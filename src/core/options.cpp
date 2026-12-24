/* pico-heroes3 - see options.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"

#include <algorithm>
#include <cstdio>

#include "box.h"

namespace h3
{
    namespace
    {
        constexpr int W = 296, H = 316, BUTTON_W = 100, BUTTON_H = 48;
        const char * const DEFS[OPTION_BOARD] = { "soload.def", "sosave.def", "sorstrt.def", "somain.def", "soquit.def", "soretrn.def" };

        struct State
        {
            Box box;
            Sprite * button[OPTION_BOARD];
            int lit, armed, done;
            bool inside;
            char under[64];
        };
        State t H3_COLD;

        struct Place
        {
            int x, y, w, h;
        };
        Place place( const int i )
        {
            if ( i == OPTION_BOARD )
                return { t.box.x + 42, t.box.y + 242, W - 84, 26 };
            return { t.box.x + 42 + i % 2 * 112, t.box.y + 66 + i / 2 * 58, BUTTON_W, BUTTON_H };
        }
        void touchOne( const int i )
        {
            const Place p = place( i );
            touch( p.x - 3, p.y - 3, p.w + 6, p.h + 6 );
        }
        void light( const int i )
        {
            touchOne( t.lit );
            t.lit = i;
            touchOne( t.lit );
        }

        void drawOptions( const Band & b )
        {
            t.box.draw( b );
            const int middle = t.box.x + W / 2;
            textMiddle( b, middle, t.box.y + 26, "System Options", inkYellow, BIG );
            for ( int i = 0; i < OPTIONS; ++i ) {
                const Place p = place( i );
                const bool down = t.armed == i && t.inside;
                if ( i < OPTION_BOARD )
                    draw( b, *t.button[i], !down, p.x, p.y );
                else {
                    frameDraw( b, p.x, p.y, p.w, p.h, inkGold );
                    textMiddle( b, middle, p.y + 7 + down, "Settings of the board", PAL_WHITE );
                }
                if ( i == t.lit )
                    frameDraw( b, p.x - 2, p.y - 2, p.w + 4, p.h + 4, inkYellow );
            }
            textMiddle( b, middle, t.box.y + 278, t.under, PAL_WHITE );
        }

        int at( const int x, const int y )
        {
            for ( int i = 0; i < OPTIONS; ++i ) {
                const Place p = place( i );
                if ( x >= p.x && y >= p.y && x < p.x + p.w && y < p.y + p.h )
                    return i;
            }
            return -1;
        }
    }

    bool optionsOpen( const Archives & a, const char * const under )
    {
        t = {};
        t.lit = OPTION_BACK;
        t.armed = t.done = -1;
        snprintf( t.under, sizeof t.under, "%s", under );
        bool ok = t.box.begin( a );
        for ( int i = 0; i < OPTION_BOARD; ++i )
            ok = ok && ( t.button[i] = spriteLoad( a.sprites, DEFS[i] ) ) && t.button[i]->frames > 1;
        return t.box.show( ok, W, H, drawOptions );
    }

    void optionsClose()
    {
        t.box.close();
    }

    void optionsMouse( const int x, const int y, const bool click, const bool held )
    {
        const int under = at( x, y );
        if ( click && under >= 0 ) {
            light( under );
            t.armed = under;
            t.inside = true;
        }
        else if ( t.armed >= 0 ) {
            const bool on = under == t.armed;
            if ( on != t.inside || !held )
                touchOne( t.armed );
            t.inside = on;
            if ( !held ) {
                if ( on )
                    t.done = t.armed;
                t.armed = -1;
            }
        }
    }

    void optionsKey( const int byX, const int byY, const bool enter )
    {
        if ( enter )
            t.done = t.lit;
        else if ( t.lit == OPTION_BOARD )
            light( byY < 0 ? static_cast<int>( OPTION_QUIT ) : byY > 0 ? static_cast<int>( OPTION_LOAD ) : t.lit );
        else if ( byX )
            light( t.lit ^ 1 );
        else if ( byY )
            light( byY > 0 && t.lit >= OPTION_QUIT ? static_cast<int>( OPTION_BOARD ) : byY < 0 && t.lit < 2 ? static_cast<int>( OPTION_BOARD ) : t.lit + 2 * byY );
    }

    int optionsDone()
    {
        const int d = t.done;
        t.done = -1;
        return d;
    }

    bool optionsTip( const int x, const int y, Tip & to, const Archives & a )
    {
        static const uint16_t lines[OPTION_BOARD] = { 321, 322, 323, 320, 324, 325 };
        const int i = at( x, y );
        return i >= 0 && i < OPTION_BOARD && tipHelp( to, a, lines[i] );
    }
}
