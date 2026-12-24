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

#include "../src/core/paint.h"
#include "../src/core/scenario.h"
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
    const size_t before = memoryNow;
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
    bad += hold( a, out, "choose", 60, [&]( const int x, const int y, h3::Tip & t ) { return h3::scenarioTip( x, y, t, a ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
    printf( "clicked about: %d choices, begun %d times\n", changes, begun );
    h3::scenarioClose();
    h3::cacheSize( 0 );
    if ( memoryNow != before )
        printf( "WRONG: %zu bytes of memory became %zu\n", before, memoryNow ), ++bad;
    printf( "%d wrong\n", bad );
    return bad;
}
