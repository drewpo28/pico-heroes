/*
 * pico-heroes - see h4.h: a map. The cells lie behind all objects, and an object has no length in front of it, so everything has to be
 * gone through: scripts, armies, quests. What is not needed yet is passed over.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "numbers.h"
#include "script.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    static_assert( sizeof( Thing ) <= 14, "there may be thousands" );
    namespace
    {
        /* the words of the kinds that have something behind them */
        enum Kind : uint8_t
        {
            OTHER, TOWN, RANDOM_TOWN, OLD_MINE, ARTIFACT, CARRIED_HERO, CONSERVATORY, RANDOM_CONSERVATORY, DWELLING, RANDOM_DWELLING, NAMED, GARRISON, MARKER, OUTPOST, PRISON, QUEST_GATE, QUEST_GUARD, HUT,
            MONSTER, SHRINE, RANDOM_SHRINE, RANDOM_TEACHER, RANDOM_TEMPLE, SCHOOL, SPAN, RAMP
        };
        static_assert( MONSTER == A_MONSTER && SPAN == A_SPAN && RAMP == A_RAMP );
        const struct
        {
            const char * word;
            Kind kind;
        } KINDS[] = { { "town", TOWN },
                      { "bridge", SPAN },
                      { "random_town", RANDOM_TOWN },
                      { "abandoned_mine", OLD_MINE },
                      { "artifact", ARTIFACT },
                      { "carryover_hero", CARRIED_HERO },
                      { "conservatory", CONSERVATORY },
                      { "random_conservatory", RANDOM_CONSERVATORY },
                      { "creature_dwelling", DWELLING },
                      { "lighthouse", DWELLING },
                      { "shipyard", DWELLING },
                      { "windmill", DWELLING },
                      { "weekly_material_generator", DWELLING },
                      { "random_weekly_material_generator", DWELLING },
                      { "random_creature_dwelling", RANDOM_DWELLING },
                      { "deletion_marker", NAMED },
                      { "event_trigger", NAMED },
                      { "ferry", NAMED },
                      { "gateway", NAMED },
                      { "pandoras_box", NAMED },
                      { "subterranean_gate", NAMED },
                      { "teleporter_entrance", NAMED },
                      { "teleporter_exit", NAMED },
                      { "whirlpool", NAMED },
                      { "ocean_bottle", NAMED },
                      { "sign", NAMED },
                      { "garrison", GARRISON },
                      { "mine", GARRISON },
                      { "obelisk_marker", MARKER },
                      { "outpost", OUTPOST },
                      { "prison", PRISON },
                      { "quest_gate", QUEST_GATE },
                      { "quest_guard", QUEST_GUARD },
                      { "seers_hut", HUT },
                      { "random_monster", MONSTER },
                      { "random_random_monster", MONSTER },
                      { "shrine", SHRINE },
                      { "random_shrine", RANDOM_SHRINE },
                      { "random_teacher", RANDOM_TEACHER },
                      { "random_temple", RANDOM_TEMPLE },
                      { "school", SCHOOL } };

        /* by the tables, NONE: no such one (numbers.h) */
        uint32_t creatureOf( Bytes & b )
        {
            const uint32_t is = b.u16();
            return is < sizeof CREATURE_ROW ? CREATURE_ROW[is] : NONE;
        }
        uint32_t spellOf( Bytes & b )
        {
            const uint32_t is = b.u16();
            return is < sizeof SPELL_ROW ? SPELL_ROW[is] : NONE;
        }

        const char * const ALIGNMENT[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        uint8_t alignment( const Word & w )
        {
            for ( int a = 0; a < TOWNS; ++a )
                if ( w.is( ALIGNMENT[a] ) )
                    return static_cast<uint8_t>( a );
            return TOWNS;
        }

        struct Reader
        {
            Bytes & b;
            Map & map;
            const char * why = nullptr;
            Band band = {};
            Hero last = {};
            uint8_t may[24] = {}, must[24] = {}; /* the spells of a town or a shrine */
            bool taught = false;

            void no( const char * const reason )
            {
                if ( !why )
                    why = reason;
                b.ok = false;
            }
            bool flag()
            {
                return b.u8() != 0;
            }
            uint32_t version( const uint32_t last, const char * const reason )
            {
                const uint32_t v = b.u16();
                if ( v > last )
                    no( reason );
                return v;
            }

            void artifact( const uint16_t of = NONE, const uint8_t at = SACK )
            {
                uint32_t a = b.u16();
                if ( a == 124 || a == 166 ) /* a parchment, a scroll: with a spell */
                    a = ( a == 166 ? A_SCROLL : A_PARCHMENT ) | ( spellOf( b ) & 0xFF );
                if ( of != NONE && b.ok && a != 0xFFFF && !more( map.load, map.loads, Gift{ of, static_cast<uint16_t>( a ), at, 0 } ) )
                    no( "no memory for an artifact" );
            }
            void artifacts( const uint16_t of = NONE )
            {
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    artifact( of );
            }
            void bits( const uint32_t n )
            {
                b.take( ( n + 7 ) / 8 );
            }
            void spells( uint8_t * const to = nullptr ) /* 24 bytes, a bit for each of World::spell() */
            {
                const uint32_t v = b.u8();
                const uint32_t n = v == 0 ? 184 : v == 1 ? 186 : 188;
                const uint8_t * const from = b.take( ( n + 7 ) / 8 );
                if ( !to )
                    return;
                memset( to, 0, 24 );
                for ( uint32_t i = 0; from && i < n; ++i )
                    if ( const uint32_t is = SPELL_ROW[v == 0 && i >= 37 ? i + 2 : i]; from[i >> 3] >> ( i & 7 ) & 1 ) /* two came between them */
                        to[is >> 3] = static_cast<uint8_t>( to[is >> 3] | 1 << ( is & 7 ) );
            }
            void skills( uint8_t * const to = nullptr ) /* 5 bytes, a bit for each */
            {
                if ( b.u8() )
                    no( "a set of skills" );
                if ( const uint8_t * const p = b.take( ( 36 + 7 ) / 8 ); p && to )
                    memcpy( to, p, ( 36 + 7 ) / 8 );
            }

            void course()
            {
                Course c = { number, {}, {} };
                skills( c.may );
                skills( c.must );
                if ( b.ok && !more( map.course, map.courses, c ) )
                    no( "no memory for a school" );
            }

            /* ---- the bytes of a script: see script.h ---- */
            void put( const uint32_t v, const int bytes )
            {
                for ( int i = 0; i < bytes && b.ok; ++i )
                    if ( !more( map.code, map.codes, static_cast<uint8_t>( v >> 8 * i ) ) )
                        no( "no memory for scripts" );
            }
            void patch( const uint32_t at )
            {
                for ( int i = 0; i < 4 && b.ok; ++i )
                    map.code[at + i] = static_cast<uint8_t>( ( map.codes - at - 4 ) >> 8 * i );
            }
            uint32_t say() /* where it is, 0: there is none */
            {
                const Word w = word( b );
                const uint32_t at = map.codes;
                if ( w.n > 60000 )
                    no( "a long text" );
                put( w.n, 2 );
                for ( uint32_t i = 0; i < w.n && b.ok; ++i )
                    put( static_cast<uint8_t>( w.s[i] ), 1 );
                put( 0, 1 );
                return w.n ? at : 0;
            }
            static uint32_t player( const uint32_t p, const uint32_t version ) /* "whose turn it is" came later */
            {
                return version < 2 && p ? p + 1 : p;
            }
            void relic()
            {
                const uint32_t a = b.u16();
                put( a, 2 );
                put( a == 124 || a == 166 ? spellOf( b ) : NONE, 2 );
            }
            void tree( const script::Grammar * const words, const int count, const uint32_t version, const int deep )
            {
                const Word w = word( b );
                int is = 0;
                while ( is < count && !w.is( words[is].word ) )
                    ++is;
                if ( is == count || deep > 60 )
                    return no( deep > 60 ? "a script goes too deep" : "a word of a script" );
                put( static_cast<uint32_t>( is ), 1 );
                for ( const char * c = words[is].has; *c && b.ok; ++c )
                    switch ( *c ) {
                    case '1':
                        put( b.u8(), 1 );
                        break;
                    case '2':
                        put( b.u16(), 2 );
                        break;
                    case 'k':
                        put( creatureOf( b ), 2 );
                        break;
                    case 'z':
                        put( spellOf( b ), 2 );
                        break;
                    case '4':
                        put( b.u32(), 4 );
                        break;
                    case 'p':
                        put( player( b.u8(), version ), 1 );
                        break;
                    case 's': {
                        const Word name = word( b );
                        put( script::named( name.s, name.n ), 4 );
                        break;
                    }
                    case 't':
                        say();
                        break;
                    case 'm':
                        for ( int i = 0; i < 7; ++i )
                            put( b.u32(), 4 );
                        break;
                    case 'a':
                        relic();
                        break;
                    case 'A': {
                        const uint32_t n = b.u16();
                        put( n, 2 );
                        for ( uint32_t i = 0; i < n && b.ok; ++i )
                            relic();
                        break;
                    }
                    case 'c': { /* it is within an army that is being read */
                        const Band mine = band;
                        band = {};
                        stacks();
                        put( map.bands, 2 );
                        if ( b.ok && !more( map.band, map.bands, band ) )
                            no( "no memory for an army" );
                        band = mine;
                        break;
                    }
                    case 'h': {
                        const uint32_t a = b.u8(), who = b.u8();
                        put( a, 1 );
                        put( a ? player( who, version ) : who, 1 );
                        break;
                    }
                    case 'B':
                        condition( version, deep + 1 );
                        break;
                    case 'N':
                        tree( script::NUMBERS, script::NUMBERS_, version, deep + 1 );
                        break;
                    case 'X': {
                        const uint32_t at = map.codes;
                        put( 0, 4 );
                        action( version, deep + 1 );
                        patch( at );
                        break;
                    }
                    default: { /* l L */
                        const uint32_t at = map.codes, n = *c == 'l' && version < 1 ? 0 : b.u16();
                        put( 0, 4 );
                        put( n, 2 );
                        for ( uint32_t i = 0; i < n && b.ok; ++i )
                            action( version, deep + 1 );
                        patch( at );
                    }
                    }
            }
            void action( const uint32_t version, const int deep )
            {
                tree( script::ACTIONS, script::ACTS, version, deep );
            }
            void condition( const uint32_t version, const int deep )
            {
                tree( script::CONDITIONS, script::IFS, version, deep );
            }
            uint32_t scripted() /* where it is, 0: it does nothing */
            {
                if ( !map.codes )
                    put( 0, 1 ); /* so that 0 is none */
                const uint32_t at = map.codes;
                action( b.u16(), 0 );
                if ( map.codes != at + 7 || map.code[at] != script::SEQ )
                    return at;
                map.codes = at; /* a row of no actions */
                return 0;
            }

            /* events; owned: of an object, with a version in front and two bytes of who it is for behind */
            static constexpr uint16_t MINE = 0xFFFE; /* of the hero that is being read */
            uint16_t whose = NONE;
            Event event = {};
            void once()
            {
                const uint16_t of = whose; /* heroes may be in a script */
                const uint32_t in = number;
                const uint32_t at = scripted();
                whose = of;
                number = in;
                event = {};
                event.at = at;
                event.of = in;
                event.hero = of;
                event.players = 127;
                event.who = 3;
                const uint32_t text_ = map.codes;
                const bool speaks = say() != 0;
                bool gives = false;
                for ( int i = 0; i < 7; ++i ) {
                    const uint32_t n = b.u32();
                    gives = gives || n;
                    put( n, 4 );
                }
                if ( speaks || gives )
                    event.head = text_;
                else
                    map.codes = text_;
            }
            uint32_t name()
            {
                const Word w = word( b );
                return script::named( w.s, w.n );
            }
            void keep( const uint8_t kind )
            {
                event.kind = kind;
                if ( b.ok && ( event.at || event.head ) && !more( map.event, map.events, event ) )
                    no( "no memory for events" );
            }
            void timed()
            {
                version( 0, "a timed event" );
                once();
                event.name = name();
                event.first = static_cast<uint16_t>( b.u16() );
                event.every = static_cast<uint16_t>( b.u16() );
                event.players = static_cast<uint8_t>( b.u8() );
                event.who = static_cast<uint8_t>( b.u8() );
                keep( Event::DAWN );
            }
            void called( const bool owned )
            {
                version( 0, "an event that is called" );
                once();
                event.name = name();
                if ( owned )
                    event.players = static_cast<uint8_t>( b.u8() ), event.who = static_cast<uint8_t>( b.u8() );
                keep( Event::CALLED );
            }
            void placed()
            {
                const uint32_t v = version( 1, "a placed event" );
                once();
                if ( v )
                    event.players = static_cast<uint8_t>( b.u8() ), event.who = static_cast<uint8_t>( b.u8() );
                event.name = name();
                keep( Event::PLACED );
            }
            void steady( const bool owned )
            {
                version( 0, "a continuous event" );
                const uint16_t of = whose;
                const uint32_t in = number, at = scripted();
                whose = of;
                number = in;
                event = {};
                event.at = at;
                event.of = in;
                event.hero = of;
                event.players = 127;
                event.who = 3;
                event.name = name();
                if ( owned )
                    event.players = static_cast<uint8_t>( b.u8() ), event.who = static_cast<uint8_t>( b.u8() ), event.turn = static_cast<uint8_t>( b.u8() );
                keep( Event::STEADY );
            }
            void steadies()
            {
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    steady( true );
            }
            void calls()
            {
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    called( true );
            }
            void events( const int own, const bool steadyFirst )
            {
                for ( int i = 0; i < own && b.ok; ++i ) {
                    version( 0, "an event of an object" );
                    once();
                    event.players = static_cast<uint8_t>( b.u8() );
                    event.who = static_cast<uint8_t>( b.u8() );
                    keep( static_cast<uint8_t>( Event::BEGINS + i ) );
                }
                if ( steadyFirst )
                    steadies();
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    timed();
                calls();
                if ( !steadyFirst )
                    steadies();
            }

            void hero()
            {
                const uint32_t v = b.u16();
                if ( v < 8 || v > 10 )
                    return no( "the version of a hero" );
                Hero one = {};
                one.who = static_cast<uint16_t>( b.u16() );
                one.trade = static_cast<uint8_t>( b.u8() );
                one.man = static_cast<uint8_t>( b.u8() );
                one.level = static_cast<uint8_t>( b.u8() );
                b.take( v >= 10 ? 4 : 6 );
                word( b );
                const Word called = word( b );
                snprintf( one.name, sizeof one.name, "%.*s", static_cast<int>( called.n ), called.s ? called.s : "" );
                one.named = called.n != 0;
                if ( flag() )
                    if ( const uint8_t * const s = b.take( sizeof one.skill ) ) {
                        one.skilled = true;
                        for ( size_t i = 0; i < sizeof one.skill; ++i ) /* none is less than nothing there */
                            one.skill[i] = static_cast<uint8_t>( s[i] < 5 ? s[i] + 1 : 0 );
                    }
                spells( one.known );
                static const uint8_t WHERE[14] = { ON_BOW, ON_FEET, ON_HEAD, ON_RING, ON_BELT, ON_BELT + 1, ON_BELT + 2, ON_BELT + 3, ON_NECK, ON_RING + 1, ON_LEFT, ON_BACK, ON_BODY, ON_RIGHT };
                const uint32_t had = map.loads;
                for ( int i = 0; i < 14 && b.ok; ++i )
                    if ( flag() )
                        artifact( OF_HERO, WHERE[i] );
                artifacts( OF_HERO );
                laid = had;
                const uint32_t from = map.events, to = map.loads;
                const uint16_t of = whose;
                whose = MINE;
                events( 3, false );
                whose = of;
                if ( v >= 9 )
                    b.u8();
                last = one;
                began = from;
                laid = had;
                ended = to;
            }
            uint32_t began = 0; /* the first event of that hero; those of others, who are in its scripts, know whose they are by now */
            uint32_t laid = 0, ended = 0; /* and its artifacts */
            void heroKeep()
            {
                for ( uint32_t i = laid; i < ended; ++i )
                    map.load[i].of = static_cast<uint16_t>( OF_HERO | map.heroes );
                for ( uint32_t i = began; i < map.events; ++i )
                    if ( map.event[i].hero == MINE )
                        map.event[i].hero = static_cast<uint16_t>( map.heroes );
                if ( b.ok && !more( map.hero, map.heroes, last ) )
                    no( "no memory for a hero" );
            }
            void stack( Stack & to )
            {
                const uint32_t kind = b.u8();
                if ( kind == 1 ) {
                    hero();
                    to = { static_cast<uint16_t>( HERO | map.heroes ), 1 };
                    heroKeep();
                    return;
                }
                if ( kind == 255 )
                    return;
                if ( kind )
                    return no( "the kind of a stack" );
                const uint32_t v = version( 1, "the version of a stack" ), who = creatureOf( b ), n = b.u16();
                if ( who != NONE )
                    to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( n ) };
                if ( v )
                    artifacts( static_cast<uint16_t>( OF_BAND | map.bands ) );
            }
            void stacks()
            {
                version( 0, "the version of an army's stacks" );
                for ( int i = 0; i < STACKS && b.ok; ++i ) {
                    Stack s{ NONE, 0 };
                    stack( s );
                    band.stack[i] = s;
                }
            }
            void garrison()
            {
                manned = guarded = flag();
                if ( guarded ) {
                    stacks();
                    guarded = std::any_of( band.stack, band.stack + STACKS, []( const Stack & s ) { return s.what != NONE; } );
                }
            }
            void army( Thing & t )
            {
                const uint32_t v = version( 9, "the version of an army" );
                for ( Stack & s : band.stack )
                    s = { NONE, 0 };
                band.least = band.most = 0;
                band.more = false;
                if ( v )
                    armyRest( v, t );
                t.model = static_cast<uint16_t>( map.bands ); /* there may be others in its scripts */
                if ( b.ok && !more( map.band, map.bands, band ) )
                    no( "no memory for an army" );
            }
            /* what it does there, and how far it goes; without a distance an army does not guard, but monsters do */
            void patrol( const bool army )
            {
                const int kind = static_cast<int8_t>( b.u8() ) + 1, far = static_cast<int8_t>( b.u8() );
                band.patrol = static_cast<uint8_t>( kind == 1 && ( far >= 0 || !army ) ? int( GUARDS ) : far < 0 ? int( WANDERS ) : std::max( far, 1 ) );
            }
            void armyRest( const uint32_t v, Thing & t )
            {
                if ( v >= 2 )
                    t.owner = static_cast<uint8_t>( b.u8() );
                if ( v < 3 && flag() ) {
                    version( 0, "a single stack" );
                    stack( band.stack[0] );
                }
                else
                    stacks();
                band.patrol = GUARDS;
                if ( v >= 4 && ( v < 5 || flag() ) )
                    patrol( true );
                if ( v >= 6 )
                    events( 3, false );
                if ( v >= 7 )
                    t.boat = static_cast<uint8_t>( b.u8() );
                if ( v >= 8 )
                    b.u8();
                if ( v >= 9 )
                    band.more = b.u8() != 0;
            }

            uint8_t linked = TOWNS; /* the alignment, TOWNS: any */
            uint32_t radius = 0; /* of a marker */
            bool stays = false; /* its guards have sworn not to leave */
            bool guarded = false, manned = false; /* somebody is there; the map says who */
            Word text = { nullptr, 0 };
            uint32_t number = NOTHING_; /* of the object */
            uint32_t held = 0;          /* the hero in a prison */
            static constexpr uint32_t NOTHING_ = 0xFFFFFFFF;
            void link()
            {
                version( 0, "a link" );
                const Word w = word( b );
                linked = alignment( w );
                if ( w.is( "player" ) )
                    b.u8();
                else if ( w.is( "town" ) )
                    word( b );
            }
            void town( const uint32_t v, Thing & t )
            {
                if ( v < 6 || v > 8 )
                    return no( "the version of a town" );
                Site site = {};
                site.thing = number;
                t.owner = static_cast<uint8_t>( b.u8() );
                const Word called = word( b );
                snprintf( site.name, sizeof site.name, "%.*s", static_cast<int>( called.n ), called.s ? called.s : "" );
                for ( Stack & s : band.stack )
                    s = { NONE, 0 };
                garrison();
                site.held = manned;
                memcpy( site.stack, band.stack, sizeof site.stack );
                for ( uint32_t i = 0; i < map.loads; ++i )
                    if ( map.load[i].of == ( OF_BAND | map.bands ) )
                        map.load[i].of = static_cast<uint16_t>( OF_TOWN | map.sites );
                site.taught = taught;
                memcpy( site.may, may, sizeof site.may );
                memcpy( site.must, must, sizeof site.must );
                /* its walls: 0 none, 1 a fort, 2 a citadel, 3 a castle, by the set of what is built there */
                t.boat = 0;
                if ( flag() ) {
                    const uint8_t * const built = b.take( 12 );
                    site.chosen = built != nullptr;
                    if ( built )
                        memcpy( site.bits, built, sizeof site.bits );
                    for ( int i = 1; built && i <= 3; ++i )
                        if ( built[0] >> ( 2 + i ) & 1 )
                            t.boat = static_cast<uint8_t>( i );
                }
                else
                    t.boat = b.u8() != 0;
                if ( b.ok && !more( map.site, map.sites, site ) )
                    no( "no memory for a town" );
                events( 4, false );
                if ( v >= 7 && flag() )
                    course();
                if ( v >= 8 )
                    b.u8();
            }
            /* a place with a quest: four texts, what happens at each visit, and what is asked for */
            Quest asked = {};
            void quest()
            {
                Quest q = {};
                q.of = number;
                if ( !map.codes )
                    put( 0, 1 );
                q.name = say();
                q.log = say();
                q.offer = say();
                q.still = say();
                q.visit = scripted();
                q.asks = map.codes;
                condition( b.u16(), 0 );
                asked = q;
            }
            void questKeep()
            {
                if ( b.ok && !more( map.quest, map.quests, asked ) )
                    no( "no memory for quests" );
            }

            void object( const Kind kind, const uint32_t v, const bool spell, Thing & t )
            {
                if ( kind == TOWN ) {
                    if ( ( taught = v >= 4 ) )
                        spells( must ), spells( may );
                    return town( b.u16(), t );
                }
                if ( kind == RANDOM_TOWN ) {
                    taught = false;
                    if ( v == 6 )
                        return town( 6, t );
                    if ( v != 7 )
                        return no( "the version of a random town" );
                    link();
                    t.many = linked;
                    return town( b.u16(), t );
                }
                if ( !v )
                    return;
                switch ( kind ) {
                case OLD_MINE:
                    events( 4, true );
                    return garrison();
                case ARTIFACT:
                    if ( !spell )
                        break;
                    b.u32();
                    return;
                case CARRIED_HERO:
                {
                    Map::Guest g = { number, 0, 0, {} };
                    t.owner = static_cast<uint8_t>( b.u8() );
                    const Word called = word( b );
                    snprintf( g.name, sizeof g.name, "%.*s", static_cast<int>( called.n ), called.s ? called.s : "" );
                    band = {};
                    for ( Stack & s : band.stack )
                        s = { NONE, 0 };
                    band.patrol = GUARDS;
                    const uint16_t of = whose;
                    whose = MINE;
                    began = map.events;
                    laid = ended = map.loads;
                    if ( v >= 2 ) {
                        if ( flag() )
                            patrol( true );
                        events( 3, false );
                    }
                    whose = of;
                    last = {};
                    last.trade = last.man = 255;
                    last.who = NONE;
                    g.hero = static_cast<uint16_t>( map.heroes );
                    heroKeep();
                    g.band = static_cast<uint16_t>( map.bands );
                    if ( b.ok && ( !more( map.band, map.bands, band ) || !more( map.guest, map.guests, g ) ) )
                        no( "no memory for heroes of a campaign" );
                    return;
                }
                case RANDOM_CONSERVATORY:
                case CONSERVATORY:
                    if ( v >= ( kind == CONSERVATORY ? 1u : 2u ) ) {
                        Shelf s = { number, {}, {} };
                        spells( s.may ), spells( s.must );
                        if ( b.ok && !more( map.shelf, map.shelves, s ) )
                            no( "no memory for a conservatory" );
                    }
                    if ( kind == RANDOM_CONSERVATORY )
                        link();
                    return;
                case DWELLING:
                case RANDOM_DWELLING:
                    t.owner = static_cast<uint8_t>( b.u8() );
                    if ( v >= ( kind == DWELLING ? 2 : 3 ) )
                        calls();
                    if ( kind == RANDOM_DWELLING && v >= 2 )
                        link();
                    return;
                case NAMED:
                    text = word( b );
                    return;
                case GARRISON:
                    t.owner = static_cast<uint8_t>( b.u8() );
                    if ( v < 2 )
                        return;
                    if ( t.owner < PLAYERS )
                        stays = !b.u8();
                    events( 4, true );
                    return garrison();
                case MARKER:
                    radius = b.u16();
                    return;
                case OUTPOST:
                    t.owner = static_cast<uint8_t>( b.u8() );
                    return;
                case PRISON:
                    hero();
                    held = map.heroes;
                    return heroKeep();
                case QUEST_GATE:
                    quest();
                    return questKeep();
                case QUEST_GUARD:
                    quest();
                    asked.question = say();
                    if ( v >= 2 )
                        asked.done = scripted();
                    return questKeep();
                case HUT:
                    quest();
                    asked.question = say();
                    if ( v < 2 )
                        asked.over = say();
                    asked.done = scripted();
                    if ( v >= 2 )
                        asked.over = say();
                    return questKeep();
                case MONSTER:
                    return monster( v, t );
                case SHRINE:
                case RANDOM_SHRINE:
                    if ( v >= 2 )
                        spells();
                    else
                        bits( 184 );
                    if ( kind == RANDOM_SHRINE && v >= 3 )
                        link();
                    return;
                case RANDOM_TEACHER:
                {
                    const uint32_t is = b.u16();
                    Course c = { number, { static_cast<uint8_t>( is ), static_cast<uint8_t>( is >> 8 & 1 ) }, {} };
                    if ( b.ok && !more( map.course, map.courses, c ) )
                        no( "no memory for an altar" );
                    return link();
                }
                case RANDOM_TEMPLE:
                    return link();
                case SCHOOL:
                    return course();
                default:
                    break;
                }
                no( "an object that should have nothing more" );
            }
            void monster( const uint32_t v, Thing & t )
            {
                linked = TOWNS;
                band.patrol = GUARDS;
                if ( v >= 3 && flag() )
                    patrol( false );
                if ( v >= 2 )
                    events( 3, false );
                link();
                if ( v >= 4 )
                    band.least = b.u32(), band.most = b.u32();
                else
                    band.least = band.most = 0;
                for ( Stack & s : band.stack )
                    s = { NONE, 0 };
                band.linked = linked;
                t.many = static_cast<uint16_t>( map.bands );
                if ( b.ok && !more( map.band, map.bands, band ) )
                    no( "no memory for monsters" );
            }
        };
    }

    int Map::index( const int row, const int column ) const
    {
        return row < 0 || row >= size || column < _row[row].from || column >= _row[row].to ? -1 : static_cast<int>( _start[row] ) + column - _row[row].from;
    }
    bool Map::corner( const int row, const int column ) const
    {
        return row >= 0 && row <= size && column >= _row[size + row].from && column < _row[size + row].to;
    }
    const Cell * Map::cell( const int row, const int column, const int level ) const
    {
        if ( level < 0 || level >= levels || row < 0 || row >= size || column < _row[row].from || column >= _row[row].to )
            return nullptr;
        return &_cell[_cells * level + _start[row] + column - _row[row].from];
    }
    int Map::height( const int row, const int column, const int level ) const
    {
        return level >= 0 && level < levels && corner( row, column ) ? _height[_corners * level + _start[size + row] + column - _row[size + row].from] : 0;
    }

    bool Map::open( const char * const file )
    {
        close();
        Packed from;
        if ( !from.open( file ) )
            return false;
        const uint32_t bytes = from.bytes;
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( bytes + 1 ) );
        bool ok = in && fileRead( from.file, from.at, in, bytes );
        maps = static_cast<uint8_t>( std::min( from.maps, 255 ) );
        from.close();
        lastError = in ? "not a map of the game" : "no memory for the map's file";
        const uint8_t * const packed = ok ? in : nullptr;
        if ( ok && packed && bytes > 18 && packed[0] == 0x1F && packed[1] == 0x8B ) {
            unpacked = Bytes( packed + bytes - 4, 4 ).u32();
            uint8_t * const out = unpacked < 64u << 20 ? static_cast<uint8_t *>( bigAlloc( unpacked ) ) : nullptr;
            ok = out && h3::inflateAll( packed, bytes, out, unpacked, true );
            if ( !out )
                lastError = "no memory to unpack the map";
            ok = ok && read( out, unpacked );
            bigFree( out );
        }
        else
            ok = false;
        bigFree( in );
        if ( !ok )
            close();
        return ok;
    }

    int Map::modelOf( const uint32_t hash )
    {
        const uint32_t k = static_cast<uint32_t>( std::find( model, model + models, hash ) - model );
        if ( k == models ) {
            if ( models == MODELS )
                return -1;
            model[models++] = hash;
        }
        return static_cast<int>( k );
    }

    bool Map::read( const uint8_t * const p, const uint32_t bytes )
    {
        Bytes b( p, bytes );
        return body( b );
    }

    bool Map::body( Bytes & b )
    {
        static char said[120];
        Reader r{ b, *this };
        const uint8_t * const start = b.p;
        const auto fail = [&]( const char * const where, const uint32_t i ) {
            snprintf( said, sizeof said, "%s %u at %u: %s", where, static_cast<unsigned>( i ), static_cast<unsigned>( b.p - start ), r.why ? r.why : "the end of the map, or no memory" );
            lastError = said;
            return false;
        };
        /* what is shown before the game */
        if ( !MapHead::read( b ) ) {
            r.no( lastError );
            return fail( "map", 0 );
        }

        /* its events and what there is in it */
        for ( uint32_t n = b.u16(), i = 0; i < n; ++i )
            if ( r.timed(), !b.ok )
                return fail( "timed event", i );
        for ( uint32_t n = b.u16(), i = 0; i < n; ++i )
            if ( r.called( false ), !b.ok )
                return fail( "event", i );
        for ( uint32_t n = b.u16(), i = 0; i < n; ++i )
            if ( r.steady( false ), !b.ok )
                return fail( "continuous event", i );
        for ( uint32_t n = b.u16(), i = 0; i < n; ++i ) {
            if ( r.placed(), !b.ok )
                return fail( "placed event", i );
        }
        riches = static_cast<Riches *>( bigAlloc( sizeof( Riches ) ) );
        if ( !riches )
            return fail( "no memory for oracles:", 0 );
        memset( static_cast<void *>( riches ), 0, sizeof *riches );
        for ( uint32_t i = 0; i < COLOURS; ++i ) {
            r.version( 0, "an obelisk" );
            const bool own = r.flag();
            const uint32_t needed = b.u16();
            riches->needed[i] = static_cast<uint16_t>( own ? needed : 65535 );
            if ( !own )
                riches->reward[riches->rewards++] = { static_cast<uint8_t>( i ), 254, 0, NONE, 1 };
            for ( uint32_t n = own ? b.u16() : 0; n-- && b.ok; ) {
                b.u16();
                Riches::Reward one = { static_cast<uint8_t>( i ), 255, 0, NONE, 0 };
                if ( word( b ).is( "artifact" ) ) {
                    one.what = static_cast<uint16_t>( b.u16() );
                    if ( one.what == 124 || one.what == 166 )
                        one.spell = static_cast<uint16_t>( spellOf( b ) );
                }
                else
                    one.material = static_cast<uint8_t>( b.u8() );
                one.many = b.u32();
                if ( riches->rewards < sizeof riches->reward / sizeof *riches->reward )
                    riches->reward[riches->rewards++] = one;
            }
            if ( !b.ok )
                return fail( "obelisk", i );
        }
        for ( uint32_t i = 0; i < players; ++i ) {
            const uint32_t who = b.u8(), most = r.flag() ? b.u16() : 0;
            if ( who < PLAYERS )
                highest[who] = static_cast<uint8_t>( std::min<uint32_t>( most, 255 ) );
            if ( version >= 23 )
                b.u8();
        }
        const auto set = [&] { r.bits( b.u16() ); };
        if ( r.flag() )
            b.u16(), set();
        if ( r.flag() )
            b.take( b.u16() );
        if ( r.flag() )
            r.skills( learns );
        if ( r.flag() )
            set();
        for ( int i = 0; i < 2 && version >= 21 && version <= 23; ++i )
            if ( r.flag() ) {
                r.version( 0, "a scene" );
                for ( int k = 0; k < 3; ++k )
                    word( b );
            }
        goods = static_cast<Relics *>( bigAlloc( sizeof( Relics ) ) );
        if ( !goods )
            return fail( "no memory for artifacts", 0 );
        memset( static_cast<void *>( goods ), 0, sizeof *goods );
        for ( int i = 0; i < 2 && version >= 22; ++i ) {
            b.u16();
            const uint32_t n = ( b.u16() + 7 ) / 8;
            if ( const uint8_t * const p = b.take( n ) )
                memcpy( i ? goods->out : goods->in, p, std::min<uint32_t>( n, sizeof goods->in ) );
        }
        for ( int i = 0; i < 3 && version >= 23; ++i ) {
            b.u16();
            b.take( 3 * b.u16() );
        }
        things = b.u32();
        if ( !b.ok || things > 65000 )
            return fail( "what there is in the map", things );

        /* what stands on it; the pictures' names once each */
        thing = static_cast<Thing *>( bigAlloc( things * sizeof( Thing ) + 1 ) );
        model = static_cast<uint32_t *>( bigAlloc( MODELS * sizeof( uint32_t ) ) );
        if ( !thing || !model )
            return fail( "no memory for things:", things );
        for ( uint32_t i = 0; i < things; ++i ) {
            Thing & t = thing[i];
            t = {};
            t.row = static_cast<uint16_t>( b.u32() );
            t.column = static_cast<uint16_t>( b.u32() );
            t.level = static_cast<uint8_t>( b.u32() );
            t.owner = NOBODY;
            t.boat = 255;
            if ( r.flag() ) {
                t.kind = ARMY;
                r.number = i;
                r.army( t );
            }
            else {
                const Word picture = word( b );
                r.version( 0, "a kind" );
                b.u16();
                const Word is = word( b );
                b.u16();
                const Word more = word( b );
                b.u16();
                const Word third = word( b );
                const uint32_t v = b.u16();
                for ( const auto & k : KINDS )
                    if ( is.is( k.word ) )
                        t.kind = k.kind;
                if ( t.kind == A_TOWN || t.kind == ANY_TOWN ) {
                    t.many = alignment( more );
                }
                if ( t.kind == SPAN && more.is( "ramp" ) )
                    t.kind = RAMP;
                if ( t.kind == MONSTER )
                    r.band.level = static_cast<uint8_t>( more.n && more.s[more.n - 1] >= '1' && more.s[more.n - 1] <= '4' ? more.s[more.n - 1] - '0' : 0 );
                r.linked = TOWNS;
                r.guarded = r.manned = r.stays = false;
                r.text = { nullptr, 0 };
                r.number = i;
                if ( b.ok )
                    r.object( static_cast<Kind>( t.kind ), v, more.is( "scroll" ) || more.is( "parchment" ), t );
                if ( t.kind == MARKER && riches->marks < sizeof riches->mark / sizeof *riches->mark )
                    riches->mark[riches->marks++] = { i, static_cast<uint16_t>( v ? r.radius : 4 ), colourOf( more ) };
                if ( const uint8_t kind = kindOf( is ); kind && b.ok ) {
                    const char * const digit = std::find_if( more.s, more.s + more.n, []( const char c ) { return c >= '1' && c <= '9'; } );
                    Place p{ i, Store::hash( more.s, more.n ), 0, kind, static_cast<uint8_t>( digit < more.s + more.n ? *digit - '0' : 0 ), r.linked, r.guarded, NONE };
                    p.stays = r.stays;
                    if ( t.kind == SHRINE )
                        p.linked = alignment( third );
                    if ( t.kind == Kind::PRISON )
                        p.text = r.held;
                    if ( r.manned && ( t.kind == OLD_MINE || t.kind == GARRISON ) ) {
                        r.band.least = r.band.most = 0;
                        p.band = static_cast<uint16_t>( bands );
                        if ( b.ok && !h4::more( band, bands, r.band ) )
                            r.no( "no memory for guards" );
                    }
                    if ( r.text.n ) {
                        if ( !texts && !h4::more( text, texts, '\0' ) )
                            r.no( "no memory for texts" );
                        p.text = texts;
                        for ( uint32_t k = 0; k <= r.text.n && b.ok; ++k )
                            if ( !h4::more( text, texts, k < r.text.n ? r.text.s[k] : '\0' ) )
                                r.no( "no memory for texts" );
                    }
                    if ( b.ok && !h4::more( place, places, p ) )
                        r.no( "no memory for places" );
                }
                if ( ( t.kind == ANY_TOWN || t.kind == A_TOWN ) && picture.n > 2 && picture.s[picture.n - 2] == ' ' && ( picture.s[picture.n - 1] | 32 ) == 'r' )
                    t.boat |= 4; /* it looks to the right */
                const uint32_t h = Store::hash( ".h4d", 4, Store::hash( picture.s, picture.n, Store::hash( "adv_object.", 11 ) ) );
                const int k = modelOf( h );
                if ( k < 0 )
                    r.no( "too many pictures" );
                t.model = static_cast<uint16_t>( std::max( k, 0 ) );
                voiced( k, is, more, third );
            }
            if ( !b.ok )
                return fail( "object", i );
        }

        /* the scripts are often large: no more than they need */
        if ( codes ) {
            uint8_t * const to = static_cast<uint8_t *>( bigAlloc( codes ) );
            if ( to ) {
                memcpy( to, code, codes );
                bigFree( code );
                code = to;
            }
        }

        /* which cells there are, row by row, and which corners */
        _row = static_cast<Row *>( bigAlloc( ( 2 * size + 1 ) * sizeof( Row ) ) );
        _start = static_cast<uint32_t *>( bigAlloc( ( 2 * size + 1 ) * sizeof( uint32_t ) ) );
        if ( !_row || !_start )
            return fail( "no memory for rows:", size );
        const int s = size, top = s / 2 - 1, low = ( 48 * s + 31 ) / 32, left = ( -32 * s - 63 ) / 64, right = ( 32 * s + 63 ) / 64 + 1;
        for ( int i = 0; i < s; ++i ) {
            _row[i].from = static_cast<int16_t>( std::max( { top - i, left + i, 0 } ) );
            _row[i].to = static_cast<int16_t>( right + i <= s ? right + i : std::min( low - i, s ) );
            _start[i] = _cells;
            _cells += _row[i].to - _row[i].from;
        }
        for ( int i = 0; i <= s; ++i ) {
            const Row &a = _row[std::max( i - 1, 0 )], &c = _row[std::min( i, s - 1 )];
            _row[s + i] = { std::min( a.from, c.from ), static_cast<int16_t>( std::max( a.to, c.to ) + 1 ) };
            _start[s + i] = _corners;
            _corners += _row[s + i].to - _row[s + i].from;
        }

        /* the cells: once to count what reaches into them, then in earnest */
        const uint32_t cells = _cells * levels;
        const Bytes back = b;
        for ( int turn = 0; turn < 2; ++turn ) {
            b = back;
            reaches = 0;
            for ( uint32_t i = 0; i < cells; ++i ) {
                Cell c = {};
                c.first = reaches;
                const auto ground = [&] {
                    const uint32_t g = b.u8(), v = b.u8();
                    if ( g >= GROUNDS || v > 1 )
                        r.no( "a ground" );
                    return static_cast<uint8_t>( ( g & 31 ) | v << 5 );
                };
                c.ground = ground();
                const uint32_t road = b.u8(), rock = b.u8();
                c.over = static_cast<uint8_t>( ( road & 3 ) | ( rock & 3 ) << 2 | ( b.u8() ? 16 : 0 ) );
                b.take( version >= 26 ? 4 : 2 ); /* what the players see */
                for ( int part = 0; part < 2; ++part ) {
                    const uint32_t n = b.u8();
                    ( part ? c.roads : c.grounds ) = static_cast<uint8_t>( n );
                    for ( uint32_t k = 0; k < n && b.ok; ++k, ++reaches ) {
                        Reach e;
                        e.what = part ? static_cast<uint8_t>( b.u8() & 3 ) : ground();
                        e.shape = static_cast<uint16_t>( b.u16() & 511 );
                        e.set = static_cast<uint8_t>( b.u8() & 31 );
                        if ( turn )
                            reach[reaches] = e;
                    }
                }
                if ( !b.ok )
                    return fail( "cell", i );
                if ( turn )
                    _cell[i] = c;
            }
            if ( !turn ) {
                _cell = static_cast<Cell *>( bigAlloc( cells * sizeof( Cell ) ) );
                reach = static_cast<Reach *>( bigAlloc( reaches * sizeof( Reach ) + 1 ) );
                _height = static_cast<uint8_t *>( bigAlloc( _corners * levels ) );
                if ( !_cell || !reach || !_height )
                    return fail( "no memory for cells:", cells );
            }
        }
        const uint8_t * const h = b.take( _corners * levels );
        if ( !h )
            return fail( "heights", _corners );
        memcpy( _height, h, _corners * levels );
        if ( b.p != b.end ) {
            r.no( "something behind the map" );
            return fail( "bytes left:", static_cast<uint32_t>( b.end - b.p ) );
        }
        return true;
    }

    uint8_t colourOf( const Word & w )
    {
        static const char * const NAME[COLOURS] = { "gold", "red", "blue", "white", "black", "green", "purple", "orange", "yellow", "brown", "silver", "bronze" };
        uint8_t i = 0;
        while ( i < COLOURS && !w.is( NAME[i] ) )
            ++i;
        return i;
    }

    const Place * Map::placeOf( const Thing & t ) const
    {
        const uint32_t i = static_cast<uint32_t>( &t - thing );
        const Place * const p = std::lower_bound( static_cast<const Place *>( place ), static_cast<const Place *>( place + places ), i, []( const Place & a, const uint32_t n ) { return a.thing < n; } );
        return p < place + places && p->thing == i ? p : nullptr;
    }

    const Course * Map::courseOf( const uint32_t of ) const
    {
        for ( uint32_t i = 0; i < courses; ++i )
            if ( course[i].thing == of )
                return course + i;
        return nullptr;
    }

    const Shelf * Map::shelfOf( const uint32_t of ) const
    {
        for ( uint32_t i = 0; i < shelves; ++i )
            if ( shelf[i].thing == of )
                return shelf + i;
        return nullptr;
    }

    void Map::close()
    {
        for ( void * p : { static_cast<void *>( thing ), static_cast<void *>( band ), static_cast<void *>( site ), static_cast<void *>( hero ), static_cast<void *>( reach ), static_cast<void *>( model ), static_cast<void *>( voice ), static_cast<void *>( place ), static_cast<void *>( text ), static_cast<void *>( course ), static_cast<void *>( shelf ), static_cast<void *>( code ), static_cast<void *>( event ), static_cast<void *>( quest ), static_cast<void *>( riches ), static_cast<void *>( goods ), static_cast<void *>( guest ), static_cast<void *>( load ), static_cast<void *>( _row ), static_cast<void *>( _start ), static_cast<void *>( _cell ),
                           static_cast<void *>( _height ) } )
            bigFree( p );
        *this = {};
    }
}
