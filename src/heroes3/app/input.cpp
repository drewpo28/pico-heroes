/* pico-heroes - see input.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "input.h"

#include <algorithm>
#include <cstdlib>

#include "frank/input.h"
#include "pico/stdlib.h"

/* a mouse and keys from the PC through the debug probe (tools/remote.sh) */
extern "C" {
volatile struct
{
    uint32_t x, y, buttons, key, seq;
} h3remote;
}

Input input;

namespace
{
    int speed = 5;
    float restX, restY;

    void push( const uint8_t k )
    {
        if ( input.keyCount < static_cast<int>( sizeof input.keys ) )
            input.keys[input.keyCount++] = k;
    }

    bool repeats( const uint8_t k )
    {
        return ( k >= KEY_RIGHT && k <= KEY_UP ) || k == KEY_PAGE_UP || k == KEY_PAGE_DOWN || k == KEY_BACKSPACE;
    }
}

void inputMouseSpeed( const int level )
{
    speed = std::max( 1, std::min( level, 9 ) );
}

void inputPoll( const bool menu )
{
    static uint64_t last;
    const uint64_t now = time_us_64();
    const float s = std::min<uint64_t>( now - last, 100000 ) / 1000000.0f;
    /* what was pressed while something was loading was not meant for the window that came of it: the second click on
       a town opened its guild. Some reports are still in the mouse then */
    static uint64_t deafTill;
    static bool slow; /* the pause before was as long: that is how it goes here, on the largest maps, and nothing was loading */
    if ( now - last > 150000 && !slow )
        deafTill = now + 60000;
    slow = now - last > 150000;
    last = now;
    const int wasX = input.x, wasY = input.y;
    input.keyCount = 0;
    input.wheel = 0;

    frank_input_poll();
    static uint8_t repeat;
    static uint64_t repeatAt;
    const auto press = [&]( const uint8_t k ) {
        push( k );
        if ( repeats( k ) ) {
            repeat = k;
            repeatAt = now + 400000;
        }
    };
    frank_key_t k;
    static bool shiftKey;
    while ( frank_input_key( &k ) ) {
        shiftKey = k.modifiers & 0x22;
        if ( k.key >= KEY_RIGHT && k.key <= KEY_UP ) {
            static const uint8_t bit[4] = { 2, 1, 8, 4 };
            if ( k.down )
                input.arrows |= bit[k.key - KEY_RIGHT];
            else
                input.arrows &= ~bit[k.key - KEY_RIGHT];
        }
        if ( k.down )
            press( k.key );
        else if ( k.key == repeat )
            repeat = 0;
    }

    static uint8_t mouseHeld;
    int dx = 0, dy = 0;
    uint8_t mouse = 0;
    if ( frank_input_mouse( &dx, &dy, &input.wheel, &mouse ) ) {
        /* murr-sdk's dy is up. 5/4: the pointer is counted in 800x600 and seen in 640x480 */
        static const float speeds[9] = { 0.4f, 0.55f, 0.7f, 0.85f, 1, 1.25f, 1.5f, 2, 2.5f };
        restX += static_cast<float>( dx ) * speeds[speed - 1] * 1.25f;
        restY -= static_cast<float>( dy ) * speeds[speed - 1] * 1.25f;
        mouseHeld = mouse;
    }

    const uint32_t pad = frank_input_pad( 0 );
    static uint32_t padWas;
    const uint32_t pressed = pad & ~padWas, released = padWas & ~pad;
    padWas = pad;
    input.shift = shiftKey || pad & ( FRANK_PAD_L1 | FRANK_PAD_R1 );
    static const struct
    {
        uint32_t bit;
        uint8_t key;
        int8_t x, y;
    } cross[4] = { { FRANK_PAD_LEFT, KEY_LEFT, -1, 0 }, { FRANK_PAD_RIGHT, KEY_RIGHT, 1, 0 }, { FRANK_PAD_UP, KEY_UP, 0, -1 }, { FRANK_PAD_DOWN, KEY_DOWN, 0, 1 } };
    for ( const auto & c : cross ) {
        if ( menu ) {
            if ( pressed & c.bit )
                press( c.key );
            if ( released & c.bit && repeat == c.key )
                repeat = 0;
        }
        else if ( pad & c.bit ) {
            restX += c.x * 400 * s;
            restY += c.y * 400 * s;
        }
    }
    int8_t axes[4] = {};
    frank_input_pad_axes( 0, axes );
    if ( abs( axes[0] ) > 20 )
        restX += axes[0] * 7 * s;
    if ( abs( axes[1] ) > 20 )
        restY += axes[1] * 7 * s;
    if ( pressed & FRANK_PAD_START )
        push( menu ? KEY_ENTER : KEY_E );
    if ( pressed & FRANK_PAD_SELECT )
        push( KEY_ESC );
    if ( menu && pressed & FRANK_PAD_EAST )
        push( KEY_ESC );
    if ( menu && pressed & FRANK_PAD_SOUTH )
        push( KEY_ENTER );
    const bool padButton = !menu && pad & FRANK_PAD_SOUTH;

    if ( menu && repeat && now >= repeatAt ) {
        push( repeat );
        repeatAt = now + 33000;
    }

    input.x += static_cast<int>( restX );
    input.y += static_cast<int>( restY );
    restX -= static_cast<float>( static_cast<int>( restX ) );
    restY -= static_cast<float>( static_cast<int>( restY ) );

    static uint32_t seen;
    static uint8_t remoteButtons;
    if ( h3remote.seq != seen ) {
        seen = h3remote.seq;
        input.x = static_cast<int>( h3remote.x );
        input.y = static_cast<int>( h3remote.y );
        remoteButtons = static_cast<uint8_t>( h3remote.buttons );
        if ( h3remote.key )
            push( static_cast<uint8_t>( h3remote.key ) );
    }
    input.x = std::max( 0, std::min( input.x, 799 ) );
    input.y = std::max( 0, std::min( input.y, 599 ) );
    const bool held = ( ( mouseHeld | remoteButtons ) & 1 ) || padButton;
    input.click = held && !input.held;
    input.held = held;
    const bool asks = ( ( mouseHeld | remoteButtons ) & 2 ) || pad & FRANK_PAD_WEST;
    input.ask = asks && !input.asks;
    input.asks = asks;
    input.moved = input.x != wasX || input.y != wasY;
    if ( now < deafTill ) {
        input.click = input.ask = false;
        input.keyCount = input.wheel = 0;
    }
}
