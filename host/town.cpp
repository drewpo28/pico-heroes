/*
 * pico-heroes3 - the towns on the PC: h3town DATA-DIR MAP OUT-DIR. Goes into each kind of town on the map,
 * saves its screens, clicks about at random and checks that the kept picture is the one drawn anew,
 * and that the adventure screen is as before afterwards.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/core/panel.h"
#include "../src/core/town.h"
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
        const char *title, *text;
        h.z = NOWHERE;
        touchAll();
        townSmith();
        if ( worldVisitor( t ) < 0 && ( !townSays( title, text ) || strncmp( text, "Only", 4 ) ) )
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
        const int64_t before = memoryNow;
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
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3town DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    h3::Archives a;
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures )
         || !h3::screenLoad( a, h3::ADVENTURE, argv[2], true ) || !h3::cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", h3::lastError ), 1;
    int bad = rates();
    bool done[h3::TOWN_TYPES] = {};
    h3::present( out, band, h3::SCALED, 0, 0, strip, nullptr, 0 );
    save( "map" );
    for ( int i = 0; i < h3::worldTowns(); ++i ) {
        const h3::Town & t = h3::worldTown( i );
        if ( done[t.type] )
            continue;
        done[t.type] = true;
        h3::touchAll();
        show();
        static uint8_t map[sizeof out];
        memcpy( map, out, sizeof out );
        const size_t memory = memoryNow;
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
            const char *title, *text;
            if ( !h3::townSays( title, text ) )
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
            const char *title, *text;
            said += h3::townSays( title, text );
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
        if ( memoryNow != memory )
            printf( "  WRONG: %zu bytes of memory became %zu\n", memory, memoryNow ), ++bad;
        show();
    }
    h3::present( out, band, h3::SCALED, 0, 0, strip, nullptr, 0 );
    save( "map-after" );
    h3::screenDrop();
    printf( "%d wrong\n", bad );
    return bad;
}
