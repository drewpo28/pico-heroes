/*
 * pico-heroes3 - levels and secondary skills on the PC: h3levels DATA-DIR MAP OUT-DIR. The table of experience, what is
 * offered at each level, the places of the map where a hero learns, the hero's screen and the window of a new level.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/hero.h"
#include "../src/heroes3/core/split.h"
#include "../src/heroes3/core/towns.h"
#include "hear.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    uint32_t r = 1;
    int roll( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        for ( size_t i = 0; i < sizeof out; ++i )
            if ( out[i] != before[i] )
                return check( false, what, static_cast<int>( i % OUT_W ), static_cast<int>( i / OUT_W ) );
    }
    Hero & me()
    {
        return const_cast<World &>( world() ).list[world().now];
    }
    int ables( const Hero & h )
    {
        int n = 0;
        for ( const Able & a : h.able )
            n += a.level != 0;
        return n;
    }

    /* every class to the highest level, choosing at random */
    void classes()
    {
        const Hero kept = me();
        long offered[ABILITIES] = {};
        int full = 0;
        for ( int type = 0; type < 18; ++type )
            for ( int round = 0; round < 30; ++round ) {
                Hero & h = me();
                h.type = static_cast<uint8_t>( type );
                h.level = 1;
                h.noWisdom = h.noSchool = 0;
                memset( h.able, 0, sizeof h.able );
                memset( h.skill, 0, sizeof h.skill );
                h.experience = worldExperience( MOST_LEVELS );
                const int slow = type & 1 ? 3 : 6;
                int since = 0;
                for ( int level = 2; level <= MOST_LEVELS; ++level ) {
                    const Rise * const n = worldRise();
                    if ( !n || n->hero != world().now || n->level != level || h.level != level ) {
                        check( false, "the next level", type, level );
                        break;
                    }
                    int sum = 0, better = 0;
                    for ( const uint8_t s : h.skill )
                        sum += s;
                    check( sum == level - 1, "a primary skill a level", type, level );
                    for ( const Able & a : h.able )
                        better += a.level && a.level < 3;
                    const int most = ables( h ) < ABLE ? 2 : std::min( better, 2 );
                    check( n->choices == most, "how many are offered", n->choices, most );
                    bool wise = false;
                    for ( int i = 0; i < n->choices; ++i ) {
                        const Able & a = n->choice[i];
                        check( a.what < ABILITIES && a.level == h.can( a.what ) + 1 && a.level <= 3, "what is offered", a.what, a.level );
                        check( !i || a.what != n->choice[0].what, "the same twice", a.what );
                        check( a.what != NECROMANCY || type == 8 || type == 9, "necromancy is for the dead", type );
                        ++offered[a.what];
                        wise |= a.what == WISDOM;
                    }
                    since = wise ? 0 : since + 1;
                    check( since < slow || h.can( WISDOM ) == 3 || map().noAble >> WISDOM & 1 || !n->choices || ( ables( h ) == ABLE && !h.can( WISDOM ) ), "wisdom does not come", type, since );
                    const Able want = n->choices ? n->choice[level % n->choices] : Able{};
                    worldRose( n->choices ? level % n->choices : -1 );
                    check( !n->choices || h.can( want.what ) == want.level, "it is learnt", want.what, want.level );
                }
                check( !worldRise() && ables( h ) == ABLE, "at the top", type, ables( h ) );
                full += ables( h ) == ABLE;
            }
        printf( "18 classes to level %d, 30 times each; offered", MOST_LEVELS );
        for ( const long n : offered )
            printf( " %ld", n );
        printf( "\n" );
        me() = kept;
    }

    /* what the skills do on the map */
    void effects()
    {
        const Hero kept = me();
        Hero & h = me();
        h.id = 145; /* a master of nothing */
        memset( h.able, 0, sizeof h.able );
        h.skill[3] = 10;
        check( worldManaMost( h ) == 100 && worldLearnt( h, 1000 ) == 1000, "without skills" );
        h.able[0] = { INTELLIGENCE, 3 };
        h.able[1] = { LEARNING, 2 };
        check( worldManaMost( h ) == 200 && worldLearnt( h, 1000 ) == 1100, "intelligence, learning", worldManaMost( h ), worldLearnt( h, 1000 ) );
        int sum[RESOURCES], more[RESOURCES];
        worldIncome( sum );
        h.able[2] = { ESTATES, 3 };
        worldIncome( more );
        check( more[GOLD] - sum[GOLD] == 500, "estates", more[GOLD] - sum[GOLD] );
        worldEndTurn();
        const int day = h.most;
        h.able[3] = { LOGISTICS, 3 };
        h.able[4] = { MYSTICISM, 3 };
        h.mana = 10;
        worldEndTurn();
        check( h.most == day * 13 / 10 && h.points == h.most, "logistics", day, h.most );
        check( h.mana == 14 || h.mana == 200, "mysticism", h.mana );
        me() = kept;
        for ( int l = 1; l < MOST_LEVELS; ++l )
            check( worldExperience( l + 1 ) > worldExperience( l ), "the table", l, worldExperience( l ) );
        check( worldExperience( 12 ) == 20600 && worldExperience( 16 ) == 40567, "the table's numbers", worldExperience( 12 ), worldExperience( 16 ) );
    }

    /* what a place says, in the game's window: every way out of it */
    void window( const Archives & a, const Ask & q, const int number )
    {
        static uint8_t map0[sizeof out];
        touchAll();
        show();
        memcpy( map0, out, sizeof out );
        const size_t memory = wordless();
        const int picks = q.options - q.refusal;
        for ( int way = 0; way < std::max( picks, 0 ) + 1; ++way ) {
            if ( !askOpen( a, q ) )
                return check( false, lastError ? lastError : "no window", number );
            touchAll();
            same( "the question" );
            int option = -1;
            askKey( '\r' );
            check( askDone( option ) == ( picks < 2 ), "Enter before the choice", number, picks );
            if ( picks > 1 ) {
                for ( int i = 0; i <= std::min( way, picks - 1 ); ++i )
                    askKey( way && i == way ? 'r' : i ? 'r' : 'l' );
                same( "a picture is chosen" );
                if ( !way )
                    save( ( "ask" + std::to_string( number ) ).c_str() );
                askKey( way == picks ? 27 : '\r' );
                check( askDone( option ) == ( way < picks || q.refusal ), "the answer", number, way );
                check( option == ( way < picks ? way : q.refusal ? picks : 0 ), "which one", option, way );
            }
            else if ( !way )
                save( ( "ask" + std::to_string( number ) ).c_str() );
            askClose();
            check( wordless() == memory, "the window's memory", number, int( memoryNow - memory ) );
        }
        if ( picks > 1 && askOpen( a, q ) ) { /* the mouse finds each picture and the tick */
            touchAll();
            int option = -1;
            for ( int y = 100; y < 560 && !askDone( option ); y += 6 )
                for ( int x = 150; x < 650 && !askDone( option ); x += 12 ) {
                    askMouse( x, y, true, true );
                    askMouse( x, y, false, false );
                }
            same( "after the clicks" );
            check( askDone( option ) && option == picks - 1, "by the mouse", number, option );
            askClose();
        }
        touchAll();
        show();
        check( !memcmp( map0, out, sizeof out ), "the map after the question", number );
    }

    /* the hero is put before each place where one learns, twice */
    void places( const Archives & a )
    {
        hearAll( a.pictures );
        int seen[256] = {}, asked = 0;
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind & k = m.kind[t.kind];
            const int id = k.id;
            if ( t.z == NOWHERE || ( id != 4 && id != 23 && id != 32 && id != 41 && id != 47 && id != 51 && id != 61 && id != 100 && id != 101 && id != 102 && id != 106 && id != 107 && id != 113 ) )
                continue;
            int x = -1, y = -1;
            for ( int row = 0; row < 6; ++row )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[row] >> c & 1 )
                        x = t.x - c, y = t.y - row;
            for ( int time = 0; time < 2 && x >= 0 && y >= 0 && y + 1 < m.size; ++time ) {
                const Hero kept = me();
                me().x = static_cast<uint8_t>( x );
                me().y = static_cast<uint8_t>( y + 1 );
                me().z = t.z;
                me().points = me().most = 3000;
                me().steps = me().at = 0;
                const_cast<World &>( world() ).have[GOLD] = 5000;
                const_cast<World &>( world() ).have[GEMS] = 50;
                worldSleep( false );
                worldLookAround();
                const Hero was = me();
                const int gold = world().have[GOLD];
                worldClick( x, y, t.z );
                if ( me().steps != 1 ) { /* something is in the way */
                    me() = kept;
                    break;
                }
                worldGo();
                for ( int s = 0; s < 40 && me().walking; ++s )
                    worldStep( 50 );
                static Ask q;
                if ( worldBattle() || !worldAsks( a.pictures, q ) ) { /* guarded */
                    me() = kept;
                    break;
                }
                check( !q.title[0] && strlen( q.text ) > 30 && wellSaid( q.text ) && strlen( q.text ) + 1 < sizeof q.text, "what it says", id, time );
                if ( !seen[id] )
                    printf( "  %d: %s: %.90s... [%s|%s|%s]\n", id, q.title, q.text, q.options > 0 ? q.option[0] : "", q.options > 1 ? q.option[1] : "", q.options > 2 ? q.option[2] : "" );
                if ( seen[id] < 2 )
                    window( a, q, id * 10 + seen[id] );
                ++seen[id];
                asked += q.options != 0;
                worldAnswer( q.options && id == 101 ? time | roll( 2 ) : 0 );
                hearAll( a.pictures );
                const Hero & h = me();
                int primary = 0;
                for ( int s = 0; s < 4; ++s )
                    primary += h.skill[s] - was.skill[s];
                const int learnt = ables( h ) - ables( was ), more = h.experience - was.experience, paid = gold - world().have[GOLD];
                const bool first = time == 0;
                switch ( id ) {
                case 4:
                    check( primary == ( first ? 2 : 0 ), "the arena", time, primary );
                    break;
                case 23:
                case 32:
                case 51:
                case 61:
                    check( primary == first, "one more", id, primary );
                    break;
                case 41:
                    check( primary == ( first && was.level + 2 * was.can( DIPLOMACY ) >= 10 ? 8 : 0 ), "the library", was.level, primary );
                    break;
                case 47:
                case 107:
                    check( primary == first && paid == ( first ? 1000 : 0 ), "a school", primary, paid );
                    break;
                case 106:
                    check( q.options ? h.machines != was.machines && paid > 0 && q.refusal : h.machines == was.machines && !paid, "the factory", h.machines, paid );
                    break;
                case 100:
                    check( more == ( first ? worldLearnt( was, 1000 ) : 0 ), "a stone", time, more );
                    break;
                case 101:
                    check( t.z == NOWHERE && ( paid < 0 ) != ( more > 0 ), "a chest", paid, more );
                    break;
                case 102:
                    check( first ? more == worldExperience( was.level + 1 ) - worldExperience( was.level ) : !more, "the tree", time, more );
                    break;
                default:
                    check( learnt == ( first && t.amount && !was.can( t.amount - 1 ) && ables( was ) < ABLE ), "the witch", learnt, t.amount );
                }
                while ( const Rise * const n = worldRise() )
                    worldRose( n->choices ? 0 : -1 );
                if ( t.z == NOWHERE )
                    break;
            }
            if ( ables( me() ) > 5 )
                memset( me().able, 0, sizeof me().able );
        }
        printf( "places visited:" );
        for ( int i = 0; i < 256; ++i )
            if ( seen[i] )
                printf( " %d:%d", i, seen[i] );
        printf( "; %d questions\n", asked );
    }

    /* the stacks on the hero's screen: chosen, moved, divided in their own window; how they stand in a battle */
    void armies( const Archives & a )
    {
        while ( heroShown() != world().now )
            heroNext( 1 );
        Hero & h = me();
        const auto click = [&]( const int x, const int y ) {
            heroMouse( x, y, false, false );
            heroMouse( x, y, true, true );
            heroMouse( x, y, false, false );
        };
        const auto stack = [&]( const int i ) { click( 64 + 15 + 66 * i + 20, 7 + 485 + 20 ); };
        const auto set = [&]( const std::initializer_list<Force> l ) {
            for ( Force & f : h.army )
                f = { NOBODY, 0 };
            std::copy( l.begin(), l.end(), h.army );
            touchAll();
        };
        const auto is = [&]( const int i, const int who, const int many ) { return h.army[i].who == who && ( who == NOBODY || h.army[i].many == many ); };
        heroNext( 0 ); /* nothing is chosen, */
        splitWanted(); /* nothing is asked */
        Troop troop;
        static Tip tip;
        troopWanted( troop, tip );
        set( { { 0, 41 }, { 7, 9 }, { 0, 5 } } );
        stack( 0 );
        show();
        save( "stack" );
        stack( 4 );
        check( is( 0, NOBODY, 0 ) && is( 4, 0, 41 ), "a stack goes to an empty cell" );
        stack( 4 ), stack( 1 );
        check( is( 1, 0, 41 ) && is( 4, 7, 9 ), "two stacks change places" );
        stack( 1 ), stack( 2 );
        check( is( 1, NOBODY, 0 ) && is( 2, 0, 46 ), "two stacks of a kind are one" );
        check( !splitWanted(), "nobody wants to divide" );
        const auto order = [&]( const int i ) { click( 64 + ( i < 2 ? 500 : 560 ), 7 + ( i & 1 ? 530 : 495 ) ); };
        order( 3 ); /* nothing is chosen: it does nothing */
        stack( 2 ), order( 3 );
        same( "the hero's screen, a stack to be divided" );
        stack( 6 );
        check( splitWanted() && splitOpen( a ), "the window", 0, 0 );
        show();
        save( "split0" );
        const auto at = [&]( const int x, const int y, const bool down, const bool held ) { splitMouse( 251 + x, 131 + y, down, held ); };
        for ( const char c : { '1', '7', 'r', 'r', 'l' } )
            splitKey( c );
        same( "the window of a divided stack" );
        at( 270, 200, true, true ), at( 270, 200, false, false );
        for ( int i = 0; i < 300; ++i ) {
            at( roll( 300 ), 190 + roll( 24 ), roll( 2 ), roll( 2 ) );
            if ( i % 20 == 0 )
                same( "the window of a divided stack" );
        }
        at( 0, 0, false, false );
        at( 100, 200, true, true ), at( 400, 200, false, true );
        at( 400, 200, false, false );
        show();
        save( "split" );
        check( is( 2, 0, 46 ) && !splitDone(), "nothing before the tick" );
        for ( const char c : { '\b', '\b', '1', '8' } )
            splitKey( c );
        at( 40, 270, true, true ), at( 40, 270, false, false );
        check( splitDone() && is( 2, 0, 28 ) && is( 6, 0, 18 ), "18 of 46", h.army[2].many, h.army[6].many );
        splitClose();
        same( "the hero's screen after the window" );
        stack( 2 ), order( 3 ), stack( 6 );
        check( splitWanted() && splitOpen( a ), "the window for two stacks" );
        splitKey( 27 );
        check( splitDone() && is( 2, 0, 28 ) && is( 6, 0, 18 ), "he thinks better of it" );
        splitClose();
        /* the same stack twice: the window about it, with its buttons */
        const auto drill = [&]( const int i, const TipDo what, const char * picture ) {
            stack( i ), stack( i );
            check( troopWanted( troop, tip ) && tip.stays, "a stack is asked about", i );
            check( !troopWanted( troop, tip ), "once" );
            if ( !tipOpen( a, tip, GAME_W / 2, GAME_H / 2 ) )
                return check( false, lastError );
            show();
            if ( picture )
                save( picture );
            const int x = ( GAME_W - 298 ) / 2 + ( what == TIP_OKAY ? 240 : what == TIP_DISMISS ? 40 : 95 ), y = ( GAME_H - 311 ) / 2 + 250;
            check( tipMouse( x, y, false, false ) == TIP_NOTHING && tipMouse( x, y, true, true ) == TIP_NOTHING, "it waits for the button" );
            same( "a stack's window, held" );
            const bool may = tipMay( what );
            check( tipMouse( x, y, false, false ) == ( may ? what : TIP_NOTHING ), "the button", what, may );
            same( "a stack's window" );
            tipClose();
            if ( may && what != TIP_OKAY ) {
                static Ask said;
                troopQuestion( troop, what == TIP_BETTER, said );
                bad += asks( a, out, "troop", said, true, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
                if ( said.refusal )
                    troopDo( troop, what == TIP_BETTER );
            }
            same( "the hero's screen after a stack's window" );
        };
        World & w = const_cast<World &>( world() );
        const int id = h.id;
        int had[RESOURCES];
        for ( int r = 0; r < RESOURCES; ++r )
            had[r] = w.have[r];
        const auto have = [&]( const int gold ) {
            for ( int r = 0; r < RESOURCES; ++r )
                w.have[r] = r == GOLD ? gold : 20;
        };
        h.id = 148;
        set( { { 18, 20 }, { 2, 10 }, { 5, 1 } } );
        have( 100000 );
        int sum[RESOURCES];
        check( worldBetterHere( h.army[0], world().now, -1, sum ) == SHARPSHOOTER && worldBetterHere( h.army[2], world().now, -1, sum ) == NOBODY, "whom Gelu teaches" );
        check( worldBetterHere( h.army[0], -1, -1, sum ) == NOBODY, "nobody else teaches them" );
        worldBetterHere( h.army[0], world().now, -1, sum );
        drill( 0, TIP_BETTER, "troop" );
        check( is( 0, SHARPSHOOTER, 20 ) && w.have[GOLD] == 100000 - sum[GOLD] && sum[GOLD] == 20 * ( worldCreature( SHARPSHOOTER ).cost[GOLD] - worldCreature( 18 ).cost[GOLD] ), "they are sharpshooters", sum[GOLD], w.have[GOLD] );
        have( 100 );
        drill( 1, TIP_BETTER, "troop1" );
        check( is( 1, 2, 10 ) && w.have[GOLD] == 100, "he is too poor" );
        drill( 1, TIP_OKAY, nullptr );
        drill( 0, TIP_DISMISS, nullptr );
        drill( 1, TIP_DISMISS, nullptr );
        check( is( 0, NOBODY, 0 ) && is( 1, NOBODY, 0 ) && is( 2, 5, 1 ), "they are dismissed" );
        drill( 2, TIP_DISMISS, nullptr );
        check( is( 2, 5, 1 ), "the last one stays" );
        h.id = 147;
        set( { { 34, 3 } } );
        check( worldBetterHere( h.army[0], world().now, -1, sum ) == 136, "whom Dracon teaches" );
        h.id = static_cast<uint8_t>( id );
        for ( int t = 0; t < worldTowns(); ++t ) { /* in a town: those whose better dwelling stands there */
            Town & o = const_cast<Town &>( worldTown( t ) );
            const uint64_t has = o.has;
            const Force f = { TOWNS[o.type].creature[4][0], 7 }, better = { TOWNS[o.type].creature[4][1], 7 };
            o.has &= ~( 1ull << ( DWELLING_UP + 4 ) );
            check( worldBetterHere( f, -1, t, sum ) == NOBODY, "without the dwelling", t );
            o.has |= 1ull << ( DWELLING_UP + 4 );
            check( worldBetterHere( f, -1, t, sum ) == better.who && worldBetterHere( better, -1, t, sum ) == NOBODY, "with it", t );
            o.has = has;
        }
        for ( int r = 0; r < RESOURCES; ++r )
            w.have[r] = had[r];
        h.able[7] = { TACTICS, 2 };
        for ( int i = 0; i < 8; ++i ) {
            order( i % 3 == 0 ? 1 : i % 3 == 1 ? 2 : 0 );
            const FightSide s = fightSide( h );
            check( s.tight == ( i % 3 != 2 ) && ( s.can[TACTICS] == 0 ) == ( h.plain != 0 ), "the orders", i );
            same( "the hero's screen, the orders" );
        }
        show();
        save( "orders" );
        set( { { 0, 10 }, { 0, 10 }, { 2, 10 }, { 7, 3 } } );
        for ( const bool tight : { false, true } ) {
            worldForm( world().now, tight, false );
            static Fight f;
            FightSide s = fightSide( h );
            memcpy( s.army, h.army, sizeof h.army );
            f.begin( s, s, 2, 0, 5 );
            static const uint8_t rows[2][4] = { { 0, 4, 6, 10 }, { 2, 4, 6, 8 } };
            int n[2] = {};
            for ( int i = 0; i < f.count; ++i )
                if ( f.f[i].who < CREATURES )
                    check( f.f[i].at / HEX_COLS == rows[tight][n[f.f[i].side]++], "where they stand", i, f.f[i].at );
        }
        worldForm( world().now, false, false );
        h.able[7] = {};
        touchAll();
    }

    void screens( const Archives & a )
    {
        Hero & h = me();
        h.x = static_cast<uint8_t>( map().size / 2 );
        viewHero();
        static const Able some[ABLE] = { { WISDOM, 1 }, { EARTH_MAGIC, 3 }, { LOGISTICS, 2 }, { SCOUTING, 1 }, { BALLISTICS, 2 }, { INTELLIGENCE, 1 }, { LEADERSHIP, 3 }, {} };
        memcpy( h.able, some, sizeof some );
        h.machines = 7;
        h.book = true;
        touchAll();
        show();
        static uint8_t map0[sizeof out];
        memcpy( map0, out, sizeof out );
        const std::vector<Hero> all( world().list, world().list + world().heroes );
        size_t memory = wordless();
        memoryPeak = 0;
        if ( !heroOpen( a, world().now ) )
            return check( false, lastError );
        touchAll();
        same( "the hero's screen" );
        save( "hero" );
        int said = 0;
        for ( int i = 0; i < 1500; ++i ) {
            const int x = roll( GAME_W ), y = roll( GAME_H );
            heroMouse( x, y, false, false );
            if ( i % 3 == 0 )
                heroMouse( x, y, true, true );
            if ( i % 9 == 0 )
                same( "the hero's screen, a button held" );
            heroMouse( roll( 2 ) ? x : 0, y, false, false );
            static Ask what;
            if ( heroSays( what ) )
                ++said, bad += asks( a, out, "hero", what, true, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
            if ( i % 9 == 1 )
                same( "the hero's screen" );
            if ( i % 200 == 199 )
                heroNext( 1 );
        }
        armies( a );
        heroDismissed();
        heroClose();
        std::copy( all.begin(), all.end(), const_cast<Hero *>( world().list ) );
        touchAll();
        show();
        check( !memcmp( map0, out, sizeof out ) && wordless() == memory, "the map after the hero's screen", int( memoryNow - memory ) );
        printf( "the hero's screen: %d things told, %zu KB at most\n", said, memoryPeak / 1024 );

        for ( int turn = 0; turn < 3; ++turn ) {
            h.level = static_cast<uint8_t>( 4 + turn );
            h.experience = worldExperience( h.level + 1 );
            for ( Able & k : h.able )
                k = turn == 2 ? Able{ static_cast<uint8_t>( &k - h.able ), 3 } : turn ? Able{ static_cast<uint8_t>( &k - h.able ), static_cast<uint8_t>( &k == h.able ? 2 : 3 ) } : k;
            const Rise * const n = worldRise();
            check( n && n->choices == 2 - turn, "the choices of a full hero", n ? n->choices : -1, turn );
            memory = wordless();
            if ( !n || !levelOpen( a, *n ) )
                return check( false, lastError ? lastError : "no level" );
            touchAll();
            same( "the new level" );
            bad += hold( a, out, "level", 12, [&]( const int x, const int y, h3::Tip & t ) { return levelTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
            int choice;
            levelKey( '\r' );
            check( levelDone( choice ) == ( turn > 0 ), "Enter before the choice", turn );
            if ( !turn ) {
                levelMouse( 207 + 297 + 20, 65 + 413 + 10, true, true );
                levelMouse( 207 + 297 + 20, 65 + 413 + 10, false, false );
                check( !levelDone( choice ), "Okay before the choice" );
                levelMouse( 207 + 192 + 75, 65 + 340, true, true );
                same( "the right one" );
                save( "level" );
                levelKey( 'l' );
                same( "the left one" );
                levelMouse( 207 + 297 + 20, 65 + 413 + 10, true, true );
                same( "Okay held" );
                levelMouse( 207 + 297 + 20, 65 + 413 + 10, false, false );
                check( levelDone( choice ) && choice == 0, "Okay", choice );
            }
            else
                save( turn == 1 ? "level1" : "level0" );
            levelClose();
            worldRose( choice );
            check( wordless() == memory && !worldRise(), "after the level", int( memoryNow - memory ) );
            touchAll();
            show();
        }
        const int heroes = world().heroes, now = world().now;
        const bool went = worldDismiss( now );
        check( world().heroes == heroes - went, "dismissed" );
        touchAll();
        show();
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3levels DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !screenLoad( a, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    for ( int i = 0; i < world().heroes; ++i ) {
        const Hero & h = world().list[i];
        printf( "%s, %s, level %u, %d experience:", h.name, h.rank, h.level, h.experience );
        for ( const Able & k : h.able )
            if ( char s[40]; k.level )
                worldAbility( k.what, k.level, s, sizeof s ), printf( " %s", s );
        printf( "\n" );
    }
    classes();
    effects();
    places( a );
    screens( a );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
