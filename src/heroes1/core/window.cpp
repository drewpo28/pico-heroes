/*
 * pico-heroes - see h1.h: the game's window with a text, and shadows.
 *
 * Its measures are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026
 * OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h1
{
    bool darkMake( const Agg & a, uint8_t to[256] )
    {
        uint8_t rgb[256][3];
        if ( !paletteRead( a, rgb ) )
            return false;
        for ( int i = 0; i < 256; ++i ) {
            int best = 0, least = 1 << 30;
            for ( int k = 0; k < 256; ++k ) {
                const int r = rgb[k][0] - rgb[i][0] / 2, g = rgb[k][1] - rgb[i][1] / 2, b = rgb[k][2] - rgb[i][2] / 2, d = r * r * 3 + g * g * 6 + b * b;
                if ( d < least && !( k >= WATER && k < WATER + WATERS ) ) {
                    best = k;
                    least = d;
                }
            }
            to[i] = static_cast<uint8_t>( best );
        }
        return true;
    }
    void darken( const Canvas & c, const Box & b, const uint8_t dark[256] )
    {
        const Box on = b.cut( c.box );
        for ( int y = on.y0; y < on.y1; ++y )
            for ( uint8_t *p = c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, *const end = p + ( on.x1 - on.x0 ); p < end; ++p )
                *p = dark[*p];
    }
    void H3_FAST( drawShade )( const Canvas & c, const Frame & f, const int left, const int top, const bool mirror, const uint8_t dark[256] )
    {
        const Box & b = c.box;
        const int start = mirror ? left - f.x : left + f.x;
        int x = start, y = top + f.y;
        if ( y >= b.y1 || y + f.h <= b.y0 )
            return;
        for ( const uint8_t * p = f.code;; ) {
            const int n = *p++;
            if ( !n ) {
                if ( ++y >= b.y1 )
                    return;
                x = start;
            }
            else if ( n == 0x80 )
                return;
            else {
                const int many = n > 0x80 ? n - 0x80 : n;
                if ( n < 0x80 && y >= b.y0 ) {
                    const int from = std::max( mirror ? x - many + 1 : x, b.x0 ), to = std::min( mirror ? x + 1 : x + many, b.x1 );
                    uint8_t * const line = c.px + ( y - b.y0 ) * c.stride - b.x0;
                    for ( int i = from; i < to; ++i )
                        line[i] = dark[line[i]];
                }
                x += mirror ? -many : many;
            }
        }
    }

    int Font::block( const Canvas * const c, const int x, int base, const int width_, const int step, const char * s, const uint8_t colour ) const
    {
        int lines = 0;
        for ( bool more = true; more; ++lines, base += step ) {
            char line[96];
            int n = 0, fits = 0;
            const char * next = nullptr;
            for ( const char * p = s;; ++p ) {
                if ( !*p || *p == '\n' || *p == ' ' || n == sizeof line - 1 ) {
                    line[n] = 0;
                    if ( fits && width( line ) > width_ )
                        break;
                    fits = n;
                    next = *p ? p + 1 : p;
                    if ( !*p || *p == '\n' || n == sizeof line - 1 )
                        break;
                }
                line[n++] = *p;
            }
            more = next[0] || next[-1] == '\n';
            line[fits] = 0;
            if ( c )
                middle( *c, x, base, line, colour );
            s = next;
        }
        return lines;
    }

    namespace
    {
        constexpr int TOP = 77, STRIP = 45, BOTTOM = 48, HALF = 151, LINE = 16, TEXT_X = HALF, TEXT_Y = 54, TEXT_W = 240, ASCENT = 12;
        constexpr int PORTRAIT_W = 111, PORTRAIT_H = 105, PORTRAIT_ROOM = 111 + 12, BUTTONS_ROOM = 39, OKAY_X = 102, YES_X = 31, NO_X = 173, BUTTON_W = 96, BUTTON_H = 25;
    }

    bool Message::open( const Agg & a, const char * const text, const bool asks, const int x, const int y, const int portrait )
    {
        close();
        char name[16];
        snprintf( name, sizeof name, "port%04d.icn", portrait );
        snprintf( _text, sizeof _text, "%s", text );
        if ( !darkMake( a, _dark ) || !_font.load( a, "font.icn" ) || !_frame.load( a, "buybuild.icn" ) || !_buttons.load( a, asks ? "system.icn" : "newgame.icn" )
             || ( portrait >= 0 && ( !_plate.load( a, "surrendr.icn" ) || !_face.load( a, name ) ) ) ) {
            close();
            return false;
        }
        _strips = std::clamp( ( _font.block( nullptr, 0, 0, TEXT_W, LINE, _text ) * LINE + BUTTONS_ROOM + ( portrait >= 0 ? PORTRAIT_ROOM : 0 ) - 12 ) / STRIP, 1, 7 );
        _height = TOP + _strips * STRIP + BOTTOM;
        _x = x - 8;
        _y = ( y >= 0 ? y : std::min( ( 480 - _height ) / 2, 28 ) ) + 1;
        _asks = asks;
        _open = true;
        return true;
    }
    void Message::close()
    {
        for ( Icn * const i : { &_frame, &_buttons, &_plate, &_face } )
            i->drop();
        _font.drop();
        _open = false;
        pressed = -1;
    }
    Box Message::box() const
    {
        return { _x, _y, _x + 304, _y + _height + 4 };
    }
    Box Message::buttonBox( const int i ) const
    {
        const int x = _x + ( !_asks ? OKAY_X : i ? NO_X : YES_X ), y = _y + _height - BOTTOM;
        return { x, y, x + BUTTON_W, y + BUTTON_H };
    }
    int Message::buttonAt( const int x, const int y ) const
    {
        for ( int i = 0; i < ( _asks ? 2 : 1 ); ++i )
            if ( const Box b = buttonBox( i ); x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1 )
                return i;
        return -1;
    }
    void Message::draw( const Canvas & c ) const
    {
        darken( c, { _x + 18, _y + 62, _x + 304, _y + _height + 4 }, _dark );
        const auto piece = [&]( const int i, const int y ) {
            const Frame f = _frame.frame( i );
            h1::draw( c, f, _x + HALF - f.x, _y + y - f.y );
            drawMirror( c, f, _x + HALF - 1 + f.x, _y + y - f.y );
        };
        piece( 0, 0 );
        for ( int i = 0; i < _strips; ++i )
            piece( 1, TOP + i * STRIP );
        piece( 2, TOP + _strips * STRIP );
        _font.block( &c, _x + TEXT_X, _y + TEXT_Y + ASCENT, TEXT_W, LINE, _text );
        if ( _face.count() ) {
            const int x = _x + HALF - PORTRAIT_W / 2, y = _y + _height + 4 - PORTRAIT_H - 27 - BUTTONS_ROOM - 1;
            h1::draw( c, _plate.frame( 4 ), x, y );
            h1::draw( c, _face.frame( 0 ), x + 5, y + 5 );
        }
        for ( int i = 0; i < ( _asks ? 2 : 1 ); ++i ) {
            const Box b = buttonBox( i );
            h1::draw( c, _buttons.frame( ( _asks ? 5 + 2 * i : 23 ) + ( pressed == i ) ), b.x0, b.y0 );
        }
    }
}
