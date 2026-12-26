/*
 * pico-heroes - see h1.h: the game's screen. The map is drawn a band at a time in fast memory and copied out whole, so that nothing
 * half drawn is seen; scrolled, what stays is moved and only the new edge is drawn.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h1
{
    constexpr Box Show::WINDOW, Show::SMALL, Show::STATUS;

    namespace
    {
        constexpr int BUTTON_W = 48, BUTTON_H = 36, ACROSS = 3, BUTTONS_X = 480, BUTTONS_Y = 320;
        constexpr int DOT = 2; /* a cell on the small map */
        constexpr uint8_t RADAR = 191, NOBODYS = 10;
        /* the small map's colours: water, grass, snow, swamp, rock, desert, dirt; 20 tiles each. Under a mountain or a tree the one 3 further */
        constexpr uint8_t GROUND[7] = { 82, 99, 7, 180, 26, 123, 55 };
        constexpr int SHADE = 3;
    }

    bool Show::open( const Agg & a, const View & v, const Map & m, uint8_t * const screen, uint8_t * const band )
    {
        close();
        _agg = &a;
        _view = &v;
        _map = &m;
        _screen = screen;
        _band = band;
        _small = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
        const bool ok = _small && _buttons.load( a, "advbtns.icn" ) && _buttons.count() >= 2 * BUTTONS && _radar.load( a, "radar.icn" ) && _radar.count() > 1 && _stone.load( a, "stonback.icn" )
                        && _sun.load( a, "sunmoon.icn" ) && _sun.count() > 4 && _font.load( a, "font.icn" ) && _little.load( a, "smalfont.icn" );
        if ( !ok ) {
            close();
            return false;
        }
        _x = _y = 0;
        _tick = 0;
        _day = 1;
        _pressed = NONE;
        smallMake();
        return true;
    }
    void Show::close()
    {
        bigFree( _small );
        _small = nullptr;
        for ( Icn * const i : { &_buttons, &_radar, &_stone, &_sun } )
            i->drop();
        _font.drop();
        _little.drop();
        _view = nullptr;
    }

    /* ---- the map ---- */
    void H3_FAST( Show::part )( const Box & b )
    {
        const int w = b.x1 - b.x0;
        if ( w <= 0 )
            return;
        const int rows = VIEW * BAND / w;
        for ( int y = b.y0; y < b.y1; y += rows ) {
            const int h = std::min( rows, b.y1 - y );
            _view->draw( { _band, w, { _x + b.x0, _y + y, _x + b.x1, _y + y + h } }, _tick );
            for ( int j = 0; j < h; ++j )
                memcpy( _screen + ( WINDOW.y0 + y + j ) * W + WINDOW.x0 + b.x0, _band + j * w, w );
        }
    }

    void H3_FAST( Show::go )( int x, int y )
    {
        x = std::clamp( x, 0, WHOLE - VIEW );
        y = std::clamp( y, 0, WHOLE - VIEW );
        const int dx = x - _x, dy = y - _y;
        if ( !dx && !dy )
            return;
        _x = x;
        _y = y;
        const int ax = std::abs( dx ), ay = std::abs( dy );
        if ( ax >= VIEW || ay >= VIEW )
            part( { 0, 0, VIEW, VIEW } );
        else {
            uint8_t * const corner = _screen + WINDOW.y0 * W + WINDOW.x0;
            const int n = VIEW - ay;
            for ( int i = 0; i < n; ++i ) {
                const int j = dy > 0 ? i : n - 1 - i; /* the row it comes to, from the side it comes from */
                uint8_t * const to = corner + ( dy > 0 ? j : j + ay ) * W;
                memmove( to + ( dx < 0 ? ax : 0 ), to + dy * W + ( dx > 0 ? ax : 0 ), VIEW - ax );
            }
            const int y0 = dy < 0 ? ay : 0, y1 = dy > 0 ? VIEW - ay : VIEW;
            if ( ay )
                part( dy > 0 ? Box{ 0, y1, VIEW, VIEW } : Box{ 0, 0, VIEW, y0 } );
            if ( ax )
                part( dx > 0 ? Box{ VIEW - ax, y0, VIEW, y1 } : Box{ 0, y0, ax, y1 } );
        }
        small();
    }

    void H3_FAST( Show::step )( uint32_t tick )
    {
        if ( tick == _tick )
            return;
        const uint32_t asked = tick == _tick + 1 ? tick : tick & ~1u; /* after a gap the slow ones have moved too */
        _tick = tick;
        const Box on = { 0, 0, VIEW, VIEW };
        const int x0 = std::max( _x / TILE - 1, 0 ), y0 = _y / TILE, x1 = std::min( ( _x + VIEW - 1 ) / TILE, SIZE - 1 ), y1 = std::min( ( _y + VIEW - 1 ) / TILE + 1, SIZE - 1 );
        for ( int y = y0; y <= y1; ++y )
            for ( int x = x0; x <= x1; ++x ) {
                Box b;
                if ( !_view->moves( x, y, asked, b ) )
                    continue;
                b = Box{ b.x0 - _x, b.y0 - _y, b.x1 - _x, b.y1 - _y }.cut( on );
                if ( b.empty() )
                    continue;
                part( b );
                ++redrawn;
            }
    }

    /* ---- the small map ---- */
    void Show::smallMake()
    {
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                const Cell & c = _map->at( x, y );
                const int group = c.group1 % 16;
                const bool under = c.sprite1 != NO_SPRITE && ( group == MOUNTAINS || group == TREES );
                _small[y * SIZE + x] = static_cast<uint8_t>( GROUND[std::min( c.ground / 20, 6 )] + ( under ? SHADE : 0 ) );
            }
        const auto block = [this]( const int x, const int y, const int w, const int h ) {
            for ( int j = std::max( y, 0 ); j < std::min( y + h, SIZE ); ++j )
                for ( int i = std::max( x, 0 ); i < std::min( x + w, SIZE ); ++i )
                    _small[j * SIZE + i] = NOBODYS;
        };
        for ( int i = 0; i < _map->towns; ++i )
            block( _map->town[i].x - 2, _map->town[i].y - 1, 4, 2 );
        for ( int i = 0; i < _map->mines; ++i )
            block( _map->mine[i].x, _map->mine[i].y, 2, 1 );
    }

    void Show::small()
    {
        constexpr int SIDE = SIZE * DOT, ROWS = VIEW * BAND / SIDE;
        static_assert( ROWS >= SIDE, "the small map is drawn at once" );
        for ( int y = 0; y < SIDE; ++y ) {
            uint8_t * const to = _band + y * SIDE;
            const uint8_t * const from = _small + y / DOT * SIZE;
            for ( int x = 0; x < SIDE; ++x )
                to[x] = from[x / DOT];
        }
        /* the dashes go around the 28 points the window is */
        drawPlain( { _band, SIDE, { 0, 0, SIDE, SIDE } }, _radar.frame( 1 ), _x * DOT / TILE - 1, _y * DOT / TILE - 1, RADAR );
        for ( int y = 0; y < SIDE; ++y )
            memcpy( _screen + ( SMALL.y0 + y ) * W + SMALL.x0, _band + y * SIDE, SIDE );
    }
    bool Show::smallAt( const int x, const int y, int & toX, int & toY )
    {
        if ( x < SMALL.x0 || y < SMALL.y0 || x >= SMALL.x1 || y >= SMALL.y1 )
            return false;
        toX = std::clamp( ( x - SMALL.x0 ) * TILE / DOT - VIEW / 2, 0, WHOLE - VIEW );
        toY = std::clamp( ( y - SMALL.y0 ) * TILE / DOT - VIEW / 2, 0, WHOLE - VIEW );
        return true;
    }

    /* ---- the rest ---- */
    void Show::button( const int i )
    {
        const int x = BUTTONS_X + i % ACROSS * BUTTON_W, y = BUTTONS_Y + i / ACROSS * BUTTON_H;
        h1::draw( { _screen, W, { 0, 0, W, H } }, _buttons.frame( i * 2 + ( i == _pressed ) ), x, y );
    }
    int Show::buttonAt( const int x, const int y )
    {
        const int i = ( x - BUTTONS_X ) / BUTTON_W, j = ( y - BUTTONS_Y ) / BUTTON_H;
        return x < BUTTONS_X || y < BUTTONS_Y || i >= ACROSS || j * ACROSS + i >= BUTTONS ? NONE : j * ACROSS + i;
    }
    void Show::press( const int i )
    {
        const int was = _pressed;
        if ( i == was )
            return;
        _pressed = i;
        if ( was != NONE )
            button( was );
        if ( i != NONE )
            button( i );
    }
    void Show::day( const int n )
    {
        _day = std::max( n, 1 );
        status();
    }
    void Show::status()
    {
        const Canvas c = { _screen, W, { 0, 0, W, H } };
        const int n = _day - 1, of = n % 7, week = n / 7 % 4, middle = ( STATUS.x0 + STATUS.x1 ) / 2 - 3;
        h1::draw( c, _stone.frame( 0 ), STATUS.x0, STATUS.y0 );
        h1::draw( c, _sun.frame( of ? 0 : week + 1 ), STATUS.x0, STATUS.y0 ); /* the sun, or the moon a week begins with */
        char s[40];
        snprintf( s, sizeof s, "Month: %d  Week: %d", n / 28 + 1, week + 1 );
        _little.middle( c, middle, STATUS.y0 + 36, s );
        snprintf( s, sizeof s, "Day: %d", of + 1 );
        _font.middle( c, middle - 1, STATUS.y0 + 55, s );
    }

    void Show::all()
    {
        uint32_t size = 0;
        uint8_t * const frame = _agg->load( "bord.bmp", size );
        if ( frame && size >= 6u + W * H && le2( frame + 2 ) == W && le2( frame + 4 ) == H )
            memcpy( _screen, frame + 6, W * H );
        else
            memset( _screen, 0, W * H );
        bigFree( frame );
        part( { 0, 0, VIEW, VIEW } );
        small();
        for ( int i = 0; i < BUTTONS; ++i )
            button( i );
        status();
    }
}
