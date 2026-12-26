/*
 * pico-heroes - the 640x480 picture on core 1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "screen.h"

#include <cmath>
#include <cstring>

#include "font5x7.h"
#include "speaker.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "pico/stdlib.h"

uint8_t h3screen[SCREEN_W * SCREEN_H] __attribute__( ( aligned( 4 ) ) );
extern "C" uint8_t h3rgb[768]; /* for tools/remote.sh */
uint8_t h3rgb[768];

namespace
{
    /* ---- what core 1 draws over the picture: all in SRAM (after pico-heroes2's display.cpp) ---- */
    constexpr int ICON = 16, ICON_X = SCREEN_W - ICON - 6, ICON_Y = 6, ARROW = 19;
    constexpr uint32_t ICON_HOLD_US = 500000;
    constexpr int32_t BUSY_AFTER_US = 400000;

    /* K outline, B body, W white; two bits a pixel, the left one highest */
    constexpr uint32_t bits( const char * s )
    {
        uint32_t v = 0;
        for ( int i = 0; i < 16; ++i )
            v = v << 2 | ( s[i] == 'K' ? 1 : s[i] == 'B' ? 2 : s[i] == 'W' ? 3 : 0 );
        return v;
    }
    uint32_t __not_in_flash( "icon" ) icon[ICON] = {
        bits( "KKKKKKKKKKKK...." ), bits( "KBBBBBBBBBBBK..." ), bits( "KBWWBWWBWWBBBK.." ), bits( "KBWWBWWBWWBBBBK." ),
        bits( "KBWWBWWBWWBWWBBK" ), bits( "KBWWBWWBWWBWWBBK" ), bits( "KBBBBBBBBBBBBBBK" ), bits( "KBBBBBBBBBBBBBBK" ),
        bits( "KBWWWWWWWWWWWWBK" ), bits( "KBWWWWWWWWWWWWBK" ), bits( "KBWKKKKKKKKKKWBK" ), bits( "KBWWWWWWWWWWWWBK" ),
        bits( "KBWKKKKKKKKWWWBK" ), bits( "KBWWWWWWWWWWWWBK" ), bits( "KBBBBBBBBBBBBBBK" ), bits( "KKKKKKKKKKKKKKKK" ),
    };
    uint32_t __not_in_flash( "icon" ) arrow[ARROW] = {
        bits( "K..............." ), bits( "KK.............." ), bits( "KWK............." ), bits( "KWWK............" ), bits( "KWWWK..........." ),
        bits( "KWWWWK.........." ), bits( "KWWWWWK........." ), bits( "KWWWWWWK........" ), bits( "KWWWWWWWK......." ), bits( "KWWWWWWWWK......" ),
        bits( "KWWWWWWWWWK....." ), bits( "KWWWWWWKKKKK...." ), bits( "KWWWKWWK........" ), bits( "KWWKKWWK........" ), bits( "KWK..KWWK......." ),
        bits( "KK...KWWK......." ), bits( "K.....KWWK......" ), bits( "......KWWK......" ), bits( ".......KK......." ),
    };

    volatile bool arrowOn, iconOn = true;
    volatile int arrowX, arrowY;
    const PointerShape * volatile shape;
    volatile int iconLit; /* 0 off, 1 reading or busy, 2 writing */
    volatile uint32_t aliveUs, reads, writes;
    uint8_t lines[2][SCREEN_W] __attribute__( ( aligned( 4 ) ) ); /* one may be in use while the next is made */
    int brightness = 5;

    /* the palette's first ones are always the same: 0 black, 1 red, 2 blue, 255 white (palette.cpp) */
    inline __attribute__( ( always_inline ) ) void stamp( uint8_t * line, int x, uint32_t v, const uint8_t body )
    {
        for ( ; v && x < SCREEN_W; ++x, v <<= 2 ) {
            const uint32_t k = v >> 30;
            if ( k )
                line[x] = k == 1 ? 0 : k == 2 ? body : 255;
        }
    }

    /* in the line interrupt. Its loops must not become calls of memcpy(), which is in the flash */
    __attribute__( ( optimize( "no-tree-loop-distribute-patterns" ) ) ) const uint8_t * __not_in_flash_func( row )( uint32_t y )
    {
        const PointerShape * const other = shape;
        const uint32_t ri = y - ICON_Y, ra = y - arrowY + ( other ? other->y : 0 );
        const int lit = ri < static_cast<uint32_t>( ICON ) ? iconLit : 0;
        const bool pointed = arrowOn && ra < static_cast<uint32_t>( other ? other->h : ARROW );
        if ( !lit && !pointed )
            return h3screen + y * SCREEN_W;
        uint8_t * line = lines[y & 1];
        const uint32_t * from = reinterpret_cast<const uint32_t *>( h3screen + y * SCREEN_W );
        uint32_t * to = reinterpret_cast<uint32_t *>( line );
        for ( int i = 0; i < SCREEN_W / 4; ++i )
            to[i] = from[i];
        if ( lit )
            stamp( line, ICON_X, icon[ri], lit == 2 ? 1 : 2 );
        if ( pointed && other ) {
            const uint32_t x = arrowX - other->x;
            for ( uint32_t i = 0; i < other->w; ++i )
                if ( const uint8_t c = other->px[ra][i]; c != PointerShape::NONE && x + i < SCREEN_W )
                    line[x + i] = c;
        }
        else if ( pointed )
            stamp( line, arrowX, arrow[ra], 0 );
        return line;
    }

    /* lit for a while after each use, so that a row of short ones is one */
    void __not_in_flash_func( core1Idle )()
    {
        static uint32_t readsWere, writesWere, readUs, writeUs;
        static bool read, write;
        const uint32_t shownUs = aliveUs; /* before the time: core 0 may change it between the two */
        const uint32_t now = time_us_32();
        if ( reads != readsWere || static_cast<int32_t>( now - shownUs ) > BUSY_AFTER_US ) {
            readsWere = reads;
            readUs = now;
            read = true;
        }
        else if ( read && now - readUs > ICON_HOLD_US )
            read = false;
        if ( writes != writesWere ) {
            writesWere = writes;
            writeUs = now;
            write = true;
        }
        else if ( write && now - writeUs > ICON_HOLD_US )
            write = false;
        iconLit = !iconOn ? 0 : write ? 2 : read ? 1 : 0;
        speakerPump();
    }

    void __not_in_flash_func( core1 )()
    {
        frank_video_run( core1Idle );
    }

    void setPalette()
    {
        if ( brightness == 5 ) {
            frank_video_set_palette( h3rgb, 3 );
            return;
        }
        uint8_t curve[256], out[768]; /* a gamma: black and white stay */
        const float power = std::exp2( static_cast<float>( 5 - brightness ) * 0.2f );
        for ( int i = 0; i < 256; ++i )
            curve[i] = static_cast<uint8_t>( std::lround( std::pow( i / 255.0f, power ) * 255.0f ) );
        for ( int i = 0; i < 768; ++i )
            out[i] = curve[h3rgb[i]];
        frank_video_set_palette( out, 3 );
    }
}

void screenPointer( const bool on, const int x, const int y )
{
    arrowX = x;
    arrowY = y;
    arrowOn = on;
}

void screenPointerShape( const PointerShape * const s )
{
    shape = s;
}

void screenIcon( const bool on )
{
    iconOn = on;
}

void screenCard( const bool write )
{
    if ( write )
        writes = writes + 1;
    else
        reads = reads + 1;
}

void screenAlive()
{
    aliveUs = time_us_32();
}

void screenBrightness( const int level )
{
    brightness = level < 1 ? 1 : level > 9 ? 9 : level;
    setPalette();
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
    screenAlive();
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
    setPalette();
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
