/*
 * pico-heroes3 - see campaign.h. An .H3C is one gzip member with all that is told of the scenarios, then one for the map of each;
 * the format as VCMI reads it (GPL-2.0-or-later). SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "campaign.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "panel.h"
#include "scene.h"

namespace h3
{
    namespace
    {
#include "campaign.inc"

        constexpr uint32_t TEXT = 32 * 1024, HEAD = 64 * 1024;
        constexpr int ABOUT = 1000;

        struct Reader
        {
            const uint8_t *p, *end;
            bool bad;
            char * text;
            uint32_t used;
            uint32_t u8()
            {
                bad |= p >= end;
                return bad ? 0 : *p++;
            }
            uint32_t u16()
            {
                const uint32_t a = u8();
                return a | u8() << 8;
            }
            uint32_t u32()
            {
                const uint32_t a = u16();
                return a | u16() << 16;
            }
            void bytes( uint8_t * const to, const int n )
            {
                for ( int i = 0; i < n; ++i )
                    to[i] = static_cast<uint8_t>( u8() );
            }
            uint32_t keep( const char * const from, const uint32_t n ) /* its place in the texts */
            {
                if ( !n || used + n + 1 > TEXT )
                    return 0;
                const uint32_t at = used;
                memcpy( text + at, from, n );
                text[at + n] = 0;
                used += n + 1;
                return at;
            }
            uint32_t string()
            {
                const uint32_t n = u32();
                bad |= n > static_cast<uint32_t>( end - p );
                if ( bad )
                    return 0;
                p += n;
                return keep( reinterpret_cast<const char *>( p - n ), n );
            }
            void told( Telling & to )
            {
                if ( !u8() )
                    return;
                to.film = static_cast<uint8_t>( u8() );
                to.music = static_cast<uint8_t>( u8() );
                to.text = string();
            }
            Boon gift( const int option )
            {
                Boon b = {};
                if ( option != 1 ) {
                    b.is = option == 2 ? GIFT_HEROES : GIFT_HERO;
                    b.player = static_cast<uint8_t>( u8() & 7 );
                    if ( option == 2 )
                        b.what = static_cast<uint8_t>( u8() );
                    else
                        b.hero = static_cast<uint16_t>( u16() );
                    return b;
                }
                b.is = static_cast<uint8_t>( u8() );
                if ( b.is != GIFT_BUILDING && b.is != GIFT_GOODS )
                    b.hero = static_cast<uint16_t>( u16() );
                switch ( b.is ) {
                case GIFT_SPELL:
                case GIFT_SCROLL:
                case GIFT_BUILDING:
                    b.what = static_cast<uint8_t>( u8() );
                    break;
                case GIFT_CREATURE:
                    b.who = static_cast<uint16_t>( u16() );
                    b.many = static_cast<int32_t>( u16() );
                    break;
                case GIFT_ART:
                    b.who = static_cast<uint16_t>( u16() );
                    break;
                case GIFT_PRIMARY:
                    bytes( b.primary, 4 );
                    break;
                case GIFT_ABILITY:
                    b.what = static_cast<uint8_t>( u8() );
                    b.level = static_cast<uint8_t>( u8() );
                    break;
                case GIFT_GOODS:
                    b.what = static_cast<uint8_t>( u8() );
                    b.many = static_cast<int32_t>( u32() );
                    break;
                default:
                    bad = true;
                }
                return b;
            }
        };

        Lod blade; /* the second set's archive; it is not needed for anything else */
        const Lod * archive( const Archives & a, const int number )
        {
            return number < 0 || number >= CAMPAIGNS ? nullptr : KNOWN[number].set == 1 ? &blade : &a.pictures;
        }
        void fileOf( const int number, char * const to, const uint32_t size )
        {
            snprintf( to, size, "%s.h3c", KNOWN[number].file );
        }
        void voices( const char * from, Stage * const stage, const int stages ) /* see Known */
        {
            for ( int i = 0; *from; ++i ) {
                const bool after = i >= stages || ( *from >= '0' && *from <= '9' );
                const int at = after ? *from++ - '0' : i;
                Stage & s = stage[std::max( 0, std::min( after && from[-1] >= 'a' ? from[-1] - 'a' + 10 : at, STAGES - 1 ) )];
                Telling & t = after ? s.then : s.before;
                size_t n = strcspn( from, " " );
                snprintf( t.voice, sizeof t.voice, "%.*s", static_cast<int>( std::min( n, sizeof t.voice - 1 ) ), from );
                from += n;
                from += *from == ' ';
            }
        }
    }

    void campaignsOpen( const char * const dir )
    {
        char name[256];
        snprintf( name, sizeof name, "%s/H3ab_bmp.lod", dir );
        blade.open( name );
        lastError = nullptr;
    }
    void campaignsClose()
    {
        blade.close();
    }
    const Lod & campaignPictures( const Archives & a, const int number )
    {
        return *archive( a, number );
    }

    bool Campaign::load( const Archives & a, const int n )
    {
        drop();
        const Lod * const lod = archive( a, n );
        char name_[16];
        uint32_t size = 0;
        if ( lod )
            fileOf( n, name_, sizeof name_ );
        uint8_t * const file = lod ? lod->load( name_, size ) : nullptr;
        uint8_t * const head = file ? static_cast<uint8_t *>( bigAlloc( HEAD ) ) : nullptr;
        text = head ? static_cast<char *>( bigAlloc( TEXT ) ) : nullptr;
        if ( !text ) {
            bigFree( head );
            bigFree( file );
            lastError = file ? "no memory for the campaign" : "the campaign is not in the archives";
            return false;
        }
        text[0] = 0;
        Reader r = { head, head + inflateSome( file, size, head, HEAD ), false, text, 1 };
        const uint32_t version = r.u32();
        land = static_cast<uint8_t>( r.u8() - 1 );
        bool ok = version >= 4 && version <= 6 && land < 20 && !r.bad;
        snprintf( name, sizeof name, "%s", at( r.string() ) );
        about = r.string();
        levels = version > 4 && r.u8();
        music = static_cast<uint8_t>( r.u8() );
        stages = ok ? LANDS[land].stages : 0;
        uint64_t all = 0;
        for ( int i = 0; i < stages && !r.bad; ++i ) {
            Stage & s = stage[i];
            r.string(); /* the map's file */
            s.size = r.u32();
            all += s.size;
            s.after = static_cast<uint16_t>( stages > 8 ? r.u16() : r.u8() );
            s.colour = static_cast<uint8_t>( r.u8() & 7 );
            s.level = static_cast<uint8_t>( std::min<uint32_t>( r.u8(), 4 ) );
            s.region = r.string();
            r.told( s.before );
            r.told( s.then );
            s.keeps = static_cast<uint8_t>( r.u8() );
            r.bytes( s.creatures, sizeof s.creatures );
            r.bytes( s.arts, version < 6 ? 17 : 18 );
            const uint32_t option = r.u8();
            r.bad |= option > 3;
            if ( option == 1 )
                s.player = static_cast<uint8_t>( r.u8() & 7 );
            const uint32_t gifts = option ? r.u8() : 0;
            for ( uint32_t k = 0; k < gifts && !r.bad; ++k ) {
                const Boon b = r.gift( static_cast<int>( option ) );
                if ( s.gifts < GIFTS )
                    s.gift[s.gifts++] = b;
            }
        }
        ok = ok && !r.bad && all < size;
        uint32_t from = static_cast<uint32_t>( size - std::min<uint64_t>( all, size ) );
        char * const words = static_cast<char *>( bigAlloc( 4096 ) );
        for ( int i = 0; i < stages && ok; ++i ) {
            Stage & s = stage[i];
            s.at = from;
            from += s.size;
            if ( !s.size )
                continue;
            words ? words[0] = 0 : 0;
            ok = mapHead( file + s.at, s.size, s.head, words, words ? ABOUT : 0, s.awaits );
            snprintf( s.head.file, sizeof s.head.file, "@%s:%d", KNOWN[n].file, i );
            s.about = words ? r.keep( words, static_cast<uint32_t>( strlen( words ) ) ) : 0;
        }
        bigFree( words );
        bigFree( head );
        bigFree( file );
        if ( !ok ) {
            drop();
            lastError = "the campaign's file cannot be read";
            return false;
        }
        voices( KNOWN[n].voice, stage, n == 1 ? 3 : stages ); /* the one with four regions that are nothing but seen */
        number = n;
        return true;
    }

    bool Campaign::write( const Archives & a, const int which, const SavePut put ) const
    {
        const Lod * const lod = archive( a, number );
        if ( !lod || which < 0 || which >= stages || !stage[which].size )
            return false;
        char name_[16];
        uint32_t size = 0;
        fileOf( number, name_, sizeof name_ );
        uint8_t * const file = lod->load( name_, size );
        const Stage & s = stage[which];
        const bool ok = file && s.at + s.size <= size && put( file + s.at, s.size );
        bigFree( file );
        if ( !ok )
            lastError = "the scenario's map cannot be written to the card";
        return ok;
    }

    void Campaign::drop()
    {
        bigFree( text );
        *this = Campaign();
    }

    bool Campaign::open( const Crusade & c, const int which ) const
    {
        if ( which < 0 || which >= stages || !stage[which].size || c.has( which ) )
            return false;
        for ( int i = 0; i < stages; ++i )
            if ( stage[which].after >> i & 1 && !c.has( i ) )
                return false;
        return true;
    }
    bool Campaign::over( const Crusade & c ) const
    {
        for ( int i = 0; i < stages; ++i )
            if ( stage[i].size && !c.has( i ) )
                return false;
        return stages > 0;
    }
    void Campaign::awaited( const Crusade & c, uint8_t to[20] ) const
    {
        memset( to, 0, 20 );
        for ( int i = 0; i < stages; ++i )
            if ( stage[i].size && !c.has( i ) )
                for ( int k = 0; k < 20; ++k )
                    to[k] |= stage[i].awaits[k];
    }
    void Campaign::march( Crusade & c, const int which, const int gift ) const
    {
        const Stage & s = stage[which];
        March & m = c.march;
        memset( &m, 0, sizeof m );
        snprintf( c.file, sizeof c.file, "%s", KNOWN[number].file );
        c.now = static_cast<uint8_t>( which );
        c.gift[which] = static_cast<uint8_t>( gift >= 0 && gift < s.gifts ? gift + 1 : 0 );
        m.gift.is = NO_GIFT;
        if ( c.gift[which] )
            m.gift = s.gift[gift];
        const bool other = m.gift.is == GIFT_HEROES || m.gift.is == GIFT_HERO;
        m.player = other ? m.gift.player : s.player;
        if ( !( s.head.humans >> m.player & 1 ) && s.head.humans ) /* the file says nothing, or not the truth */
            m.player = static_cast<uint8_t>( __builtin_ctz( s.head.humans ) );
        m.from = m.gift.is == GIFT_HEROES ? m.gift.what : c.wins ? c.won[c.wins - 1] : NO_STAGE;
        m.keeps = s.keeps;
        memcpy( m.creatures, s.creatures, sizeof m.creatures );
        memcpy( m.arts, s.arts, sizeof m.arts );
        awaited( c, m.awaited );
        const char * const f = KNOWN[number].file;
        if ( !strcmp( f, "YOG" ) )
            m.odd = static_cast<uint8_t>( YOG_ALONE | ( which == 2 ? YOG_ARMED : 0 ) );
        else if ( !strcmp( f, "GEM" ) || !strcmp( f, "FINAL" ) )
            m.odd = GEM_WITCH;
    }

    CampaignPlace campaignPlace( const int n )
    {
        const Known & k = KNOWN[n];
        return { k.file, k.picture, k.set, k.x, k.y, k.needs };
    }
    int campaignFirst( const int set )
    {
        int n = 0;
        while ( n < CAMPAIGNS && KNOWN[n].set < set )
            ++n;
        return n;
    }
    int campaignNumber( const char * const file )
    {
        for ( int i = 0; i < CAMPAIGNS; ++i )
            if ( !strcasecmp( KNOWN[i].file, file ) )
                return i;
        return -1;
    }
    bool campaignThere( const Archives & a, const int n )
    {
        const Lod * const lod = archive( a, n );
        char name[16];
        if ( lod )
            fileOf( n, name, sizeof name );
        return lod && lod->has( name );
    }

    bool campaignSetup( const Crusade & c, const char * const map, Setup & to )
    {
        static Seats seats H3_COLD;
        if ( !mapSeats( map, seats ) )
            return false;
        to = setupUsual( seats, 0 );
        const int p = c.march.player & 7;
        to.who[p] = 1;
        snprintf( to.name[0], sizeof to.name[0], "%.15s", c.player );
        if ( c.march.gift.is == GIFT_HERO )
            to.hero[p] = c.march.gift.hero < 156 ? static_cast<uint8_t>( c.march.gift.hero ) : static_cast<uint8_t>( ANYONE );
        return true;
    }

    void campaignTitle( const Archives & a, const int n, char * const to, const uint32_t size )
    {
        static uint8_t in[1024] H3_COLD, out[256] H3_COLD;
        char name[16];
        fileOf( n, name, sizeof name );
        to[0] = 0;
        if ( !campaignThere( a, n ) || !archive( a, n )->begin( name, in, sizeof in ) || inflateSome( in, sizeof in, out, sizeof out ) != sizeof out )
            return;
        const uint32_t length = std::min<uint32_t>( out[5] | out[6] << 8, sizeof out - 9 );
        snprintf( to, size, "%.*s", static_cast<int>( length ), reinterpret_cast<const char *>( out ) + 9 );
    }

    void campaignAbout( const Archives & a, const char * const map, char * const to, const uint32_t size )
    {
        static Campaign c H3_COLD;
        const char * const colon = strchr( map, ':' );
        const int which = colon ? atoi( colon + 1 ) : -1;
        char file[12];
        snprintf( file, sizeof file, "%.*s", static_cast<int>( colon ? std::min<ptrdiff_t>( colon - map - 1, 11 ) : 0 ), map + 1 );
        to[0] = 0;
        if ( c.load( a, campaignNumber( file ) ) && which >= 0 && which < c.stages )
            snprintf( to, size, "%s", c.at( c.stage[which].about ) );
        c.drop();
    }

    const char * campaignFilm( const int film, const char *& then )
    {
        then = film == 14 ? "EVIL2AP2" : film == 36 ? "H3ABdb4b" : film == 82 ? "H3x2_RNe2" : nullptr;
        return film >= 0 && film <= 100 ? FILMS[film] : "";
    }

    CampaignRegion campaignRegion( const int land, const int which, const int what, const int colour )
    {
        static const char * const kinds[3] = { "En", "Se", "Co" };
        static const char * const one[8] = { "R", "B", "N", "G", "O", "V", "T", "P" }, * const two[8] = { "Re", "Bl", "Br", "Gr", "Or", "Vi", "Te", "Pi" };
        CampaignRegion to = {};
        if ( land >= 0 && land < 20 && which >= 0 && which < LANDS[land].stages ) {
            const Land & l = LANDS[land];
            const Region & r = l.region[which];
            to.x = r.x;
            to.y = r.y;
            snprintf( to.picture, sizeof to.picture, "%s%s_%s%s.pcx", l.pre, r.part, kinds[what], ( land < 7 ? one : two )[colour & 7] );
        }
        return to;
    }

    void boonLook( const Archives & a, const Campaign & c, const int which, const int gift, BoonLook & to )
    {
        memset( &to, 0, sizeof to );
        to.frame = -1;
        const Stage & s = c.stage[which];
        if ( gift < 0 || gift >= s.gifts )
            return;
        const Boon & g = s.gift[gift];
        const Lod & lod = a.pictures;
        char what[80] = "", more[40] = "", form[80] = "", both[128] = "";
        const auto cell = [&]( const char * const file, const int line, const int column ) { worldCell( lod, file, line, column, what, sizeof what ); };
        const auto general = [&]( const int line ) { worldLine( lod, &line, 1, form, sizeof form ); };
        const auto frame = [&]( const char * const def, const int n ) {
            snprintf( to.picture, sizeof to.picture, "%s.def", def );
            to.frame = n;
        };
        /* the texts have one %s, or a %d and a %s */
        const auto say = [&]( const char * const with ) {
            const char * const at = strstr( form, "%s" );
            at ? snprintf( to.text, sizeof to.text, "%.*s%s%s", static_cast<int>( at - form ), form, with, at + 2 ) : snprintf( to.text, sizeof to.text, "%s", form );
        };
        const auto count = [&] {
            snprintf( both, sizeof both, "%ld %s", static_cast<long>( g.many ), what );
            general( 716 );
            say( both );
        };
        switch ( g.is ) {
        case GIFT_SPELL:
        case GIFT_SCROLL:
            frame( "spellbon", g.what );
            worldWord( lod, WORD_SPELL, g.what, what, sizeof what );
            general( g.is == GIFT_SPELL ? 716 : 717 );
            say( what );
            break;
        case GIFT_CREATURE:
            frame( "twcrport", g.who + 2 );
            worldWord( lod, WORD_CREATURES, g.who, what, sizeof what );
            count();
            break;
        case GIFT_BUILDING:
            for ( const Built & b : BUILDS )
                if ( b.campaign == c.number && b.stage == which && b.number == g.what ) {
                    snprintf( to.picture, sizeof to.picture, "%s.pcx", b.picture );
                    worldWord( lod, WORD_BUILDING, b.town * 64 + b.id, what, sizeof what );
                }
            snprintf( to.text, sizeof to.text, "%s", what );
            break;
        case GIFT_ART:
            frame( "artifbon", g.who );
            cell( "artraits.txt", 2 + g.who, 0 );
            general( 716 );
            say( what );
            break;
        case GIFT_PRIMARY: {
            int most = 0;
            size_t n = 0;
            for ( int i = 0; i < 4; ++i ) {
                most = g.primary[i] > g.primary[most] ? i : most;
                static const char * const names[4] = { "Attack Skill", "Defense Skill", "Spell Power", "Knowledge" };
                if ( g.primary[i] && n < sizeof what )
                    n += static_cast<size_t>( snprintf( what + n, sizeof what - n, "%s%u %s", n ? ", " : "", g.primary[i], names[i] ) );
            }
            frame( "pskilbon", most );
            general( 716 );
            say( what );
            break;
        }
        case GIFT_ABILITY:
            frame( "sskilbon", g.what * 3 + std::max<int>( g.level, 1 ) - 1 );
            cell( "skilllev.txt", std::max<int>( g.level, 1 ) - 1, 0 );
            snprintf( more, sizeof more, "%s", what );
            cell( "sstraits.txt", 2 + g.what, 0 );
            snprintf( both, sizeof both, "%s %s", more, what );
            general( 716 );
            say( both );
            break;
        case GIFT_GOODS:
            frame( "bores", g.what == GOODS_COMMON ? 7 : g.what == GOODS_RARE ? 8 : g.what );
            if ( g.what < RESOURCES )
                cell( "restypes.txt", g.what, 0 );
            else {
                general( g.what == GOODS_COMMON ? 722 : 723 );
                snprintf( what, sizeof what, "%s", form );
            }
            count();
            break;
        case GIFT_HEROES:
            frame( "crest58", g.player );
            general( 720 );
            say( g.what < c.stages ? c.stage[g.what].head.name : "" );
            break;
        case GIFT_HERO:
            if ( g.hero > 155 ) {
                snprintf( to.picture, sizeof to.picture, "cbonn1a3.pcx" );
                general( 721 );
                snprintf( to.text, sizeof to.text, "%s", form );
                break;
            }
            portraitName( g.hero, to.picture, sizeof to.picture, true );
            cell( "hotraits.txt", 2 + g.hero, 0 );
            general( 716 );
            say( what );
            break;
        default:
            break;
        }
    }
}
