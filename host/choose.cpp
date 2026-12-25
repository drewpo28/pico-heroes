/*
 * pico-heroes3 - the list of scenarios on the PC: h3choose DATA-DIR MAPS-DIR OUT-DIR. Reads the maps' heads and
 * checks them against the whole maps, saves pictures, clicks about at random and checks that the kept picture
 * is the one drawn anew.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "../src/heroes3/core/paint.h"
#include "../src/heroes3/core/scenario.h"
#include "hold.h"
#include "platform.h"

namespace
{
    uint8_t out[h3::OUT_W * h3::OUT_H], kept[sizeof out], band[h3::GAME_W * h3::BAND_H];
    std::string where;

    void show()
    {
        h3::present( out, band, h3::SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        show();
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", h3::OUT_W, h3::OUT_H );
        for ( const uint8_t p : out )
            fwrite( h3::palette[p], 1, 3, f );
        fclose( f );
    }
    void click( const int x, const int y )
    {
        h3::scenarioMouse( x, y, true, true, 0 );
        h3::scenarioMouse( x, y, false, false, 0 );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3choose DATA-DIR MAPS-DIR OUT-DIR\n" ), 1;
    where = argv[3];
    int bad = 0;
    std::vector<h3::MapHead> heads;
    std::vector<std::string> files;
    for ( const auto & i : std::filesystem::directory_iterator( argv[2] ) )
        if ( i.path().extension() == ".h3m" )
            files.push_back( i.path().string() );
    std::sort( files.begin(), files.end() );
    for ( const std::string & i : files ) {
        h3::MapHead h;
        h3::Map m;
        static char about[8000];
        const bool head = h3::mapHead( i.c_str(), h, about, sizeof about ), whole = m.load( i.c_str() );
        if ( head != whole || ( whole && ( strncmp( h.name, m.name, sizeof h.name - 1 ) || h.size != m.size || h.levels != m.levels || h.humans != m.humans || h.win != m.win
                                           || h.loss != m.loss || !( h.humans & h.players ) || strcmp( about, m.about ? m.about : "" ) ) ) )
            printf( "WRONG head of %s: %s\n", i.c_str(), h3::lastError ), ++bad;
        if ( head )
            heads.push_back( h );
        m.drop();
    }
    printf( "%zu heads of %zu maps, %zu bytes each\n", heads.size(), files.size(), sizeof heads[0] );

    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    h3::Archives a;
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures ) || !h3::paint::skinLoad( &a.pictures, "", &a.sprites ) )
        return printf( "%s\n", h3::lastError ), 1;
    const auto open = [&]( const int chosen ) { return h3::scenarioOpen( a, argv[2], heads.data(), static_cast<int>( heads.size() ), chosen, 1 ); };
    /* the tables of the sprites and of the colours are made once and stay */
    if ( !open( 0 ) )
        return printf( "%s\n", h3::lastError ), 1;
    h3::scenarioClose();
    h3::cacheSize( 0 );
    const size_t before = wordless();
    memoryPeak = memoryNow;
    if ( !open( 40 ) )
        return printf( "%s\n", h3::lastError ), 1;
    printf( "open: %zu KB, %zu at most, palette %.1f dB\n", memoryNow / 1024, memoryPeak / 1024, h3::palettePsnr() );
    if ( h3::scenarioChosen() != 40 )
        printf( "WRONG: %d is chosen, not 40\n", h3::scenarioChosen() ), ++bad;
    save( "choose" );
    click( 280, 65 ); /* the large ones, by their victory */
    click( 320, 100 );
    click( 320, 100 );
    click( 393 + 220, 470 );
    save( "choose-large" );
    click( 370, 65 );
    h3::scenarioLetter( 'M' );
    save( "choose-m" );
    uint32_t r = 1;
    const auto random = [&]( const int m ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
    int begun = 0, changes = 0, last = -1;
    for ( int k = 0; k < 4000 && !bad; ++k ) {
        const int what = random( 10 );
        if ( what < 5 )
            h3::scenarioMouse( random( 800 ), random( 600 ), random( 2 ), random( 2 ), random( 5 ) ? 0 : random( 3 ) - 1 );
        else if ( what < 8 )
            click( random( 3 ) ? 30 + random( 380 ) : random( 800 ), random( 600 ) );
        else if ( what == 8 )
            h3::scenarioMove( random( 41 ) - 20 );
        else
            h3::scenarioLetter( static_cast<char>( 'a' + random( 26 ) ) );
        h3::scenarioStep( random( 200 ) );
        begun += h3::scenarioNext() == h3::SCENARIO_BEGIN;
        changes += last != h3::scenarioChosen();
        last = h3::scenarioChosen();
        show();
        memcpy( kept, out, sizeof out );
        h3::touchAll();
        show();
        if ( memcmp( kept, out, sizeof out ) ) {
            for ( size_t i = 0; i < sizeof out; ++i )
                if ( kept[i] != out[i] ) {
                    printf( "WRONG: step %d (%d) differs at %zu,%zu\n", k, what, i % 640, i / 640 );
                    break;
                }
            ++bad;
        }
    }
    if ( const int left = bad; !left ) { /* the settings, of one person and of several */
        static h3::Setup setup;
        static h3::Wish wish = h3::WISH_USUAL;
        wish.seed = 7;
        int wishes = 0;
        for ( const bool several : { false, true } ) {
            h3::scenarioClose();
            setup = {};
            snprintf( setup.name[0], sizeof setup.name[0], "Player" );
            if ( !h3::scenarioOpen( a, argv[2], heads.data(), static_cast<int>( heads.size() ), 40, 1, &setup, several, &wish ) )
                return printf( "%s\n", h3::lastError ), 1;
            printf( "with the settings: %zu KB, palette %.1f dB\n", memoryNow / 1024, h3::palettePsnr() );
            if ( several ) {
                show();
                h3::scenarioMove( 1 );
                h3::scenarioType( 'A' );
                h3::scenarioType( 'x' );
                h3::scenarioType( 8 );
                save( "names" );
                h3::scenarioMove( 1 );
                h3::scenarioMove( 1 );
                h3::scenarioType( 'B' );
                bad += !h3::scenarioNames();
                click( 218 + 120, 96 + 350 );
                if ( h3::scenarioNames() || strcmp( setup.name[1], "A" ) || strcmp( setup.name[2], "B" ) || setup.name[3][0] )
                    printf( "WRONG names: %s, %s, %s\n", setup.name[0], setup.name[1], setup.name[2] ), ++bad;
            }
            click( 393 + 60, 120 ); /* a random map */
            save( several ? "random-several" : "random" );
            for ( int k = 0; k < 2500 && !bad; ++k ) {
                const int what = random( 12 );
                if ( what < 8 )
                    click( 60 + random( 340 ), 75 + random( 500 ) );
                else if ( what < 10 )
                    h3::scenarioMouse( random( 800 ), random( 600 ), random( 2 ), random( 2 ), 0 );
                else if ( !random( 6 ) )
                    click( 393 + 60, random( 2 ) ? 525 : 95 );
                else
                    click( 393 + 60, 120 );
                if ( k == 40 )
                    save( several ? "random-several-2" : "random-2" );
                h3::scenarioStep( 50 );
                h3::scenarioNext();
                show();
                memcpy( kept, out, sizeof out );
                h3::touchAll();
                show();
                if ( memcmp( kept, out, sizeof out ) )
                    printf( "WRONG: random maps, step %d (%d) differs\n", k, what ), ++bad;
                h3::Wish w;
                if ( !h3::scenarioMade( w ) )
                    continue;
                ++wishes;
                int persons = 0, all = 0;
                for ( int p = 0; p < 8; ++p ) {
                    persons += setup.who[p] != 0;
                    all += setup.town[p] != 0 || setup.hero[p] != 0;
                }
                const auto off = []( const int got, const int wanted ) { return wanted >= 0 && got != wanted; };
                if ( persons != ( several ? 3 : 1 ) || w.players < persons || w.players + w.computers < 2 || w.players + w.computers > 8 || w.teams >= w.players || ( w.computers && w.computerTeams >= w.computers ) || w.water < 0
                     || w.strength < 0 || off( w.players, wish.players ) || off( w.computers, wish.computers ) || off( w.water, wish.water ) || off( w.strength, wish.strength ) || off( w.size, wish.size ) )
                    printf( "WRONG: a random map with %d persons for %d and %d (%d, %d asked), teams %d, %d\n", persons, w.players, w.computers, wish.players, wish.computers, w.teams, w.computerTeams ), ++bad;
            }
            wish = h3::WISH_USUAL;
            wish.seed = 7;
            click( 393 + 60, 95 );
            const int chosen = h3::scenarioChosen();
            click( 393 + 60, 120 );
            bad += hold( a, out, several ? "random-s" : "random", 60, [&]( const int x, const int y, h3::Tip & t ) { return h3::scenarioTip( x, y, t, a ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
            click( 393 + 60, 525 );
            save( several ? "random-seats-several" : "random-seats" );
            click( 393 + 60, 120 );
            click( 3 + 170, 435 );
            click( 3 + 360, 98 );
            click( 3 + 240, 98 );
            click( 3 + 170, 170 );
            save( several ? "random-several-3" : "random-3" );
            click( 393 + 60, 95 );
            if ( h3::scenarioChosen() != chosen )
                printf( "WRONG: %d was chosen, now %d\n", chosen, h3::scenarioChosen() ), ++bad;
            click( 393 + 60, 525 );
            for ( int k = 0; k < 9; ++k ) { /* a town, a hero of it, a bonus for the first two */
                click( 57 + 168 + 5, 128 + 10 + 50 * ( k & 1 ) );
                click( 57 + ( k > 5 ? 320 : 244 ) + 5, 128 + 10 + 50 * ( k & 1 ) );
            }
            save( several ? "settings-several" : "settings" );
            for ( int k = 0; k < 2500 && !bad; ++k ) {
                const int what = random( 12 );
                if ( what < 7 )
                    click( 10 + random( 390 ), 120 + random( 460 ) );
                else if ( what < 10 )
                    h3::scenarioMouse( random( 800 ), random( 600 ), random( 2 ), random( 2 ), 0 );
                else if ( what == 10 && !random( 8 ) )
                    h3::scenarioMove( random( 41 ) - 20 );
                else if ( !random( 8 ) )
                    click( 393 + 60, random( 2 ) ? 525 : 95 );
                h3::scenarioStep( 50 );
                h3::scenarioNext();
                show();
                memcpy( kept, out, sizeof out );
                h3::touchAll();
                show();
                if ( memcmp( kept, out, sizeof out ) )
                    for ( size_t i = 0; i < sizeof out; ++i )
                        if ( kept[i] != out[i] ) {
                            printf( "WRONG: settings, step %d (%d) differs at %zu,%zu\n", k, what, i % 640, i / 640 ), ++bad;
                            break;
                        }
            }
            click( 393 + 60, 95 ); /* it may be at the random maps, and there are none */
            click( 393 + 60, 525 );
            save( several ? "settings-several-2" : "settings-2" );
            const h3::MapHead & h = heads[h3::scenarioChosen()];
            int persons = 0;
            for ( int p = 0; p < 8; ++p )
                if ( setup.who[p] ) {
                    ++persons;
                    if ( !( h.humans >> p & 1 ) )
                        printf( "WRONG: a person plays %d of %s\n", p, h.name ), ++bad;
                }
            if ( persons != ( several ? 3 : 1 ) )
                printf( "WRONG: %d persons on %s\n", persons, h.name ), ++bad;
            bad += hold( a, out, several ? "settings-s" : "settings", 60, [&]( const int x, const int y, h3::Tip & t ) { return h3::scenarioTip( x, y, t, a ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
        }
        printf( "%d random maps looked at\n", wishes );
        h3::scenarioClose();
        open( 40 );
    }
    bad += hold( a, out, "choose", 60, [&]( const int x, const int y, h3::Tip & t ) { return h3::scenarioTip( x, y, t, a ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
    printf( "clicked about: %d choices, begun %d times\n", changes, begun );
    h3::scenarioClose();
    h3::cacheSize( 0 );
    if ( wordless() != before )
        printf( "WRONG: %zu bytes of memory became %zu\n", before, memoryNow ), ++bad;
    printf( "%d wrong\n", bad );
    return bad;
}
