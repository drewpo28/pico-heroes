/*
 * pico-heroes3 - saved games on the PC: h3save DATA-DIR MAPS-DIR MAP OUT-DIR (MAP: the file's name). A game is played by
 * chance and saved; loaded, it has to look the same, and to go on the same as the one that was not interrupted. Spoiled files
 * are refused. The lists of games and the menu are opened over the map.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/options.h"
#include "../src/heroes3/core/paint.h"
#include "../src/heroes3/core/prefs.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scenario.h"
#include "../src/heroes3/core/scene.h"
#include "fight.h"
#include "platform.h"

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
    void check( const bool good, const char * what, const long a = 0, const long b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%ld, %ld) %s\n", what, a, b, lastError ? lastError : "" );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        show();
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
        check( !memcmp( before, out, sizeof out ), what );
    }

    std::vector<uint8_t> file;
    MapHead head;
    std::vector<uint8_t> keep()
    {
        file.clear();
        check( worldSave( head, 0x5B975E80, []( const void * p, const uint32_t n ) {
                   file.insert( file.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        return file;
    }

    /* everything a person may do on the map; till nothing waits */
    void play( const Archives & a, const int steps )
    {
        static Ask q;
        for ( int i = 0; i < steps || !worldCalm(); ++i ) {
            if ( i > steps + 5000 )
                return check( false, "it never gets calm" );
            const World & w = world();
            if ( !fightWaiting() && !worldAsks( a.pictures, q ) ) {
                if ( const Rise * const n = worldRise() )
                    worldRose( n->choices ? roll( n->choices ) : -1 );
                worldEntered();
                static Stall stall;
                worldStall( stall );
                worldMet();
            }
            else
                worldAnswer( q.options ? roll( q.options ) : 0 ), q.options = 0;
            if ( i < steps && !w.hero().walking && worldCalm() ) {
                const int what = roll( 30 );
                if ( w.hero().points < 200 || !what )
                    worldEndTurn();
                else if ( what == 1 && worldTowns() )
                    worldBuild( roll( worldTowns() ), roll( BUILDINGS ) );
                else if ( what == 2 && worldTowns() )
                    worldHire( roll( worldTowns() ), roll( OFFERS ) );
                else if ( what == 3 && worldTowns() )
                    worldSwap( roll( worldTowns() ) );
                else if ( what == 4 )
                    worldDeal( roll( RESOURCES ), roll( RESOURCES ), 1 );
                else if ( w.now < MOST_HEROES ) {
                    if ( w.heroes > 1 && !roll( 4 ) )
                        worldSelect( roll( w.heroes ) );
                    worldClick( w.hero().x + roll( 19 ) - 9, w.hero().y + roll( 19 ) - 9, w.hero().z );
                    worldGo();
                }
            }
            worldStep( 70 );
        }
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 5 )
        return printf( "h3save DATA-DIR MAPS-DIR MAP OUT-DIR\n" ), 1;
    where = argv[4];
    const std::string map = std::string( argv[2] ) + "/" + argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !paint::skinLoad( &a.pictures, "", &a.sprites ) || !mapHead( map.c_str(), head ) )
        return printf( "%s\n", lastError ), 1;
    snprintf( head.file, sizeof head.file, "%s", argv[3] );
    const auto load = [&]( const std::vector<uint8_t> * from ) {
        cacheSize( 0 );
        sceneSaved( from ? from->data() : nullptr, from ? static_cast<uint32_t>( from->size() ) : 0 );
        const bool ok = screenLoad( a, ADVENTURE, map.c_str(), true );
        sceneSaved( nullptr, 0 );
        if ( ok )
            cacheGive( 2048 * 1024 );
        return ok;
    };
    worldDifficulty( 1 );
    Seats seats;
    if ( !mapSeats( map.c_str(), seats ) )
        return printf( "%s\n", lastError ), 1;
    const Setup usual = setupUsual( seats, 1, nullptr );
    if ( setupPersons( usual ) )
        worldSetup( &usual );
    if ( !load( nullptr ) )
        return printf( "%s\n", lastError ), 1;
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    static uint8_t picture[sizeof out], colours[256][3];
    std::vector<uint8_t> first;
    for ( int time = 0; time < 5; ++time ) {
        play( a, 200 + time * 400 );
        first = keep();
        const uint32_t from = r;
        for ( int i = 0; i < 60; ++i ) /* the heroes' sprites, and what the eyes of the magi show passes */
            screenStep( 1500 );
        viewHero();
        touchAll();
        show();
        memcpy( picture, out, sizeof out );
        memcpy( colours, palette, sizeof colours );
        if ( !time )
            save( "played" );
        play( a, 600 );
        const std::vector<uint8_t> on = keep();
        worldDifficulty( 4 );
        check( load( &first ), "it is loaded", time );
        check( keep() == first, "saved again it is the same", time );
        viewHero();
        touchAll();
        show();
        /* the palette is made anew of what is on the map now, so the colours are a little others; what moves (ice on the water, a mill) is in another moment */
        long off = 0, far = 0;
        for ( size_t i = 0; i < sizeof out; ++i ) {
            int d = 0;
            for ( int k = 0; k < 3; ++k )
                d += abs( palette[out[i]][k] - colours[picture[i]][k] );
            off += d;
            far += d > 90;
        }
        if ( !time )
            save( "loaded" );
        if ( far > 100000 ) {
            save( "other" );
            memcpy( out, picture, sizeof out );
            memcpy( palette, colours, sizeof colours );
            save( "before" );
        }
        check( off < 40l * static_cast<long>( sizeof out ) && far < 20000, "it looks the same", off / static_cast<long>( sizeof out ), far );
        r = from;
        play( a, 600 );
        const std::vector<uint8_t> again = keep();
        check( again == on, "it goes on the same", time );
        for ( size_t i = 0, piece = 0; i < std::min( on.size(), again.size() ); ++i ) { /* which piece of it is another */
            if ( i + 4 < on.size() && !memcmp( &on[i], &again[i], 4 ) && isupper( on[i] ) && isupper( on[i + 1] ) && isupper( on[i + 2] ) && isupper( on[i + 3] ) )
                piece = i;
            if ( again[i] != on[i] ) {
                printf( "%.4s and %zu: %d, not %d\n", reinterpret_cast<const char *>( &on[piece] ), i - piece, again[i], on[i] );
                break;
            }
        }
    }
    printf( "%zu KB; day %d, %d heroes\n", first.size() / 1024, world().day, world().heroes );
    /* spoiled ones */
    for ( int i = 0; i < 60; ++i ) {
        std::vector<uint8_t> x = first;
        if ( i % 3 )
            x[roll( static_cast<int>( x.size() ) )] ^= static_cast<uint8_t>( 1 << roll( 8 ) );
        else
            x.resize( static_cast<size_t>( roll( static_cast<int>( x.size() ) ) ) );
        const std::vector<uint8_t> was = keep();
        check( !worldLoad( x.data(), static_cast<uint32_t>( x.size() ) ) && lastError && keep() == was, "a spoiled one", i );
    }
    lastError = nullptr;
    /* the menu and the lists, over the map */
    touchAll();
    show();
    memcpy( picture, out, sizeof out );
    const auto back = [&]( const char * what, const size_t memory ) {
        touchAll();
        show();
        check( !memcmp( picture, out, sizeof out ) && wordless() == memory, what, static_cast<long>( memoryNow ) - static_cast<long>( memory ) );
    };
    size_t memory = wordless();
    memoryPeak = 0;
    prefs.hdmiThere = true;
    if ( optionsOpen( a, "Month 1, Week 1, Day 1" ) ) {
        touchAll();
        same( "the menu" );
        save( "options" );
        int seen = 0;
        for ( int y = 100; y < 540; y += 5 )
            for ( int x = 160; x < 640; x += 9 ) {
                optionsMouse( x, y, true, true );
                same( "a button held" );
                optionsMouse( x, y, false, false );
                const int d = optionsDone();
                seen |= d < 0 ? 0 : 1 << d;
            }
        for ( int i = 0; i < 60; ++i ) {
            optionsKey( roll( 3 ) - 1, roll( 3 ) - 1, false );
            same( "the keys" );
        }
        prefs = {};
        check( seen == ( 1 << OPTIONS ) - 1, "every button", seen );
        optionsClose();
    }
    else
        check( false, std::string( "no menu: " ).append( lastError ? lastError : "" ).c_str() );
    back( "the map after the menu", memory );
    for ( const bool digs : { true, false } ) { /* what else there is on the map */
        const bool replays = !digs;
        if ( !moreOpen( a, digs, replays ) ) {
            check( false, "no other menu" );
            break;
        }
        touchAll();
        same( "the other menu" );
        save( digs ? "more" : "more0" );
        int seen = 0;
        for ( int y = 90; y < 510; y += 5 )
            for ( int x = 240; x < 560; x += 9 ) {
                moreMouse( x, y, true, true );
                same( "its button held" );
                moreMouse( x, y, false, false );
                const int d = moreDone();
                seen |= d < 0 ? 0 : 1 << d;
            }
        check( seen == ( ( ( 1 << MORES ) - 1 ) & ~( replays ? 0 : 1 << MORE_REPLAY ) & ~( digs ? 0 : 1 << MORE_DIG ) ), "each button that works", seen );
        moreEnd();
        check( moreDone() == MORE_BACK, "back from it" );
        moreClose();
        back( "the map after the other menu", memory );
    }
    static SavedGame games[40];
    SaveHead h;
    memcpy( &h, first.data(), sizeof h );
    for ( int i = 0; i < 40; ++i ) {
        games[i].head = h;
        games[i].head.when -= static_cast<uint32_t>( i * 7919 );
        games[i].head.day = i * 5;
        snprintf( games[i].name, sizeof games[i].name, i ? "Game %d" : "Autosave", i );
    }
    paint::countSkin();
    for ( const int count : { 40, 0 } ) {
        SavedGame now = games[3];
        if ( !count )
            snprintf( now.name, sizeof now.name, "New one" );
        if ( !saveOpen( a, argv[2], games, count, now ) ) {
            check( false, "no list" );
            continue;
        }
        touchAll();
        same( "the list to save" );
        check( scenarioChosen() == ( count ? 3 : -1 ) && !strcmp( scenarioName(), now.name ), "the name offered", scenarioChosen() );
        save( count ? "save" : "save0" );
        while ( scenarioName()[0] )
            scenarioType( 8 );
        for ( const char * c = "Game 12"; *c; ++c ) {
            scenarioType( *c );
            same( "a letter" );
        }
        check( scenarioChosen() == ( count ? 12 : -1 ), "a name that is there", scenarioChosen() );
        for ( int i = 0; i < 300; ++i ) {
            if ( roll( 3 ) )
                scenarioMouse( roll( 800 ), roll( 600 ), roll( 2 ), roll( 2 ), roll( 3 ) - 1 );
            else
                roll( 2 ) ? scenarioMove( roll( 9 ) - 4 ) : scenarioType( roll( 3 ) ? static_cast<char>( 'a' + roll( 26 ) ) : static_cast<char>( 8 ) );
            scenarioStep( 50 );
            same( "the list to save, clicked about" );
        }
        scenarioClose();
        back( "the map after the list", memory );
    }
    for ( const bool planned : { true, false } ) { /* what is being played: only to be read */
        static Setup with;
        with = {};
        if ( planned )
            with = worldCame();
        SavedGame now = games[3];
        now.head.when = 0;
        const std::string file = std::string( argv[2] ) + "/" + now.head.map.file;
        if ( !scenarioInfo( a, argv[2], file.c_str(), now, with ) ) {
            check( false, "no scenario to read of" );
            break;
        }
        touchAll();
        same( "the scenario being played" );
        save( planned ? "info" : "info0" );
        for ( int i = 0; i < 300; ++i ) {
            scenarioMouse( roll( 800 ), roll( 600 ), roll( 2 ), roll( 2 ), roll( 3 ) - 1 );
            if ( !roll( 4 ) )
                scenarioMove( 1 ), scenarioType( 'a' ), scenarioLetter( 'a' ), scenarioHarder( 1 );
            scenarioStep( 50 );
            if ( !( i % 3 ) )
                same( "the scenario being played, clicked about" );
            const ScenarioDo to = scenarioNext();
            check( to == SCENARIO_STAY || to == SCENARIO_BACK, "only back from it", to );
        }
        check( !scenarioReady(), "it cannot be begun" );
        scenarioClose();
        back( "the map after its scenario", memory );
    }
    if ( savesOpen( a, argv[2], games, 40, 0, true ) ) {
        touchAll();
        same( "the list to load" );
        check( scenarioChosen() == 0, "the newest" );
        save( "load" );
        scenarioMove( 5 );
        scenarioCount( 39 );
        same( "one less" );
        scenarioClose();
    }
    else
        check( false, "no list to load" );
    back( "the map after the other list", memory );
    printf( "over the map: %zu KB at most\n%d wrong\n", memoryPeak / 1024, bad );
    return bad != 0;
}
