/*
 * pico-heroes3 - a window over the picture: a title, a text, rows to choose from, two buttons.
 * It is made in 24 bits (paint.h) and keeps what was under it, so one can stand on another.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    struct DialogRow
    {
        char name[64];
        char value[32];
    };
    /* what it shows; may change while it is open, but not its size: w, title, visible, the lines */
    struct DialogLook
    {
        int w = 400;
        const char * title = nullptr;
        const char * text = nullptr; /* wrapped; \n: a new line */
        int rows = 0, visible = 0;
        void ( *row )( int i, DialogRow & to ) = nullptr;
        const char * help = nullptr; /* under the rows */
        int helpLines = 0;
        const char * buttons[2] = {}; /* the first is Enter's, the last Esc's */
        int focus = 0;                /* a row, or rows + a button */
        int first = 0;                /* the row at the top */
        int buttonCount() const
        {
            return !buttons[0] ? 0 : buttons[1] ? 2 : 1;
        }
    };

    class Dialog
    {
    public:
        static constexpr int NOTHING = -1, TRACK = -2; /* the bar beside a long list */

        bool open( const DialogLook & l, uint8_t * out ); /* 640x480; false: no memory */
        void draw( const DialogLook & l, uint8_t * out ); /* what changed since */
        void close( uint8_t * out );                      /* puts back what was there; nullptr: only gives the memory back */
        int at( const DialogLook & l, int x, int y ) const; /* a row, rows + a button */
        int firstAt( const DialogLook & l, int y ) const;   /* the top row for a point of the bar */

    private:
        static constexpr int MOST = 20;
        uint8_t * _base = nullptr; /* the empty window, 24 bits */
        uint8_t * _under = nullptr;
        uint8_t * _strip = nullptr;
        int _x = 0, _y = 0, _w = 0, _h = 0;
        int _textY = 0, _textH = 0, _rowsY = 0, _helpY = 0, _helpH = 0, _buttonsY = 0;
        uint32_t _sum[MOST + 3];

        int buttonW( const DialogLook & l ) const;
        int buttonX( const DialogLook & l, int i ) const;
        template <class F>
        void piece( int i, uint32_t sum, int y, int h, uint8_t * out, F paint );
    };
}
