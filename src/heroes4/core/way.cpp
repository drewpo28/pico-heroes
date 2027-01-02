/*
 * pico-heroes - see h4.h: where an army can go, and the cheapest way.
 *
 * What an object bars it bars by cells and by the sides between them; under and on a bridge a cell is two places. A ramp is the way
 * from one to the other. An object is entered over certain sides of its cells.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace h4
{
    const int8_t ROW_BY[DIRECTIONS] = { -1, -1, 0, 1, 1, 1, 0, -1 }, COLUMN_BY[DIRECTIONS] = { 0, 1, 1, 1, 0, -1, -1, -1 };

    namespace
    {
        /* of a cell; its sides: LEFT to the column before, RIGHT to the row before */
        enum : uint16_t
        {
            SOLID = 1, LEFT = 2, RIGHT = 4, LEFT_UP = 8, RIGHT_UP = 16, /* cannot be crossed on the ground, on a bridge */
            ENTRY = 32, IN_LEFT = 64, IN_RIGHT = 128,
            SPAN = 256, RAMP = 512, OPEN_LEFT = 1024, OPEN_RIGHT = 2048, /* a ramp begins there */
            HELD = 4096, HELD_UP = 16384 /* two bits each: who is there */
        };
        bool bit( const uint8_t * const p, const int i )
        {
            return p[i / 8] >> ( i % 8 ) & 1;
        }
    }

    struct Ways::Node
    {
        uint32_t cost;
        int16_t row, column;
        uint16_t left, heap; /* movement that day; its place there + 1 */
        uint8_t direction, flags;
    };
    namespace
    {
        enum : uint8_t { KNOWN = 1, UP = 2, SEA = 4, ENTERS = 8 };
    }

    int Ways::costOf( const int ground )
    {
        switch ( ground ) {
        case SWAMP:
            return 200;
        case SNOW:
            return 175;
        case SAND:
        case RIVER:
        case ICE:
            return 150;
        case ROUGH:
        case LAVA:
        case MAGIC_DEATH:
        case MAGIC_CHAOS:
        case MAGIC_MIGHT:
            return 125;
        default:
            return 100;
        }
    }

    uint16_t * Ways::at( const Spot & s )
    {
        const int i = s.level < _map->levels ? _map->index( s.row, s.column ) : -1;
        return i < 0 ? nullptr : _bits + _map->cells() * s.level + i;
    }
    uint16_t Ways::bits( const Spot & s ) const
    {
        const uint16_t * const p = const_cast<Ways *>( this )->at( s );
        return p ? *p : static_cast<uint16_t>( SOLID );
    }

    /* what an object bars */
    void Ways::stamp( const Thing & t, const Head & h, uint8_t * const heights )
    {
        const uint8_t * p = h.steps();
        const int rows = h.rows, columns = h.columns, left = rows * ( columns + 1 ), right = columns * ( rows + 1 );
        const auto bytes = []( const int n ) { return ( n + 7 ) / 8; };
        const uint8_t * const solid = p;
        p += bytes( rows * columns );
        const uint8_t * const inLeft = h.foot & TRIGGERS ? p : nullptr;
        p += h.foot & TRIGGERS ? bytes( left ) : 0;
        const uint8_t * const inRight = h.foot & TRIGGERS ? p : nullptr;
        p += h.foot & TRIGGERS ? bytes( right ) : 0;
        const uint8_t * const wallLeft = h.foot & WALLS ? p : nullptr;
        p += h.foot & WALLS ? bytes( left * 2 ) : 0;
        const uint8_t * const wallRight = h.foot & WALLS ? p : nullptr;
        p += h.foot & WALLS ? bytes( right * 2 ) : 0;
        const bool isRamp = t.kind == A_RAMP, isBridge = isRamp || t.kind == A_SPAN;
        const Map & m = *_map;
        for ( int i = 0; i <= rows; ++i )
            for ( int j = 0; j <= columns; ++j ) {
                const Spot s{ static_cast<int16_t>( t.row + i ), static_cast<int16_t>( t.column + j ), t.level, false };
                uint16_t * const c = at( s );
                if ( !c )
                    continue;
                const auto set = [c]( const bool is, const int what ) {
                    if ( is )
                        *c = static_cast<uint16_t>( *c | what );
                };
                const bool in = i < rows && j < columns, isSolid = in && bit( solid, j * rows + i );
                if ( i < rows ) { /* the side to the column before */
                    const int k = j * rows + i;
                    const bool up = wallLeft && bit( wallLeft, k * 2 ), down = wallLeft && bit( wallLeft, k * 2 + 1 );
                    set( up, LEFT_UP );
                    set( down || isSolid || ( j && bit( solid, ( j - 1 ) * rows + i ) ), LEFT );
                    set( inLeft && bit( inLeft, k ), IN_LEFT );
                    set( isRamp && ( j == 0 || j == columns ) && !down, OPEN_LEFT );
                }
                if ( j < columns ) { /* to the row before */
                    const int k = i * columns + j;
                    const bool up = wallRight && bit( wallRight, k * 2 ), down = wallRight && bit( wallRight, k * 2 + 1 );
                    set( up, RIGHT_UP );
                    set( down || isSolid || ( i && bit( solid, j * rows + i - 1 ) ), RIGHT );
                    set( inRight && bit( inRight, k ), IN_RIGHT );
                    set( isRamp && ( i == 0 || i == rows ) && !down, OPEN_RIGHT );
                }
                if ( !in )
                    continue;
                set( isSolid, SOLID );
                set( isBridge, SPAN );
                set( isRamp, RAMP );
                if ( inLeft ) {
                    const bool l = bit( inLeft, j * rows + i ), r = bit( inRight, i * columns + j ), l1 = bit( inLeft, ( j + 1 ) * rows + i ), r1 = bit( inRight, ( i + 1 ) * columns + j );
                    set( ( l && ( !j || isSolid ) ) || ( r && ( !i || isSolid ) ) || ( l1 && ( j + 1 == columns || isSolid ) ) || ( r1 && ( i + 1 == rows || isSolid ) ), ENTRY );
                }
            }
        if ( !( h.foot & HEIGHTS ) || !heights )
            return;
        int sum = 0, n = 0; /* it stands as View::standsAt() says, but the heights matter only for bridges, which have no flat cells */
        for ( int i = 0; i <= rows; ++i )
            for ( int j = 0; j <= columns; ++j )
                if ( m.corner( t.row + i, t.column + j ) )
                    sum += m.height( t.row + i, t.column + j, t.level ), ++n;
        const int stands = n ? ( sum + n / 2 ) / n : 0;
        for ( int i = 0; i <= rows; ++i )
            for ( int j = 0; j <= columns; ++j )
                if ( const int by = p[i * ( columns + 1 ) + j]; by && m.corner( t.row + i, t.column + j ) ) {
                    uint8_t & k = heights[( ( m.size + 1 ) * t.level + t.row + i ) * ( m.size + 2 ) + t.column + j];
                    k = static_cast<uint8_t>( std::clamp( stands + by, static_cast<int>( k ), 255 ) );
                }
    }

    namespace
    {
        /* _fast: the directions that are not barred, then */
        enum : uint16_t { SLOW = 256, WET = 512, COST = 10, ROAD = 14 }; /* a ramp is near; bits from which the cost (in 25) and the road are */
    }

    /* nobody goes into rock and lava: that is as a cell that an object bars */
    void Ways::rock( const int r, const int c, const int l )
    {
        const Map & m = *_map;
        const Cell * const k = m.cell( r, c, l );
        if ( !k || !( ( k->ground & 31 ) == LAVA_RIVER || ( k->over >> 2 & 3 && !( k->over >> 4 ) ) ) )
            return;
        const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( l ), false };
        uint16_t * p = at( s );
        *p = static_cast<uint16_t>( *p | SOLID | LEFT | RIGHT );
        if ( ( p = at( { static_cast<int16_t>( r + 1 ), s.column, s.level, false } ) ) )
            *p = static_cast<uint16_t>( *p | RIGHT );
        if ( ( p = at( { s.row, static_cast<int16_t>( c + 1 ), s.level, false } ) ) )
            *p = static_cast<uint16_t>( *p | LEFT );
    }

    void Ways::fast( const int r, const int c, const int l )
    {
        const Map & m = *_map;
        const int i = m.index( r, c );
        if ( i < 0 )
            return;
        const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( l ), false };
        const Cell & k = *m.cell( r, c, l );
        uint32_t is = ( bits( s ) & RAMP ? SLOW : 0 ) | ( sea( s ) ? WET : 0 ) | static_cast<uint32_t>( costOf( k.ground & 31 ) / 25 ) << COST | static_cast<uint32_t>( k.over & 3 ) << ROAD;
        for ( int d = 0; d < DIRECTIONS; ++d ) {
            const Spot to{ static_cast<int16_t>( r + ROW_BY[d] ), static_cast<int16_t>( c + COLUMN_BY[d] ), s.level, false };
            if ( m.index( to.row, to.column ) < 0 )
                continue;
            is |= ( bits( to ) & RAMP ? SLOW : 0 ) | ( wall( s, d ) ? 0 : 1u << d );
        }
        _fast[m.cells() * l + i] = static_cast<uint16_t>( is );
    }

    bool Ways::open( const Map & m, const View & v )
    {
        close();
        _map = &m;
        const uint32_t cells = m.cells() * m.levels, corners = ( m.size + 1 ) * ( m.size + 2 ) * m.levels;
        _bits = static_cast<uint16_t *>( bigAlloc( cells * sizeof *_bits ) );
        _fast = static_cast<uint16_t *>( bigAlloc( cells * sizeof *_fast ) );
        _guard = static_cast<uint8_t *>( bigAlloc( cells ) );
        uint8_t * const heights = static_cast<uint8_t *>( bigAlloc( corners ) );
        const auto fail = [&] {
            bigFree( heights );
            close();
            lastError = "no memory for the ways";
            return false;
        };
        if ( !_bits || !_fast || !_guard || !heights )
            return fail();
        memset( _bits, 0, cells * sizeof *_bits );
        memset( _guard, 0, cells );
        memset( heights, 0, corners );
        for ( uint32_t i = 0; i < m.things; ++i )
            if ( const Head * const h = v.headOf( m.thing[i] ); h && m.thing[i].kind != A_WAY )
                stamp( m.thing[i], *h, heights );
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c )
                    rock( r, c, l );
        uint32_t most = 0;
        for ( int turn = 0; turn < 2; ++turn ) {
            _bridges = 0;
            for ( int l = 0; l < m.levels; ++l ) {
                const uint32_t before = _bridges;
                for ( int r = 0; r < m.size; ++r )
                    for ( int c = 0; c < m.size; ++c ) {
                        const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( l ), true };
                        if ( !( bits( s ) & SPAN ) || m.index( r, c ) < 0 )
                            continue;
                        if ( turn ) {
                            int sum = 0;
                            for ( int k = 0; k < 4; ++k )
                                sum += heights[( ( m.size + 1 ) * l + r + ( k & 1 ) ) * ( m.size + 2 ) + c + ( k >> 1 )];
                            _bridge[_bridges] = { static_cast<uint16_t>( m.index( r, c ) ), s.level, static_cast<int16_t>( ( sum + 2 ) / 4 ) };
                        }
                        ++_bridges;
                    }
                most = std::max( most, _bridges - before );
            }
            if ( !turn && !( _bridge = static_cast<Bridge *>( bigAlloc( _bridges * sizeof( Bridge ) + 4 ) ) ) )
                return fail();
        }
        bigFree( heights );
        const uint32_t nodes = m.cells() + most;
        _nodes = nodes;
        if ( nodes > 65534 || !whole() ) {
            close();
            lastError = "no memory for the ways";
            return false;
        }
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c )
                    fast( r, c, l );
        return true;
    }

    void Ways::slim()
    {
        bigFree( _node );
        bigFree( _heap );
        _node = nullptr;
        _heap = nullptr;
    }
    bool Ways::spare()
    {
        if ( !_node || _searching )
            return false;
        slim();
        return true;
    }
    uint32_t Ways::holds() const
    {
        return _node ? _nodes * static_cast<uint32_t>( sizeof( Node ) + sizeof( uint16_t ) ) + 32 : 0;
    }
    bool Ways::whole()
    {
        if ( _node )
            return true;
        _searching = true; /* the second is not to take the first away: spare() */
        _node = static_cast<Node *>( bigAlloc( _nodes * sizeof( Node ) ) );
        _heap = static_cast<uint16_t *>( bigAlloc( _nodes * sizeof( uint16_t ) ) );
        _searching = false;
        if ( _node && _heap ) {
            memset( static_cast<void *>( _node ), 0, _nodes * sizeof( Node ) );
            _low = 1, _high = 0;
            return true;
        }
        slim();
        lastError = "no memory for the ways";
        return false;
    }

    void Ways::close()
    {
        for ( void * p : { static_cast<void *>( _bits ), static_cast<void *>( _fast ), static_cast<void *>( _guard ), static_cast<void *>( _bridge ), static_cast<void *>( _node ), static_cast<void *>( _heap ) } )
            bigFree( p );
        _bits = nullptr;
        _fast = nullptr;
        _guard = nullptr;
        _bridge = nullptr;
        _node = nullptr;
        _heap = nullptr;
        _bridges = 0;
    }

    const Ways::Bridge * Ways::bridgeAt( const Spot & s ) const
    {
        const int cell = _map->index( s.row, s.column );
        const Bridge * const end = _bridge + _bridges;
        const Bridge * const b = std::lower_bound( static_cast<const Bridge *>( _bridge ), end, cell, [&s]( const Bridge & a, const int c ) { return a.level != s.level ? a.level < s.level : a.cell < c; } );
        return b < end && b->level == s.level && b->cell == cell ? b : nullptr;
    }
    int Ways::node( const Spot & s ) const
    {
        if ( !s.up )
            return _map->index( s.row, s.column );
        const Bridge * const b = bridgeAt( s );
        const Bridge * first = _bridge;
        while ( b && first->level != s.level )
            ++first;
        return b ? static_cast<int>( _map->cells() + ( b - first ) ) : -1;
    }

    bool Ways::bridge( const Spot & s ) const
    {
        return _map->index( s.row, s.column ) >= 0 && bits( s ) & SPAN;
    }
    bool Ways::ramp( const Spot & s ) const
    {
        return _map->index( s.row, s.column ) >= 0 && bits( s ) & RAMP;
    }
    bool Ways::sea( const Spot & s ) const
    {
        const Cell * const c = _map->cell( s.row, s.column, s.level );
        return c && !s.up && ( c->ground & 31 ) == WATER;
    }
    bool Ways::blocked( const Spot & s ) const
    {
        return bits( s ) & SOLID && !s.up ? true : s.up && !( bits( s ) & SPAN );
    }
    bool Ways::there( const Spot & s ) const
    {
        return _map->index( s.row, s.column ) >= 0 && !blocked( s );
    }
    int Ways::height( const Spot & s ) const
    {
        if ( s.up )
            if ( const Bridge * const b = bridgeAt( s ) )
                return b->height;
        int sum = 0, n = 0;
        for ( int k = 0; k < 4; ++k )
            if ( const int r = s.row + ( k & 1 ), c = s.column + ( k >> 1 ); _map->corner( r, c ) )
                sum += _map->height( r, c, s.level ), ++n;
        return n ? ( sum + n / 2 ) / n : 0;
    }

    void Ways::hold( const Spot & s, const Held who )
    {
        if ( uint16_t * const p = at( s ) ) {
            const uint32_t shift = s.up ? 14 : 12;
            *p = static_cast<uint16_t>( ( *p & ~( 3u << shift ) ) | static_cast<uint32_t>( who ) << shift );
        }
    }
    Ways::Held Ways::held( const Spot & s ) const
    {
        return static_cast<Held>( bits( s ) >> ( s.up ? 14 : 12 ) & 3 );
    }

    /* whether the step goes up a ramp or down from it */
    bool Ways::climbs( const Spot & s, const int direction ) const
    {
        const Spot to{ static_cast<int16_t>( s.row + ROW_BY[direction] ), static_cast<int16_t>( s.column + COLUMN_BY[direction] ), s.level, s.up };
        if ( _map->index( to.row, to.column ) < 0 || _map->index( s.row, s.column ) < 0 )
            return false;
        const uint16_t here = bits( s ), over = bits( to );
        if ( !( ( here | over ) & RAMP ) || ( s.up && !( here & RAMP ) ) || s.up == !!( over & RAMP ) )
            return false;
        if ( direction & 1 )
            return climbs( s, ( direction + 1 ) & 7 ) || climbs( s, direction - 1 ) || climbs( to, ( direction + 3 ) & 7 ) || climbs( to, ( direction + 5 ) & 7 );
        if ( direction == 0 || direction == 6 )
            return here & ( direction ? OPEN_LEFT : OPEN_RIGHT );
        return over & ( direction == 4 ? OPEN_RIGHT : OPEN_LEFT );
    }
    bool Ways::next( const Spot & from, const int direction, Spot & to ) const
    {
        to = { static_cast<int16_t>( from.row + ROW_BY[direction] ), static_cast<int16_t>( from.column + COLUMN_BY[direction] ), from.level, from.up };
        if ( _map->index( to.row, to.column ) < 0 )
            return false;
        to.up = from.up != climbs( from, direction );
        return true;
    }
    bool Ways::wall( const Spot & s, const int direction ) const
    {
        const Spot to{ static_cast<int16_t>( s.row + ROW_BY[direction] ), static_cast<int16_t>( s.column + COLUMN_BY[direction] ), s.level, s.up };
        if ( _map->index( to.row, to.column ) < 0 || _map->index( s.row, s.column ) < 0 )
            return true;
        if ( direction & 1 ) /* over a corner: none of the four sides there may be barred */
            return wall( s, ( direction + 1 ) & 7 ) || wall( s, direction - 1 ) || wall( to, ( direction + 3 ) & 7 ) || wall( to, ( direction + 5 ) & 7 );
        const uint16_t here = bits( s ), over = bits( to );
        if ( climbs( s, direction ) )
            return s.up ? over & SOLID : !( over & SPAN );
        const bool right = direction == 0 || direction == 4;
        return ( direction == 0 || direction == 6 ? here : over ) & ( right ? ( s.up ? RIGHT_UP : RIGHT ) : ( s.up ? LEFT_UP : LEFT ) );
    }
    bool Ways::entry( const Spot & s, const int direction ) const
    {
        Spot to;
        if ( !next( s, direction, to ) || to.up )
            return false;
        const uint16_t over = bits( to );
        if ( !( over & ENTRY ) )
            return false;
        const int r = ROW_BY[direction], c = COLUMN_BY[direction];
        if ( ( c > 0 && over & IN_LEFT ) || ( r > 0 && over & IN_RIGHT ) )
            return true;
        const auto beside = [&]( const int row, const int column ) {
            const Spot n{ static_cast<int16_t>( s.row + row ), static_cast<int16_t>( s.column + column ), s.level, false };
            return _map->index( n.row, n.column ) < 0 ? static_cast<uint16_t>( 0 ) : bits( n );
        };
        return ( c < 0 && beside( r, 0 ) & IN_LEFT ) || ( r < 0 && beside( 0, c ) & IN_RIGHT );
    }

    bool Ways::enters( const Spot & s ) const
    {
        return !s.up && _map->index( s.row, s.column ) >= 0 && bits( s ) & ENTRY;
    }

    bool Ways::enters( const Thing & t, const Head & h, const Spot & s )
    {
        const int rows = h.rows, columns = h.columns, i = s.row - t.row, j = s.column - t.column;
        if ( !( h.foot & TRIGGERS ) || s.level != t.level || i < 0 || j < 0 || i >= rows || j >= columns )
            return false;
        const auto bytes = []( const int n ) { return ( n + 7 ) / 8; };
        const uint8_t * const inLeft = h.steps() + bytes( rows * columns );
        const uint8_t * const inRight = inLeft + bytes( rows * ( columns + 1 ) );
        const bool solid = bit( h.steps(), j * rows + i );
        return ( bit( inLeft, j * rows + i ) && ( !j || solid ) ) || ( bit( inRight, i * columns + j ) && ( !i || solid ) ) || ( bit( inLeft, ( j + 1 ) * rows + i ) && ( j + 1 == columns || solid ) )
               || ( bit( inRight, ( i + 1 ) * columns + j ) && ( i + 1 == rows || solid ) );
    }

    /* the cells it covered are made anew from all that is still there; bridges are never taken away */
    void Ways::renew( const Thing & was, const Head & h, const View & v )
    {
        const Map & m = *_map;
        const int r1 = was.row + h.rows, c1 = was.column + h.columns, l = was.level;
        for ( int r = was.row; r <= r1; ++r )
            for ( int c = was.column; c <= c1; ++c )
                if ( uint16_t * const p = at( { static_cast<int16_t>( r ), static_cast<int16_t>( c ), was.level, false } ) )
                    *p = static_cast<uint16_t>( *p & ( 15u * HELD ) );
        for ( uint32_t i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Head * const o = t.level == l && t.kind != A_WAY ? v.headOf( t ) : nullptr;
            if ( o && t.row <= r1 && t.column <= c1 && t.row + o->rows >= was.row && t.column + o->columns >= was.column )
                stamp( t, *o, nullptr );
        }
        for ( int r = std::max<int>( was.row - 1, 0 ); r <= std::min( r1, m.size - 1 ); ++r )
            for ( int c = std::max<int>( was.column - 1, 0 ); c <= std::min( c1, m.size - 1 ); ++c )
                rock( r, c, l );
        for ( int r = std::max<int>( was.row - 1, 0 ); r <= std::min( r1 + 1, m.size - 1 ); ++r )
            for ( int c = std::max<int>( was.column - 1, 0 ); c <= std::min( c1 + 1, m.size - 1 ); ++c )
                fast( r, c, l );
        guard( l );
    }

    /* From its cell an enemy reaches those around it, two away at most: f( cell, cost, direction ) */
    template <class F> void Ways::around( const Spot & enemy, const F & f ) const
    {
        const int r = enemy.row, c = enemy.column;
        uint8_t far[5][5];
        memset( far, 99, sizeof far );
        far[2][2] = 0;
        const bool water = sea( enemy );
        Spot list[64] = { enemy };
        for ( int i = 0, n = 1; i < n; ++i ) {
            const Spot s = list[i];
            const int by = far[s.row - r + 2][s.column - c + 2], away = std::abs( s.row - r ) + std::abs( s.column - c );
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                Spot to;
                if ( !next( s, d, to ) || to.up || std::abs( to.row - r ) > 2 || std::abs( to.column - c ) > 2 || std::abs( to.row - r ) + std::abs( to.column - c ) < away || blocked( to ) || wall( s, d )
                     || sea( to ) != water )
                    continue;
                if ( Spot b; water && d & 1 && ( !next( s, ( d + 1 ) & 7, b ) || !sea( b ) || !next( s, d - 1, b ) || !sea( b ) ) )
                    continue; /* as a ship sails: not over a corner of the land */
                const uint8_t cost = static_cast<uint8_t>( by + ( d & 1 ? 3 : 2 ) );
                uint8_t & is = far[to.row - r + 2][to.column - c + 2];
                if ( is <= cost )
                    continue;
                is = cost;
                f( to, cost, d );
                if ( n < 64 && held( to ) == FREE )
                    list[n++] = to;
            }
        }
    }
    bool Ways::reaches( const Spot & enemy, const Spot & s ) const
    {
        bool is = false;
        around( enemy, [&]( const Spot & to, uint8_t, int ) { is = is || to.is( s ); } );
        return is;
    }
    /* who comes there can only go to the enemy */
    void Ways::guard( const int level )
    {
        const Map & m = *_map;
        uint8_t * const guards = _guard + m.cells() * level;
        memset( guards, 0, m.cells() );
        /* a row's cells lie one after another, without a look at every cell's place */
        const uint16_t * const bits = _bits + m.cells() * level;
        for ( int r = 0; r < m.size; ++r ) {
            const int from = std::max<int>( m.row( r ).from, 0 ), to = std::min<int>( m.row( r ).to, m.size );
            const uint16_t * b = from < to ? bits + m.index( r, from ) : nullptr;
            for ( int c = from; c < to; ++c, ++b ) {
                if ( ( *b >> 12 & 3 ) != ENEMY )
                    continue;
                const Spot enemy{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( level ), false };
                if ( minds && !minds( with, enemy, true ) )
                    continue;
                around( enemy, [&]( const Spot & to, const uint8_t cost, const int d ) {
                    uint8_t & g = guards[m.index( to.row, to.column )];
                    if ( !g || g >> 4 >= cost )
                        g = static_cast<uint8_t>( std::min<int>( cost, 15 ) << 4 | ( ( ( d + 4 ) & 7 ) + 1 ) );
                } );
            }
        }
    }
    int Ways::guarded( const Spot & s ) const
    {
        const int i = _map->index( s.row, s.column );
        return i < 0 || s.up ? -1 : ( _guard[_map->cells() * s.level + i] & 15 ) - 1;
    }

    int Ways::find( const Spot & from, const bool atSea, const int ( &left )[2], const int ( &most )[2], const Spot & to, Step * const steps, const int room )
    {
        return search( from, atSea, left, most, &to ) ? path( from, to, steps, room ) : 0;
    }
    bool Ways::search( const Spot & from, const bool atSea, const int ( &left )[2], const int ( &most )[2], const Spot * const to, const uint32_t limit )
    {
        const Map & m = *_map;
        uint32_t here = 0;
        for ( const Bridge * b = _bridge; b < _bridge + _bridges; ++b )
            here += b->level == from.level;
        const int first = node( from ), last = to && to->level == from.level ? node( *to ) : -1;
        looked = 0;
        ++times;
        if ( first < 0 || ( to && last < 0 ) || first == last || !whole() )
            return false;
        /* only what the search before wrote: all 46512 nodes of the largest map are 744 KB, 48 ms each time on the board, and an army
           that roams looks half a day around itself, 450 times a day */
        _searching = true;
        if ( _low <= _high )
            memset( static_cast<void *>( _node + _low ), 0, ( _high - _low + 1 ) * sizeof( Node ) );
        memset( static_cast<void *>( _node + m.cells() ), 0, ( _nodes - m.cells() ) * sizeof( Node ) ); /* the bridges, of any level */
        _low = _high = static_cast<uint32_t>( std::min<int>( first, static_cast<int>( m.cells() ) - 1 ) );
        int heap = 0;
        const auto sift = [&]( int i ) { /* towards the root */
            const uint16_t n = _heap[i];
            for ( ; i && _node[_heap[( i - 1 ) / 2]].cost > _node[n].cost; i = ( i - 1 ) / 2 )
                _node[_heap[i] = _heap[( i - 1 ) / 2]].heap = static_cast<uint16_t>( i + 1 );
            _heap[i] = n;
            _node[n].heap = static_cast<uint16_t>( i + 1 );
        };
        _node[first] = { 0, from.row, from.column, static_cast<uint16_t>( left[atSea] ), 0, 0, static_cast<uint8_t>( KNOWN | ( from.up ? UP : 0 ) | ( atSea ? SEA : 0 ) ) };
        _heap[heap++] = static_cast<uint16_t>( first );
        sift( 0 );
        while ( heap ) {
            const int n = _heap[0];
            Node & a = _node[n];
            a.heap = 0;
            const uint16_t moved = _heap[--heap];
            if ( heap ) {
                int i = 0;
                for ( int k; ( k = i * 2 + 1 ) < heap; i = k ) {
                    k += k + 1 < heap && _node[_heap[k + 1]].cost < _node[_heap[k]].cost;
                    if ( _node[_heap[k]].cost >= _node[moved].cost )
                        break;
                    _node[_heap[i] = _heap[k]].heap = static_cast<uint16_t>( i + 1 );
                }
                _heap[i] = moved;
                _node[moved].heap = static_cast<uint16_t>( i + 1 );
            }
            ++looked;
            if ( n == last || a.cost > limit )
                break;
            if ( a.flags & ENTERS )
                continue;
            if ( !( looked & 1023 ) )
                h3::alive();
            const Spot s{ a.row, a.column, from.level, ( a.flags & UP ) != 0 };
            const bool water = a.flags & SEA;
            const int kept = n == first || ghost == GOES_THROUGH ? -1 : guarded( s ); /* who stands before an enemy already may go away */
            const uint32_t level = m.cells() * s.level;
            const uint32_t ground = _fast[level + ( s.up ? m.index( s.row, s.column ) : n )];
            const bool stuck = n == first && !s.up && _bits[level + n] & SOLID; /* a map may put an army where nobody can stand */
            const bool slow = stuck || s.up || ground & SLOW;
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                if ( kept >= 0 && kept != d )
                    continue;
                Spot t{ static_cast<int16_t>( s.row + ROW_BY[d] ), static_cast<int16_t>( s.column + COLUMN_BY[d] ), s.level, false };
                const int cell = m.index( t.row, t.column );
                if ( cell < 0 || ( slow && ( !next( s, d, t ) || ( water && ramp( t ) ) ) ) )
                    continue;
                if ( fog && fog->dark( level + cell ) )
                    continue;
                const int k = t.up ? node( t ) : cell;
                if ( k < 0 || k == first || ( _node[k].flags & KNOWN && !_node[k].heap && !( _node[k].flags & ENTERS ) ) )
                    continue;
                const uint16_t is = _bits[level + cell];
                const uint32_t there = _fast[level + cell];
                Held who = static_cast<Held>( is >> ( t.up ? 14 : 12 ) & 3 );
                if ( who == ENEMY && minds && !minds( with, t, false ) )
                    who = FREE;
                if ( ghost && ( who != ENEMY || ghost == GOES_THROUGH ) )
                    who = FREE;
                const bool solid = t.up ? !( is & SPAN ) : is & SOLID, walled = stuck ? false : slow ? wall( s, d ) : !( ground >> d & 1 );
                const bool in = who != FREE || ( is & ENTRY && entry( s, d ) ), barred = solid || who == OWN || who == ENEMY || walled;
                if ( barred && ( !in || ( !solid && ( who != FREE || d & 1 ) && walled ) ) )
                    continue;
                const bool wet = there & WET && !t.up;
                bool afloat = water;
                if ( water && !wet ) {
                    if ( in && who == FREE )
                        continue; /* first one lands */
                    afloat = who == ENEMY || who == OWN;
                }
                else if ( water && d & 1 ) {
                    /* a ship does not cut a corner of the land */
                    Spot b;
                    if ( !next( s, ( d + 1 ) & 7, b ) || !sea( b ) || !next( s, d - 1, b ) || !sea( b ) )
                        continue;
                }
                else if ( !water && wet ) {
                    if ( who != SHIP && !( calls && who == FREE && !in ) )
                        continue;
                    afloat = true;
                }
                uint32_t cost = 100;
                if ( t.up )
                    cost = 75;
                else if ( !water ) {
                    const uint32_t road = there >> ROAD;
                    cost = ground >> ROAD && road ? ( road == 2 ? 100 : 75 ) : ( there >> COST & 15 ) * 25;
                    if ( easy && cost > 100 && easy >> ( m.cell( t.row, t.column, t.level )->ground & 31 ) & 1 )
                        cost = 100;
                    else if ( less && cost > 100 && !( ground >> ROAD && road ) )
                        cost = std::max( cost, 100 + less ) - less;
                }
                if ( d & 1 )
                    cost += cost / 2;
                if ( afloat != water && !hat )
                    cost = std::max<uint32_t>( a.left, 1 );
                const bool ends = in && !( who == SHIP && !water );
                if ( _node[k].flags & KNOWN && _node[k].cost <= a.cost + cost && ( ends || !( _node[k].flags & ENTERS ) ) )
                    continue;
                const int rest = static_cast<int>( a.left ) - static_cast<int>( cost );
                const uint16_t where = _node[k].heap;
                _node[k] = { a.cost + cost, t.row, t.column, static_cast<uint16_t>( rest > 0 ? rest : most[afloat] ), where, static_cast<uint8_t>( d ),
                             static_cast<uint8_t>( KNOWN | ( t.up ? UP : 0 ) | ( afloat ? SEA : 0 ) | ( ends ? ENTERS : 0 ) ) };
                if ( static_cast<uint32_t>( k ) < m.cells() )
                    _low = std::min<uint32_t>( _low, static_cast<uint32_t>( k ) ), _high = std::max<uint32_t>( _high, static_cast<uint32_t>( k ) );
                if ( !where )
                    _heap[heap++] = static_cast<uint16_t>( k );
                sift( where ? where - 1 : heap - 1 );
            }
        }
        _searching = false;
        return true;
    }

    /* after a search from there */
    uint32_t Ways::costTo( const Spot & to ) const
    {
        const int n = node( to );
        return n < 0 || !_node || !( _node[n].flags & KNOWN ) ? NEVER : _node[n].cost;
    }
    int Ways::path( const Spot & from, const Spot & to, Step * const steps, const int room ) const
    {
        const int first = node( from ), last = to.level == from.level ? node( to ) : -1;
        if ( first < 0 || last < 0 || first == last || !_node || !( _node[last].flags & KNOWN ) )
            return 0;
        /* back from the end */
        int count = 0;
        const auto before = [&]( const int n ) {
            const Node & a = _node[n];
            const Spot s{ static_cast<int16_t>( a.row - ROW_BY[a.direction] ), static_cast<int16_t>( a.column - COLUMN_BY[a.direction] ), from.level, ( a.flags & UP ) != 0 };
            for ( int up = 0; up < 2; ++up ) { /* the one of the two there from which this step leads here */
                const Spot b{ s.row, s.column, s.level, up != 0 };
                Spot t;
                const int k = node( b );
                if ( k >= 0 && _node[k].flags & KNOWN && !( _node[k].flags & ENTERS ) && _node[k].cost < a.cost && next( b, a.direction, t ) && t.up == s.up )
                    return k;
            }
            return -1;
        };
        for ( int n = last; n != first; ++count )
            if ( ( n = before( n ) ) < 0 )
                return 0;
        if ( count > room )
            return 0;
        for ( int n = last, i = count; i--; n = before( n ) ) {
            const Node & a = _node[n];
            steps[i] = { a.row, a.column, static_cast<uint8_t>( ( a.flags & UP ) != 0 ), a.direction, static_cast<uint8_t>( ( a.flags & SEA ) != 0 ), static_cast<uint8_t>( ( a.flags & ENTERS ) != 0 ), a.cost };
        }
        return count;
    }
}
