/*
 * pico-heroes - see h1.h: the picture of a map. In the game's own order: the ground of all cells with what lies flat on it, the lower
 * pictures of the first row; then row by row its monsters and heroes with the upper pictures, and the lower pictures of the row after
 * it; the way of the hero and the fog over all.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstring>

namespace h1
{
    namespace
    {
        constexpr int STARS = 4; /* tiles of the dark */
        const char * const NAMES[GROUPS] = { "obj32-00.icn", "obj32-01.icn", "obj32-02.icn", "obj32-03.icn", "obj32-04.icn", "obj32-05.icn", "obj32-06.icn", "obj32-07.icn",
                                             "mtn32.icn", "tree32.icn", "town32.icn", "rsrc32.icn", "mons32.icn", "art32.icn", "flag32.icn" };
        constexpr int POSES = 7, STEPS = 6; /* a monster's last pose is for its attack */
        constexpr int FEET = 31, KEEL = 21, AXIS = 33; /* where a hero stands in his cell, and a ship, and about what they are mirrored */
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
        static const char * const HEROES_[ANY_SIDE + 1] = { "kngt32.icn", "sorc32.icn", "barb32.icn", "wrlk32.icn", "boat32.icn" };
        static const char * const COLOURS[PLAYERS] = { "b-flag32.icn", "g-flag32.icn", "r-flag32.icn", "y-flag32.icn" };
        static const char * const PENNANTS[PLAYERS] = { "b-bflg32.icn", "g-bflg32.icn", "r-bflg32.icn", "y-bflg32.icn" };
        constexpr int WALKS = 45, ARROWS = 28, EDGES = 34;
        _ground = a.load( "ground32.til", size );
        _grounds = _ground && size >= 6 ? static_cast<int>( le2( _ground ) ) : 0;
        bool ok = _grounds && le2( _ground + 2 ) == TILE && le2( _ground + 4 ) == TILE && size >= 6u + _grounds * TILE * TILE;
        for ( int i = 0; i < GROUPS && ok; ++i ) {
            ok = _icn[i].load( a, NAMES[i] );
            alive();
        }
        ok = ok && _monster.load( a, "minimon.icn" ) && _monster.count() >= CREATURES * POSES;
        for ( int i = 0; i <= ANY_SIDE && ok; ++i )
            ok = _hero[i].load( a, HEROES_[i] ) && _hero[i].count() >= WALKS;
        for ( int i = 0; i < PLAYERS && ok; ++i )
            ok = _colours[i].load( a, COLOURS[i] ) && _colours[i].count() >= WALKS && _pennant[i].load( a, PENNANTS[i] ) && _pennant[i].count() >= WALKS;
        ok = ok && _route.load( a, "route.icn" ) && _route.count() >= ARROWS && _edge.load( a, "clop32.icn" ) && _edge.count() >= EDGES;
        if ( ok ) {
            _stars = a.load( "clof32.til", size );
            ok = _stars && size >= 6u + STARS * TILE * TILE && le2( _stars ) == STARS;
        }
        if ( !ok )
            close();
        return ok;
    }
    void View::close()
    {
        for ( Icn & i : _icn )
            i.drop();
        for ( Icn & i : _hero )
            i.drop();
        for ( Icn & i : _colours )
            i.drop();
        for ( Icn & i : _pennant )
            i.drop();
        for ( Icn * const i : { &_monster, &_route, &_edge } )
            i->drop();
        bigFree( _ground );
        bigFree( _stars );
        _ground = _stars = nullptr;
        scene = {};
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

    /* the flags of towns are of the lower pictures, those of mines of the upper ones */
    void H3_FAST( View::flag )( const Canvas & c, const int x, const int y, const bool upper ) const
    {
        const int f = scene.flag ? scene.flag[x * SIZE + y] : 0;
        if ( f && ( f > 2 * PLAYERS ) == upper )
            sprite( c, _icn[FLAGS_], f - 1, x, y );
    }

    Box View::boxOf( const Actor & a )
    {
        if ( a.look == Actor::SHIP )
            return { a.x - 24, a.y - 30, a.x + 49, a.y + 24 }; /* -23 to 47, -29 to 22 */
        return { a.x - 10, a.y - 22, a.x + 44, a.y + 38 }; /* -9 to 42, -18 to 36 over all the frames */
    }
    void H3_FAST( View::hero )( const Canvas & c, const Actor & a ) const
    {
        const bool ship = a.look == Actor::SHIP;
        const Frame body = _hero[a.look].frame( a.frame );
        const int foot = a.y + ( ship ? KEEL : FEET );
        const auto one = [&]( const Frame & f ) {
            if ( a.mirror )
                drawMirror( c, f, a.x + AXIS - 1, foot );
            else
                h1::draw( c, f, a.x, foot );
        };
        one( body );
        if ( a.colour < PLAYERS ) /* a ship may be nobody's */
            one( ( ship ? _pennant : _colours )[a.colour].frame( a.frame ) );
    }

    /* the dark: stars, or its edge where one of the neighbours is known */
    void H3_FAST( View::fog )( const Canvas & c, const int x, const int y ) const
    {
        if ( !scene.dark( x, y ) )
            return;
        const auto known = [&]( const int dx, const int dy ) { return !scene.dark( x + dx, y + dy ); };
        const bool n = known( 0, -1 ), e = known( 1, 0 ), s = known( 0, 1 ), w = known( -1, 0 );
        const bool ne = known( 1, -1 ), se = known( 1, 1 ), sw = known( -1, 1 ), nw = known( -1, -1 );
        const int sides = n + e + s + w;
        const uint32_t some = static_cast<uint32_t>( x ) * 73856093u ^ static_cast<uint32_t>( y ) * 19349663u;
        int f = -1; /* of clop32 */
        bool mirror = false, corner = false;
        switch ( sides ) {
        case 1:
            f = s ? 4 : n ? 0 : 2;
            f += some & 1;
            mirror = w;
            break;
        case 2:
            if ( n && s )
                f = 29;
            else if ( e && w )
                f = 9;
            else {
                f = ( s ? 12 : 11 ) + ( some & 1 ) * 2;
                mirror = w;
            }
            break;
        case 3:
            f = !n ? 6 : !s ? 8 : 7;
            mirror = !w;
            if ( !n || !s )
                mirror = false;
            break;
        case 4:
            f = 10;
            break;
        default: { /* only corners: a whole tile with notches */
            static const struct
            {
                uint8_t frame;
                bool mirror;
            } NOTCH[16] = { /* north-west 1, north-east 2, south-west 4, south-east 8 */
                            { 0, false },  { 15, true },  { 15, false }, { 18, false }, { 22, true },  { 16, true },  { 17, false }, { 20, true },
                            { 22, false }, { 17, true },  { 16, false }, { 20, false }, { 23, false }, { 19, true }, { 19, false }, { 21, false } };
            const int k = nw + ne * 2 + sw * 4 + se * 8;
            if ( k ) {
                f = NOTCH[k].frame;
                mirror = NOTCH[k].mirror;
                corner = k == 1 || k == 2 || k == 4 || k == 8;
            }
        }
        }
        if ( f < 0 ) {
            const uint8_t * const tile = _stars + 6 + some % STARS * TILE * TILE;
            const Box b = Box{ x * TILE, y * TILE, x * TILE + TILE, y * TILE + TILE }.cut( c.box );
            for ( int j = b.y0; j < b.y1; ++j )
                memcpy( c.px + ( j - c.box.y0 ) * c.stride + b.x0 - c.box.x0, tile + ( j - y * TILE ) * TILE + b.x0 - x * TILE, b.x1 - b.x0 );
            return;
        }
        Frame p = _edge.frame( f );
        if ( corner )
            p.x = p.y = 0;
        if ( mirror )
            drawMirror( c, p, x * TILE + TILE - 1, y * TILE );
        else
            h1::draw( c, p, x * TILE, y * TILE );
    }

    void H3_FAST( View::ground )( const Canvas & c, const Box & cells, const bool all ) const /* the last cells are among them */
    {
        for ( int y = cells.y0; y <= cells.y1; ++y )
            for ( int x = cells.x0; x <= cells.x1; ++x ) {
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
                if ( all && e.flags & FLAT && e.sprite1 != NO_SPRITE && e.group1 % 16 < GROUPS && !plate( e.group1 % 16, e.sprite1 ) )
                    sprite( c, _icn[e.group1 % 16], e.sprite1, x, y );
            }
    }

    void H3_FAST( View::draw )( const Canvas & c, const uint32_t tick ) const
    {
        const auto cell = []( const int v ) { return std::clamp( v >= 0 ? v / TILE : -1, -1, SIZE - 1 ); };
        const int x0 = cell( c.box.x0 ), y0 = cell( c.box.y0 ), x1 = cell( c.box.x1 - 1 ), y1 = cell( c.box.y1 - 1 );
        const int fx = std::max( x0, 0 ), fy = std::max( y0, 0 );
        if ( c.box.x0 < 0 || c.box.y0 < 0 || c.box.x1 > WHOLE || c.box.y1 > WHOLE ) /* there is nothing beyond */
            for ( int y = c.box.y0; y < c.box.y1; ++y )
                memset( c.px + ( y - c.box.y0 ) * c.stride, 0, c.box.x1 - c.box.x0 );
        ground( c, { fx, fy, x1, y1 }, true );

        /* the heroes that reach into this piece; their cells may be beyond it */
        const Actor * near[MOST_HEROES + SHIPS];
        int nears = 0;
        for ( int i = 0; i < scene.actors && nears < MOST_HEROES + SHIPS; ++i )
            if ( !boxOf( scene.actor[i] ).cut( c.box ).empty() )
                near[nears++] = &scene.actor[i];
        const int ax = std::max( fx - ( nears ? 2 : REACH ), 0 ), bx = std::min( x1 + ( nears ? 2 : 0 ), SIZE - 1 );
        for ( int y = nears ? fy - 2 : fy - 1; y <= std::min( y1 + ( nears ? 2 : 1 ), SIZE - 1 ); ++y ) {
            if ( y >= 0 )
                for ( int k = ax; k <= bx; ++k ) {
                    const int x = scene.west ? ax + bx - k : k;
                    const bool in = x >= fx && x <= x1 && y >= fy && y <= y1;
                    const Cell & e = _map->at( x, y );
                    if ( e.kind == A_MONSTER && e.sprite1 < CREATURES )
                        h1::draw( c, _monster.frame( e.sprite1 * POSES + static_cast<int>( tick / 2 % STEPS ) ), x * TILE, y * TILE - RISE );
                    for ( int i = 0; i < nears; ++i )
                        if ( near[i]->cx == x && near[i]->cy == y )
                            hero( c, *near[i] );
                    if ( in ) {
                        layer( c, x, y, 2, tick );
                        flag( c, x, y, true );
                    }
                }
            if ( y + 1 >= fy && y + 1 <= y1 )
                for ( int x = fx; x <= x1; ++x ) {
                    layer( c, x, y + 1, 1, tick );
                    flag( c, x, y + 1, false );
                }
        }
        for ( int i = 0; i < scene.arrows; ++i ) {
            const Arrow & a = scene.arrow[i];
            if ( a.x < fx || a.x > x1 || a.y < fy || a.y > y1 )
                continue;
            if ( a.mirror )
                drawMirror( c, _route.frame( a.frame ), a.x * TILE + TILE - 1, a.y * TILE );
            else
                sprite( c, _route, a.frame, a.x, a.y );
        }
        if ( scene.seen )
            for ( int y = fy; y <= y1; ++y )
                for ( int x = fx; x <= x1; ++x )
                    fog( c, x, y );
    }

    void View::land( const Canvas & c, const int cross ) const
    {
        const auto cell = []( const int v ) { return std::clamp( v / TILE, 0, SIZE - 1 ); };
        const Box on = { cell( c.box.x0 ), cell( c.box.y0 ), cell( c.box.x1 - 1 ), cell( c.box.y1 - 1 ) };
        constexpr int LAVAS = 4;
        const auto rises = []( const uint8_t group ) { return group % 16 == LAVAS || group % 16 == MOUNTAINS || group % 16 == TREES; };
        ground( c, on, false );
        for ( int y = on.y0; y <= on.y1; ++y )
            for ( const int which : { 1, 2 } )
                for ( int x = on.x0; x <= on.x1; ++x ) {
                    const Cell & e = _map->at( x, y );
                    if ( const int n = which == 1 ? e.sprite1 : e.sprite2; n != NO_SPRITE && rises( which == 1 ? e.group1 : e.group2 ) && !( which == 1 && e.flags & FLAT ) )
                        sprite( c, _icn[( which == 1 ? e.group1 : e.group2 ) % 16], n, x, y );
                }
        constexpr int RED_CROSS = 13;
        if ( cross >= 0 )
            h1::draw( c, _route.frame( RED_CROSS ), cross / SIZE * TILE, cross % SIZE * TILE + 2 );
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
