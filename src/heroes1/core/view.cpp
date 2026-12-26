/*
 * pico-heroes - see h1.h: the picture of a map. In the game's own order: the ground of all cells with what lies flat on it, the lower
 * pictures of the first row; then row by row its monsters with the upper pictures, and the lower pictures of the row after it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstring>

namespace h1
{
    namespace
    {
        const char * const NAMES[GROUPS] = { "obj32-00.icn", "obj32-01.icn", "obj32-02.icn", "obj32-03.icn", "obj32-04.icn", "obj32-05.icn", "obj32-06.icn", "obj32-07.icn",
                                             "mtn32.icn", "tree32.icn", "town32.icn", "rsrc32.icn", "mons32.icn", "art32.icn", "flag32.icn" };
        constexpr int POSES = 7, STEPS = 6; /* a monster's last pose is for its attack */
        constexpr int RISE = 5, REACH = 1;  /* a monster stands so many points higher, and may reach into the next cell */

        /* the violet plates of the editor, for what is left to chance */
        bool plate( const int group, const int n )
        {
            return ( group == TOWNS_ && n >= 96 ) || ( group == THINGS && n >= 84 ) || ( group == MONSTERS && n >= CREATURES ) || ( group == ARTIFACTS && n >= 37 );
        }
    }

    bool View::open( const Agg & a, const Map & m )
    {
        close();
        _map = &m;
        uint32_t size = 0;
        _ground = a.load( "ground32.til", size );
        _grounds = _ground && size >= 6 ? static_cast<int>( le2( _ground ) ) : 0;
        bool ok = _grounds && le2( _ground + 2 ) == TILE && le2( _ground + 4 ) == TILE && size >= 6u + _grounds * TILE * TILE;
        for ( int i = 0; i < GROUPS && ok; ++i ) {
            ok = _icn[i].load( a, NAMES[i] );
            alive();
        }
        ok = ok && _monster.load( a, "minimon.icn" ) && _monster.count() >= CREATURES * POSES;
        if ( !ok )
            close();
        return ok;
    }
    void View::close()
    {
        for ( Icn & i : _icn )
            i.drop();
        _monster.drop();
        bigFree( _ground );
        _ground = nullptr;
        _grounds = 0;
        _map = nullptr;
    }

    void H3_FAST( View::sprite )( const Canvas & c, const Icn & i, const int n, const int x, const int y ) const
    {
        if ( n < i.count() )
            h1::draw( c, i.frame( n ), x * TILE, y * TILE );
        else
            ++missing;
    }

    void H3_FAST( View::layer )( const Canvas & c, const int x, const int y, const int which, const uint32_t tick ) const
    {
        const Cell & e = _map->at( x, y );
        const int n = which == 1 ? e.sprite1 : e.sprite2, group = ( which == 1 ? e.group1 : e.group2 ) % 16;
        const bool flat = which == 1 && e.flags & FLAT;
        if ( n != NO_SPRITE && group < GROUPS && group != MONSTERS && !flat && !plate( group, n ) ) {
            sprite( c, _icn[group], n, x, y );
            if ( e.flags & ( which == 1 ? MOVES1 : MOVES2 ) ) /* what moves is drawn over what stands */
                sprite( c, _icn[group], n + 1 + static_cast<int>( tick % STEPS ), x, y );
        }
        if ( which == 1 && e.flags & LOADED )
            sprite( c, _icn[THINGS], e.load_, x, y );
    }

    void H3_FAST( View::draw )( const Canvas & c, const uint32_t tick ) const
    {
        const auto cell = []( const int v ) { return std::clamp( v >= 0 ? v / TILE : -1, -1, SIZE - 1 ); };
        const int x0 = cell( c.box.x0 ), y0 = cell( c.box.y0 ), x1 = cell( c.box.x1 - 1 ), y1 = cell( c.box.y1 - 1 );
        const int fx = std::max( x0, 0 ), fy = std::max( y0, 0 );
        if ( c.box.x0 < 0 || c.box.y0 < 0 || c.box.x1 > WHOLE || c.box.y1 > WHOLE ) /* there is nothing beyond */
            for ( int y = c.box.y0; y < c.box.y1; ++y )
                memset( c.px + ( y - c.box.y0 ) * c.stride, 0, c.box.x1 - c.box.x0 );
        for ( int y = fy; y <= y1; ++y )
            for ( int x = fx; x <= x1; ++x ) {
                const Cell & e = _map->at( x, y );
                const Box b = Box{ x * TILE, y * TILE, x * TILE + TILE, y * TILE + TILE }.cut( c.box );
                const uint8_t * const tile = _ground + 6 + std::min<int>( e.ground, _grounds - 1 ) * TILE * TILE;
                for ( int j = b.y0; j < b.y1; ++j ) {
                    const int row = e.flags & FLIP_Y ? TILE - 1 - ( j - y * TILE ) : j - y * TILE;
                    uint8_t * const to = c.px + ( j - c.box.y0 ) * c.stride + b.x0 - c.box.x0;
                    const uint8_t * const from = tile + row * TILE;
                    if ( e.flags & FLIP_X )
                        for ( int i = b.x0; i < b.x1; ++i )
                            to[i - b.x0] = from[TILE - 1 - ( i - x * TILE )];
                    else
                        memcpy( to, from + b.x0 - x * TILE, b.x1 - b.x0 );
                }
                if ( e.flags & FLAT && e.sprite1 != NO_SPRITE && e.group1 % 16 < GROUPS && !plate( e.group1 % 16, e.sprite1 ) )
                    sprite( c, _icn[e.group1 % 16], e.sprite1, x, y );
            }
        for ( int x = fx; x <= x1; ++x )
            layer( c, x, fy, 1, tick );
        for ( int y = fy; y <= std::min( y1 + 1, SIZE - 1 ); ++y ) {
            for ( int x = std::max( fx - REACH, 0 ); x <= x1; ++x ) {
                const Cell & e = _map->at( x, y );
                if ( e.kind == A_MONSTER && e.sprite1 < CREATURES )
                    h1::draw( c, _monster.frame( e.sprite1 * POSES + static_cast<int>( tick / 2 % STEPS ) ), x * TILE, y * TILE - RISE );
                layer( c, x, y, 2, tick );
            }
            if ( y < y1 + 1 && y + 1 < SIZE )
                for ( int x = fx; x <= x1; ++x )
                    layer( c, x, y + 1, 1, tick );
        }
    }

    bool View::moves( const int x, const int y, const uint32_t tick, Box & b ) const
    {
        const Cell & e = _map->at( x, y );
        b = { x * TILE, y * TILE, x * TILE + TILE, y * TILE + TILE };
        if ( e.kind == A_MONSTER && e.sprite1 < CREATURES && !( tick & 1 ) ) { /* on the other ticks what is over it may move */
            b = { x * TILE, y * TILE - RISE, x * TILE + 2 * TILE, y * TILE + TILE };
            return true;
        }
        return ( e.flags & MOVES1 && e.sprite1 != NO_SPRITE && !( e.flags & FLAT ) ) || ( e.flags & MOVES2 && e.sprite2 != NO_SPRITE );
    }
}
