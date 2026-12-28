/*
 * pico-heroes - see h4.h: the screen's picture of the map. It is kept in 256 colours; what is drawn goes through a small canvas of
 * 16 bits, for a whole one has no room in the fast memory.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "files.h"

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
        _menu = nullptr;
        _deal = nullptr;
        _panel = nullptr;
        _rise = {};
    }

    /* ---- where the map is on the screen, and what stands around it ---- */
    namespace
    {
        const Box WHOLE{ 0, 0, SHOW_W, SHOW_H };
        const Box AROUND[] = { { 0, 0, SHOW_W, 16 }, { 0, 16, 16, SHOW_H }, { 390, 16, SHOW_W, SHOW_H }, { 71, 415, 390, SHOW_H }, { 16, 464, 71, SHOW_H } };
    }
    const Box & Show::window( const int i ) const
    {
        return _panel ? Panel::WINDOW[i] : WHOLE;
    }
    int Show::windows() const
    {
        return _panel ? Panel::WINDOWS : 1;
    }
    Box Show::on() const
    {
        Box b = window();
        for ( int i = 1; i < windows(); ++i )
            b = b.with( window( i ) );
        return b.moved( _x - window().x0, _y - window().y0 );
    }

    /* all of it is the map, or none; in the screen's pixels */
    void Show::part( const Box & all, const bool map )
    {
        if ( all.empty() )
            return;
        /* squares, or as near to them as the canvas has room for: a cell is drawn anew in each it touches */
        const int w = all.x1 - all.x0, h = all.y1 - all.y0, dx = _x - window().x0, dy = _y - window().y0;
        const int wide = std::min( w, std::max( 128, CANVAS / h ) ), high = std::min( h, CANVAS / wide );
        for ( int y = all.y0; y < all.y1; y += high )
            for ( int x = all.x0; x < all.x1; x += wide ) {
                const Canvas on{ _canvas, x, y, std::min( wide, all.x1 - x ), std::min( high, all.y1 - y ) };
                const Canvas c{ _canvas, x + dx, y + dy, on.w, on.h };
                _to = _screen + y * SHOW_W + x;
                if ( !_over || !_over->covers( on.box() ) ) {
                    if ( map && !_hidden )
                        _view->draw( c );
                    else
                        memset( _canvas, 0, on.w * on.h * sizeof *_canvas );
                }
                if ( map && !_hidden ) {
                    if ( _rise.s[0] )
                        _font->draw( c, _rise.x, _rise.y - _rise.up, _rise.s, 0xFFFF );
                    for ( int i = 0; _font && i < LINES; ++i )
                        if ( _line[i][0] )
                            _font->draw( c, _x + 8, _y + 6 + i * _font->height(), _line[i], 0xFFFF );
                }
                if ( _panel && !_hidden && ( !map || y >= window().y1 ) )
                    _panel->draw( on );
                if ( _menu )
                    _menu->draw( on );
                if ( _deal )
                    _deal->draw( on );
                if ( _over )
                    _over->draw( on );
                given( map ? c : on );
                h3::alive();
            }
    }
    /* where it is on the screen is told by the canvas: of the map's picture, or of the screen itself */
    void Show::given( const Canvas & c )
    {
        if ( !h3::paletteCounting() )
            return toPalette( c, _to, SHOW_W );
        for ( int i = 0; i < c.w * c.h; i += 2 )
            h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
    }
    void Show::deal( const Deal * const d )
    {
        Box at;
        if ( _deal && _deal->looks( at ) )
            _view->look( _look, _level );
        _deal = d;
        if ( const Spot * const s = d ? d->looks( at ) : nullptr ) {
            const int x = _map->x( s->row, s->column ), y = _map->y( s->row, s->column ) + 16, w = at.x1 - at.x0, h = at.y1 - at.y0;
            _view->look( { x - w / 2 - 96, y - h / 2 - 96, x + w / 2 + 96, y + h / 2 + 96 }, s->level );
        }
    }
    /* the land around what is buried, in grey */
    void Show::land()
    {
        Box at;
        const Spot * const s = _deal ? _deal->looks( at ) : nullptr;
        if ( !s )
            return;
        const int dx = _map->x( s->row, s->column ) - ( at.x0 + at.x1 ) / 2, dy = _map->y( s->row, s->column ) + 16 - ( at.y0 + at.y1 ) / 2;
        static_assert( 128 * 64 <= CANVAS );
        for ( int y = at.y0; y < at.y1; y += 64 )
            for ( int x = at.x0; x < at.x1; x += 128 ) {
                const Canvas c{ _canvas, x + dx, y + dy, std::min( 128, at.x1 - x ), std::min( 64, at.y1 - y ) };
                _view->draw( c );
                for ( int i = 0; i < c.w * c.h; ++i ) {
                    const uint32_t v = c.px[i], g = ( ( v >> 11 ) * 2 * 5 + ( v >> 5 & 63 ) * 9 + ( v & 31 ) * 2 * 2 ) >> 4;
                    c.px[i] = static_cast<uint16_t>( ( g >> 1 ) << 11 | g << 5 | g >> 1 );
                }
                _to = _screen + y * SHOW_W + x;
                given( c );
                h3::alive();
            }
    }
    void Show::paint( const Box & b )
    {
        const Box at = b.moved( window().x0 - _x, window().y0 - _y );
        for ( int i = 0; i < windows(); ++i )
            part( at.cut( window( i ) ), true );
    }
    void Show::screen( const Box & b )
    {
        for ( int i = 0; i < windows(); ++i )
            part( b.cut( window( i ) ), true );
        for ( int i = 0; _panel && i < static_cast<int>( sizeof AROUND / sizeof *AROUND ); ++i )
            part( b.cut( AROUND[i] ), false );
        land();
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
        screen( WHOLE );
    }

    void Show::go( int x, int y, const int level )
    {
        const Box at = window();
        const int W = at.x1 - at.x0, H = at.y1 - at.y0;
        x = std::clamp( x, 0, std::max( 0, _map->size * 32 - W ) );
        y = std::clamp( y, 0, std::max( 0, _map->size * 16 - H ) );
        const int dx = x - _x, dy = y - _y;
        if ( level != _level )
            for ( Box none; _view->veiled( {}, none ); ) /* all of it is drawn anew */
                ;
        const bool anew = !_drawn || level != _level || std::abs( dx ) >= W || std::abs( dy ) >= H;
        if ( !anew && !dx && !dy )
            return;
        const Box was = wordsAt(); /* where they are in the map's picture */
        _x = x;
        _y = y;
        const Box now = on(), in = now.cut( _look );
        if ( level != _level || in.x0 != now.x0 || in.y0 != now.y0 || in.x1 != now.x1 || in.y1 != now.y1 || in.empty() ) {
            _look = { now.x0 - 96, now.y0 - 96, now.x1 + 96, now.y1 + 96 };
            _view->look( _look, level );
        }
        const bool other = level != _level;
        _level = level;
        if ( !_drawn )
            return all();
        if ( anew || other ) {
            paint( now );
            return;
        }
        const int w = W - std::abs( dx ), h = H - std::abs( dy );
        uint8_t * const corner = _screen + at.y0 * SHOW_W + at.x0;
        const uint8_t * const from = corner + std::max( dy, 0 ) * SHOW_W + std::max( dx, 0 );
        uint8_t * const to = corner + std::max( -dy, 0 ) * SHOW_W + std::max( -dx, 0 );
        for ( int j = 0; j < h; ++j ) {
            const int row = dy > 0 ? j : h - 1 - j;
            memmove( to + row * SHOW_W, from + row * SHOW_W, w );
        }
        if ( dy )
            part( Box{ at.x0, dy > 0 ? at.y1 - dy : at.y0, at.x1, dy > 0 ? at.y1 : at.y0 - dy }, true );
        const int y0 = dy < 0 ? at.y0 - dy : at.y0, y1 = dy > 0 ? at.y1 - dy : at.y1;
        if ( dx )
            part( Box{ dx > 0 ? at.x1 - dx : at.x0, y0, dx > 0 ? at.x1 : at.x0 - dx, y1 }, true );
        for ( int i = 1; i < windows(); ++i ) /* the panel lies over a part of these */
            part( window( i ), true );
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
        while ( h3::nowUs() - from < us && _view->veiled( on(), b ) ) {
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
