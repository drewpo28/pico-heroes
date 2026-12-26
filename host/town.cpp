/*
 * pico-heroes - the towns on the PC: h3town DATA-DIR MAP OUT-DIR. Goes into each kind of town on the map,
 * saves its screens, clicks about at random and checks that the kept picture is the one drawn anew,
 * and that the adventure screen is as before afterwards.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/heroes3/core/doll.h"
#include "../src/heroes3/core/gate.h"
#include "../src/heroes3/core/hero.h"
#include "../src/heroes3/core/meet.h"
#include "../src/heroes3/core/panel.h"
#include "../src/heroes3/core/stall.h"
#include "../src/heroes3/core/town.h"
#include "hold.h"
#include "platform.h"

namespace
{
    uint8_t out[h3::OUT_W * h3::OUT_H], before[sizeof out], band[h3::GAME_W * h3::BAND_H];
    std::string where;

    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", h3::OUT_W, h3::OUT_H );
        for ( const uint8_t p : out )
            fwrite( h3::palette[p], 1, 3, f );
        fclose( f );
    }
    void strip( const h3::Band & b )
    {
        static const h3::Figure f[] = { { "FPS", "125", 80 }, { "Processor", "45%", 126 }, { "Picture", "12%", 110 }, { "Memory", "5.9 MB", 126 },
                                        { "Card", "120 KB", 118 }, { "", "12:34", 80 } };
        h3::stripDraw( b, h3::sceneBar(), f, 6 );
    }
    void show()
    {
        h3::present( out, band, h3::SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void click( const int x, const int y )
    {
        h3::townMouse( x, y, false, false, 0 );
        h3::townMouse( x, y, true, true, 0 );
        h3::townMouse( x, y, false, false, 0 );
    }
    bool same( const char * what, const int step )
    {
        show();
        memcpy( before, out, sizeof out );
        h3::touchAll();
        show();
        for ( size_t k = 0; k < sizeof out; ++k )
            if ( out[k] != before[k] ) {
                save( "wrong-anew" );
                std::swap( out, before );
                save( "wrong-was" );
                std::swap( out, before );
                size_t n = 0, x1 = 0, y1 = 0;
                for ( size_t m = k; m < sizeof out; ++m )
                    if ( out[m] != before[m] )
                        ++n, x1 = std::max( x1, m % h3::OUT_W ), y1 = m / h3::OUT_W;
                printf( "  WRONG %s: step %d differs at %zu,%zu, %zu pixels up to %zu,%zu\n", what, step, k % h3::OUT_W, k / h3::OUT_W, n, x1, y1 );
                return false;
            }
        return true;
    }
}

namespace
{
    /* the original's table: heroes.thelazy.net, Marketplace */
    int rates()
    {
        using namespace h3;
        static const struct
        {
            uint8_t give, want;
            uint16_t many[10]; /* gives, and for gold gets; with 1..9 markets and more */
        } table[] = { { GOLD, WOOD, { 2500, 1667, 1250, 1000, 833, 714, 625, 556, 500, 500 } },
                      { GOLD, GEMS, { 5000, 3333, 2500, 2000, 1667, 1429, 1250, 1111, 1000, 1000 } },
                      { WOOD, GOLD, { 25, 37, 50, 62, 75, 88, 100, 112, 125, 125 } },
                      { SULFUR, GOLD, { 50, 75, 100, 125, 150, 175, 200, 225, 250, 250 } },
                      { ORE, WOOD, { 10, 7, 5, 4, 3, 3, 3, 2, 2, 2 } },
                      { WOOD, MERCURY, { 20, 13, 10, 8, 7, 6, 5, 4, 4, 4 } },
                      { CRYSTAL, ORE, { 5, 3, 3, 2, 2, 1, 1, 1, 1, 1 } },
                      { GEMS, SULFUR, { 10, 7, 5, 4, 3, 3, 3, 2, 2, 2 } } };
        int bad = 0;
        for ( const auto & t : table )
            for ( int n = 1; n <= 10; ++n ) {
                int gives, gets;
                if ( !marketRate( n, t.give, t.want, gives, gets ) || ( t.want == GOLD ? gets : gives ) != t.many[n - 1] || ( t.want == GOLD ? gives : gets ) != 1 )
                    printf( "WRONG rate: %d for %d with %d markets: %d for %d\n", t.give, t.want, n, gives, gets ), ++bad;
            }
        return bad;
    }

    /* a hero stands in the gate and buys what the smith makes, once */
    int smith( const int town, const std::string & n )
    {
        using namespace h3;
        Town & t = const_cast<Town &>( worldTown( town ) );
        if ( !world().heroes )
            return printf( "  no hero\n" ), 0;
        const Town was = t;
        t.has |= 1ull << BLACKSMITH;
        t.owner = world().player;
        World & w = const_cast<World &>( world() );
        Hero & h = w.list[0];
        const Hero kept = h;
        int bad = 0;
        static Ask said;
        h.z = NOWHERE;
        touchAll();
        townSmith();
        if ( worldVisitor( t ) < 0 && ( !townSays( said ) || !said.text[0] ) )
            printf( "  WRONG: the smith works for nobody\n" ), ++bad;
        h.x = t.x;
        h.y = t.y;
        h.z = t.z;
        const int who = worldVisitor( t ), made = worldSmith( t, BLACKSMITH );
        if ( who < 0 || made <= CATAPULT || made >= FIGHTING )
            return printf( "  WRONG: visitor %d, machine %d\n", who, made ), 1;
        w.list[who].machines = 0;
        const int cost = worldCreature( made ).cost[GOLD];
        w.have[GOLD] = cost;
        for ( int time = 0; time < 2; ++time ) {
            townSmith();
            bad += !same( "smith", time );
            for ( int k = 0; k < 12; ++k ) {
                townStep( 90 );
                bad += !same( "smith's machine", k );
            }
            save( n + "-smith" + std::to_string( time ) );
            click( 235 + 42 + 30, 90 + 312 + 15 );
            bad += !same( "smith, bought", time );
            if ( w.list[who].machines != machineBit( made ) || w.have[GOLD] )
                printf( "  WRONG: machines %d, gold %d of %d\n", w.list[who].machines, w.have[GOLD], cost ), ++bad;
            townBack();
            townNext();
        }
        printf( "  smith: %s for %d\n", worldCreature( made ).name, cost );
        w.have[GOLD] = 20000;
        h = kept;
        t = was;
        touchAll();
        return bad;
    }

    /* the market is built if it can be, then each resource is traded for each */
    int market( const h3::Archives &, const int town, const std::string & n )
    {
        using namespace h3;
        const Town & t = worldTown( town );
        const int64_t before = wordless();
        for ( int day = 0; day < 60 && !( t.has >> MARKETPLACE & 1 ); ++day ) {
            worldEndTurn();
            worldBuild( town, MARKETPLACE );
        }
        touchAll();
        if ( !( t.has >> MARKETPLACE & 1 ) )
            return printf( "  no market\n" ), 0;
        townBack(); /* the hall or a window */
        townBack();
        townNext();
        int bad = 0, deals = 0;
        townMarket();
        bad += !same( "market", -1 );
        save( n + "-market" );
        const auto cell = []( const int side, const int r ) {
            const int at = r == GOLD ? 7 : r;
            click( 100 + ( side ? 327 : 39 ) + at % 3 * 83 + 30, 3 + 181 + at / 3 * 79 + 30 );
        };
        for ( int k = 0; k < 49; ++k ) {
            const int give = k / 7, want = k % 7;
            int was[RESOURCES], gives, gets;
            memcpy( was, world().have, sizeof was );
            const bool can = marketRate( worldMarkets(), give, want, gives, gets );
            cell( 0, give );
            cell( 1, want );
            const int most = can ? was[give] / gives : 0;
            townMouse( 0, 0, false, false, 1 ); /* the wheel: one */
            bad += !same( "market", k );
            const bool all = k == 13 || k == 20; /* for gold */
            if ( all )
                click( 100 + 228 + 30, 3 + 520 + 15 ); /* all */
            bad += !same( "market", k );
            if ( most > 0 && all )
                save( n + "-deal" );
            click( 100 + 306 + 30, 3 + 520 + 15 );
            bad += !same( "market", k );
            const int times = most ? all ? most : 1 : 0;
            deals += times > 0;
            for ( int r = 0; r < RESOURCES; ++r )
                if ( world().have[r] != was[r] - ( times && r == give ? times * gives : 0 ) + ( times && r == want ? times * gets : 0 ) || world().have[r] < 0 )
                    printf( "  WRONG deal %d for %d: resource %d was %d, is %d\n", give, want, r, was[r], world().have[r] ), ++bad;
        }
        while ( world().have[WOOD] < 5 && worldDeal( GOLD, WOOD, 1 ) ) /* for the next town's */
            ;
        touchAll();
        save( n + "-dealt" );
        townBack();
        bad += !same( "market closed", 0 );
        bad += smith( town, n );
        printf( "  market: %d deals of 42, %d markets; memory %+lld KB\n", deals, worldMarkets(), ( (long long)memoryNow - before ) / 1024 );
        return bad;
    }

    /* the special buildings, all of them, with a hero at the gate: each is clicked in the picture, the windows over the town
     * are clicked about, nothing is had for nothing, and all is as before afterwards */
    int yards( const h3::Archives & a, const int town, const std::string & n, const bool lent = false )
    {
        using namespace h3;
        World & w = const_cast<World &>( world() );
        Town & t = const_cast<Town &>( worldTown( town ) );
        if ( !w.heroes )
            return printf( "  no hero\n" ), 0;
        static uint32_t seed = 5;
        const auto roll = [&]( const int m ) { return int( ( seed = seed * 1664525 + 1013904223 ) >> 8 ) % m; };
        const Town was = t;
        const Hero kept = w.list[0];
        const int chosen = w.now;
        int bad = 0;
        const auto check = [&]( const bool ok, const char * what, const int x = 0, const int y = 0 ) {
            if ( !ok )
                printf( "  WRONG %s: %s (%d, %d)\n", n.c_str(), what, x, y ), ++bad;
            return ok;
        };
        static Ask said;
        t.owner = w.player;
        for ( int id = 0; id < BUILDINGS; ++id ) /* all but the boat, the lower dwellings stay beside the upper ones */
            if ( char name[64], about[8]; worldBuilding( t, id, name, sizeof name, about, sizeof about ), name[0] && id != SHIP && id != GRAIL )
                t.has |= 1ull << id;
        Hero & h = w.list[0];
        for ( int i = 0; i < w.heroes; ++i ) /* nobody else at the gate */
            if ( i && w.list[i].x == t.x && w.list[i].y == t.y && w.list[i].z == t.z )
                return t = was, printf( "  the gate is taken\n" ), 0;
        h.x = t.x, h.y = t.y, h.z = t.z;
        h.stables = false;
        h.boat = 0;
        h.mana = 1;
        const Hero before = h;
        for ( int i = 0; i < ARMY; ++i )
            h.army[i] = { static_cast<uint16_t>( i == 1 ? 27 : roll( 8 ) * 14 + i * 2 ), static_cast<uint16_t>( 1 + roll( 30 ) ) };
        for ( int i = 0; i < 6; ++i )
            artGive( h, static_cast<uint16_t>( 10 + roll( 100 ) ) );
        t.drained = 0;
        townClose();
        if ( !townOpen( a, town ) )
            return check( false, lastError ), bad;
        /* what they give at once, and only once */
        std::string gave;
        for ( int time = 0; time < 2; ++time ) {
            townStep( 130 );
            const bool says = townSays( said );
            if ( !time && says )
                gave = said.text;
            check( !time || !says, "they give once" );
        }
        const auto sum = [&] { return h.skill[0] + h.skill[1] + h.skill[2] + h.skill[3]; };
        static const char * const GIFT[TOWN_TYPES] = { "able", "", "able", "able", "", "able", "able", "able", "" };
        if ( GIFT[t.type][0] && !lent ) /* a lent town may have given it as another */
            check( !gave.empty(), "they give something" );
        printf( "  gives: %s | skills %+d, experience %+d, mana %d, moves %+d\n", gave.c_str(), sum() - before.skill[0] - before.skill[1] - before.skill[2] - before.skill[3],
                h.experience - before.experience, h.mana, h.points - before.points );
        for ( int time = 0; time < 2; ++time ) { /* a new level over the town, then one without a choice */
            h.experience = worldExperience( h.level + 1 );
            const Able able[2] = { h.able[0], h.able[1] };
            if ( time )
                for ( Able & k : h.able )
                    k = { static_cast<uint8_t>( &k - h.able ), 3 };
            const Rise * const rise = worldRise();
            touchAll();
            show();
            static uint8_t street[sizeof out];
            memcpy( street, out, sizeof out );
            const size_t memory = wordless();
            const uint32_t cache = cacheSize();
            if ( !check( rise && levelOpen( a, *rise ), "a new level", h.level, time ) ) {
                worldRose( 0 );
                break;
            }
            bad += !same( "a new level over the town", time );
            if ( !time )
                save( n + "-level" );
            bad += hold( a, out, n + "-level", 9, [&]( const int x, const int y, h3::Tip & t ) { return levelTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
            levelKey( 'r' );
            bad += !same( "the other one", time );
            levelKey( '\r' );
            int choice;
            check( levelDone( choice ), "it is done", choice );
            levelClose();
            check( wordless() - cacheSize() <= memory - cache && cacheSize() + 512 * 1024 >= cache, "the memory after a level", int( memoryNow - memory ), int( cacheSize() - cache ) );
            show();
            check( !memcmp( street, out, sizeof out ), "the town after a level", time );
            worldRose( choice );
            check( !worldRise(), "one level", h.level );
            if ( time )
                h.able[0] = able[0], h.able[1] = able[1];
        }
        h.level = before.level;
        h.experience = before.experience;
        for ( int & r : w.have )
            r = 50000;
        if ( t.type == 5 ) {
            int many;
            for ( int i = 0; i < map().things; ++i ) /* a dwelling outside is his */
                if ( map().kind[map().thing[i].kind].id == 17 && worldDwelling( i, 0, many ) < CREATURES ) {
                    const_cast<Thing &>( map().thing[i] ).owner = w.player;
                    break;
                }
            worldEndTurn(); /* it is counted then */
            touchAll();
            for ( t.callers = 9, t.caller = 0; t.caller < CREATURES && worldDwelling( t.thing, 0, many ) == NOBODY; )
                ++t.caller;
            printf( "  through the portal: %d\n", t.caller );
        }
        const bool portal = t.type != 5 || t.caller < CREATURES;
        int windows = 0;
        uint32_t opened = 0;
        std::string told;
        touchAll();
        same( "all built", 0 );
        save( n + "-all" );
        for ( int y = 4; y < 372; y += 9 )
            for ( int x = 4; x < 800; x += 9 ) {
                click( x, y );
                Stall s;
                const int go = townNext();
                if ( go == -4 && told.find( "[gate]" ) == std::string::npos )
                    told += " [gate]";
                if ( !worldStall( s ) ) {
                    if ( townSays( said ) && told.find( said.text ) == std::string::npos )
                        told += std::string( " " ) + said.text + ";", bad += asks( a, out, n, said, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
                    townBack();
                    townNext();
                    continue;
                }
                if ( opened >> s.building & 1 ) {
                    worldYardClose();
                    continue;
                }
                opened |= 1u << s.building;
                ++windows;
                check( s.town == town && s.name[0], "the window knows its town", s.town, s.building );
                touchAll();
                show();
                static uint8_t street[sizeof out];
                memcpy( street, out, sizeof out );
                const size_t memory = wordless();
                const uint32_t cache = cacheSize();
                const std::string file = n + "-yard" + std::to_string( s.building );
                int had = 0, art = 0;
                const auto soldiers = [&] { int k = 0; for ( const Force & f : h.army ) k += f.who == NOBODY ? 0 : f.many; return k; };
                const auto arts = [&] { int k = h.packed; for ( const uint16_t c : h.worn ) k += c && !( c & ART_LOCK ); return k; };
                had = soldiers();
                art = arts();
                memoryPeak = 0;
                if ( !stallOpen( a, s ) ) {
                    check( false, lastError ? lastError : "no window", s.building );
                    worldYardClose();
                    continue;
                }
                touchAll();
                bad += !same( "a window over the town", s.building );
                save( file );
                bad += hold( a, out, file, 40, [&]( const int x, const int y, h3::Tip & t ) { return stallTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
                int again = 0;
                if ( s.kind == STALL_UNIVERSITY ) { /* a lesson by the keys: Esc thinks better of it, Enter pays */
                    const Able keeps[ABLE] = { h.able[0], h.able[1], h.able[2], h.able[3], h.able[4], h.able[5], h.able[6], h.able[7] };
                    for ( Able & k : h.able )
                        k = {};
                    for ( const char k : { char( 27 ), '\r' } ) {
                        const int gold = w.have[GOLD];
                        stallMouse( 242, 362, false, false, 0 ), stallMouse( 242, 362, true, true, 0 ), stallMouse( 242, 362, false, false, 0 );
                        stallKey( k );
                        check( !stallDone() && w.have[GOLD] == gold - ( k == 27 ? 0 : 2000 ) && ( h.able[0].level == 1 ) == ( k != 27 ), "a lesson by the keys", k, w.have[GOLD] - gold );
                    }
                    stallKey( 27 );
                    check( stallDone(), "the question closes with the deal" );
                    for ( int i = 0; i < ABLE; ++i )
                        h.able[i] = keeps[i];
                }
                if ( s.kind == STALL_BONES ) { /* all of them, then the deal */
                    const auto push = [&]( const int x, const int y ) { stallMouse( x, y, false, false, 0 ), stallMouse( x, y, true, true, 0 ), stallMouse( x, y, false, false, 0 ); };
                    push( 100 + 170, 57 + 430 );
                    bad += !same( "all go to the transformer", 0 );
                    save( file + "all" );
                    push( 100 + 295, 57 + 430 );
                    bad += !same( "they are transformed", 0 );
                    save( file + "done" );
                }
                for ( int i = 0; i < 500 && bad < 9; ++i ) {
                    const int gold = w.have[GOLD], cx = 100 + roll( 600 ), cy = roll( 600 );
                    stallMouse( cx, cy, false, false, 0 );
                    stallMouse( cx, cy, true, true, 0 );
                    if ( !( i % 9 ) )
                        bad += !same( "held in a window over the town", s.building );
                    stallMouse( cx, cy, false, false, roll( 9 ) ? 0 : 1 );
                    if ( !( i % 9 ) )
                        bad += !same( "clicked in a window over the town", s.building );
                    if ( i == 20 || i == 120 )
                        save( file + ( i == 20 ? "b" : "c" ) );
                    if ( stallSays( said ) )
                        bad += asks( a, out, n + "-stall", said, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
                    if ( dollSays( said ) && said.refusal )
                        dollAnswer( roll( 2 ) ), touchAll();
                    for ( const int r : w.have )
                        check( r >= 0, "nothing below zero", r );
                    if ( s.kind == STALL_BLACK && arts() > art )
                        check( w.have[GOLD] <= gold, "nothing for nothing" );
                    if ( stallDone() ) {
                        stallClose();
                        check( worldYardOpen( town, s.building ) && worldStall( s ), "it opens again" );
                        if ( !stallOpen( a, s ) )
                            return check( false, lastError ), bad;
                        ++again;
                    }
                }
                stallClose();
                check( w.now == chosen, "the chosen hero stays", w.now, chosen );
                check( wordless() - cacheSize() <= memory - cache, "the window's memory", int( memoryNow - memory ) / 1024 );
                if ( s.kind == STALL_BONES ) {
                    check( soldiers() == had, "as many skeletons", soldiers(), had );
                    int bones = 0;
                    for ( const Force & f : h.army )
                        bones += f.who == 56 || f.who == 68 || f.who == NOBODY || worldBones( f.who ) == f.who;
                    check( bones == ARMY && h.army[1].who == 68, "skeletons and dragons", h.army[1].who );
                }
                printf( "  %s: kind %d, soldiers %d to %d, artifacts %d to %d, opened again %d, peak %zu KB\n", s.name, s.kind, had, soldiers(), art, arts(), again, memoryPeak / 1024 );
                show();
                if ( s.kind != STALL_DWELLING && memcmp( street, out, sizeof out ) ) { /* the strip below has the hero's army: only above */
                    check( !memcmp( street, out, OUT_W * 290 ), "the town after the window", s.building );
                }
                bad += !same( "the town after a window", s.building );
            }
        printf( "  %d windows; told:%s\n", windows, told.c_str() );
        static const int WINDOWS[TOWN_TYPES] = { 0, 0, 1, 0, 1, 2, 1, 0, 2 };
        check( windows == WINDOWS[t.type] - !portal, "a window for each", windows, WINDOWS[t.type] );
        if ( t.type == 3 ) { /* the castle gate, to another Inferno */
            int to[4], other = -1;
            check( !worldGates( town, to, 4 ) || worldTowns() > 1, "no gate to itself" );
            for ( int i = 0; i < worldTowns() && other < 0; ++i )
                if ( i != town )
                    other = i;
            if ( other >= 0 ) {
                Town & o = const_cast<Town &>( worldTown( other ) );
                const Town keeps = o;
                o.type = 3;
                o.owner = w.player;
                o.has = t.has;
                if ( worldVisitor( o ) < 0 ) {
                    check( worldGates( town, to, 4 ) >= 1 && std::find( to, to + 4, other ) != to + 4, "the other gate is there" );
                    bool asked = false;
                    for ( int y = 4; y < 372 && !asked; y += 9 )
                        for ( int x = 4; x < 800 && !asked; x += 9 ) {
                            click( x, y );
                            asked = townNext() == -4;
                            townSays( said );
                            townBack();
                            townNext();
                        }
                    check( asked, "the gate is asked for by a click" );
                    townClose();
                    touchAll();
                    show();
                    if ( check( gateOpen( a, town ), "the gates' window" ) ) {
                        bad += !same( "the gates", 0 );
                        save( n + "-gates" );
                        gateClose();
                        bad += !same( "after the gates", 0 );
                    }
                    check( worldGate( town, other ) && worldVisitor( o ) == 0 && h.x == o.x && h.y == o.y, "through the gate", h.x, h.y );
                    check( worldEntered() == other, "and into the town" );
                    if ( !townOpen( a, town ) )
                        return check( false, lastError ), bad;
                }
                o = keeps;
            }
        }
        w.list[0] = kept;
        t = was;
        worldSelect( chosen );
        w.now = chosen;
        townClose();
        touchAll();
        if ( !townOpen( a, town ) )
            check( false, lastError );
        return bad;
    }

    /* the second click on a hero's portrait: his screen over the town, or the two meet; one is dismissed there, and the chosen
     * one of the map stays so. All is as before afterwards */
    int guests( const h3::Archives & a, const int town, const std::string & n )
    {
        using namespace h3;
        World & w = const_cast<World &>( world() );
        Town & t = const_cast<Town &>( worldTown( town ) );
        if ( !w.heroes )
            return 0;
        static World kept;
        kept = w;
        const Town was = t;
        int bad = 0;
        const auto check = [&]( const bool ok, const char * what, const int x = 0, const int y = 0 ) {
            if ( !ok )
                printf( "  WRONG %s: %s (%d, %d)\n", n.c_str(), what, x, y ), ++bad;
            return ok;
        };
        static uint32_t seed = 7;
        const auto roll = [&]( const int m ) { return int( ( seed = seed * 1664525 + 1013904223 ) >> 8 ) % m; };
        for ( int round = 0; round < 3; ++round ) { /* at the gate, in the garrison, both */
            w = kept;
            t.owner = w.player;
            for ( int i = 0; i < w.heroes; ++i ) /* nobody here but those */
                if ( w.list[i].town == town || ( w.list[i].x == t.x && w.list[i].y == t.y && w.list[i].z == t.z ) )
                    w.list[i].town = NOWHERE, w.list[i].x = 0, w.list[i].y = 0, w.list[i].z = 0;
            while ( w.heroes < 3 ) {
                w.list[w.heroes] = w.list[0];
                snprintf( w.list[w.heroes].name, sizeof w.list[0].name, "Number %d", w.heroes );
                w.list[w.heroes].x = w.heroes, w.list[w.heroes].y = 0, w.list[w.heroes].z = 0;
                ++w.heroes;
            }
            const int guest = round == 1 ? -1 : 0, keeper = round ? 1 : -1, chosen = 2;
            for ( const int i : { 0, 1 } ) {
                Hero & h = w.list[i];
                h.steps = h.at = 0;
                h.boat = 0;
                h.army[6] = { static_cast<uint16_t>( 14 * roll( 8 ) ), static_cast<uint16_t>( 1 + roll( 40 ) ) };
                for ( int k = 0; k < 4; ++k )
                    artGive( h, static_cast<uint16_t>( 10 + roll( 100 ) ) );
            }
            if ( guest >= 0 )
                w.list[guest].x = t.x, w.list[guest].y = t.y, w.list[guest].z = t.z, w.list[guest].town = NOWHERE;
            if ( keeper >= 0 )
                w.list[keeper].town = static_cast<decltype( w.list[0].town )>( town ), w.list[keeper].z = NOWHERE;
            w.list[2].town = NOWHERE;
            if ( w.list[2].z == NOWHERE )
                w.list[2].z = 0, w.list[2].x = w.list[2].y = 0;
            w.list[2].steps = w.list[2].at = 0;
            w.now = chosen;
            check( worldVisitor( t ) == guest && worldKeeper( t ) == keeper, "who is here", worldVisitor( t ), worldKeeper( t ) );
            townClose();
            if ( !check( townOpen( a, town ), "the town" ) )
                break;
            townStep( 100 );
            for ( Ask said; townSays( said ); )
                ;
            townNext();
            const std::string name = n + "-guest" + std::to_string( round );
            for ( const int row : { 0, 1 } ) {
                const int who = row ? guest : keeper, other = row ? keeper : guest;
                if ( who < 0 )
                    continue;
                const auto press = [&] {
                    click( 241 + 29, ( row ? 483 : 387 ) + 32 );
                    check( townNext() == -1, "the first click chooses him", row );
                    bad += !same( "he is chosen", row );
                    save( name + "-chosen" + std::to_string( row ) );
                    click( 241 + 29, ( row ? 483 : 387 ) + 32 );
                    const int next = townNext();
                    check( next == TOWN_HERO - who, "the second click", next, who );
                    townMouse( 5, 590, false, false, 0 );
                    bad += !same( "he is let go", row );
                };
                press();
                const bool two = other >= 0;
                const auto open = [&] { return check( two ? meetOpen( a, who, other ) : heroOpen( a, who ), lastError ? lastError : "the window", row ); };
                const auto close = [&] { two ? meetClose() : heroClose(); };
                static uint8_t street[sizeof out], colours[sizeof palette];
                show();
                memcpy( street, out, sizeof out );
                memcpy( colours, palette, sizeof colours );
                const size_t memory = wordless();
                const uint32_t cache = cacheSize();
                memoryPeak = 0;
                if ( !open() )
                    continue;
                bad += !same( "over the town", row );
                save( name + ( two ? "-meet" : "-hero" ) + std::to_string( row ) );
                if ( two )
                    bad += hold( a, out, name, 12, [&]( const int x, const int y, h3::Tip & t ) { return meetTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
                else
                    bad += hold( a, out, name, 12, [&]( const int x, const int y, h3::Tip & t ) { return heroTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
                const uint32_t with = cacheSize();
                close();
                const uint32_t less = cache - cacheSize(); /* near the board's end a step of it may not come back; and the town gives its unseen pictures away */
                check( ( cacheSize() >= cache || less <= 512 * 1024 ) && wordless() - cacheSize() <= memory - cache, "the memory after it", int( memoryNow - memory ), int( cacheSize() - cache ) );
                check( !memcmp( colours, palette, sizeof colours ), "the colours after it", row );
                show();
                check( !memcmp( street, out, sizeof out ), "the town after it", row );
                if ( !open() )
                    continue;
                for ( int k = 0; k < 150; ++k ) { /* stacks and artifacts move about */
                    const int x = roll( 800 ), y = roll( 600 );
                    for ( const bool down : { false, true, false } )
                        two ? meetMouse( x, y, down, down ) : heroMouse( x, y, down, down );
                    static Ask said;
                    if ( !two )
                        heroSays( said ), heroDismissed();
                    if ( k % 15 == 0 )
                        bad += !same( "clicked about over the town", k );
                }
                close();
                townAnew();
                bad += !same( "the town after changes", row );
                check( w.now == chosen, "the chosen hero", w.now );
                printf( "  %s %s: the most %zu KB, cache %u KB\n", row ? "guest" : "keeper", two ? "meets" : "alone", memoryPeak / 1024, with / 1024 );
            }
            { /* he goes from the town, the other stays */
                const int who = guest >= 0 ? guest : keeper, heroes = w.heroes;
                const std::string left = w.list[chosen].name, two = round == 2 ? w.list[keeper].name : "";
                check( worldMayDismiss() && worldDismiss( who ), "he is dismissed", who );
                check( w.heroes == heroes - 1 && w.now == chosen - 1 && left == w.list[w.now].name, "the chosen hero after it", w.now, w.heroes );
                check( worldVisitor( t ) < 0 && ( round == 2 ? worldKeeper( t ) >= 0 && two == w.list[worldKeeper( t )].name : worldKeeper( t ) < 0 ), "who is left" );
                townAnew();
                bad += !same( "the town without him", round );
                save( name + "-gone" );
            }
        }
        townClose();
        w = kept;
        t = was;
        worldSelect( MOST_HEROES ); /* the ground is made for him anew */
        worldSelect( kept.now );
        w.now = kept.now;
        touchAll();
        if ( !townOpen( a, town ) )
            check( false, lastError );
        return bad;
    }

    /* the market's other side: resources for another player */
    int presents( const h3::Archives & a, const int town, const std::string & n )
    {
        using namespace h3;
        Town & t = const_cast<Town &>( worldTown( town ) );
        World & w = const_cast<World &>( world() );
        const int chosen = w.now;
        int bad = 0;
        uint32_t dice = 7;
        const auto roll = [&]( const int k ) { return static_cast<int>( ( dice = dice * 69069 + 1 ) >> 16 ) % k; };
        const auto check = [&]( const bool ok, const char * what, const int x = 0, const int y = 0 ) {
            if ( !ok )
                printf( "  WRONG %s: %s (%d, %d)\n", n.c_str(), what, x, y ), ++bad;
            return ok;
        };
        t.owner = w.player;
        t.has |= 1ull << 14; /* a market */
        if ( !townOpen( a, town ) )
            return check( false, lastError ), bad;
        uint8_t to[8];
        if ( check( worldOthers( to ), "there are others" ) ) {
        const auto push = [&]( const int x, const int y ) { stallMouse( 99 + x, 3 + y, false, false, 0 ), stallMouse( 99 + x, 3 + y, true, true, 0 ), stallMouse( 99 + x, 3 + y, false, false, 0 ); };
        townMarket();
        bad += !same( "the market", 0 );
        save( n + "-shop" );
        click( 100 + 40, 3 + 535 );
        Stall s;
        touchAll();
        show();
        if ( check( worldStall( s ) && s.kind == STALL_GIVE && s.town == town, "the button for gifts" ) && check( stallOpen( a, s ), "its window" ) ) {
            bad += !same( "gifts", 0 );
            save( n + "-give" );
            w.have[GOLD] = 12345;
            const int had = worldGold( to[0] );
            push( 40 + 83 + 30, 183 + 158 + 30 );
            push( 333 + 30, 84 + 30 );
            push( 230 + 60, 489 + 8 );
            bad += !same( "some of it", 0 );
            save( n + "-give2" );
            push( 228 + 20, 520 + 10 );
            bad += !same( "all of it", 0 );
            push( 306 + 20, 520 + 10 );
            bad += !same( "given", 0 );
            save( n + "-give3" );
            check( !w.have[GOLD] && worldGold( to[0] ) == had + 12345, "he has it", w.have[GOLD], worldGold( to[0] ) - had );
            check( !worldGive( GOLD, to[0], 1 ) && !worldGive( WOOD, w.player, 1 ) && !worldGive( WOOD, to[0], -5 ), "what cannot be given" );
            bad += hold( a, out, n + "-give", 40, [&]( const int x, const int y, h3::Tip & t ) { return stallTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
            push( 516 + 20, 485 + 10 );
            bad += !same( "and back to the market", 0 );
            save( n + "-shop2" );
            for ( int i = 0; i < 400 && bad < 9 && !stallDone(); ++i ) {
                int64_t before = 0;
                for ( const int r : w.have )
                    before += r;
                const int x = 20 + roll( 560 ), y = 40 + roll( 520 );
                if ( x < 516 || y < 515 )
                    push( x, y );
                if ( !( i % 7 ) )
                    bad += !same( "clicked about in the market", i );
                for ( const int r : w.have )
                    check( r >= 0, "nothing below zero", r );
                if ( i % 50 == 49 ) {
                    for ( int & r : w.have )
                        r += 5000;
                    touchAll();
                }
            }
            stallClose();
            check( w.now == chosen, "the chosen hero stays", w.now, chosen );
        }
        bad += !same( "the town after the gifts", 0 );
    }
        townClose();
        return bad;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3town DATA-DIR MAP OUT-DIR [gifts]\n" ), 1;
    where = argv[3];
    memoryBoard();
    h3::Archives a;
    const bool gifts = argc > 4; /* anything: only the presents, for they want other players */
    h3::worldRivals( gifts );
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures )
         || !h3::screenLoad( a, h3::ADVENTURE, argv[2], true ) || !h3::cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", h3::lastError ), 1;
    int bad = rates();
    bool done[h3::TOWN_TYPES] = {};
    h3::present( out, band, h3::SCALED, 0, 0, strip, nullptr, 0 );
    save( "map" );
    if ( gifts ) {
        for ( int i = 0; i < h3::worldTowns(); ++i )
            if ( h3::worldTown( i ).owner == h3::world().player && !done[h3::worldTown( i ).type] ) {
                done[h3::worldTown( i ).type] = true;
                bad += presents( a, i, "t" + std::to_string( h3::worldTown( i ).type ) );
            }
        printf( "%d wrong\n", bad );
        return bad != 0;
    }
    for ( int i = 0; i < h3::worldTowns(); ++i ) {
        const h3::Town & t = h3::worldTown( i );
        if ( done[t.type] )
            continue;
        done[t.type] = true;
        h3::touchAll();
        show();
        static uint8_t map[sizeof out];
        memcpy( map, out, sizeof out );
        const size_t memory = wordless();
        h3::stats = {};
        memoryPeak = 0;
        if ( !h3::townOpen( a, i ) ) {
            printf( "town %d: %s\n", i, h3::lastError );
            ++bad;
            continue;
        }
        printf( "%s (%d): memory %zu KB, loading %zu, cache %u KB, swap %u KB (LOD read %u KB), palette %.1f dB, has %llx\n", t.name, t.type, memoryNow / 1024,
                memoryPeak / 1024, h3::cacheSize() / 1024, h3::swapUsed() / 1024, h3::stats.readBytes / 1024, h3::palettePsnr(),
                static_cast<unsigned long long>( t.has ) );
        const std::string n = "t" + std::to_string( t.type );
        h3::stats = {};
        show();
        printf( "  first picture %u sprites %u KB", h3::stats.pages, h3::stats.pageBytes / 1024 );
        h3::stats = {};
        for ( int k = 0; k < 250; ++k ) {
            h3::townStep( 40 );
            show();
        }
        printf( "; 10 s: %u sprites %u KB, %u px a frame\n", h3::stats.pages, h3::stats.pageBytes / 1024, h3::stats.drawnPx / 250 );
        save( n + "-street" );
        static uint8_t plain[sizeof out];
        show();
        memcpy( plain, out, sizeof out );
        for ( int y = 20, lines = 0; y < 370; y += 25 ) /* the line around what the pointer is on */
            for ( int x = 10; x < 800; x += 35 ) {
                h3::townMouse( x, y, false, false, 0 );
                bad += !same( "a building's line", y * 1000 + x );
                if ( lines < 40 && memcmp( plain, out, h3::OUT_W * 290 ) && ++lines % 20 == 1 )
                    save( n + "-line" + std::to_string( lines ) );
            }
        h3::townMouse( 5, 590, false, false, 0 );
        for ( int & r : const_cast<h3::World &>( h3::world() ).have )
            r = 50000;
        click( 99, 430 );
        show();
        save( n + "-hall" );
        for ( int j = 0; j < 20; ++j ) { /* a box with something to build: the smith first, he is new */
            const int k = ( j + 3 ) % 20;
            click( 80 + 194 * ( k % 4 ), 60 + 104 * ( k / 4 ) );
            static h3::Ask said;
            if ( !h3::townSays( said ) )
                break;
        }
        show();
        save( n + "-build" );
        h3::townEnter();
        show();
        save( n + "-built" );
        for ( int ms = 40; ms <= 2200; ms += 40 ) { /* it appears, and a line glows around it */
            h3::townStep( 40 );
            bad += !same( "a new building", ms );
            if ( ms == 240 || ms == 520 || ms == 1000 || ms == 2200 )
                save( n + "-new" + std::to_string( ms ) );
        }
        h3::townBack();
        h3::townBack();
        h3::townNext();
        click( 38, 480 );
        h3::townEnter();
        show();
        save( n + "-hire" );
        h3::townEnter();
        h3::townBack();
        h3::townNext();
        if ( t.has >> h3::FORT & 1 ) {
            click( 140, 430 );
            show();
            save( n + "-yard" );
        }
        bad += market( a, i, n );
        bad += yards( a, i, n );
        bad += guests( a, i, n );
        uint32_t r = 1;
        const auto random = [&]( const int m ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
        int said = 0;
        for ( int k = 0; k < 1500; ++k ) {
            const int what = random( 12 );
            if ( what < 6 )
                h3::townMouse( random( 800 ), random( 600 ), random( 2 ), random( 2 ), random( 3 ) - 1 );
            else if ( what < 9 )
                click( random( 800 ), random( 2 ) ? random( 600 ) : 374 + random( 226 ) );
            else if ( what == 9 )
                random( 4 ) ? h3::townEnter() : h3::townBack();
            h3::townStep( random( 60 ) );
            static h3::Ask tells;
            said += h3::townSays( tells );
            h3::townNext();
            if ( k % 60 == 0 )
                bad += hold( a, out, n, 12, [&]( const int x, const int y, h3::Tip & t ) { return h3::townTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
            if ( random( 200 ) == 0 )
                h3::worldEndTurn(), h3::touchAll(); /* in the game it is done on the map */
            if ( !same( n.c_str(), k ) ) {
                ++bad;
                break;
            }
        }
        printf( "  clicked about: %d messages, has %llx\n", said, static_cast<unsigned long long>( t.has ) );
        save( n + "-after" );
        h3::townClose();
        if ( wordless() != memory )
            printf( "  WRONG: %zu bytes of memory became %zu\n", memory, memoryNow ), ++bad;
        show();
    }
    for ( int type = 0; type < h3::TOWN_TYPES && h3::worldTowns(); ++type ) { /* those the map does not have: only their special buildings */
        h3::Town & t = const_cast<h3::Town &>( h3::worldTown( 0 ) );
        if ( done[type] )
            continue;
        const h3::Town was = t;
        t.type = static_cast<uint8_t>( type );
        if ( !h3::townOpen( a, 0 ) )
            printf( "town of type %d: %s\n", type, h3::lastError ), ++bad;
        else
            bad += yards( a, 0, "t" + std::to_string( type ), true );
        h3::townClose();
        t = was;
    }
    h3::present( out, band, h3::SCALED, 0, 0, strip, nullptr, 0 );
    save( "map-after" );
    h3::screenDrop();
    printf( "%d wrong\n", bad );
    return bad;
}
