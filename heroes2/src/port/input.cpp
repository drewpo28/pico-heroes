/*
 * pico-heroes2 - murr-sdk's keyboards, mice and pads as the SDL events the engine reads.
 *
 * Keys come as HID usage codes, which are SDL's scancodes; the keycode is the
 * character for the printable keys and SDLK_SCANCODE_MASK | scancode for the rest,
 * as SDL makes it for a US layout. The mouse is relative (murr-sdk's +dy is up): the port keeps the
 * pointer in the 640x480 frame. A pad moves the pointer: D-pad or left stick,
 * SOUTH the left button, EAST the right one, START Enter, SELECT Escape.
 * F12 is the port's: the figures of perf.cpp on the screen on or off.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <SDL.h>
#include <algorithm>
#include <cstring>

#include "frank/input.h"
#include "frank/platform.h"
#include "h2compose.h"
#include "h2input.h"
#include "h2pager.h"
#include "h2perf.h"
#include "h2sound.h"
#include "pico/stdlib.h"
#include "settings.h"

/* The mouse from the debug probe (tools/remote.sh): written over SWD while the game runs */
extern "C" {
volatile struct
{
    uint32_t x, y, buttons, key, seq;
} h2remote;
}

namespace
{
    uint32_t remoteSeen;
    uint8_t remoteButtons;

    constexpr int W = 640;
    constexpr int H = 480;

    H2_PSRAM_BSS SDL_Event queue[64];
    unsigned head;
    unsigned tail;

    int pointerX = W / 2;
    int pointerY = H / 2;
    int mouseSpeed = 5;
    uint8_t mouseButtons; /* bit 0 left, 1 right, 2 middle: the mouse's and the pad's together */
    uint8_t padButtons;
    uint32_t padHeld;
    uint64_t padLastUs;
    uint64_t padMovingSinceUs;
    float padRestX;
    float padRestY;
    SDL_Keymod modState = KMOD_NONE;

    SDL_Event * push( const Uint32 type )
    {
        if ( head - tail >= sizeof queue / sizeof queue[0] )
            return nullptr; /* full: the oldest stay, this one is lost */
        SDL_Event * e = &queue[head++ % ( sizeof queue / sizeof queue[0] )];
        memset( e, 0, sizeof *e );
        e->type = type;
        e->common.timestamp = to_ms_since_boot( get_absolute_time() );
        return e;
    }

    SDL_Keycode keycodeOf( const uint8_t hid )
    {
        static const char digits[] = "1234567890";
        if ( hid >= 0x04 && hid <= 0x1D )
            return 'a' + ( hid - 0x04 );
        if ( hid >= 0x1E && hid <= 0x27 )
            return digits[hid - 0x1E];
        switch ( hid ) {
        case 0x28:
            return SDLK_RETURN;
        case 0x29:
            return SDLK_ESCAPE;
        case 0x2A:
            return SDLK_BACKSPACE;
        case 0x2B:
            return SDLK_TAB;
        case 0x2C:
            return SDLK_SPACE;
        case 0x2D:
            return SDLK_MINUS;
        case 0x2E:
            return SDLK_EQUALS;
        case 0x2F:
            return SDLK_LEFTBRACKET;
        case 0x30:
            return SDLK_RIGHTBRACKET;
        case 0x31:
            return SDLK_BACKSLASH;
        case 0x33:
            return SDLK_SEMICOLON;
        case 0x34:
            return SDLK_QUOTE;
        case 0x35:
            return SDLK_BACKQUOTE;
        case 0x36:
            return SDLK_COMMA;
        case 0x37:
            return SDLK_PERIOD;
        case 0x38:
            return SDLK_SLASH;
        case 0x4C:
            return SDLK_DELETE;
        default:
            return SDL_SCANCODE_TO_KEYCODE( hid );
        }
    }

    /* HID modifier bits (LCtrl LShift LAlt LGUI RCtrl RShift RAlt RGUI) as SDL's */
    SDL_Keymod modOf( const uint8_t hid )
    {
        int m = 0;
        if ( hid & 0x01 )
            m |= KMOD_LCTRL;
        if ( hid & 0x02 )
            m |= KMOD_LSHIFT;
        if ( hid & 0x04 )
            m |= KMOD_LALT;
        if ( hid & 0x08 )
            m |= KMOD_LGUI;
        if ( hid & 0x10 )
            m |= KMOD_RCTRL;
        if ( hid & 0x20 )
            m |= KMOD_RSHIFT;
        if ( hid & 0x40 )
            m |= KMOD_RALT;
        if ( hid & 0x80 )
            m |= KMOD_RGUI;
        return static_cast<SDL_Keymod>( m );
    }

    void pushKey( const SDL_Keycode sym, const SDL_Scancode code, const bool down )
    {
        if ( SDL_Event * e = push( down ? SDL_KEYDOWN : SDL_KEYUP ) ) {
            e->key.state = down ? SDL_PRESSED : SDL_RELEASED;
            e->key.keysym.scancode = code;
            e->key.keysym.sym = sym;
            e->key.keysym.mod = static_cast<Uint16>( modState );
        }
    }

    /* A key held repeats, as a PC's system has it: only the last one pressed, and only those that
     * move or erase something; a repeated Enter or a hotkey would answer the next window too. */
    constexpr uint32_t REPEAT_AFTER_US = 400000;
    constexpr uint32_t REPEAT_EACH_US = 33000;
    constexpr uint32_t POLL_GAP_US = 200000;
    uint8_t heldKey;
    uint32_t repeatAt;

    bool repeats( const uint8_t hid )
    {
        return hid == 0x2A || ( hid >= 0x4A && hid <= 0x52 ) || ( hid >= 0x59 && hid <= 0x61 ); /* Backspace; Home to the arrows; the keypad's digits */
    }

    void keyEvent( const uint8_t hid, const bool down )
    {
        if ( down ) {
            heldKey = repeats( hid ) ? hid : 0;
            repeatAt = time_us_32() + REPEAT_AFTER_US;
        }
        else if ( hid == heldKey ) {
            heldKey = 0;
        }
        pushKey( keycodeOf( hid ), static_cast<SDL_Scancode>( hid ), down );
    }

    void repeatKey()
    {
        static uint32_t polledAt;
        const uint32_t now = time_us_32();
        if ( now - polledAt > POLL_GAP_US ) /* the game was busy: the key may be up by now, its report still to come */
            repeatAt = now + REPEAT_AFTER_US;
        polledAt = now;
        if ( !heldKey || static_cast<int32_t>( now - repeatAt ) < 0 )
            return;
        repeatAt = now + REPEAT_EACH_US;
        pushKey( keycodeOf( heldKey ), static_cast<SDL_Scancode>( heldKey ), true );
    }

    void pushMotion( const int dx, const int dy )
    {
        const int x = std::clamp( pointerX + dx, 0, W - 1 );
        const int y = std::clamp( pointerY + dy, 0, H - 1 );
        if ( x == pointerX && y == pointerY )
            return;
        if ( SDL_Event * e = push( SDL_MOUSEMOTION ) ) {
            e->motion.x = x;
            e->motion.y = y;
            e->motion.xrel = x - pointerX;
            e->motion.yrel = y - pointerY;
            e->motion.state = mouseButtons;
        }
        pointerX = x;
        pointerY = y;
    }

    void pushButtons( const uint8_t now )
    {
        static const Uint8 sdlButton[3] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE };
        for ( int i = 0; i < 3; ++i ) {
            const uint8_t bit = static_cast<uint8_t>( 1u << i );
            if ( ( now ^ mouseButtons ) & bit ) {
                const bool down = now & bit;
                if ( SDL_Event * e = push( down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP ) ) {
                    e->button.button = sdlButton[i];
                    e->button.state = down ? SDL_PRESSED : SDL_RELEASED;
                    e->button.clicks = 1;
                    e->button.x = pointerX;
                    e->button.y = pointerY;
                }
            }
        }
        mouseButtons = now;
    }

    /* the pad as a mouse: 400 px/s, 1000 px/s after half a second held; the stick in proportion */
    void padPoll( uint8_t & buttonsOut )
    {
        const uint32_t pad = frank_input_pad( 0 );
        const uint64_t now = time_us_64();
        const float dtMs = padLastUs ? static_cast<float>( now - padLastUs ) / 1000.0f : 0.0f;
        padLastUs = now;

        int8_t axes[4];
        frank_input_pad_axes( 0, axes );
        float vx = ( pad & FRANK_PAD_RIGHT ) ? 1.0f : ( pad & FRANK_PAD_LEFT ) ? -1.0f : 0.0f;
        float vy = ( pad & FRANK_PAD_DOWN ) ? 1.0f : ( pad & FRANK_PAD_UP ) ? -1.0f : 0.0f;
        if ( vx == 0 && vy == 0 ) {
            if ( axes[0] > 24 || axes[0] < -24 )
                vx = axes[0] / 127.0f;
            if ( axes[1] > 24 || axes[1] < -24 )
                vy = axes[1] / 127.0f;
        }
        if ( vx != 0 || vy != 0 ) {
            if ( !padMovingSinceUs )
                padMovingSinceUs = now;
            const float speed = ( now - padMovingSinceUs > 500000 ) ? 1.0f : 0.4f; /* px per ms */
            padRestX += vx * speed * dtMs;
            padRestY += vy * speed * dtMs;
            const int dx = static_cast<int>( padRestX );
            const int dy = static_cast<int>( padRestY );
            padRestX -= dx;
            padRestY -= dy;
            if ( dx || dy )
                pushMotion( dx, dy );
        }
        else {
            padMovingSinceUs = 0;
            padRestX = padRestY = 0;
        }

        buttonsOut = static_cast<uint8_t>( ( ( pad & FRANK_PAD_SOUTH ) ? 1 : 0 ) | ( ( pad & FRANK_PAD_EAST ) ? 2 : 0 ) );

        const uint32_t changed = pad ^ padHeld;
        if ( changed & FRANK_PAD_START )
            pushKey( SDLK_RETURN, SDL_SCANCODE_RETURN, pad & FRANK_PAD_START );
        if ( changed & FRANK_PAD_SELECT )
            pushKey( SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, pad & FRANK_PAD_SELECT );
        padHeld = pad;
    }

    void poll()
    {
        if ( h2remote.seq != remoteSeen ) {
            remoteSeen = h2remote.seq;
            pushMotion( static_cast<int>( h2remote.x ) - pointerX, static_cast<int>( h2remote.y ) - pointerY );
            remoteButtons = static_cast<uint8_t>( h2remote.buttons );
            if ( h2remote.key == 240 )
                h2composeOff = !h2composeOff;
            else if ( const uint32_t key = h2remote.key ) { /* a HID usage code: pressed and let go; + 256 only pressed, + 512 only let go */
                if ( !( key & 512 ) )
                    keyEvent( static_cast<uint8_t>( key ), true );
                if ( !( key & 256 ) )
                    keyEvent( static_cast<uint8_t>( key ), false );
            }
        }
        frank_input_poll();
        if ( h2soundLostHdmi() ) /* DEL at power-on: the next starts are without HDMI sound too */
            Settings::Get().Save( Settings::configFileName );
        frank_console_poll( nullptr, nullptr ); /* the UART console while the engine runs */

        h2perfTick();

        frank_key_t k;
        while ( frank_input_key( &k ) ) {
            if ( k.key == SDL_SCANCODE_F12 ) { /* the port's: the figures on the screen */
                if ( k.down )
                    h2perfToggle();
                continue;
            }
            modState = static_cast<SDL_Keymod>( modOf( k.modifiers ) | ( modState & KMOD_CAPS ) );
            if ( k.key == SDL_SCANCODE_CAPSLOCK && k.down )
                modState = static_cast<SDL_Keymod>( modState ^ KMOD_CAPS );
            keyEvent( k.key, k.down );
        }
        repeatKey();

        int dx = 0;
        int dy = 0;
        int wheel = 0;
        uint8_t mouse = 0;
        static uint8_t mouseHeld;
        if ( frank_input_mouse( &dx, &dy, &wheel, &mouse ) ) {
            /* murr-sdk's dy is up (its USB driver turns HID's down into it, as PS/2 has it);
             * the frame's y is down (hw-confirmed 2026-12-22, DV, USB mouse) */
            static const float speeds[9] = { 0.4f, 0.55f, 0.7f, 0.85f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f };
            static float restX;
            static float restY;
            restX += static_cast<float>( dx ) * speeds[mouseSpeed - 1];
            restY -= static_cast<float>( dy ) * speeds[mouseSpeed - 1];
            const int mx = static_cast<int>( restX );
            const int my = static_cast<int>( restY );
            restX -= static_cast<float>( mx );
            restY -= static_cast<float>( my );
            pushMotion( mx, my );
            mouseHeld = mouse;
            if ( wheel ) {
                if ( SDL_Event * e = push( SDL_MOUSEWHEEL ) ) {
                    e->wheel.y = wheel;
                    e->wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                }
            }
        }

        padPoll( padButtons );
        pushButtons( static_cast<uint8_t>( mouseHeld | padButtons | remoteButtons ) );
    }
}

void h2inputSetMouseSpeed( const int level )
{
    mouseSpeed = std::clamp( level, 1, 9 );
}

int h2inputMouseSpeed()
{
    return mouseSpeed;
}

void h2inputStart()
{
    frank_input_init();
}

extern "C" {

int SDL_PollEvent( SDL_Event * event )
{
    if ( head == tail )
        poll();
    if ( head == tail )
        return 0;
    const SDL_Event & e = queue[tail++ % ( sizeof queue / sizeof queue[0] )];
    if ( event )
        *event = e;
    return 1;
}

Uint8 SDL_EventState( Uint32, int )
{
    return SDL_ENABLE;
}

SDL_Keymod SDL_GetModState()
{
    return modState;
}

const char * SDL_GetKeyName( SDL_Keycode key )
{
    static char name[2];
    if ( key > ' ' && key < 127 ) {
        name[0] = static_cast<char>( key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key );
        return name;
    }
    return "";
}

}
