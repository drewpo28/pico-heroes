/*
 * pico-heroes - see h4.h: the screen's picture of the map. It is kept in 256 colours; what is drawn goes through a small canvas of
 * 16 bits, for a whole one has no room in the fast memory.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "files.h"
#include "curtain.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    void toPaletteFast( const Canvas & c, uint8_t * out, int stride );
    void H3_FAST( toPaletteFast )( const Canvas & c, uint8_t * const out, const int stride )
    {
        /* what is between two colours of the palette becomes a pattern of both: a little is added, in 5 bits a channel. The three channels are added
           to at once, each in a byte of its own, in halves of the 5 bits so that the mean stays */
        static const uint8_t pattern[4][4] = { { 0, 2, 0, 3 }, { 3, 1, 2, 1 }, { 1, 3, 0, 2 }, { 2, 0, 3, 1 } };
        const uint8_t * const table = h3::blendTo;
        const auto one = [table]( const uint32_t v, const uint32_t d ) __attribute__( ( always_inline ) ) -> uint32_t {
            uint32_t w = ( v & 0xF800 ) << 8 | ( v & 0x07E0 ) << 5 | ( v & 0x1F ) << 3;
#ifdef __ARM_FEATURE_SIMD32
            __asm__( "uqadd8 %0, %0, %1" : "+r"( w ) : "r"( d ) );
#else
            const auto most = []( const uint32_t is ) { return is > 255 ? 255u : is; };
            w = most( ( w >> 16 & 255 ) + ( d & 255 ) ) << 16 | most( ( w >> 8 & 255 ) + ( d & 255 ) ) << 8 | most( ( w & 255 ) + ( d & 255 ) );
#endif
            const uint32_t is = table[( w >> 19 & 31 ) << 10 | ( w >> 11 & 31 ) << 5 | ( w >> 3 & 31 )];
            return v ? is : 0;
        };
        for ( int j = 0; j < c.h; ++j ) {
            const uint16_t * p = c.px + j * c.w;
            const uint8_t * const add = pattern[( c.y + j ) & 3];
            uint8_t *to = out + j * stride, *const end = to + c.w;
            uint32_t d[4];
            for ( int i = 0; i < 4; ++i )
                d[i] = add[( c.x + i ) & 3] * 0x040404u;
            const uint32_t d0 = d[0], d1 = d[1], d2 = d[2], d3 = d[3];
            for ( ; to + 4 <= end; to += 4, p += 4 ) {
                const uint32_t v = one( p[0], d0 ) | one( p[1], d1 ) << 8 | one( p[2], d2 ) << 16 | one( p[3], d3 ) << 24;
                __builtin_memcpy( to, &v, 4 );
            }
            for ( int i = 0; to < end; ++i )
                *to++ = static_cast<uint8_t>( one( *p++, d[i] ) );
        }
    }

    Strip strip H3_COLD;
    void Strip::draw( const Canvas & c ) const
    {
        if ( !font || c.y >= HIGH || h3::paletteCounting() )
            return;
        static const int16_t AT[CELLS + 1] = { 0, 78, 200, 312, 436, 560, SHOW_W };
        for ( int y = c.y; y < std::min( c.y + c.h, HIGH ); ++y )
            for ( int x = c.x; x < c.x + c.w; ++x )
                *c.at( x, y ) = y == HIGH - 1 ? 0x6A84 : 0x1061;
        for ( int i = 0; i < CELLS; ++i ) {
            if ( AT[i] >= c.x + c.w || AT[i + 1] <= c.x )
                continue;
            const int wide = name[i] && *name[i] ? font->width( name[i] ) + 5 : 0, y = ( HIGH - 1 - font->height() ) / 2;
            const int x = std::max<int>( AT[i] + 2, ( AT[i] + AT[i + 1] - wide - font->width( value[i] ) ) / 2 );
            if ( wide )
                font->draw( c, x, y, name[i], 0xE5AD );
            font->draw( c, x + wide, y, value[i], 0xFFFF );
        }
    }
    void Show::strip()
    {
        if ( _drawn )
            screen( { 0, 0, SHOW_W, Strip::HIGH } );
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
        for ( auto & r : _rise )
            r = {};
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
        const Box solid = _over ? _over->solid().cut( all ) : Box{};
        if ( !solid.empty() && ( solid.x0 != all.x0 || solid.y0 != all.y0 || solid.x1 != all.x1 || solid.y1 != all.y1 ) ) { /* what the window hides is a part of its own */
            for ( const Box & b : { Box{ all.x0, all.y0, all.x1, solid.y0 }, Box{ all.x0, solid.y0, solid.x0, solid.y1 }, solid, Box{ solid.x1, solid.y0, all.x1, solid.y1 }, Box{ all.x0, solid.y1, all.x1, all.y1 } } )
                part( b, map );
            return;
        }
        /* squares, or as near to them as the canvas has room for: a cell is drawn anew in each it touches */
        const int w = all.x1 - all.x0, h = all.y1 - all.y0, dx = _x - window().x0, dy = _y - window().y0;
        const int wide = std::min( w, std::max( 128, CANVAS / h ) ), high = std::min( h, CANVAS / wide );
        for ( int y = all.y0; y < all.y1; y += high )
            for ( int x = all.x0; x < all.x1; x += wide ) {
                const Canvas on{ _canvas, x, y, std::min( wide, all.x1 - x ), std::min( high, all.y1 - y ) };
                const Canvas c{ _canvas, x + dx, y + dy, on.w, on.h };
                _to = _screen + y * SHOW_W + x;
                /* with few grounds left the land under a window is read from the card ground by ground: the window stands on black then */
                const bool bare = _deal && _bare && !Box{ x, y, x + on.w, y + on.h }.cut( _deal->box() ).empty();
                if ( solid.empty() ) {
                    if ( map && !_hidden && !bare )
                        _view->draw( c );
                    else
                        memset( _canvas, 0, on.w * on.h * sizeof *_canvas );
                }
                if ( map && !_hidden && solid.empty() ) {
                    for ( const auto & r : _rise )
                        if ( r.s[0] )
                            _big.draw( c, r.x - r.up, r.y - r.up, r.s, 0xFFFF );
                    for ( int i = 0; _font && i < LINES; ++i )
                        if ( _line[i][0] )
                            _font->draw( c, _x + 8, _y + 6 + i * _font->height(), _line[i], 0xFFFF );
                }
                if ( _panel && !_hidden && solid.empty() && ( !map || y >= window().y1 ) )
                    _panel->draw( on );
                if ( _menu && solid.empty() )
                    _menu->draw( on );
                if ( _deal && solid.empty() )
                    _deal->draw( on );
                if ( _over )
                    _over->draw( on );
                if ( !_hidden )
                    h4::strip.draw( on );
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
        _bare = false;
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
        const Change change( _deal ? Box{} : b, _screen ); /* a deal may paint the land over itself */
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

    Box Show::riseAt( const int i ) const
    {
        const auto & r = _rise[i];
        return r.s[0] ? Box{ r.x - r.up - 2, r.y - r.up - 2, r.x - r.up + _big.width( r.s ) + 4, r.y - r.up + _big.height() + 4 } : Box{};
    }
    /* words over the map that drift away; the oldest makes room */
    void Show::rise( const Store & store, const int x, const int y, const char * const s )
    {
        if ( !*s ) { /* all of them are gone */
            for ( int i = 0; i < RISES; ++i ) {
                const Box was = riseAt( i );
                _rise[i].s[0] = 0;
                if ( !was.empty() )
                    paint( was );
            }
            return;
        }
        if ( !_big.is() && !_big.open( store, "font.prose_antique.20" ) )
            return;
        const uint32_t now = static_cast<uint32_t>( h3::nowUs() / 1000 );
        int i = 0;
        for ( int k = 0; k < RISES; ++k )
            if ( _rise[i].s[0] && ( !_rise[k].s[0] || now - _rise[k].since > now - _rise[i].since ) )
                i = k;
        const Box was = riseAt( i );
        auto & r = _rise[i];
        r.x = x - _big.width( s ) / 2;
        r.y = y - _big.height();
        r.up = 0;
        r.since = now;
        snprintf( r.s, sizeof r.s, "%s", s );
        if ( !was.empty() )
            paint( was );
        paint( riseAt( i ) );
    }

    void Show::all()
    {
        _drawn = true;
        screen( WHOLE );
    }

    void Show::again()
    {
        for ( Box none; _view->veiled( {}, none ); ) /* all of it is drawn anew */
            ;
        _view->look( _look, _level );
    }
    void Show::go( int x, int y, const int level )
    {
        const Box at = window();
        const int W = at.x1 - at.x0, H = at.y1 - at.y0;
        x = std::clamp( x, 0, std::max( 0, _map->size * 32 - W ) );
        y = std::clamp( y, -_view->above( level ), std::max( 0, _map->size * 16 - H ) ); /* the hills of the first rows are seen whole */
        const int dx = x - _x, dy = y - _y;
        if ( level != _level )
            for ( Box none; _view->veiled( {}, none ); ) /* all of it is drawn anew */
                ;
        /* what is mostly new is painted as a whole: then it is seen at once */
        const bool anew = !_drawn || level != _level || std::abs( dx ) >= W || std::abs( dy ) >= H || ( W - std::abs( dx ) ) * ( H - std::abs( dy ) ) * 3 < W * H * 2;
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
            const Change change( WHOLE, _screen );
            paint( now );
            return;
        }
        const int w = W - std::abs( dx ), h = H - std::abs( dy );
        uint8_t * const corner = curtainAt( _screen ) + at.y0 * SHOW_W + at.x0;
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
        if ( h4::strip.font && at.y0 < Strip::HIGH ) /* it was moved with the picture, too */
            paint( Box{ _x, _y + std::min( -dy, 0 ), _x + W, _y + std::max( -dy, 0 ) + Strip::HIGH } );
        /* the words were moved with the picture */
        if ( !was.empty() )
            paint( was.with( wordsAt() ) );
    }

    bool Show::step( const uint32_t ms, const uint32_t us )
    {
        const uint64_t from = h3::nowUs();
        bool some = false;
        Box b;
        for ( int i = 0; i < RISES; ++i ) {
            auto & r = _rise[i];
            if ( !r.s[0] )
                continue;
            const uint32_t age = static_cast<uint32_t>( from / 1000 ) - r.since;
            if ( const int up = static_cast<int>( age * 8 / 1000 ); up != r.up || age > 3000 ) {
                const Box was = riseAt( i );
                r.up = up;
                if ( age > 3000 )
                    r.s[0] = 0;
                paint( was.with( riseAt( i ) ) );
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
