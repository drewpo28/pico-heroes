/*
 * pico-heroes - see campaign.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "campaign.h"
#include "save.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr uint32_t HEAD = 12 * 1024; /* what stands before the maps is shorter */
        const Store * archives = nullptr;
        const char * const PATH[TOURS + 1] = {
            "game_maps.campaign.life_campaign",       "game_maps.campaign.might_campaign",       "game_maps.campaign.order_campaign",
            "game_maps.campaign.nature_campaign",     "game_maps.campaign.death_campaign",       "game_maps.campaign.chaos_campaign",
            "game_maps.storm_campaign.archmage",      "game_maps.storm_campaign.chaosorder",     "game_maps.storm_campaign.bard",
            "game_maps.storm_campaign.dogwoggle campaign", "game_maps.storm_campaign.death-life", "game_maps.storm_campaign.gatheringstorm",
            "game_maps.wow_campaign.spazz_chaos",     "game_maps.wow_campaign.mongo_might",      "game_maps.wow_campaign.mysterio_order",
            "game_maps.wow_campaign.erutan_nature",   "game_maps.wow_campaign.tarkin_death",     "game_maps.wow_campaign.winds_of_war",
            "game_maps.single.tutorial",
        };

        /* what stands before the packed maps; b is after it then. whole: of the file, from b's first byte. at: from there to the map that is asked for */
        bool begins( Bytes & b, const uint32_t whole, const int number, int & maps, uint32_t & at, uint32_t & bytes, Tour * const t )
        {
            const uint8_t * const from = b.p;
            const uint8_t * const sign = b.take( 10 );
            if ( !sign || memcmp( sign, "H4CAMPAIGN", 10 ) )
                return false;
            b.u32();
            maps = 1;
            if ( !b.u8() ) {
                at = static_cast<uint32_t>( b.p - from );
                bytes = whole > at ? whole - at : 0;
                return b.ok && !number && bytes;
            }
            const uint32_t v = b.u16();
            const Word name = word( b ), about = v >= 1 ? word( b ) : Word{ "", 0 };
            if ( t ) {
                copy( t->name, sizeof t->name, name );
                copy( t->about, sizeof t->about, about );
            }
            if ( v >= 2 ) {
                if ( b.u8() )
                    for ( uint32_t n = b.u16(); n-- && b.ok; ) {
                        const Word one = word( b );
                        if ( t && t->needed < Tour::NEEDS )
                            copy( t->needs[t->needed++], Tour::NAME, one );
                    }
                const bool on = b.u8();
                if ( t )
                    t->goesOn = on;
            }
            if ( v >= 3 ) {
                const uint32_t pv = b.u16();
                if ( b.u8() ) {
                    const Word asks = word( b );
                    b.u8(); /* how many persons may choose */
                    if ( t ) {
                        t->chooses = true;
                        copy( t->question, sizeof t->question, asks );
                    }
                    for ( int i = 0; i < PLAYERS; ++i )
                        if ( b.u8() ) {
                            const uint32_t face = b.u32();
                            const bool own = pv >= 1 && b.u8();
                            const Word called = own ? word( b ) : Word{ "", 0 }, life = own ? word( b ) : Word{ "", 0 };
                            if ( t ) {
                                Tour::Man & m = t->man[i];
                                m.is = true;
                                m.face = face;
                                copy( m.name, sizeof m.name, called );
                                copy( m.life, sizeof m.life, life );
                            }
                        }
                }
            }
            maps = static_cast<int>( b.u16() );
            at = bytes = 0;
            for ( int i = 0; i < maps && b.ok; ++i ) {
                const uint32_t n = b.u32();
                if ( i < number )
                    at += n;
                else if ( i == number )
                    bytes = n;
            }
            at += static_cast<uint32_t>( b.p - from );
            if ( t )
                t->maps = static_cast<uint8_t>( std::min( maps, 255 ) );
            return b.ok && number < maps && bytes && at <= whole && bytes <= whole - at;
        }

        int strong( const Hero & h )
        {
            int n = 0;
            for ( const uint8_t k : h.skill )
                n += k;
            return n;
        }

        /* the file, and where in it that stands */
        bool finds( const char * const name, File *& f, bool & own, uint32_t & at, uint32_t & whole, int & number )
        {
            int which;
            number = 0;
            own = !tourOf( name, which, number );
            if ( own ) {
                f = h3::fileOpen( name, false );
                at = 0;
                whole = f ? h3::fileSize( f ) : 0;
                lastError = "no such map";
                return f != nullptr;
            }
            const Store::Entry * const e = archives ? archives->find( Store::hash( ".h4d", 4, Store::hash( PATH[which], static_cast<uint32_t>( strlen( PATH[which] ) ) ) ) ) : nullptr;
            lastError = "this campaign is not in the archives";
            if ( !e || e->packed )
                return false;
            f = archives->fileOf( *e );
            at = e->at;
            whole = e->size & 0x0FFFFFFF;
            return true;
        }
        bool reads( const char * const name, File *& f, bool & own, uint32_t & at, uint32_t & bytes, int & maps, Tour * const t )
        {
            uint32_t whole = 0;
            int number = 0;
            if ( !finds( name, f, own, at, whole, number ) )
                return false;
            const uint32_t here = std::min( whole, HEAD );
            uint8_t * const room = static_cast<uint8_t *>( bigAlloc( HEAD ) );
            bool ok = room && here > 40 && fileRead( f, at, room, here );
            lastError = room ? "not a map of the game" : "no memory for the map's file";
            uint32_t skip = 0;
            if ( ok && !own ) /* in the archives a few numbers stand before it */
                while ( skip < 32 && memcmp( room + skip, "H4CAMPAIGN", 10 ) )
                    ++skip;
            if ( ok ) {
                Bytes b( room + skip, here - skip );
                uint32_t from = 0;
                ok = begins( b, whole - skip, number, maps, from, bytes, t );
                at += skip + from;
            }
            bigFree( room );
            return ok;
        }
    }

    void campaignsAt( const Store * const s )
    {
        archives = s;
    }
    const char * tourPath( const int which )
    {
        return PATH[which];
    }
    bool tourOf( const char * map, int & which, int & number )
    {
        if ( const char * const s = strrchr( map, '/' ) )
            map = s + 1;
        const auto digit = []( const char c ) { return c >= '0' && c <= '9'; };
        if ( map[0] != '*' || !digit( map[1] ) || !digit( map[2] ) || map[3] != '.' || !digit( map[4] ) || map[5] )
            return false;
        which = ( map[1] - '0' ) * 10 + map[2] - '0';
        number = map[4] - '0';
        return which <= TUTORIAL;
    }
    void tourMap( const int which, const int number, char * const to, const size_t room )
    {
        snprintf( to, room, "*%02d.%d", which % 100, number % 10 );
    }

    bool Packed::open( const char * const name )
    {
        close();
        if ( reads( name, file, own, at, bytes, maps, nullptr ) )
            return true;
        const char * const why = lastError;
        close();
        lastError = why;
        return false;
    }
    void Packed::close()
    {
        if ( file && own )
            h3::fileClose( file );
        file = nullptr;
    }
    bool Tour::open( const int which )
    {
        memset( static_cast<void *>( this ), 0, sizeof *this );
        char name_[8];
        tourMap( which, 0, name_, sizeof name_ );
        File * f = nullptr;
        bool own = false;
        uint32_t at, bytes;
        int n;
        return reads( name_, f, own, at, bytes, n, this );
    }

    /* ---- who waits ---- */
    void Pool::clear()
    {
        bigFree( hero );
        bigFree( gift );
        *this = Pool();
    }
    bool Pool::add( const Pool & p )
    {
        const uint32_t from = heroes;
        for ( uint32_t i = 0; i < p.heroes; ++i )
            if ( !more( hero, heroes, p.hero[i] ) )
                return false;
        for ( uint32_t i = 0; i < p.gifts; ++i ) {
            Gift g = p.gift[i];
            if ( ( g.of & OF_ALL ) == OF_HERO )
                g.of = static_cast<uint16_t>( g.of + from );
            if ( !more( gift, gifts, g ) )
                return false;
        }
        return true;
    }
    bool Pool::settles()
    {
        Pool p;
        if ( !p.add( *this ) ) {
            p.clear();
            return false;
        }
        clear();
        *this = p;
        return true;
    }
    void Pool::leaves( const uint32_t i )
    {
        uint32_t n = 0;
        for ( uint32_t k = 0; k < gifts; ++k ) {
            Gift g = gift[k];
            if ( g.of == ( OF_HERO | i ) || g.of == NONE )
                continue;
            if ( ( g.of & OF_ALL ) == OF_HERO && ( g.of & OF_WHO ) > i )
                --g.of;
            gift[n++] = g;
        }
        gifts = n;
        std::copy( hero + i + 1, hero + heroes, hero + i );
        --heroes;
        /* more() asks for room when there are 1, 2, 4.. of them: a shorter list moves then, and nothing is written outside of it */
    }
    bool Pool::pass( Ark & a )
    {
        static_assert( sizeof( Carried ) == 152, "a saved game would be another: VERSION" );
        if ( !a.grown( tag( "WAIT" ), hero, heroes, 4096 ) || !a.grown( tag( "BAGS" ), gift, gifts, 1u << 16 ) )
            return false;
        for ( uint32_t i = 0; i < gifts && !a.writes; ++i )
            if ( ( gift[i].of & OF_ALL ) == OF_HERO && ( gift[i].of & OF_WHO ) >= heroes )
                return a.ok = false;
        return true;
    }
    void Journey::clear()
    {
        came.clear();
        rest.clear();
        told = Told();
    }
    bool Journey::pass( Ark & a )
    {
        a.one( told );
        return a.ok && came.pass( a ) && rest.pass( a );
    }

    /* ---- the map begins: who of them is there ---- */
    void World::boards()
    {
        const Map & m = *_map;
        if ( _journey && _journey->is() ) {
            _journey->rest.clear();
            _journey->rest.add( _journey->came );
        }
        _aboard = static_cast<Aboard *>( m.guests ? bigAlloc( m.guests * sizeof( Aboard ) ) : nullptr );
        for ( uint32_t i = 0; _aboard && i < m.guests; ++i )
            _aboard[i].is = -1;
        if ( !_aboard || !_journey || !_journey->is() )
            return;
        const Pool & p = _journey->rest;
        const bool byColour = m.human & ( m.human - 1 ) && _journey->told.tour == TOURS - 1; /* one of several was chosen: each colour has its own */
        const auto taken = [&]( const uint32_t k ) {
            for ( uint32_t i = 0; i < m.guests; ++i )
                if ( _aboard[i].is == static_cast<int>( k ) )
                    return true;
            return false;
        };
        /* those with a name are looked for first */
        for ( const bool named : { true, false } )
            for ( uint32_t i = 0; i < m.guests; ++i ) {
                const Map::Guest & g = m.guest[i];
                const uint8_t owner = m.thing[g.thing].owner;
                if ( ( g.name[0] != 0 ) != named || ( !named && owner >= PLAYERS ) )
                    continue;
                int is = -1;
                for ( const bool mans : { true, false } ) {
                    for ( uint32_t k = 0; k < p.heroes; ++k ) {
                        const Carried & c = p.hero[k];
                        if ( c.mans != mans || taken( k ) )
                            continue;
                        if ( named ? !c.hero.named || strncasecmp( c.hero.name, g.name, sizeof c.hero.name - 1 ) : byColour ? c.owner != owner : mans ? owner != me : owner == me || c.owner != owner )
                            continue;
                        if ( is < 0 || ( !named && strong( c.hero ) > strong( p.hero[is].hero ) ) )
                            is = static_cast<int>( k );
                    }
                    if ( is >= 0 )
                        break;
                }
                _aboard[i].is = is;
            }
        for ( uint32_t i = 0; i < m.guests; ++i ) {
            const Map::Guest & g = m.guest[i];
            Thing & t = m.thing[g.thing];
            if ( _aboard[i].is < 0 ) {
                t.kind = GONE;
                continue;
            }
            m.hero[g.hero] = p.hero[_aboard[i].is].hero;
            m.hero[g.hero].town = 0;
            m.band[g.band].stack[0] = { static_cast<uint16_t>( HERO | g.hero ), 1 };
            const Cell * const at = m.cell( t.row, t.column, t.level );
            t.kind = ARMY;
            t.model = g.band;
            t.boat = at && ( at->ground & 31 ) == WATER ? static_cast<uint8_t>( alignmentOf( g.hero ) ) : 255;
        }
    }
    bool World::guest( const int hero, const bool there ) const /* there: and it came */
    {
        for ( uint32_t i = 0; _aboard && i < _map->guests; ++i )
            if ( _map->guest[i].hero == hero )
                return !there || _aboard[i].is >= 0;
        return false;
    }
    /* what they know and carry; then all that the others had goes to the person's best one */
    void World::lands()
    {
        const Map & m = *_map;
        if ( !_aboard )
            return;
        for ( uint32_t i = 0; i < m.guests; ++i )
            if ( _aboard[i].is < 0 ) { /* nobody: but it is of some class, as all are */
                Hero & h = m.hero[m.guest[i].hero];
                h.trade = 0;
                h.man = 0;
            }
        if ( !_journey || !_journey->is() )
            return;
        Pool & p = _journey->rest;
        const auto comes = [&]( const Gift & g ) {
            for ( int n = 0; n < 256; ++n )
                if ( m.goods && m.goods->in[n >> 3] >> ( n & 7 ) & 1 && ( g.relic & ( A_SCROLL | A_PARCHMENT ) ? n == ( g.relic & A_SCROLL ? 166 : 124 ) : relicNumbered( static_cast<uint32_t>( n ), 0 ) == g.relic ) )
                    return true;
            return false;
        };
        for ( uint32_t i = 0; i < m.guests; ++i ) {
            if ( _aboard[i].is < 0 )
                continue;
            const int hero = m.guest[i].hero;
            const Carried & c = p.hero[_aboard[i].is];
            const int player = m.thing[m.guest[i].thing].owner;
            _deeds[hero] = c.deeds;
            _deeds[hero].worn = 0;
            /* it wears what it wore: two hands first is not needed, for it could do so before */
            for ( uint32_t k = 0; k < p.gifts; ++k ) {
                Gift & g = p.gift[k];
                if ( g.of != ( OF_HERO | _aboard[i].is ) )
                    continue;
                if ( player == me && comes( g ) ) {
                    if ( !more( _gift, _gifts, Gift{ static_cast<uint16_t>( OF_HERO | hero ), g.relic, SACK, 0 } ) )
                        continue;
                    if ( g.at != SACK )
                        puts( _gifts - 1, static_cast<uint16_t>( OF_HERO | hero ), g.at );
                    g.of = NONE;
                }
                else
                    g.of = static_cast<uint16_t>( ( c.mans ? Pool::MANS : 0 ) | c.owner );
            }
            _deeds[hero].points = static_cast<int16_t>( mostPoints( hero ) );
        }
        /* their places are free; the highest first, so that the others keep theirs */
        for ( int k = static_cast<int>( p.heroes ); k--; )
            for ( uint32_t i = 0; i < m.guests; ++i )
                if ( _aboard[i].is == k ) {
                    for ( uint32_t n = 0; n < p.gifts; ++n ) /* what found no room */
                        if ( p.gift[n].of == ( OF_HERO | k ) )
                            p.gift[n].of = static_cast<uint16_t>( ( p.hero[k].mans ? Pool::MANS : 0 ) | p.hero[k].owner );
                    p.leaves( static_cast<uint32_t>( k ) );
                    break;
                }
        int best = -1, army_ = -1, dear = 0;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == me && !_army[i].empty() ) {
                for ( const Stack & s : _army[i].stack )
                    if ( s.what != NONE && s.what & HERO ) {
                        if ( best < 0 || strong( m.hero[s.what & ~HERO] ) > strong( m.hero[best] ) )
                            best = s.what & ~HERO;
                    }
                    else if ( s.what != NONE && ( army_ < 0 || _creature[s.what].experience > dear ) )
                        army_ = i, dear = _creature[s.what].experience;
            }
        uint32_t n = 0;
        for ( uint32_t k = 0; k < p.gifts; ++k ) {
            const Gift g = p.gift[k];
            if ( g.of == NONE )
                continue;
            const bool mans = ( g.of & OF_ALL ) == OF_HERO ? p.hero[g.of & OF_WHO].mans : g.of & Pool::MANS;
            if ( mans && ( best >= 0 || army_ >= 0 ) && comes( g ) && more( _gift, _gifts, Gift{ static_cast<uint16_t>( best >= 0 ? OF_HERO | best : army_ ), g.relic, SACK, 0 } ) )
                continue;
            p.gift[n++] = g;
        }
        p.gifts = n;
    }

    /* ---- the map is won ---- */
    bool World::departs()
    {
        if ( !_journey || !_journey->is() )
            return false;
        const Map & m = *_map;
        Pool now;
        bool ok = true;
        const auto goes = [&]( const Gift & g ) {
            for ( int n = 0; n < 256; ++n )
                if ( m.goods && m.goods->out[n >> 3] >> ( n & 7 ) & 1 && ( g.relic & ( A_SCROLL | A_PARCHMENT ) ? n == ( g.relic & A_SCROLL ? 166 : 124 ) : relicNumbered( static_cast<uint32_t>( n ), 0 ) == g.relic ) )
                    return true;
            return false;
        };
        const auto joins_ = [&]( const int hero, const int owner ) {
            Carried c = {};
            c.hero = m.hero[hero];
            c.hero.town = 0;
            c.owner = static_cast<uint8_t>( owner );
            c.mans = owner == eye;
            Deeds & to = c.deeds;
            to = _deeds[hero];
            to.spells = to.worn = 0;
            to.hurt = 0;
            to.dead = false;
            to.calls = 0;
            to.leads = 0;
            const uint16_t as = static_cast<uint16_t>( OF_HERO | now.heroes );
            ok = ok && more( now.hero, now.heroes, c );
            for ( uint32_t i = 0; i < _gifts && ok; ++i )
                if ( _gift[i].of == ( OF_HERO | hero ) && goes( _gift[i] ) )
                    ok = more( now.gift, now.gifts, Gift{ as, _gift[i].relic, _gift[i].at, 0 } );
        };
        for ( int p = 0; p < PLAYERS; ++p ) {
            troops( p, [&]( const Stack ( &s )[STACKS] ) {
                for ( const Stack & k : s )
                    if ( k.what != NONE && k.what & HERO )
                        joins_( k.what & ~HERO, p );
            } );
            for ( uint32_t i = 0; _convoys && i < _convoys->cells; ++i )
                if ( _convoys->cell[i].owner == p )
                    joins_( _convoys->cell[i].hero, p );
        }
        /* what the person's creatures carry */
        for ( uint32_t i = 0; i < _gifts && ok; ++i ) {
            const Gift & g = _gift[i];
            const uint16_t of = g.of & OF_WHO;
            const bool mine = !( g.of & OF_ALL ) ? of < _armies && _army[of].there && _army[of].owner == eye : ( g.of & OF_ALL ) == OF_TOWN && of < _towns && where( _town[of] ).owner == eye;
            if ( mine && goes( g ) )
                ok = more( now.gift, now.gifts, Gift{ static_cast<uint16_t>( Pool::MANS | eye ), g.relic, SACK, 0 } );
        }
        ok = ok && now.add( _journey->rest );
        if ( !ok ) {
            now.clear();
            lastError = "no memory for those who go on";
            return false;
        }
        _journey->came.clear();
        _journey->rest.clear();
        _journey->came = now;
        return true;
    }

    /* ---- what a won campaign leaves ---- */
    namespace
    {
        struct Legacy
        {
            uint32_t magic, version, size, sum;
        };
        constexpr uint32_t SIGN = 0x43573448 /* H4WC */, FIRST = 1;
    }
    uint32_t legacySave( bool ( *const to )( uint32_t, const void *, uint32_t ), Pool & p )
    {
        Legacy h = {};
        Ark a = { true, true, sizeof h, 0, 0, 2166136261u, 0, nullptr, to, static_cast<uint8_t *>( bigAlloc( Ark::ROOM ) ), FIRST };
        lastError = a.room ? "The card does not take what the campaign leaves." : "no memory for what the campaign leaves";
        bool ok = a.room && to( 0, &h, sizeof h ) && p.pass( a );
        if ( ok )
            a.flush();
        bigFree( a.room );
        h = { SIGN, FIRST, a.at, a.sum };
        ok = ok && a.ok && to( 0, &h, sizeof h );
        return ok ? h.size : 0;
    }
    bool legacyLoad( const char * const file, Pool & to )
    {
        lastError = "This is not what a campaign has left, or it is damaged.";
        File * const f = h3::fileOpen( file, false );
        const uint32_t n = f ? h3::fileSize( f ) : 0;
        Legacy h;
        bool ok = n > sizeof h && h3::fileRead( f, 0, &h, sizeof h ) && h.magic == SIGN && h.version == FIRST && h.size == n;
        uint8_t * const room = static_cast<uint8_t *>( ok ? bigAlloc( Ark::ROOM ) : nullptr );
        ok = ok && room;
        uint32_t sum = 2166136261u;
        for ( uint32_t at = sizeof h; ok && at < n; ) {
            const uint32_t k = std::min( Ark::ROOM, n - at );
            ok = h3::fileRead( f, at, room, k );
            for ( uint32_t i = 0; ok && i < k; ++i )
                sum = ( sum ^ room[i] ) * 16777619u;
            at += k;
        }
        ok = ok && sum == h.sum;
        if ( ok ) {
            Pool p;
            Ark a = { false, true, sizeof h, 0, 0, 0, n, f, nullptr, room, FIRST };
            ok = p.pass( a ) && to.add( p );
            p.clear();
        }
        if ( f )
            h3::fileClose( f );
        bigFree( room );
        return ok;
    }
}
