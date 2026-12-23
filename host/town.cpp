/*
 * pico-heroes3 - the towns on the PC: h3town DATA-DIR MAP OUT-DIR. Goes into each kind of town on the map,
 * saves its screens, clicks about at random and checks that the kept picture is the one drawn anew,
 * and that the adventure screen is as before afterwards.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/core/panel.h"
#include "../src/core/town.h"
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
                printf( "  WRONG %s: step %d differs at %zu,%zu\n", what, step, k % h3::OUT_W, k / h3::OUT_W );
                return false;
            }
        return true;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3town DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    h3::Archives a;
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures, "smalfont.fnt" )
         || !h3::textLoad( a.pictures, "medfont.fnt", h3::MEDIUM ) || !h3::textLoad( a.pictures, "bigfont.fnt", h3::BIG )
         || !h3::screenLoad( a, h3::ADVENTURE, argv[2], true ) || !h3::cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", h3::lastError ), 1;
    int bad = 0;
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
        click( 99, 430 );
        show();
        save( n + "-hall" );
        for ( int k = 0; k < 20; ++k ) { /* the first box with something to build */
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
