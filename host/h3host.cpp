/*
 * pico-heroes3 - the screens on the PC: pictures to look at, and what the swap file and the
 * cache cost. h3host DATA-DIR MAP OUT-DIR
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <string>
#include <vector>

#include "../src/core/scene.h"
#include "platform.h"

namespace
{
    uint8_t out[h3::OUT_W * h3::OUT_H], band[h3::GAME_W * h3::BAND_H];

    void save( const std::string & name, const uint8_t * px, const int w, const int h )
    {
        FILE * f = fopen( name.c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", w, h );
        for ( int i = 0; i < w * h; ++i )
            fwrite( h3::palette[px[i]], 1, 3, f );
        fclose( f );
    }

    /* a scroll over the map with a cache of this size; the card's cost from HoMM2's figures: 0.9 ms + 3.8 MB/s */
    void scroll( const uint32_t cache, const int speed )
    {
        if ( !h3::cacheSize( cache ) ) {
            printf( "  %4u KB: %s\n", cache / 1024, h3::lastError );
            return;
        }
        h3::viewSet( 0, 0, 0 );
        h3::stats = {};
        h3::present( out, band, h3::WINDOW, 0, 0, nullptr );
        const uint32_t first = h3::stats.pageBytes, firstPages = h3::stats.pages;
        h3::stats = {};
        double worst = 0, sum = 0;
        int frames = 0, dir = 1, slow = 0;
        const int side = h3::map().size * 32;
        for ( int y = 0; y + 546 <= side && frames < 4000; ) {
            const uint32_t p = h3::stats.pages, n = h3::stats.pageBytes;
            const int before = h3::viewX();
            h3::viewMove( dir * speed, 0 );
            if ( h3::viewX() == before ) {
                dir = -dir;
                y += speed;
                h3::viewMove( 0, speed * 8 );
                y = h3::viewY() + 546 >= side ? side : h3::viewY();
            }
            h3::screenStep( 40 );
            h3::present( out, band, h3::WINDOW, 0, 0, nullptr );
            const double ms = ( h3::stats.pages - p ) * 0.9 + ( h3::stats.pageBytes - n ) / 3800.0;
            worst = ms > worst ? ms : worst;
            sum += ms;
            slow += ms > 40;
            ++frames;
        }
        printf( "  %4u KB, %2d px a frame: first picture %u frames %u KB; then a frame reads %.1f sprites, %.1f KB = %.1f ms, worst %.0f ms, %d of %d over 40 ms\n",
                cache / 1024, speed, firstPages, first / 1024, double( h3::stats.pages ) / frames, h3::stats.pageBytes / 1024.0 / frames, sum / frames,
                worst, slow, frames );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3host DATA-DIR MAP OUT-DIR\n" ), 1;
    const std::string to = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    h3::Archives a;
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( to + "/swap.bin" ).c_str() ) || !h3::textLoad( a.pictures, "smalfont.fnt" ) )
        return printf( "%s\n", h3::lastError ), 1;
    printf( "archives open: %zu KB\n", memoryNow / 1024 );
    int bad = 0;
    for ( int s = 0; s < h3::SCREENS; ++s ) {
        h3::cacheSize( 64 );
        h3::stats = {};
        memoryPeak = 0;
        if ( !h3::screenLoad( a, static_cast<h3::Screen>( s ), argv[2], true ) ) {
            printf( "%s: %s\n", h3::screenNames[s], h3::lastError );
            ++bad;
            continue;
        }
        printf( "%s: %d sprites, swap %u KB (LOD read %u KB, unpacked %u KB), tables %u KB, memory %zu KB (while loading %zu), palette %.1f dB\n",
                h3::screenNames[s], h3::spriteCount(), h3::swapUsed() / 1024, h3::stats.readBytes / 1024, h3::stats.inflatedBytes / 1024,
                h3::spriteTables() / 1024, memoryNow / 1024, memoryPeak / 1024, h3::palettePsnr() );
        h3::stats = {};
        if ( !h3::cacheSize( 2 * 1024 * 1024 ) )
            printf( "  %s\n", h3::lastError );
        h3::screenStep( 1300 );
        std::vector<uint8_t> whole( h3::GAME_W * h3::GAME_H );
        h3::screenDraw( { whole.data(), h3::GAME_W, 0, 0, h3::GAME_W, h3::GAME_H } );
        const std::string name = to + "/" + std::to_string( s );
        save( name + "-800x600.ppm", whole.data(), h3::GAME_W, h3::GAME_H );
        h3::present( out, band, h3::WINDOW, 80, 60, nullptr );
        save( name + "-window.ppm", out, h3::OUT_W, h3::OUT_H );
        h3::present( out, band, h3::SCALED, 0, 0, nullptr );
        save( name + "-scaled.ppm", out, h3::OUT_W, h3::OUT_H );
        if ( s == h3::ADVENTURE )
            for ( const uint32_t kb : { 4096, 3072, 2048, 1024, 512 } )
                for ( const int speed : { 8, 32 } )
                    scroll( kb * 1024, speed );
        else {
            for ( const uint32_t kb : { 3072, 2048, 1024 } ) {
                h3::cacheSize( kb * 1024 );
                h3::stats = {};
                for ( int i = 0; i < 1000; ++i ) {
                    h3::screenStep( 40 );
                    h3::present( out, band, h3::WINDOW, 80, 60, nullptr );
                }
                printf( "  %4u KB: %u sprites read in 1000 frames, %u KB\n", kb, h3::stats.pages, h3::stats.pageBytes / 1024 );
            }
        }
    }
    h3::screenDrop();
    return bad;
}
