/*
 * pico-heroes3 - the 640x480 picture on core 1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "screen.h"

#include <cstring>

#include "font5x7.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "pico/stdlib.h"

uint8_t h3screen[SCREEN_W * SCREEN_H] __attribute__( ( aligned( 4 ) ) );
extern "C" uint8_t h3rgb[768]; /* for tools/remote.sh */
uint8_t h3rgb[768];

static const uint8_t * __not_in_flash_func( row )( uint32_t y )
{
    return h3screen + y * SCREEN_W;
}

static void __not_in_flash_func( core1 )()
{
    frank_video_run( nullptr );
}

/* the 640x480 mode's tables on the PIO back-end: static, so that the heap's state does not matter */
extern "C" void * frank_video_hires_memory( const size_t n )
{
    static uint8_t tables[27 * 1024] __attribute__( ( aligned( 16 ) ) );
    return n <= sizeof tables ? tables : nullptr;
}

void screenStart()
{
    memset( h3rgb + 3, 255, 765 );
    frank_video_init();
    if ( !frank_video_set_mode( SCREEN_W, SCREEN_H ) )
        panic( "no 640x480 mode" );
    frank_video_set_palette( h3rgb, 3 );
    frank_video_set_row_callback( row );
    frank_launch_core1( core1 );
}

void screenPalette( const uint8_t rgb[256][3] )
{
    memcpy( h3rgb, rgb, sizeof h3rgb );
    frank_video_set_palette( h3rgb, 3 );
}

void screenClear( const uint8_t colour )
{
    memset( h3screen, colour, sizeof h3screen );
}

void screenText( const int col, const int row, const char * s, const uint8_t colour )
{
    if ( row < 0 || row >= SCREEN_H / 16 )
        return;
    for ( int x = col * 12; *s && x + 10 <= SCREEN_W; ++s, x += 12 ) {
        const uint8_t * g = font5x7[glyph( *s )];
        for ( int r = 0; r < 14; ++r )
            for ( int c = 0; c < 10; ++c )
                if ( g[r / 2] & ( 0x10 >> ( c / 2 ) ) )
                    h3screen[( row * 16 + 1 + r ) * SCREEN_W + x + c] = colour;
    }
}
