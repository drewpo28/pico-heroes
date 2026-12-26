/*
 * pico-heroes - see h4.h: the screen's picture of the map. It is kept in 256 colours; what is drawn goes through a small canvas of
 * 16 bits, for a whole one has no room in the fast memory.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    void H3_FAST( toPalette )( const Canvas & c, uint8_t * const out, const int stride )
    {
        /* what is between two colours of the palette becomes a pattern of both: a little is added, in 5 bits a channel */
        static const uint8_t pattern[4][4] = { { 0, 2, 0, 3 }, { 3, 1, 2, 1 }, { 1, 3, 0, 2 }, { 2, 0, 3, 1 } };
        for ( int j = 0; j < c.h; ++j ) {
            const uint16_t * p = c.px + j * c.w;
            const uint8_t * const add = pattern[( c.y + j ) & 3];
            uint8_t * const to = out + j * stride;
            for ( int i = 0; i < c.w; ++i ) {
                const uint32_t v = *p++, d = add[( c.x + i ) & 3];
                /* in halves of the 5 bits, so that the mean stays */
                uint32_t r = ( ( v >> 11 ) * 2 + d ) / 2, g = ( ( v >> 5 & 63 ) + d ) / 2, b = ( ( v & 31 ) * 2 + d ) / 2;
                r = r > 31 ? 31 : r;
                g = g > 31 ? 31 : g;
                b = b > 31 ? 31 : b;
                to[i] = v ? h3::blendTo[r << 10 | g << 5 | b] : 0;
            }
        }
    }

    void Show::open( View & v, const Map & m, uint8_t * const screen, uint16_t * const canvas )
    {
        _view = &v;
        _map = &m;
        _screen = screen;
        _canvas = canvas;
        _drawn = false;
        _look = {};
        _over = nullptr;
        _rise = {};
    }

    void Show::paint( const Box & b )
    {
        const Box all = b.cut( { _x, _y, _x + SHOW_W, _y + SHOW_H } );
        if ( all.empty() )
            return;
        /* squares, or as near to them as the canvas has room for: a cell is drawn anew in each it touches */
        const int w = all.x1 - all.x0, h = all.y1 - all.y0;
        const int wide = std::min( w, std::max( 128, CANVAS / h ) ), high = std::min( h, CANVAS / wide );
        for ( int y = all.y0; y < all.y1; y += high )
            for ( int x = all.x0; x < all.x1; x += wide ) {
                const Canvas c{ _canvas, x, y, std::min( wide, all.x1 - x ), std::min( high, all.y1 - y ) };
                const Canvas on{ _canvas, x - _x, y - _y, c.w, c.h };
                if ( !_over || !_over->covers( on.box() ) )
                    _view->draw( c );
                if ( _rise.s[0] )
                    _font->draw( c, _rise.x, _rise.y - _rise.up, _rise.s, 0xFFFF );
                for ( int i = 0; _font && i < LINES; ++i )
                    if ( _line[i][0] )
                        _font->draw( c, _x + 8, _y + 6 + i * _font->height(), _line[i], 0xFFFF );
                if ( _over )
                    _over->draw( on );
                toPalette( c, _screen + ( y - _y ) * SHOW_W + x - _x, SHOW_W );
                h3::alive();
            }
    }

    Box Show::wordsAt() const
    {
        Box b = {};
        for ( int i = 0; _font && i < LINES; ++i )
            if ( _line[i][0] )
                b = b.with( { _x + 4, _y + 2 + i * _font->height(), _x + 16 + _font->width( _line[i] ), _y + 10 + ( i + 1 ) * _font->height() } );
        return b;
    }

    void Show::letters( const Font * const f )
    {
        _font = f;
        memset( _line, 0, sizeof _line );
    }

    void Show::say( const int line, const char * const s )
    {
        if ( !strncmp( _line[line], s, sizeof _line[line] - 1 ) )
            return;
        const Box was = wordsAt();
        snprintf( _line[line], sizeof _line[line], "%s", s );
        if ( _drawn )
            paint( was.with( wordsAt() ) );
    }

    Box Show::riseAt() const
    {
        return _rise.s[0] ? Box{ _rise.x - 2, _rise.y - _rise.up - 2, _rise.x + _font->width( _rise.s ) + 4, _rise.y - _rise.up + _font->height() + 4 } : Box{};
    }
    void Show::rise( const int x, const int y, const char * const s )
    {
        if ( !_font )
            return;
        const Box was = riseAt();
        _rise.x = x - _font->width( s ) / 2;
        _rise.y = y - _font->height();
        _rise.up = 0;
        _rise.since = static_cast<uint32_t>( h3::nowUs() / 1000 );
        snprintf( _rise.s, sizeof _rise.s, "%s", s );
        if ( !was.empty() )
            paint( was );
        paint( riseAt() );
    }

    void Show::all()
    {
        _drawn = true;
        paint( { _x, _y, _x + SHOW_W, _y + SHOW_H } );
    }

    void Show::go( int x, int y, const int level )
    {
        x = std::clamp( x, 0, std::max( 0, _map->size * 32 - SHOW_W ) );
        y = std::clamp( y, 0, std::max( 0, _map->size * 16 - SHOW_H ) );
        const int dx = x - _x, dy = y - _y;
        const bool anew = !_drawn || level != _level || std::abs( dx ) >= SHOW_W || std::abs( dy ) >= SHOW_H;
        if ( !anew && !dx && !dy )
            return;
        const Box was = wordsAt(); /* where they are in the map's picture */
        _x = x;
        _y = y;
        const Box now{ x, y, x + SHOW_W, y + SHOW_H };
        const Box in = now.cut( _look );
        if ( level != _level || in.x0 != now.x0 || in.y0 != now.y0 || in.x1 != now.x1 || in.y1 != now.y1 || in.empty() ) {
            _look = { x - 96, y - 96, x + SHOW_W + 96, y + SHOW_H + 96 };
            _view->look( _look, level );
        }
        _level = level;
        if ( anew )
            return all();
        const int w = SHOW_W - std::abs( dx ), h = SHOW_H - std::abs( dy );
        const uint8_t * const from = _screen + std::max( dy, 0 ) * SHOW_W + std::max( dx, 0 );
        uint8_t * const to = _screen + std::max( -dy, 0 ) * SHOW_W + std::max( -dx, 0 );
        for ( int j = 0; j < h; ++j ) {
            const int row = dy > 0 ? j : h - 1 - j;
            memmove( to + row * SHOW_W, from + row * SHOW_W, w );
        }
        if ( dy )
            paint( dy > 0 ? Box{ x, y + SHOW_H - dy, x + SHOW_W, y + SHOW_H } : Box{ x, y, x + SHOW_W, y - dy } );
        const int y0 = dy < 0 ? y - dy : y, y1 = dy > 0 ? y + SHOW_H - dy : y + SHOW_H;
        if ( dx )
            paint( dx > 0 ? Box{ x + SHOW_W - dx, y0, x + SHOW_W, y1 } : Box{ x, y0, x - dx, y1 } );
        /* the words were moved with the picture */
        if ( !was.empty() )
            paint( was.with( wordsAt() ) );
    }

    bool Show::step( const uint32_t ms, const uint32_t us )
    {
        const uint64_t from = h3::nowUs();
        bool some = false;
        Box b;
        if ( _rise.s[0] ) {
            const uint32_t age = static_cast<uint32_t>( from / 1000 ) - _rise.since;
            if ( const int up = static_cast<int>( age / 50 ) * 2; up != _rise.up || age > 1500 ) {
                const Box was = riseAt();
                _rise.up = up;
                if ( age > 1500 )
                    _rise.s[0] = 0;
                paint( was.with( riseAt() ) );
                some = true;
            }
        }
        while ( _view->dirty( b ) ) {
            paint( b );
            some = true;
        }
        while ( h3::nowUs() - from < us && _view->step( ms, b ) ) {
            paint( b );
            some = true;
        }
        return some;
    }
}
