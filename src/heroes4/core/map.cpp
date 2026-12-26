/*
 * pico-heroes - see h4.h: a map. The cells lie behind all objects, and an object has no length in front of it, so everything has to be
 * gone through: scripts, armies, quests. What is not needed yet is passed over.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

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
            MONSTER, SHRINE, RANDOM_SHRINE, RANDOM_TEACHER, RANDOM_TEMPLE, SCHOOL
        };
        const struct
        {
            const char * word;
            Kind kind;
        } KINDS[] = { { "town", TOWN },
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

        /* What the arguments of a script's word are, a letter each:
         *   1 2 4  bytes   s  a word   m  seven amounts   a  an artifact   A  their number and artifacts   c  seven stacks
         *   B N X  a condition, a number, an action   L  a number of actions   l  the same, from version 1 on   h  who has the artifact */
        struct Grammar
        {
            const char *word, *has;
        };
        const Grammar ACTIONS[] = { { "seq", "L" }, { "if", "BXX" }, { "text", "sl" }, { "give_creature", "122" }, { "take_creature", "122" }, { "inc_exp", "14" }, { "inc_level", "11" }, { "win", "1" }, { "lose", "1" },
                                    { "set_num", "sN" }, { "set_bool", "sB" }, { "gosub", "s" }, { "detonate", "s" }, { "give_material", "1m" }, { "take_material", "1m" }, { "give_artifact", "1A" }, { "rem_artifact", "1A" },
                                    { "change_owner", "1" }, { "no_op", "" }, { "rem_event", "" }, { "rem_this", "" }, { "set_vc_text", "1s" }, { "set_lc_text", "1s" }, { "set_v_msg", "1s" }, { "set_l_msg", "1s" },
                                    { "clear_vc_text", "1" }, { "clear_lc_text", "1" }, { "clear_v_msg", "1" }, { "clear_l_msg", "1" }, { "combat", "1cXX" }, { "disable_vc", "1" }, { "enable_vc", "1" }, { "build", "1" },
                                    { "inc_morale", "11" }, { "dec_morale", "11" }, { "inc_luck", "11" }, { "dec_luck", "11" }, { "give_skill", "111" }, { "inc_skill", "111" }, { "give_spell", "12" }, { "ask", "sXX" },
                                    { "inc_damage", "121" }, { "inc_max_hp", "121" }, { "inc_max_mana", "121" }, { "inc_speed", "121" }, { "dec_damage", "121" }, { "dec_max_hp", "121" }, { "dec_max_mana", "121" },
                                    { "dec_speed", "121" }, { "inc_mana", "12" }, { "dec_mana", "12" }, { "inc_move", "11" }, { "inc_pop", "12" }, { "dec_pop", "12" } };
        const Grammar CONDITIONS[] = { { "true", "" }, { "false", "" }, { "var", "s" }, { "not", "B" }, { "and", "BB" }, { "or", "BB" }, { "==", "NN" }, { ">", "NN" }, { ">=", "NN" }, { "<", "NN" }, { "<=", "NN" },
                                       { "has_alignment", "11" }, { "has_hero", "1s" }, { "give_skill?", "111" }, { "has_artifact", "ha" }, { "is_dead", "s" }, { "is_imprisoned", "s" }, { "is_alignment", "11" },
                                       { "is_color", "11" }, { "is_computer", "1" }, { "is_eliminated", "1" }, { "is_human", "1" }, { "owns_hero", "1s" }, { "owns_town", "1s" } };
        const Grammar NUMBERS[] = { { "lit", "4" }, { "var", "s" }, { "neg", "N" }, { "+", "NN" }, { "-", "NN" }, { "*", "NN" }, { "/", "NN" }, { "%", "NN" }, { "rand", "44" }, { "day", "" }, { "dow", "" }, { "week", "" },
                                    { "wom", "" }, { "month", "" }, { "creatures", "12" }, { "total_creatures", "1" }, { "total_heroes", "1" }, { "exp_level", "1" }, { "mastery", "11" }, { "materials", "11" },
                                    { "player", "1" } };

        struct Reader
        {
            Bytes & b;
            const char * why = nullptr;
            int first = 0; /* what an army begins with */
            int many = 0;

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

            void artifact()
            {
                const uint32_t a = b.u16();
                if ( a == 124 || a == 166 ) /* a parchment, a scroll: with a spell */
                    b.u16();
            }
            void artifacts()
            {
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    artifact();
            }
            void bits( const uint32_t n )
            {
                b.take( ( n + 7 ) / 8 );
            }
            void spells()
            {
                const uint32_t v = b.u8();
                bits( v == 0 ? 184 : v == 1 ? 186 : 188 );
            }
            void skills()
            {
                if ( b.u8() )
                    no( "a set of skills" );
                bits( 36 );
            }

            void tree( const Grammar * const words, const int count, const uint32_t version, const int deep )
            {
                const Word w = word( b );
                const Grammar * g = nullptr;
                for ( int i = 0; i < count && !g; ++i )
                    if ( w.is( words[i].word ) )
                        g = &words[i];
                if ( !g || deep > 60 )
                    return no( deep > 60 ? "a script goes too deep" : "a word of a script" );
                for ( const char * c = g->has; *c && b.ok; ++c )
                    switch ( *c ) {
                    case '1':
                        b.u8();
                        break;
                    case '2':
                        b.u16();
                        break;
                    case '4':
                        b.u32();
                        break;
                    case 's':
                        word( b );
                        break;
                    case 'm':
                        b.take( 28 );
                        break;
                    case 'a':
                        artifact();
                        break;
                    case 'A':
                        artifacts();
                        break;
                    case 'c':
                        stacks();
                        break;
                    case 'h':
                        b.take( 2 );
                        break;
                    case 'B':
                        condition( version, deep + 1 );
                        break;
                    case 'N':
                        tree( NUMBERS, sizeof NUMBERS / sizeof *NUMBERS, version, deep + 1 );
                        break;
                    case 'X':
                        action( version, deep + 1 );
                        break;
                    case 'l':
                        if ( version < 1 )
                            break;
                        [[fallthrough]];
                    case 'L':
                        for ( uint32_t n = b.u16(); n-- && b.ok; )
                            action( version, deep + 1 );
                    }
            }
            void action( const uint32_t version, const int deep )
            {
                tree( ACTIONS, sizeof ACTIONS / sizeof *ACTIONS, version, deep );
            }
            void condition( const uint32_t version, const int deep )
            {
                tree( CONDITIONS, sizeof CONDITIONS / sizeof *CONDITIONS, version, deep );
            }
            void script()
            {
                action( b.u16(), 0 );
            }

            /* events; owned: of an object, with a version in front and two bytes of who it is for behind */
            void once()
            {
                script();
                word( b );
                b.take( 28 );
            }
            void timed()
            {
                version( 0, "a timed event" );
                once();
                word( b );
                b.take( 4 + 2 );
            }
            void called( const bool owned )
            {
                version( 0, "an event that is called" );
                once();
                word( b );
                b.take( owned ? 2 : 0 );
            }
            void steady( const bool owned )
            {
                version( 0, "a continuous event" );
                script();
                word( b );
                b.take( owned ? 3 : 0 );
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
                    b.take( 2 );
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
                const uint32_t who = b.u16();
                if ( first == NONE )
                    first = HERO | ( who & 0x3FFF ), many = 1;
                b.take( 3 );
                b.take( v >= 10 ? 4 : 6 );
                word( b );
                word( b );
                if ( flag() )
                    b.take( 36 );
                spells();
                for ( int i = 0; i < 14 && b.ok; ++i )
                    if ( flag() )
                        artifact();
                artifacts();
                events( 3, false );
                if ( v >= 9 )
                    b.u8();
            }
            void stack()
            {
                const uint32_t kind = b.u8();
                if ( kind == 1 )
                    return hero();
                if ( kind == 255 )
                    return;
                if ( kind )
                    return no( "the kind of a stack" );
                const uint32_t v = version( 1, "the version of a stack" ), who = b.u16(), n = b.u16();
                if ( first == NONE && who != 0xFFFF )
                    first = static_cast<int>( who ), many = static_cast<int>( n );
                if ( v )
                    artifacts();
            }
            void stacks()
            {
                version( 0, "the version of an army's stacks" );
                for ( int i = 0; i < 7 && b.ok; ++i )
                    stack();
            }
            void garrison()
            {
                if ( flag() )
                    stacks();
            }
            void army( Thing & t )
            {
                const uint32_t v = version( 9, "the version of an army" );
                first = NONE;
                if ( !v )
                    return;
                if ( v >= 2 )
                    t.owner = static_cast<uint8_t>( b.u8() );
                if ( v < 3 && flag() ) {
                    version( 0, "a single stack" );
                    stack();
                }
                else
                    stacks();
                t.model = static_cast<uint16_t>( first );
                t.many = static_cast<uint16_t>( many );
                if ( v >= 4 && ( v < 5 || flag() ) )
                    b.take( 2 );
                if ( v >= 6 )
                    events( 3, false );
                if ( v >= 7 )
                    t.boat = static_cast<uint8_t>( b.u8() );
                if ( v >= 8 )
                    b.u8();
                if ( v >= 9 )
                    b.u8();
            }

            void link()
            {
                version( 0, "a link" );
                const Word w = word( b );
                if ( w.is( "player" ) )
                    b.u8();
                else if ( w.is( "town" ) )
                    word( b );
            }
            void town( const uint32_t v, Thing & t )
            {
                if ( v < 6 || v > 8 )
                    return no( "the version of a town" );
                t.owner = static_cast<uint8_t>( b.u8() );
                word( b );
                garrison();
                if ( flag() )
                    b.take( 12 );
                else
                    b.u8();
                events( 4, false );
                if ( v >= 7 && flag() )
                    skills(), skills();
                if ( v >= 8 )
                    b.u8();
            }
            void quest()
            {
                for ( int i = 0; i < 4; ++i )
                    word( b );
                script();
                condition( b.u16(), 0 );
            }

            void object( const Kind kind, const uint32_t v, const bool spell, Thing & t )
            {
                if ( kind == TOWN ) {
                    if ( v >= 4 )
                        spells(), spells();
                    return town( b.u16(), t );
                }
                if ( kind == RANDOM_TOWN ) {
                    if ( v == 6 )
                        return town( 6, t );
                    if ( v != 7 )
                        return no( "the version of a random town" );
                    link();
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
                    t.owner = static_cast<uint8_t>( b.u8() );
                    word( b );
                    if ( v >= 2 ) {
                        if ( flag() )
                            b.take( 2 );
                        events( 3, false );
                    }
                    return;
                case RANDOM_CONSERVATORY:
                case CONSERVATORY:
                    if ( kind == CONSERVATORY || v >= 2 )
                        spells(), spells();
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
                    word( b );
                    return;
                case GARRISON:
                    t.owner = static_cast<uint8_t>( b.u8() );
                    if ( v < 2 )
                        return;
                    if ( t.owner < PLAYERS )
                        b.u8();
                    events( 4, true );
                    return garrison();
                case MARKER:
                    b.u16();
                    return;
                case OUTPOST:
                    t.owner = static_cast<uint8_t>( b.u8() );
                    return;
                case PRISON:
                    return hero();
                case QUEST_GATE:
                    return quest();
                case QUEST_GUARD:
                    quest();
                    word( b );
                    if ( v >= 2 )
                        script();
                    return;
                case HUT:
                    quest();
                    word( b );
                    if ( v < 2 )
                        word( b );
                    script();
                    if ( v >= 2 )
                        word( b );
                    return;
                case MONSTER:
                    return monster( v );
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
                    b.u16();
                    return link();
                case RANDOM_TEMPLE:
                    return link();
                case SCHOOL:
                    skills();
                    return skills();
                default:
                    break;
                }
                no( "an object that should have nothing more" );
            }
            void monster( const uint32_t v )
            {
                if ( v >= 3 && flag() ) /* how it stands, how far it goes */
                    b.take( 2 );
                if ( v >= 2 )
                    events( 3, false );
                link();
                if ( v >= 4 )
                    b.take( 8 ); /* from how many to how many */
            }
        };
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
        File * const f = h3::fileOpen( file, false );
        if ( !f ) {
            lastError = "no such map";
            return false;
        }
        const uint32_t all = h3::fileSize( f );
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( all + 1 ) );
        bool ok = in && all > 40 && fileRead( f, 0, in, all );
        h3::fileClose( f );
        lastError = in ? "not a map of the game" : "no memory for the map's file";
        Bytes b( in, ok ? all : 0 );
        const uint8_t * const sign = b.take( 10 );
        ok = ok && sign && !memcmp( sign, "H4CAMPAIGN", 10 );
        b.u32();
        maps = 1;
        uint32_t bytes = 0;
        if ( ok && b.u8() ) { /* several of them */
            const uint32_t v = b.u16();
            word( b );
            if ( v >= 1 )
                word( b );
            if ( v >= 2 ) {
                if ( b.u8() )
                    for ( uint32_t n = b.u16(); n-- && b.ok; )
                        word( b );
                b.u8();
            }
            if ( v >= 3 ) {
                const uint32_t pv = b.u16();
                if ( b.u8() ) { /* who one is: six colours with portraits */
                    word( b );
                    b.u8();
                    for ( int i = 0; i < 6; ++i )
                        if ( b.u8() ) {
                            b.u32();
                            if ( pv >= 1 && b.u8() )
                                word( b ), word( b );
                        }
                }
            }
            maps = static_cast<int>( b.u16() );
            bytes = b.u32();
            b.take( 4 * ( maps - 1 ) );
        }
        else
            bytes = static_cast<uint32_t>( b.end - b.p );
        const uint8_t * const packed = b.take( bytes );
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

    bool Map::read( const uint8_t * const p, const uint32_t bytes )
    {
        Bytes b( p, bytes );
        return body( b );
    }

    bool Map::body( Bytes & b )
    {
        static char said[120];
        Reader r{ b };
        const uint8_t * const start = b.p;
        const auto fail = [&]( const char * const where, const uint32_t i ) {
            snprintf( said, sizeof said, "%s %u at %u: %s", where, static_cast<unsigned>( i ), static_cast<unsigned>( b.p - start ), r.why ? r.why : "the end of the map, or no memory" );
            lastError = said;
            return false;
        };
        /* what is shown before the game */
        version = static_cast<int>( b.u16() );
        if ( version < 20 || version > 29 ) {
            r.no( "the version" );
            return fail( "map", 0 );
        }
        if ( version >= 28 )
            b.u16();
        size = static_cast<int>( b.u16() );
        levels = static_cast<int>( b.u8() );
        seed = b.u32();
        const uint32_t players = b.u8();
        for ( uint32_t i = 0; i < players; ++i )
            b.take( 5 );
        const Word called = word( b );
        snprintf( name, sizeof name, "%.*s", static_cast<int>( called.n ), called.s ? called.s : "" );
        b.u8();
        word( b );
        b.u16();
        b.take( b.u8() );
        const auto scene = [&] {
            if ( !r.flag() )
                return;
            r.version( 0, "a scene" );
            for ( int i = 0; i < 3; ++i )
                word( b );
        };
        for ( int i = 0; i < 2; ++i )
            if ( r.flag() )
                word( b );
        if ( version >= 25 )
            b.u8();
        if ( version >= 24 )
            scene(), scene();
        if ( version >= 27 )
            word( b );
        if ( version >= 29 )
            b.u8();
        if ( !b.ok || size < 8 || size > 512 || levels < 1 || levels > 2 || !players || players > PLAYERS )
            return fail( "the map's head", 0 );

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
            const uint32_t v = r.version( 1, "a placed event" );
            r.once();
            b.take( v ? 2 : 0 );
            word( b );
            if ( !b.ok )
                return fail( "placed event", i );
        }
        for ( uint32_t i = 0; i < 12; ++i ) { /* obelisks */
            r.version( 0, "an obelisk" );
            const bool own = r.flag();
            b.u16();
            for ( uint32_t n = own ? b.u16() : 0; n-- && b.ok; ) {
                b.u16();
                if ( word( b ).is( "artifact" ) )
                    r.artifact();
                else
                    b.u8();
                b.u32();
            }
            if ( !b.ok )
                return fail( "obelisk", i );
        }
        for ( uint32_t i = 0; i < players; ++i ) {
            b.u8();
            if ( r.flag() )
                b.u16();
            if ( version >= 23 )
                b.u8();
        }
        const auto set = [&] { r.bits( b.u16() ); };
        if ( r.flag() )
            b.u16(), set();
        if ( r.flag() )
            b.take( b.u16() );
        if ( r.flag() )
            r.skills();
        if ( r.flag() )
            set();
        if ( version >= 21 && version <= 23 )
            scene(), scene();
        for ( int i = 0; i < 2 && version >= 22; ++i )
            b.u16(), set();
        for ( int i = 0; i < 3 && version >= 23; ++i ) {
            b.u16();
            b.take( 3 * b.u16() );
        }
        things = b.u32();
        if ( !b.ok || things > 65000 )
            return fail( "what there is in the map", things );

        /* what stands on it; the pictures' names once each */
        thing = static_cast<Thing *>( bigAlloc( things * sizeof( Thing ) + 1 ) );
        constexpr uint32_t MODELS = 4096;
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
                word( b );
                const uint32_t v = b.u16();
                for ( const auto & k : KINDS )
                    if ( is.is( k.word ) )
                        t.kind = k.kind;
                if ( t.kind == A_TOWN || t.kind == ANY_TOWN ) {
                    static const char * const alignment[6] = { "life", "order", "death", "chaos", "nature", "might" };
                    t.many = 6;
                    for ( int a = 0; a < 6; ++a )
                        if ( more.is( alignment[a] ) )
                            t.many = static_cast<uint16_t>( a );
                }
                if ( b.ok )
                    r.object( static_cast<Kind>( t.kind ), v, more.is( "scroll" ) || more.is( "parchment" ), t );
                const uint32_t h = Store::hash( ".h4d", 4, Store::hash( picture.s, picture.n, Store::hash( "adv_object.", 11 ) ) );
                const uint32_t * const at = std::find( model, model + models, h );
                t.model = static_cast<uint16_t>( at - model );
                if ( t.model == models ) {
                    if ( models == MODELS )
                        r.no( "too many pictures" );
                    else
                        model[models++] = h;
                }
            }
            if ( !b.ok )
                return fail( "object", i );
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

    void Map::close()
    {
        for ( void * p : { static_cast<void *>( thing ), static_cast<void *>( reach ), static_cast<void *>( model ), static_cast<void *>( _row ), static_cast<void *>( _start ), static_cast<void *>( _cell ),
                           static_cast<void *>( _height ) } )
            bigFree( p );
        *this = {};
    }
}
