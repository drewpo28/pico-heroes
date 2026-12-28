/*
 * pico-heroes - see h4.h: what the windows over the whole screen have in common (book.cpp, files.cpp, choice.cpp)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"
#include "curtain.h"

#include <algorithm>
#include <cstring>

namespace h4
{
    inline uint32_t hashed( const char * const s )
    {
        return Store::hash( s, static_cast<uint32_t>( strlen( s ) ) );
    }
    inline bool in( const Box & b, const int x, const int y )
    {
        return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
    }
    /* what stands in b may be seen in the canvas: letters and pictures reach a little out of it */
    inline bool reaches( const Canvas & c, const Box & b )
    {
        return !Box{ b.x0 - 4, b.y0 - 4, b.x1 + 8, b.y1 + 8 }.cut( c.box() ).empty();
    }
    /* a part of the screen, or its colours for the palette */
    template <typename D> void pieces( Box b, uint8_t * const screen, uint16_t * const canvas, const D & draw )
    {
        b = b.cut( { 0, 0, SHOW_W, SHOW_H } );
        const Change change( b, screen );
        constexpr int WIDE = 160, HIGH = CANVAS / WIDE;
        for ( int y = b.y0; y < b.y1; y += HIGH )
            for ( int x = b.x0; x < b.x1; x += WIDE ) {
                const Canvas c{ canvas, x, y, std::min<int>( WIDE, b.x1 - x ), std::min<int>( HIGH, b.y1 - y ) };
                draw( c );
                if ( h3::paletteCounting() )
                    for ( int i = 0; i < c.w * c.h; ++i )
                        h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
                else
                    toPalette( c, screen + y * SHOW_W + x, SHOW_W );
                h3::alive();
            }
    }
    constexpr uint16_t INK = 0x0020, GLINT = 0xCE59; /* the letters and what lights them from below */
    /* in one row from the left or in the middle; what is too long is cut */
    inline void words( const Canvas & c, const Font & f, const Box & b, const char * const s, const bool middle, const uint16_t colour, const uint16_t shade )
    {
        if ( !reaches( c, b ) )
            return;
        char cut[80];
        size_t n = std::min( strlen( s ), sizeof cut - 1 );
        memcpy( cut, s, n );
        for ( cut[n] = 0; n && f.width( cut ) > b.x1 - b.x0; cut[--n] = 0 )
            ;
        f.draw( c, middle ? ( b.x0 + b.x1 - f.width( cut ) ) / 2 : b.x0, ( b.y0 + b.y1 - f.height() ) / 2, cut, colour, shade );
    }
    /* rows in the middle of a box, as large as they fit */
    inline void block( const Canvas & c, const Font & large, const Font & small, const Box & b, const char * const s )
    {
        if ( !reaches( c, b ) || !*s )
            return;
        char rows[800];
        const Font * f = &large;
        int n = wrapped( *f, s, b.x1 - b.x0, rows, sizeof rows );
        if ( n * f->height() > b.y1 - b.y0 + 4 )
            n = wrapped( *( f = &small ), s, b.x1 - b.x0, rows, sizeof rows );
        int y = std::max<int>( b.y0, ( b.y0 + b.y1 - n * f->height() ) / 2 );
        for ( const char * r = rows; n--; r += strlen( r ) + 1, y += f->height() )
            f->draw( c, ( b.x0 + b.x1 - f->width( r ) ) / 2, y, r, INK, GLINT );
    }
    inline void put( const Canvas & c, const Box & clip, const Part & p, const int x = 0, const int y = 0 )
    {
        if ( p.data )
            skinDraw( c, clip, p.ref, p.data, true, x, y );
    }
    inline bool groups( Pack & p, const char * const * const names, const int n )
    {
        bool ok = true;
        for ( int i = 0; i < n; ++i ) {
            Head * const h = p.group( names[i], 4, 5 );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        }
        return p.sync() && ok;
    }
}
