/*
 * pico-heroes - Heroes IV on the PC: reads maps, and draws them.
 *   h4map DATA MAP...                       every map is read to its last byte
 *   h4map DATA MAP -view OUT.ppm X Y - - LEVEL [RING KB]     the board's screen at X Y of the map's picture; X -1: its middle
 *   h4map DATA MAP -all OUT.ppm DIVISOR LEVEL                the whole map, made smaller
 *   h4map DATA MAP -walk STEPS SEED                          scrolled at random, against pictures drawn anew
 *   h4map DATA - -town OUT.ppm TYPE GROUND [OUT2.ppm]        a town with all its buildings
 * The unpacked pictures go to the file PACK (build-host/h4pack.bin).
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
        return printf( "h4map DATA MAP... | MAP -view.. -all.. -walk.. | - -town..\n" ), 2;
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

    /* as on the board: 8 MB less what the firmware has for itself */
    memoryLimit = 8 * 1024 * 1024 - 256 * 1024;
    static uint8_t screen[h4::SHOW_W * h4::SHOW_H], again[sizeof screen];
    static uint16_t canvas[h4::CANVAS];
    int wrong = 0;
    const auto number = [&]( const int i, const int other ) { return i < argc ? atoi( argv[i] ) : other; };
    const auto picture = [&]( const char * const name ) {
        std::vector<uint8_t> rgb( sizeof screen * 3 );
        for ( size_t i = 0; i < sizeof screen; ++i )
            memcpy( &rgb[i * 3], h3::palette[screen[i]], 3 );
        save( name, rgb, h4::SHOW_W, h4::SHOW_H );
    };
    h4::Pack pack;
    const char * const file = getenv( "PACK" ) ? getenv( "PACK" ) : "build-host/h4pack.bin";
    if ( !pack.open( file, store ) )
        return printf( "pack: %s\n", h4::lastError ), 1;

    if ( !strcmp( argv[3], "-town" ) ) { /* -town OUT TYPE GROUND */
        const size_t mine = memoryNow;
        h4::TownScreen town;
        memoryPeak = memoryNow;
        t = now();
        if ( !town.open( pack, number( 5, 0 ), number( 6, 1 ), "Somewhere", screen, canvas ) )
            return printf( "town: %s\n", h4::lastError ), 1;
        printf( "town: %.0f ms, new in the file %u, %zu KB, %zu KB at most\n", now() - t, pack.made, ( memoryNow - mine ) >> 10, ( memoryPeak - mine ) >> 10 );
        h3::paletteBegin();
        town.all();
        h3::paletteEnd( true );
        t = now();
        town.all();
        printf( "palette %.1f dB, a picture in %.1f ms\n", h3::palettePsnr(), now() - t );
        picture( argv[4] );
        /* what moves and what is pointed at, against a picture drawn anew */
        for ( int i = 1; i < 60; ++i ) {
            town.step( i * 97, 1000000 );
            if ( i % 3 == 0 )
                town.point( i * 131 % 640, i * 71 % 320 );
            memcpy( again, screen, sizeof screen );
            if ( i % 10 == 0 ) {
                town.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    ++wrong;
            }
        }
        if ( argc > 7 )
            picture( argv[7] );
        town.close();
        if ( memoryNow != mine + 131072 + 16 ) /* the palette's */
            printf( "it keeps memory: %zu\n", memoryNow - mine - 131088 ), ++wrong;
        printf( "%d wrong\n", wrong );
        return wrong;
    }

    h4::Map m;
    if ( !m.open( argv[2] ) )
        return printf( "map: %s\n", h4::lastError ), 1;
    printf( "%s: %dx%d, levels %d\n", m.name, m.size, m.size, m.levels );
    h4::View view;
    memoryPeak = memoryNow;
    const uint32_t groundKb = getenv( "GROUND" ) ? atoi( getenv( "GROUND" ) ) : 3300, ringKb = number( 10, 1536 );
    t = now();
    if ( !h3::paletteBegin() || !view.open( pack, m, groundKb * 1024, ringKb * 1024 ) )
        return printf( "view: %s\n", h4::lastError ), 1;
    printf( "opened in %.0f ms, new in the file %u (%u MB of it), heads %u KB, memory %zu KB, at most %zu\n", now() - t, pack.made, pack.used() >> 20, view.headBytes >> 10, memoryNow >> 10, memoryPeak >> 10 );
    view.count();
    h3::paletteEnd( true );
    printf( "palette %.1f dB\n", h3::palettePsnr() );

    if ( !strcmp( argv[3], "-view" ) ) {
        const int level = number( 9, 0 );
        int x = number( 5, -1 ), y = number( 6, -1 );
        if ( x < 0 )
            x = ( m.size * 32 - h4::SHOW_W ) / 2, y = ( m.size * 16 - h4::SHOW_H ) / 2;
        h4::Show show;
        show.open( view, m, screen, canvas );
        for ( int turn = 0; turn < 2; ++turn ) {
            view.loads = view.loadedBytes = view.tiles = 0;
            const uint32_t reads = view.ring().reads, bytes = view.ring().readBytes;
            t = now();
            turn ? show.all() : show.go( x, y, level );
            printf( "%s: %.1f ms, tiles %u, objects %u, grounds read %u, %u KB, layers read %u, %u KB, missing %u\n", turn ? "again" : "first", now() - t, view.tiles, view.seen(), view.loads, view.loadedBytes >> 10,
                    view.ring().reads - reads, ( view.ring().readBytes - bytes ) >> 10, view.missing );
        }
        picture( argv[4] );
    }
    else if ( !strcmp( argv[3], "-walk" ) ) { /* -walk STEPS SEED: scrolled at random and moving by itself, against pictures drawn anew */
        h4::Show show;
        show.open( view, m, screen, canvas );
        srand( number( 5, 1 ) );
        int x = m.size * 16, y = m.size * 8, dx = 16, dy = 0, level = 0;
        uint32_t most = 0, all = 0, was = 0, mostReads = 0, wasReads = 0;
        const int steps = number( 4, 600 );
        for ( int i = 0; i < steps; ++i ) {
            if ( rand() % 24 == 0 )
                dx = rand() % 49 - 24, dy = rand() % 33 - 16;
            if ( rand() % 200 == 0 )
                level = rand() % m.levels, x = rand() % ( m.size * 32 ), y = rand() % ( m.size * 16 );
            show.go( x + dx, y + dy, level );
            x = show.x();
            y = show.y();
            show.step( i * 60, 1000000 );
            const uint32_t read = view.ring().readBytes + view.loadedBytes, reads = view.ring().reads + view.loads;
            if ( i > 3 ) {
                most = std::max( most, read - was );
                mostReads = std::max( mostReads, reads - wasReads );
                all += read - was;
            }
            was = read;
            wasReads = reads;
            if ( i % 20 == 19 ) {
                memcpy( again, screen, sizeof screen );
                show.all();
                was = view.ring().readBytes + view.loadedBytes;
                wasReads = view.ring().reads + view.loads;
                int n = 0, at = -1;
                for ( size_t k = 0; k < sizeof screen; ++k )
                    if ( screen[k] != again[k] )
                        ++n, at = at < 0 ? static_cast<int>( k ) : at;
                if ( n )
                    printf( "WRONG: step %d, %d pixels, the first at %d,%d\n", i, n, at % 640, at / 640 ), ++wrong;
            }
        }
        printf( "%d steps: read %.1f KB a step, %u KB and %u reads at most, missing %u, memory at most %zu KB\n%d wrong\n", steps, all / 1024.0 / steps, most >> 10, mostReads, view.missing, memoryPeak >> 10, wrong );
    }
    else { /* -all OUT DIVISOR LEVEL, in all colours */
        const int by = std::max( 1, number( 5, 4 ) ), level = number( 6, 0 ), W = m.size * 32 / by, H = m.size * 16 / by;
        std::vector<int> sum( W * H * 3 );
        t = now();
        for ( int y = 0; y < m.size * 16; y += 64 )
            for ( int x = 0; x < m.size * 32; x += 160 ) {
                if ( x % 640 == 0 )
                    view.look( { x, y, x + 640, y + 64 }, level );
                view.draw( { canvas, x, y, 160, 64 } );
                for ( int j = 0; j < 64; ++j )
                    for ( int i = 0; i < 160; ++i ) {
                        const int a = ( x + i ) / by, b = ( y + j ) / by;
                        if ( a >= W || b >= H )
                            continue;
                        int c[3];
                        split( canvas[j * 160 + i], c );
                        for ( int k = 0; k < 3; ++k )
                            sum[( b * W + a ) * 3 + k] += c[k];
                    }
            }
        printf( "all: %.0f ms, layers read %u, missing %u, memory at most %zu KB\n", now() - t, view.ring().reads, view.missing, memoryPeak >> 10 );
        std::vector<uint8_t> rgb( W * H * 3 );
        for ( size_t i = 0; i < rgb.size(); ++i )
            rgb[i] = static_cast<uint8_t>( sum[i] / ( by * by ) );
        save( argv[4], rgb, W, H );
        wrong = view.missing != 0;
    }
    view.close();
    m.close();
    pack.close();
    return wrong;
}
