/*
 * pico-heroes3 - H3M maps.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "map.h"

namespace h3
{
    namespace
    {
        struct Reader
        {
            const uint8_t * p;
            const uint8_t * end;
            bool ab, sod;
            bool bad = false;
            uint32_t amount = 0; /* of the object read last */
            uint16_t link = 0;   /* its phase, if it has one of its own */
            Extra extra = {};    /* the same, for a town and a hero */
            Map * map = nullptr; /* for its texts */
            bool some = false;   /* something is guarded or given there */

            void skip( const uint32_t n )
            {
                if ( n > static_cast<uint32_t>( end - p ) ) {
                    bad = true;
                    p = end;
                }
                else
                    p += n;
            }
            uint32_t get( const int n )
            {
                const uint8_t * q = p;
                skip( n );
                uint32_t v = 0;
                if ( !bad )
                    for ( int i = 0; i < n; ++i )
                        v |= static_cast<uint32_t>( q[i] ) << ( 8 * i );
                return v;
            }
            uint32_t u8()
            {
                return get( 1 );
            }
            uint32_t u16()
            {
                return get( 2 );
            }
            uint32_t u32()
            {
                return get( 4 );
            }
            bool flag()
            {
                const uint32_t v = u8();
                if ( v > 1 )
                    bad = true; /* read out of step */
                return v == 1;
            }
            void text()
            {
                skip( u32() );
            }
            void text( char * to, const uint32_t size )
            {
                const uint32_t n = u32(), k = std::min( n, size - 1 );
                const uint8_t * t = p;
                skip( n );
                if ( !bad )
                    memcpy( to, t, k );
                to[bad ? 0 : k] = 0;
            }
            uint32_t id() /* an artifact's or a creature's */
            {
                return ab ? u16() : u8();
            }
            void bits( uint8_t ( &to )[9] ) /* a bit a spell */
            {
                for ( uint8_t & b : to )
                    b = static_cast<uint8_t>( u8() );
            }
            int idSize() const
            {
                return ab ? 2 : 1;
            }
            void creatures()
            {
                skip( 7 * ( idSize() + 2 ) );
            }
            void army()
            {
                extra.hasArmy = true;
                for ( Force & f : extra.army ) {
                    const uint32_t most = ab ? 0xFFFF : 0xFF, who = id();
                    f.many = static_cast<uint16_t>( u16() );
                    f.who = static_cast<uint16_t>( who == most ? NOBODY : who >= most - 14 ? ANY_CREATURE + ( most - 1 - who ) : who );
                    if ( !f.many )
                        f.who = NOBODY;
                }
            }
            void said()
            {
                const uint32_t n = u32();
                const uint8_t * const t = p;
                skip( n );
                if ( !bad && n && map )
                    extra.text = map->addText( t, n );
                some |= extra.text != 0;
            }
            void guards()
            {
                if ( !flag() )
                    return;
                said();
                if ( flag() ) {
                    army();
                    some = true;
                }
                skip( 4 );
            }
            uint16_t artifact() /* 0: none */
            {
                const uint32_t a = id();
                return static_cast<uint16_t>( a && a < 141 && a != 1 ? a : 0 );
            }
            void artifacts()
            {
                if ( !flag() )
                    return;
                extra.ownArts = true;
                for ( int slot = 0; slot < ( sod ? 19 : 18 ); ++slot ) {
                    if ( slot == 17 ) { /* the book's */
                        extra.book = id() == 0;
                        continue;
                    }
                    const uint16_t what = artifact();
                    if ( what >= 3 && what <= 6 )
                        extra.machines |= what == 3 ? 0 : what == 4 ? 1 : what == 5 ? 4 : 2;
                    else
                        extra.worn[slot] = what;
                }
                int k = 0;
                for ( uint32_t n = u16(); n && !bad; --n )
                    if ( const uint16_t what = artifact(); what > 6 && k < 16 )
                        extra.pack[k++] = what;
            }
            void event()
            {
                text();
                text();
                skip( 28 + 1 );
                if ( sod )
                    skip( 1 );
                skip( 1 + 2 + 2 + 16 );
            }
            uint32_t quest()
            {
                const uint32_t type = u8();
                switch ( type ) {
                case 0:
                    return 0;
                case 1:
                case 2:
                case 3:
                case 4:
                    skip( 4 );
                    break;
                case 5:
                    skip( u8() * idSize() );
                    break;
                case 6:
                    skip( u8() * ( idSize() + 2 ) );
                    break;
                case 7:
                    skip( 28 );
                    break;
                case 8:
                case 9:
                    skip( 1 );
                    break;
                default:
                    bad = true;
                }
                skip( 4 );
                text();
                text();
                text();
                return type;
            }
            void box()
            {
                guards();
                skip( 4 + 4 + 1 + 1 + 28 + 4 );
                skip( u8() * 2 );
                skip( u8() * idSize() );
                skip( u8() );
                skip( u8() * ( idSize() + 2 ) );
                skip( 8 );
            }
            uint32_t hero()
            {
                if ( ab )
                    skip( 4 );
                const uint32_t owner = u8();
                extra.hero = static_cast<uint8_t>( u8() );
                if ( flag() )
                    text( extra.name, sizeof extra.name );
                if ( !sod || flag() )
                    extra.experience = static_cast<int>( std::min<uint32_t>( u32(), 2000000000 ) );
                if ( flag() )
                    skip( 1 );
                if ( flag() ) {
                    extra.ownSkills = true;
                    int k = 0;
                    for ( uint32_t n = u32(); n && !bad; --n ) {
                        const uint32_t skill = u8();
                        const uint8_t level = static_cast<uint8_t>( std::min<uint32_t>( u8(), 3 ) );
                        if ( skill < ABILITIES && level && k < ABLE )
                            extra.able[k++] = { static_cast<uint8_t>( skill ), level };
                    }
                }
                if ( flag() )
                    army();
                skip( 1 );
                artifacts();
                skip( 1 );
                if ( ab ) {
                    if ( flag() )
                        text();
                    skip( 1 );
                }
                if ( sod ) {
                    if ( flag() ) {
                        extra.ownSpells = true;
                        bits( extra.spells );
                    }
                    if ( flag() ) {
                        extra.ownPrimary = true;
                        for ( uint8_t & v : extra.primary )
                            v = static_cast<uint8_t>( u8() );
                    }
                }
                else if ( ab ) {
                    const uint32_t spell = u8(); /* 254: his usual one, 255: none */
                    extra.ownSpells = spell != 254;
                    if ( spell < 72 )
                        extra.spells[spell / 8] = static_cast<uint8_t>( 1 << spell % 8 );
                }
                skip( 16 );
                return owner;
            }
            uint32_t town()
            {
                if ( ab )
                    link = static_cast<uint16_t>( u32() );
                const uint32_t owner = u8();
                if ( flag() )
                    text( extra.name, sizeof extra.name );
                if ( flag() )
                    army();
                skip( 1 );
                extra.custom = flag();
                if ( extra.custom ) {
                    for ( uint8_t & b : extra.bits )
                        b = static_cast<uint8_t>( u8() );
                    skip( 6 );
                }
                else
                    extra.fort = flag();
                if ( ab )
                    bits( extra.spells );
                bits( extra.never );
                for ( uint32_t n = u32(); n && !bad; --n ) {
                    event();
                    skip( 6 + 14 + 4 );
                }
                if ( sod )
                    skip( 1 );
                skip( 3 );
                return owner;
            }
            void seer()
            {
                const bool mission = ab ? quest() != 0 : u8() != 0xFF;
                if ( mission ) {
                    static const uint8_t reward[11] = { 0, 4, 4, 1, 1, 5, 2, 2, 0, 1, 2 };
                    const uint32_t type = u8();
                    if ( type > 10 )
                        bad = true;
                    else
                        skip( reward[type] + ( type == 8 || type == 10 ? idSize() : 0 ) );
                }
                else
                    skip( 1 );
                skip( 2 );
            }

            void header( Map & map );
            void rules( Map & map );
            uint32_t body( uint32_t id, uint32_t sub );
        };

        void Reader::header( Map & map )
        {
            skip( 1 );
            map.size = static_cast<int>( u32() );
            map.levels = flag() ? 2 : 1;
            const uint32_t n = u32();
            const uint8_t * t = p;
            skip( n );
            if ( !bad ) {
                const uint32_t k = std::min<uint32_t>( n, sizeof map.name - 1 );
                memcpy( map.name, t, k );
                map.name[k] = 0;
            }
            const uint32_t size = std::min<uint32_t>( u32(), static_cast<uint32_t>( end - p ) );
            map.about = size ? static_cast<char *>( bigAlloc( size + 1 ) ) : nullptr;
            if ( map.about ) {
                memcpy( map.about, p, size );
                map.about[size] = 0;
            }
            skip( size );
            map.difficulty = static_cast<uint8_t>( u8() );
            skip( ab ? 1 : 0 );
            for ( int i = 0; i < 8; ++i ) {
                const bool person = flag(), machine = flag();
                if ( person )
                    map.humans |= static_cast<uint8_t>( 1 << i );
                if ( person || machine )
                    map.players |= static_cast<uint8_t>( 1 << i );
                skip( 1 + ( sod ? 1 : 0 ) + ( ab ? 2 : 1 ) + 1 );
                if ( flag() )
                    skip( ( ab ? 2 : 0 ) + 3 );
                skip( 1 );
                if ( u8() != 0xFF ) {
                    skip( 1 );
                    text();
                }
                if ( ab ) {
                    skip( 1 );
                    for ( uint32_t k = u32(); k && !bad; --k ) {
                        skip( 1 );
                        text();
                    }
                }
            }
            const uint32_t win = u8();
            map.win = static_cast<uint8_t>( win );
            if ( win != 0xFF ) {
                map.alsoUsual = u8();
                skip( 1 );
                static const uint8_t more[11] = { 0, 4, 5, 5, 3, 3, 3, 3, 0, 0, 4 };
                if ( win > 10 )
                    bad = true;
                else
                    skip( more[win] + ( win < 2 ? idSize() : 0 ) );
            }
            const uint32_t loss = u8();
            if ( loss != 0xFF )
                skip( loss < 2 ? 3 : 2 );
            map.loss = static_cast<uint8_t>( loss );
            const bool teams = u8();
            for ( uint8_t & i : map.team )
                i = teams ? static_cast<uint8_t>( u8() ) : 255;
        }

        void Reader::rules( Map & map )
        {
            for ( int i = 0; i < ( ab ? 20 : 16 ); ++i )
                map.heroes[i] = static_cast<uint8_t>( u8() );
            if ( ab )
                skip( u32() );
            if ( sod )
                for ( uint32_t k = u8(); k && !bad; --k ) {
                    skip( 2 );
                    text();
                    skip( 1 );
                }
            skip( 31 );
            if ( ab )
                for ( int i = 0; i < ( sod ? 18 : 17 ); ++i )
                    map.noArts[i] = static_cast<uint8_t>( u8() );
            if ( sod ) {
                bits( map.noSpells );
                map.noAble = u32();
            }
            for ( uint32_t k = u32(); k && !bad; --k ) {
                text();
                text();
            }
            if ( sod )
                for ( int i = 0; i < 156 && !bad; ++i ) {
                    if ( !flag() )
                        continue;
                    if ( flag() )
                        skip( 4 );
                    if ( flag() )
                        skip( u32() * 2 );
                    artifacts();
                    if ( flag() )
                        text();
                    skip( 1 );
                    if ( flag() )
                        skip( 9 );
                    if ( flag() )
                        skip( 4 );
                }
        }

        /* what follows an object by its class; gives its owner */
        uint32_t Reader::body( const uint32_t id, const uint32_t sub )
        {
            switch ( id ) {
            case 26: /* event */
                box();
                skip( 1 + 1 + 1 + 4 );
                break;
            case 6: /* Pandora's box */
                box();
                break;
            case 34:
            case 70:
            case 62: /* heroes, prison */
                return hero();
            case 54:
            case 71:
            case 72:
            case 73:
            case 74:
            case 75:
            case 162:
            case 163:
            case 164: /* monsters */
                if ( ab )
                    skip( 4 );
                amount = u16();
                skip( 1 );
                if ( flag() ) {
                    some = true;
                    said();
                    for ( int & g : extra.goods )
                        g = static_cast<int>( u32() );
                    extra.pack[0] = artifact();
                }
                skip( 1 ); /* never flees */
                amount = std::min<uint32_t>( amount, SAME_AMOUNT - 1 );
                if ( flag() )
                    amount |= SAME_AMOUNT;
                skip( 2 );
                break;
            case 59:
            case 91: /* bottle, sign */
                said();
                skip( 4 );
                break;
            case 83:
                seer();
                break;
            case 113: /* witch hut */
                extra.teaches = ab ? u32() : ~( 1u << LEADERSHIP | 1u << NECROMANCY );
                break;
            case 81: { /* scholar: what he teaches, and which; 0 in amount: as it comes */
                const uint32_t what = u8(), which = u8();
                amount = what < 3 ? 1 + ( what << 8 | which ) : 0;
                skip( 6 );
                break;
            }
            case 33:
            case 219: { /* garrison */
                const uint32_t owner = u32();
                creatures();
                skip( ab ? 9 : 8 );
                return owner;
            }
            case 5:
            case 65:
            case 66:
            case 67:
            case 68:
            case 69: /* artifacts */
                guards();
                break;
            case 93: /* spell scroll */
                guards();
                amount = u32();
                break;
            case 76:
            case 79: /* resources */
                guards();
                amount = u32();
                skip( 4 );
                break;
            case 77:
            case 98:
                return town();
            case 53: /* mine; the abandoned one has a mask instead of an owner */
                if ( sub >= 7 ) {
                    skip( 4 );
                    break;
                }
                return u32();
            case 17:
            case 18:
            case 19:
            case 20: /* dwellings */
            case 42:
            case 87: /* lighthouse, shipyard */
                return u32();
            case 88:
            case 89:
            case 90: { /* shrines; 0: any spell of the level */
                const uint32_t spell = u8();
                amount = spell < 70 ? 1 + spell : 0;
                skip( 3 );
                break;
            }
            case 220:
            case 36: /* abandoned mine, grail */
                skip( 4 );
                break;
            case 216:
            case 217:
            case 218: { /* random dwellings */
                /* amount: the towns it may be of (bits), 3 bits of the least level and 3 of the most; phase: as this town */
                const uint32_t owner = u32();
                uint32_t towns = 0x1FF, low = 1, high = 7;
                if ( id != 218 ) {
                    const uint32_t as = u32();
                    link = static_cast<uint16_t>( as );
                    if ( !as ) {
                        towns = ab ? u16() : u8();
                        towns &= 0x1FF;
                    }
                }
                if ( id != 217 ) {
                    low = u8() + 1;
                    high = u8() + 1;
                }
                low = std::min<uint32_t>( std::max<uint32_t>( low, 1 ), 7 );
                high = std::min<uint32_t>( std::max( high, low ), 7 );
                amount = towns | low << 9 | high << 12;
                return owner;
            }
            case 214: { /* a place for a campaign's hero */
                const uint32_t owner = u8();
                if ( u8() == 0xFF )
                    skip( 1 );
                return owner;
            }
            case 215:
                quest();
                break;
            default:
                break;
            }
            return 255;
        }
    }

    namespace
    {
        uint8_t mirrored( const uint8_t v )
        {
            uint8_t r = 0;
            for ( int i = 0; i < 8; ++i )
                r |= static_cast<uint8_t>( ( v >> i & 1 ) << ( 7 - i ) );
            return r;
        }
    }

    int Map::addKind( const Kind & k )
    {
        constexpr int MORE = 64;
        if ( kinds >= kindRoom ) {
            Kind * all = static_cast<Kind *>( bigAlloc( ( kinds + MORE ) * sizeof( Kind ) ) );
            if ( !all )
                return -1;
            memcpy( all, kind, kinds * sizeof( Kind ) );
            bigFree( kind );
            kind = all;
            kindRoom = kinds + MORE;
        }
        kind[kinds] = k;
        return kinds++;
    }

    bool Map::addExtra( const Extra & e )
    {
        constexpr int MORE = 32;
        if ( extras >= extraRoom ) {
            Extra * all = static_cast<Extra *>( bigAlloc( ( extras + MORE ) * sizeof( Extra ) ) );
            if ( !all )
                return false;
            if ( extras )
                memcpy( all, extra, extras * sizeof( Extra ) );
            bigFree( extra );
            extra = all;
            extraRoom = extras + MORE;
        }
        extra[extras++] = e;
        return true;
    }

    uint32_t Map::addText( const uint8_t * from, uint32_t n )
    {
        constexpr uint32_t MORE = 8192;
        n = std::min<uint32_t>( n, 2000 );
        texts = std::max<uint32_t>( texts, 1 );
        if ( texts + n + 1 > textRoom ) {
            char * const all = static_cast<char *>( bigAlloc( texts + n + 1 + MORE ) );
            if ( !all )
                return 0;
            if ( text )
                memcpy( all, text, texts );
            bigFree( text );
            text = all;
            textRoom = texts + n + 1 + MORE;
        }
        const uint32_t at = texts;
        memcpy( text + at, from, n );
        text[at + n] = 0;
        texts += n + 1;
        return at;
    }

    bool mapHead( const char * path, MapHead & to, char * about, const uint32_t aboutSize )
    {
        constexpr uint32_t OUT = 32768;
        File * f = fileOpen( path, false );
        if ( !f )
            return false;
        const uint32_t size = fileSize( f );
        uint8_t * out = static_cast<uint8_t *>( bigAlloc( OUT ) );
        bool good = false;
        for ( uint32_t n = 6144; out && !good; n *= 4 ) { /* nearly always the first piece is enough */
            const uint32_t part = std::min( n, size );
            uint8_t * in = static_cast<uint8_t *>( bigAlloc( part ) );
            uint32_t got = 0;
            if ( in && part > 20 && fileRead( f, 0, in, part ) ) {
                const bool packed = in[0] == 0x1F && in[1] == 0x8B;
                got = packed ? inflateSome( in, part, out, OUT ) : std::min( part, OUT );
                if ( !packed )
                    memcpy( out, in, got );
            }
            bigFree( in );
            if ( got > 20 ) {
                Reader r{ out, out + got, false, false };
                Map m;
                m.version = r.u32();
                r.ab = m.version >= 0x15;
                r.sod = m.version >= 0x1C;
                if ( m.version == 0x0E || m.version == 0x15 || m.version == 0x1C )
                    r.header( m );
                else
                    r.bad = true;
                if ( !r.bad && m.size >= 36 && m.size <= 144 ) {
                    good = true;
                    memset( &to, 0, sizeof to );
                    const char * const file = strrchr( path, '/' );
                    snprintf( to.file, sizeof to.file, "%s", file ? file + 1 : path );
                    snprintf( to.name, sizeof to.name, "%.47s", m.name[0] ? m.name : to.file );
                    to.version = static_cast<uint8_t>( m.version );
                    to.size = static_cast<uint8_t>( m.size );
                    to.levels = static_cast<uint8_t>( m.levels );
                    to.difficulty = m.difficulty;
                    to.humans = m.humans;
                    to.players = m.players;
                    to.win = m.win;
                    to.loss = m.loss;
                    to.alsoUsual = m.alsoUsual;
                    memcpy( to.team, m.team, sizeof to.team );
                    if ( about && aboutSize )
                        snprintf( about, aboutSize, "%s", m.about ? m.about : "" );
                }
                m.drop();
            }
            if ( part == size || n > 100000 )
                break;
        }
        bigFree( out );
        fileClose( f );
        if ( !good )
            lastError = "not a RoE, AB or SoD map";
        return good;
    }

    bool Map::parse( const uint8_t * data, const uint32_t n )
    {
        Reader r{ data, data + n, false, false };
        r.map = this;
        version = r.u32();
        r.ab = version >= 0x15;
        r.sod = version >= 0x1C;
        if ( version != 0x0E && version != 0x15 && version != 0x1C ) {
            lastError = "not a RoE, AB or SoD map";
            return false;
        }
        r.header( *this );
        r.rules( *this );
        if ( r.bad || size < 36 || size > 144 ) {
            lastError = "bad map header";
            return false;
        }
        const uint32_t area = static_cast<uint32_t>( size * size * levels * sizeof( Tile ) );
        const uint8_t * tiles = r.p;
        r.skip( area );
        kinds = static_cast<int>( r.u32() );
        if ( r.bad || kinds > 4000 ) {
            lastError = "bad map terrain";
            return false;
        }
        tile = static_cast<Tile *>( bigAlloc( area ) );
        kind = static_cast<Kind *>( bigAlloc( kinds * sizeof( Kind ) ) );
        if ( !tile || !kind ) {
            lastError = "no memory for the map";
            return false;
        }
        memcpy( tile, tiles, area );
        for ( int i = 0; i < kinds; ++i ) {
            Kind & k = kind[i];
            memset( &k, 0, sizeof k );
            const uint32_t len = r.u32();
            const uint8_t * t = r.p;
            r.skip( len );
            if ( !r.bad )
                memcpy( k.def, t, std::min<uint32_t>( len, 12 ) );
            /* the file has the rows from the top one, the bits from the left one; blocked is 0 */
            for ( int row = 5; row >= 0; --row )
                k.block[row] = mirrored( static_cast<uint8_t>( ~r.u8() ) );
            for ( int row = 5; row >= 0; --row )
                k.visit[row] = mirrored( static_cast<uint8_t>( r.u8() ) );
            r.skip( 2 + 2 );
            k.id = static_cast<uint8_t>( std::min<uint32_t>( r.u32(), 255 ) );
            k.sub = static_cast<uint8_t>( std::min<uint32_t>( r.u32(), 255 ) );
            k.type = static_cast<uint8_t>( r.u8() );
            k.priority = static_cast<uint8_t>( r.u8() );
            r.skip( 16 );
        }
        const uint32_t count = r.u32();
        if ( r.bad || count > 60000 ) {
            lastError = "bad map templates";
            return false;
        }
        kindRoom = kinds;
        thing = static_cast<Thing *>( bigAlloc( ( count + 1 ) * sizeof( Thing ) ) );
        if ( !thing ) {
            lastError = "no memory for the map";
            return false;
        }
        for ( uint32_t i = 0; i < count && !r.bad; ++i ) {
            Thing & t = thing[i];
            t.x = static_cast<uint8_t>( r.u8() );
            t.y = static_cast<uint8_t>( r.u8() );
            t.z = static_cast<uint8_t>( r.u8() );
            const uint32_t k = r.u32();
            r.skip( 5 );
            if ( k >= static_cast<uint32_t>( kinds ) || t.z >= levels ) {
                r.bad = true;
                break;
            }
            t.kind = static_cast<uint16_t>( k );
            t.phase = static_cast<uint16_t>( i * 7 );
            r.amount = 0;
            r.link = 0;
            r.extra = {};
            r.some = false;
            const uint32_t owner = r.body( kind[k].id, kind[k].sub ) & 255;
            if ( r.link )
                t.phase = r.link;
            t.amount = static_cast<uint16_t>( std::min<uint32_t>( r.amount, 65535 ) );
            t.owner = static_cast<uint8_t>( owner < 8 ? owner : 255 );
            const uint8_t id = kind[k].id;
            const bool more = id == 34 || id == 62 || id == 70 || id == 77 || id == 98 || id == 113 || r.some; /* heroes, towns and witches */
            t.extra = more && addExtra( r.extra ) ? static_cast<uint16_t>( extras - 1 ) : NO_EXTRA;
            things = static_cast<int>( i + 1 );
        }
        for ( uint32_t k = r.u32(); k && !r.bad; --k )
            r.event();
        if ( r.bad ) {
            lastError = "bad map objects";
            return false;
        }
        left = static_cast<uint32_t>( r.end - r.p );
        const Kind * ks = kind;
        std::sort( thing, thing + things, [ks]( const Thing & a, const Thing & b ) {
            if ( a.z != b.z )
                return a.z < b.z;
            const Kind & ka = ks[a.kind];
            const Kind & kb = ks[b.kind];
            if ( ka.priority != kb.priority )
                return ka.priority > kb.priority;
            if ( a.y != b.y )
                return a.y < b.y;
            const bool ha = ka.id == 34 || ka.id == 70, hb = kb.id == 34 || kb.id == 70;
            if ( ha != hb )
                return hb;
            return a.x < b.x;
        } );
        return true;
    }

    bool Map::load( const char * file )
    {
        drop();
        File * f = fileOpen( file, false );
        if ( !f ) {
            lastError = "no map file";
            return false;
        }
        const uint32_t n = fileSize( f );
        uint8_t * in = static_cast<uint8_t *>( bigAlloc( n ) );
        bool ok = in && n > 20 && fileRead( f, 0, in, n );
        fileClose( f );
        if ( !ok )
            lastError = "map not read";
        else if ( in[0] == 0x1F && in[1] == 0x8B ) {
            uint32_t full;
            memcpy( &full, in + n - 4, 4 );
            uint8_t * out = full < 8u << 20 ? static_cast<uint8_t *>( bigAlloc( full ) ) : nullptr;
            if ( !out )
                lastError = "no memory for the map";
            ok = out && inflateAll( in, n, out, full, true ) && parse( out, full );
            bigFree( out );
        }
        else
            ok = parse( in, n );
        bigFree( in );
        if ( !ok )
            drop();
        alive();
        return ok;
    }

    void Map::drop()
    {
        bigFree( tile );
        bigFree( kind );
        bigFree( thing );
        bigFree( extra );
        bigFree( text );
        bigFree( about );
        *this = Map();
    }
}
