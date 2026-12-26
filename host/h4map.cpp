/*
 * pico-heroes - Heroes IV on the PC: reads maps, and draws them.
 *   h4map DATA MAP...                       every map is read to its last byte
 *   h4map DATA MAP -view OUT.ppm X Y W H LEVEL [CACHE KB]    a view at X Y of the map's picture; X -1: its middle
 *   h4map DATA MAP -all OUT.ppm DIVISOR LEVEL                the whole map, made smaller
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../src/heroes4/core/h4.h"
#include "platform.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    double now()
    {
        return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
    void save( const char * name, const std::vector<uint8_t> & rgb, const int w, const int h )
    {
        FILE * const f = fopen( name, "wb" );
        if ( !f )
            return;
        fprintf( f, "P6\n%d %d\n255\n", w, h );
        fwrite( rgb.data(), 1, rgb.size(), f );
        fclose( f );
    }
    void split( const uint16_t p, int * c )
    {
        c[0] = ( p >> 11 ) * 255 / 31;
        c[1] = ( p >> 5 & 63 ) * 255 / 63;
        c[2] = ( p & 31 ) * 255 / 31;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h4map DATA MAP... | MAP -view OUT X Y W H LEVEL [KB] | MAP -all OUT DIVISOR LEVEL\n" ), 2;
    h4::Store store;
    double t = now();
    if ( !store.open( argv[1] ) )
        return printf( "archives: %s\n", h4::lastError ), 1;
    printf( "archives: %u files, list %zu KB, %.0f ms\n", store.count(), memoryNow >> 10, now() - t );
    const size_t before = memoryNow;

    if ( argc < 5 || argv[3][0] != '-' ) {
        int wrong = 0;
        size_t most = 0, mostKept = 0;
        for ( int i = 2; i < argc; ++i ) {
            h4::Map m;
            memoryPeak = memoryNow;
            t = now();
            const char * const slash = strrchr( argv[i], '/' );
            const char * const file = slash ? slash + 1 : argv[i];
            if ( !m.open( argv[i] ) ) {
                printf( "%-44s WRONG: %s\n", file, h4::lastError );
                ++wrong;
                continue;
            }
            uint32_t missing = 0;
            for ( uint32_t k = 0; k < m.models; ++k )
                missing += !store.find( m.model[k] );
            most = std::max( most, memoryPeak - before );
            mostKept = std::max( mostKept, memoryNow - before );
            printf( "%-44s v%d %dx%dx%d, maps %d, %u KB, things %u, pictures %u (%u missing), reaches %u, memory %zu, at most %zu KB, %.0f ms\n", file, m.version, m.size, m.size, m.levels, m.maps, m.unpacked >> 10,
                    m.things, m.models, missing, m.reaches, ( memoryNow - before ) >> 10, ( memoryPeak - before ) >> 10, now() - t );
            m.close();
            if ( memoryNow != before )
                printf( "it keeps memory\n" ), ++wrong;
        }
        printf( "%d maps, %d wrong; memory at most %zu KB, kept %zu KB\n", argc - 2, wrong, most >> 10, mostKept >> 10 );
        return wrong ? 1 : 0;
    }

    h4::Map m;
    if ( !m.open( argv[2] ) )
        return printf( "map: %s\n", h4::lastError ), 1;
    printf( "%s: %dx%d, levels %d\n", m.name, m.size, m.size, m.levels );
    const bool all = !strcmp( argv[3], "-all" );
    const auto number = [&]( const int i, const int other ) { return i < argc ? atoi( argv[i] ) : other; };
    const int w = all ? 640 : number( 7, 800 ), h = all ? 480 : number( 8, 600 ), level = number( all ? 6 : 9, 0 );
    h4::View view;
    if ( !view.open( store, m, number( 10, 3072 ) * 1024 ) )
        return printf( "view: %s\n", h4::lastError ), 1;
    std::vector<uint16_t> px( w * h );
    const h4::Canvas c{ px.data(), w, h };
    if ( !all ) {
        int x = number( 5, -1 ), y = number( 6, -1 );
        if ( x < 0 )
            x = ( m.size * 32 - w ) / 2, y = ( m.size * 16 - h ) / 2;
        for ( int turn = 0; turn < 2; ++turn ) {
            view.loads = view.loadedBytes = view.objects = view.tiles = 0;
            t = now();
            view.draw( c, x, y, level, 0 );
            printf( "%s: %.1f ms, tiles %u, objects %u, loads %u, %u KB, missing %u, memory at most %zu KB\n", turn ? "again" : "first", now() - t, view.tiles, view.objects, view.loads, view.loadedBytes >> 10, view.missing,
                    memoryPeak >> 10 );
        }
        std::vector<uint8_t> rgb( w * h * 3 );
        for ( int i = 0; i < w * h; ++i ) {
            int s[3];
            split( px[i], s );
            for ( int k = 0; k < 3; ++k )
                rgb[i * 3 + k] = static_cast<uint8_t>( s[k] );
        }
        save( argv[4], rgb, w, h );
    }
    else {
        const int by = std::max( 1, number( 5, 4 ) ), W = m.size * 32 / by, H = m.size * 16 / by;
        std::vector<int> sum( W * H * 3 );
        t = now();
        for ( int y = 0; y < m.size * 16; y += h )
            for ( int x = 0; x < m.size * 32; x += w ) {
                view.draw( c, x, y, level, 0 );
                for ( int j = 0; j < h; ++j )
                    for ( int i = 0; i < w; ++i ) {
                        const int a = ( x + i ) / by, b = ( y + j ) / by;
                        if ( a >= W || b >= H )
                            continue;
                        int s[3];
                        split( px[j * w + i], s );
                        for ( int k = 0; k < 3; ++k )
                            sum[( b * W + a ) * 3 + k] += s[k];
                    }
            }
        printf( "all: %.0f ms, loads %u, %u KB, missing %u, memory at most %zu KB\n", now() - t, view.loads, view.loadedBytes >> 10, view.missing, memoryPeak >> 10 );
        std::vector<uint8_t> rgb( W * H * 3 );
        for ( size_t i = 0; i < rgb.size(); ++i )
            rgb[i] = static_cast<uint8_t>( sum[i] / ( by * by ) );
        save( argv[4], rgb, W, H );
    }
    view.close();
    m.close();
    if ( memoryNow != before )
        return printf( "it keeps memory: %zu\n", memoryNow - before ), 1;
    return 0;
}
