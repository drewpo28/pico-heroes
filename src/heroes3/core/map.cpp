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
            uint8_t temper = 0;
            uint16_t link = 0;   /* its phase, if it has one of its own */
            Extra extra = {};    /* the same, for a town and a hero */
            Map * map = nullptr; /* for its texts */
            bool some = false;   /* something is guarded or given there */
            bool linked = false; /* its phase is a number that quests know */
            uint8_t * closed = nullptr; /* rules() reads only who may be chosen, and this: see Seats */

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
            Force stack()
            {
                const uint32_t most = ab ? 0xFFFF : 0xFF, who = id();
                const uint16_t many = static_cast<uint16_t>( u16() );
                if ( !many || who == most )
                    return { NOBODY, 0 };
                return { static_cast<uint16_t>( who >= most - 14 ? ANY_CREATURE + ( most - 1 - who ) : who ), many };
            }
            void army()
            {
                extra.hasArmy = true;
                for ( Force & f : extra.army )
                    f = stack();
            }
            void stacks( Force * to ) /* a list of them */
            {
                int k = 0;
                for ( uint32_t n = u8(); n && !bad; --n )
                    if ( const Force f = stack(); f.who != NOBODY && k < ARMY )
                        to[k++] = f;
            }
            uint32_t words() /* into the map's texts; 0: none */
            {
                const uint32_t n = u32();
                const uint8_t * const t = p;
                skip( n );
                return !bad && n && map ? map->addText( t, n ) : 0;
            }
            void said()
            {
                extra.text = words();
                some |= extra.text != 0;
            }
            void goods( int * to )
            {
                for ( int i = 0; i < 7; ++i )
                    to[i] = static_cast<int>( u32() );
            }
            static Deed & fresh( Deed & d )
            {
                memset( &d, 0, sizeof d );
                d.target = NO_EXTRA;
                d.last = -1;
                for ( Grant * const g : { &d.wants, &d.gives } )
                    for ( Force & f : g->army )
                        f.who = NOBODY;
                return d;
            }
            void keep( const Deed & d )
            {
                extra.deed = static_cast<uint16_t>( map && !bad ? map->addDeed( d ) : 0 );
                some = true;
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
            void artifacts( Extra & extra )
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
            /* town: its Extra */
            void event( const uint16_t town )
            {
                Dated d;
                memset( &d, 0, sizeof d );
                d.town = town;
                text();
                d.text = words();
                goods( d.goods );
                d.players = static_cast<uint8_t>( u8() );
                d.human = !sod || u8();
                d.computer = u8();
                d.first = static_cast<uint16_t>( u16() );
                d.every = static_cast<uint16_t>( u16() );
                skip( 16 );
                if ( town != NO_EXTRA ) {
                    for ( uint8_t & b : d.bits )
                        b = static_cast<uint8_t>( u8() );
                    for ( uint16_t & n : d.army )
                        n = static_cast<uint16_t>( u16() );
                    skip( 4 );
                }
                if ( map && !bad )
                    map->addDated( d );
            }
            uint32_t quest( Deed & d )
            {
                const uint32_t type = u8();
                d.errand = static_cast<Errand>( type );
                switch ( type ) {
                case 0:
                    return 0;
                case REACH_LEVEL:
                case BEAT_HERO:
                case BEAT_MONSTER:
                    d.what = u32();
                    break;
                case HAVE_SKILLS:
                    for ( uint8_t & v : d.wants.primary )
                        v = static_cast<uint8_t>( u8() );
                    break;
                case BRING_ARTS:
                    listArts( d.wants );
                    break;
                case BRING_ARMY:
                    stacks( d.wants.army );
                    break;
                case BRING_GOODS:
                    goods( d.wants.goods );
                    break;
                case BE_HERO:
                case BE_PLAYER:
                    d.what = u8();
                    break;
                default:
                    bad = true;
                }
                d.last = static_cast<int>( u32() );
                for ( uint32_t & t : d.said )
                    t = words();
                return type;
            }
            void listArts( Grant & g )
            {
                int k = 0;
                for ( uint32_t n = u8(); n && !bad; --n )
                    if ( const uint16_t what = artifact(); what && k < 16 )
                        g.art[k++] = what;
            }
            void learns( Grant & g, const uint32_t what, const uint32_t level )
            {
                for ( Able & a : g.able )
                    if ( !a.level && what < ABILITIES && level ) {
                        a = { static_cast<uint8_t>( what ), static_cast<uint8_t>( std::min<uint32_t>( level, 3 ) ) };
                        return;
                    }
            }
            void knows( Grant & g, const uint32_t spell )
            {
                if ( spell < 70 )
                    g.spells[spell / 8] |= static_cast<uint8_t>( 1 << spell % 8 );
            }
            void box( Deed & d )
            {
                Grant & g = d.gives;
                guards();
                g.experience = static_cast<int>( u32() );
                g.mana = static_cast<int>( u32() );
                g.morale = static_cast<int8_t>( u8() );
                g.luck = static_cast<int8_t>( u8() );
                goods( g.goods );
                for ( uint8_t & v : g.primary )
                    v = static_cast<uint8_t>( u8() );
                for ( uint32_t n = u8(); n && !bad; --n ) {
                    const uint32_t what = u8();
                    learns( g, what, u8() );
                }
                listArts( g );
                for ( uint32_t n = u8(); n && !bad; --n )
                    knows( g, u8() );
                stacks( g.army );
                skip( 8 );
            }
            void known() /* by this number quests find him */
            {
                if ( !ab )
                    return;
                link = static_cast<uint16_t>( u32() );
                linked = true;
            }
            void skills( Extra & extra )
            {
                if ( !flag() )
                    return;
                extra.ownSkills = true;
                int k = 0;
                for ( uint32_t n = u32(); n && !bad; --n ) {
                    const uint32_t skill = u8();
                    const uint8_t level = static_cast<uint8_t>( std::min<uint32_t>( u8(), 3 ) );
                    if ( skill < ABILITIES && level && k < ABLE )
                        extra.able[k++] = { static_cast<uint8_t>( skill ), level };
                }
            }
            void magic( Extra & extra ) /* and the primary skills */
            {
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
            uint32_t hero()
            {
                known();
                const uint32_t owner = u8();
                extra.hero = static_cast<uint8_t>( u8() );
                if ( flag() )
                    text( extra.name, sizeof extra.name );
                if ( !sod || flag() )
                    extra.experience = static_cast<int>( std::min<uint32_t>( u32(), 2000000000 ) );
                if ( flag() )
                    extra.face = static_cast<uint8_t>( u8() + 1 );
                skills( extra );
                if ( flag() )
                    army();
                skip( 1 );
                artifacts( extra );
                skip( 1 );
                if ( ab ) {
                    if ( flag() )
                        text();
                    skip( 1 );
                }
                if ( sod )
                    magic( extra );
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
                for ( uint32_t n = u32(); n && !bad; --n )
                    event( static_cast<uint16_t>( map ? map->extras : 0 ) ); /* the town's own is added after this */
                if ( sod )
                    skip( 1 );
                skip( 3 );
                return owner;
            }
            void seer()
            {
                Deed d;
                fresh( d );
                if ( ab )
                    quest( d );
                else if ( const uint32_t art = u8(); art != 0xFF ) {
                    d.errand = BRING_ARTS;
                    d.wants.art[0] = static_cast<uint16_t>( art );
                }
                if ( d.errand != NO_ERRAND ) {
                    Grant & g = d.gives;
                    switch ( u8() ) {
                    case 0:
                        break;
                    case 1:
                        g.experience = static_cast<int>( u32() );
                        break;
                    case 2:
                        g.mana = static_cast<int>( u32() );
                        break;
                    case 3:
                        g.morale = static_cast<int8_t>( u8() );
                        break;
                    case 4:
                        g.luck = static_cast<int8_t>( u8() );
                        break;
                    case 5: {
                        const uint32_t what = u8();
                        g.goods[what % 7] = static_cast<int>( u32() );
                        break;
                    }
                    case 6: {
                        const uint32_t what = u8();
                        g.primary[what & 3] = static_cast<uint8_t>( u8() );
                        break;
                    }
                    case 7: {
                        const uint32_t what = u8();
                        learns( g, what, u8() );
                        break;
                    }
                    case 8:
                        g.art[0] = artifact();
                        break;
                    case 9:
                        knows( g, u8() );
                        break;
                    case 10:
                        g.army[0] = stack();
                        break;
                    default:
                        bad = true;
                    }
                }
                else
                    skip( 1 );
                skip( 2 );
                keep( d );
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
            map.levelMost = static_cast<uint8_t>( ab ? u8() : 0 );
            for ( int i = 0; i < 8; ++i ) {
                const bool person = flag(), machine = flag();
                if ( person )
                    map.humans |= static_cast<uint8_t>( 1 << i );
                if ( person || machine )
                    map.players |= static_cast<uint8_t>( 1 << i );
                Seat & s = map.seat[i];
                s = {};
                if ( !person && !machine ) {
                    skip( sod ? 13 : ab ? 12 : 6 );
                    continue;
                }
                map.manner[i] = static_cast<uint8_t>( u8() );
                s.human = person;
                s.computer = machine;
                skip( sod ? 1 : 0 );
                s.towns = static_cast<uint16_t>( ( ab ? u16() : u8() ) & 511 );
                s.anyTown = flag();
                s.mainTown = flag();
                if ( s.mainTown ) {
                    s.newHero = !ab || flag();
                    skip( ab ? 1 : 0 );
                    for ( uint8_t & k : s.at )
                        k = static_cast<uint8_t>( u8() );
                }
                s.anyHero = flag();
                s.hero = static_cast<uint8_t>( u8() );
                if ( s.hero != 0xFF ) {
                    skip( 1 );
                    text( s.name, sizeof s.name );
                }
                if ( ab ) {
                    skip( 1 );
                    for ( uint32_t k = u32(); k && !bad; --k ) {
                        const uint32_t who = u8();
                        if ( who < 156 )
                            map.named[who / 8] |= static_cast<uint8_t>( 1 << who % 8 );
                        text();
                    }
                }
            }
            const uint32_t win = u8();
            map.win = static_cast<uint8_t>( win );
            if ( win != 0xFF ) {
                map.alsoUsual = u8();
                skip( 1 );
                if ( win > WIN_BRING )
                    bad = true;
                if ( win == WIN_ART || win == WIN_ARMY )
                    map.winWhat = static_cast<uint16_t>( ab ? u16() : u8() );
                else if ( win == WIN_GOODS || win == WIN_BRING )
                    map.winWhat = static_cast<uint16_t>( u8() );
                if ( win == WIN_ARMY || win == WIN_GOODS )
                    map.winMany = u32();
                if ( ( win >= WIN_CITY && win <= WIN_BEAST ) || win == WIN_BRING )
                    for ( uint8_t & i : map.winAt )
                        i = static_cast<uint8_t>( u8() );
                if ( win == WIN_CITY ) {
                    map.winWhat = static_cast<uint16_t>( u8() );
                    map.winMany = u8();
                }
            }
            const uint32_t loss = u8();
            if ( loss < LOSS_TIME )
                for ( uint8_t & i : map.lossAt )
                    i = static_cast<uint8_t>( u8() );
            else if ( loss != 0xFF )
                map.lossDays = static_cast<uint16_t>( u16() );
            map.loss = static_cast<uint8_t>( loss );
            const bool teams = u8();
            for ( uint8_t & i : map.team )
                i = teams ? static_cast<uint8_t>( u8() ) : 255;
        }

        void Reader::rules( Map & map )
        {
            for ( int i = 0; i < ( ab ? 20 : 16 ); ++i )
                map.heroes[i] = static_cast<uint8_t>( u8() );
            for ( uint32_t k = ab ? u32() : 0; k && !bad; --k )
                if ( const uint32_t who = u8(); who < 156 )
                    map.awaits[who / 8] |= static_cast<uint8_t>( 1 << who % 8 );
            static Extra other H3_COLD;
            if ( sod )
                for ( uint32_t k = u8(); k && !bad; --k ) {
                    memset( &other, 0, sizeof other );
                    const uint32_t who = u8(), face = u8();
                    other.hero = static_cast<uint8_t>( who );
                    other.face = static_cast<uint8_t>( face + 1 ); /* 255: none */
                    text( other.name, sizeof other.name );
                    const uint32_t whose = u8();
                    if ( !closed && ( other.face || other.name[0] ) )
                        map.addShape( other );
                    if ( closed && who < 156 )
                        closed[who] = static_cast<uint8_t>( ~whose );
                }
            if ( closed ) /* no more is wanted */
                return;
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
                    const Extra * const named = map.shapeOf( i );
                    if ( named )
                        other = *named;
                    else
                        memset( &other, 0, sizeof other );
                    other.hero = static_cast<uint8_t>( i );
                    if ( flag() )
                        other.experience = static_cast<int>( std::min<uint32_t>( u32(), 2000000000 ) );
                    skills( other );
                    artifacts( other );
                    if ( flag() )
                        text();
                    skip( 1 );
                    magic( other );
                    if ( named )
                        *const_cast<Extra *>( named ) = other;
                    else
                        map.addShape( other );
                }
        }

        /* what follows an object by its class; gives its owner */
        uint32_t Reader::body( const uint32_t id, const uint32_t sub )
        {
            switch ( id ) {
            case 26: /* event */
            case 6: { /* Pandora's box */
                Deed d;
                fresh( d );
                box( d );
                if ( id == 26 ) {
                    d.players = static_cast<uint8_t>( u8() );
                    d.computer = u8();
                    d.once = u8();
                    skip( 4 );
                }
                keep( d );
                break;
            }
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
                known();
                amount = u16();
                temper = static_cast<uint8_t>( std::min<uint32_t>( u8(), 4 ) );
                if ( flag() ) {
                    some = true;
                    said();
                    goods( extra.goods );
                    extra.pack[0] = artifact();
                }
                temper |= flag() ? STAYS_PUT : 0;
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
                army();
                extra.stays = ab && !flag();
                skip( 8 );
                some = true;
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
                    amount = u32() & 127;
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
                amount = id == 36 ? u32() : u32() & 127;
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
                amount = u8();
                if ( amount == 0xFF )
                    amount |= u8() << 8;
                return owner;
            }
            case 215: {
                Deed d;
                fresh( d );
                quest( d );
                keep( d );
                break;
            }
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

    template <typename T> static bool addTo( T *& list, int & count, int & room, const T & e )
    {
        constexpr int MORE = 32;
        if ( count >= room ) {
            T * const all = static_cast<T *>( bigAlloc( ( count + MORE ) * sizeof( T ) ) );
            if ( !all )
                return false;
            if ( count )
                memcpy( all, list, count * sizeof( T ) );
            bigFree( list );
            list = all;
            room = count + MORE;
        }
        list[count++] = e;
        return true;
    }
    bool Map::addExtra( const Extra & e )
    {
        return addTo( extra, extras, extraRoom, e );
    }
    bool Map::addShape( const Extra & e )
    {
        return addTo( shape, shapes, shapeRoom, e );
    }
    const Extra * Map::shapeOf( const int hero ) const
    {
        for ( int i = 0; i < shapes; ++i )
            if ( shape[i].hero == hero )
                return shape + i;
        return nullptr;
    }
    int Map::addDeed( const Deed & d )
    {
        return addTo( deed, deeds, deedRoom, d ) ? deeds : 0;
    }
    bool Map::addDated( const Dated & d )
    {
        return addTo( dated, dates, dateRoom, d );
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

    /* the first pieces of the file, till read() is content with what it got of them; get( to, n ): its first bytes */
    template<class G, class F>
    static bool headOf( const uint32_t size, const G & get, const F & read )
    {
        constexpr uint32_t OUT = 32768;
        uint8_t * out = static_cast<uint8_t *>( bigAlloc( OUT ) );
        bool good = false;
        for ( uint32_t n = 6144; out && !good; n *= 4 ) { /* nearly always the first piece is enough */
            const uint32_t part = std::min( n, size );
            uint8_t * in = static_cast<uint8_t *>( bigAlloc( part ) );
            uint32_t got = 0;
            if ( in && part > 20 && get( in, part ) ) {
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
                good = !r.bad && m.size >= 36 && m.size <= 144 && read( r, m );
                m.drop();
            }
            if ( part == size || n > 100000 )
                break;
        }
        bigFree( out );
        if ( !good )
            lastError = "not a RoE, AB or SoD map";
        return good;
    }
    template<class F>
    static bool headOf( const char * path, const F & read )
    {
        File * const f = fileOpen( path, false );
        if ( !f )
            return false;
        const bool good = headOf( fileSize( f ), [f]( uint8_t * const to, const uint32_t n ) { return fileRead( f, 0, to, n ); }, read );
        fileClose( f );
        return good;
    }

    static auto headTaker( const char * file, MapHead & to, char * about, const uint32_t aboutSize )
    {
        return [&to, file, about, aboutSize]( Reader &, const Map & m ) {
            memset( &to, 0, sizeof to );
            snprintf( to.file, sizeof to.file, "%s", file );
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
            return true;
        };
    }
    bool mapHead( const char * path, MapHead & to, char * about, const uint32_t aboutSize )
    {
        const char * const file = strrchr( path, '/' );
        return headOf( path, headTaker( file ? file + 1 : path, to, about, aboutSize ) );
    }
    bool mapHead( const uint8_t * file, const uint32_t size, MapHead & to, char * about, const uint32_t aboutSize, uint8_t * awaits )
    {
        const auto take = headTaker( "", to, about, aboutSize );
        static uint8_t none[156];
        return headOf(
            size,
            [file]( uint8_t * const in, const uint32_t n ) {
                memcpy( in, file, n );
                return true;
            },
            [&]( Reader & r, Map & m ) {
                r.closed = none;
                r.rules( m );
                memcpy( awaits, m.awaits, sizeof m.awaits );
                return !r.bad && take( r, m );
            } );
    }

    bool mapSeats( const char * path, Seats & to )
    {
        return headOf( path, [&]( Reader & r, Map & m ) {
            memset( &to, 0, sizeof to );
            r.closed = to.closed;
            r.rules( m );
            memcpy( to.of, m.seat, sizeof to.of );
            for ( uint32_t i = 0; i < sizeof to.heroes; ++i )
                to.heroes[i] = static_cast<uint8_t>( m.heroes[i] & ~m.named[i] );
            return !r.bad;
        } );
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
        thing = static_cast<Thing *>( bigAlloc( ( count + 1 + SPARE_THINGS + NEWCOMERS ) * sizeof( Thing ) ) );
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
            r.temper = 0;
            r.link = 0;
            r.extra = {};
            r.some = r.linked = false;
            const uint32_t owner = r.body( kind[k].id, kind[k].sub ) & 255;
            if ( r.link || r.linked )
                t.phase = r.link;
            t.amount = static_cast<uint16_t>( std::min<uint32_t>( r.amount, 65535 ) );
            t.temper = r.temper;
            t.owner = static_cast<uint8_t>( owner < 8 ? owner : 255 );
            const uint8_t id = kind[k].id;
            const bool more = id == 34 || id == 62 || id == 70 || id == 77 || id == 98 || id == 113 || r.some; /* heroes, towns and witches */
            t.extra = more && addExtra( r.extra ) ? static_cast<uint16_t>( extras - 1 ) : NO_EXTRA;
            things = static_cast<int>( i + 1 );
        }
        for ( uint32_t k = r.u32(); k && !r.bad; --k )
            r.event( NO_EXTRA );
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
        bigFree( shape );
        bigFree( deed );
        bigFree( dated );
        bigFree( text );
        bigFree( about );
        *this = Map();
    }
}
