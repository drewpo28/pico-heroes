/*
 * pico-heroes - see battle.h: walls, towers, the gate and the moat. Where they stand is in the game's files castle.*, a list of the things
 * of combat_object.*. The defenders open the gate for themselves, the others break it or fly over the wall; who stands on a tower is twice
 * as strong; a shot goes over a wall only from close behind it, or at somebody close behind it.
 *
 * The rules and the files' layout were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr int CLIMBS = 400;    /* up a tower or down */
        constexpr int BLOW = 50;       /* one does not harm the gate more */
        constexpr int OVER_WALL = 4;   /* cells to it for a shot */
        const char * const CASTLE_OF[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        const char * const WALLED[4] = { "", "fort", "citadel", "castle" };

        uint32_t hashed( const char * const s, const uint32_t from = 2166136261u )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ), from );
        }
        float middle( const int at, const int foot )
        {
            return static_cast<float>( at ) + static_cast<float>( foot ) * 0.5f;
        }
    }

    bool Fort::read( const Store & s, const int kind, const int walls )
    {
        n = 0;
        level = 0;
        if ( walls <= 0 || walls > 3 )
            return true;
        char name[80];
        if ( kind < TOWNS )
            snprintf( name, sizeof name, "castle.%s.%s", CASTLE_OF[kind], WALLED[walls] );
        else
            snprintf( name, sizeof name, "castle.garrison.garrison" );
        uint32_t size = 0;
        uint8_t * const file = s.load( name, size );
        if ( !file )
            return false;
        Bytes b( file, size );
        bool ok = b.u8() == 1;
        for ( uint32_t left = b.u16(); left-- && ok; ) {
            Piece p = {};
            const Word w = word( b );
            p.row = static_cast<int16_t>( b.i32() );
            p.column = static_cast<int16_t>( b.i32() );
            if ( !( ok = b.ok ) )
                break;
            if ( n == PIECES )
                continue;
            p.name = Store::hash( ".h4d", 4, Store::hash( w.s, w.n, hashed( "combat_object." ) ) );
            const Piece * const same = std::find_if( piece, piece + n, [&]( const Piece & o ) { return o.name == p.name; } );
            if ( same < piece + n ) {
                const Piece & o = *same;
                p.rows = o.rows, p.columns = o.columns, p.high = o.high, p.fps = o.fps, p.kind = o.kind;
            }
            else {
                uint8_t head[40];
                if ( !( ok = s.head( p.name, head, sizeof head ) ) )
                    break;
                Bytes h( head, sizeof head );
                const uint32_t version = h.u16();
                p.rows = static_cast<uint8_t>( h.u8() );
                p.columns = version < 2 ? p.rows : static_cast<uint8_t>( h.u8() );
                p.high = static_cast<uint8_t>( h.u8() );
                p.fps = static_cast<uint8_t>( std::max<uint32_t>( h.u8(), 1 ) );
                const bool lies = h.u8();
                const bool blocks = h.u8();
                h.take( 4 );
                h.u16();
                const Word is = word( h );
                p.kind = lies ? FLOOR : is.is( "castle_gate" ) ? GATE : is.is( "castle_tower" ) && !blocks ? TOWER : WALL;
            }
            piece[n++] = p;
        }
        bigFree( file );
        static const char * const STATE[4] = { "destroyed", "heavy_damage", "light_damage", "intact" };
        for ( int i = 0; i < 4; ++i ) {
            if ( kind < TOWNS )
                snprintf( name, sizeof name, "combat_object.castle.%s.%s.gate.%s.h4d", CASTLE_OF[kind], WALLED[walls], STATE[i] );
            else
                snprintf( name, sizeof name, "combat_object.garrison.gate.%s.h4d", STATE[i] );
            gate[i] = hashed( name );
        }
        if ( !ok ) {
            lastError = "a castle's walls are broken";
            n = 0;
            return false;
        }
        level = static_cast<uint8_t>( walls );
        return true;
    }
    int Fort::front() const
    {
        int is = 0;
        for ( int i = 0; i < n; ++i )
            is = std::max( is, piece[i].rows + ( piece[i].row >> 4 ) );
        return is;
    }

    /* ---- where it stands, and who behind it ---- */
    void Battle::stands( const Fort & f )
    {
        _level = f.level;
        if ( !f.level )
            return;
        for ( int i = 0; i < f.n; ++i ) {
            const Fort::Piece & p = f.piece[i];
            const int row = p.row >> 4, column = p.column >> 4;
            _inside = std::max( _inside, row );
            if ( p.kind == Fort::FLOOR )
                continue;
            if ( p.kind == Fort::TOWER ) {
                if ( _towers == TOWERS || p.rows > HIGH || p.columns != p.rows || ( _towers && p.rows != _high ) )
                    continue;
                _high = p.rows; /* they are alike */
                _tower[_towers++] = { static_cast<int16_t>( row ), static_cast<int16_t>( column ), p.high, p.rows };
            }
            if ( p.kind == Fort::GATE )
                _gate = { static_cast<int16_t>( row ), static_cast<int16_t>( column ), p.columns, static_cast<int16_t>( f.level * 50 ), static_cast<int16_t>( f.level * 50 ), false };
            for ( int r = 0; r < p.rows; ++r )
                for ( int c = 0; c < p.columns; ++c )
                    if ( there( row + r, column + c ) && ( p.kind != Fort::TOWER || covers( _high, r, c ) ) ) {
                        uint8_t & to = _cell[( row + r ) * SIZE + column + c];
                        if ( !( to & WALL ) ) /* the posts stand at the ends of the gate */
                            to = static_cast<uint8_t>( p.kind == Fort::WALL ? BLOCKED | WALL : p.kind == Fort::GATE ? GATE | HIDES : TOWER | HIDES );
                    }
        }
        if ( const int m = f.moat() )
            for ( int r = m; r < m + 4; ++r )
                for ( int c = 0; c < SIZE; ++c )
                    if ( there( r, c ) && !( _cell[r * SIZE + c] & ( WALL | GATE ) ) )
                        _cell[r * SIZE + c] |= MOAT;
    }

    /* shooters at the wall, or on the towers of a castle; the others behind them */
    void Battle::musters()
    {
        for ( int i = 0; i < _n; ++i ) {
            Fighter & f = _f[i];
            if ( f.side != 1 )
                continue;
            if ( const int t = towerAt( f.foot, f.row, f.column ); t >= 0 && _who[( _tower[t].row + 4 ) * SIZE + _tower[t].column + 4] == 255 ) {
                f.tower = static_cast<int8_t>( t );
                f.on = static_cast<uint8_t>( _high );
                f.row = static_cast<int16_t>( _tower[t].row + ( _high - f.foot ) / 2 );
                f.column = static_cast<int16_t>( _tower[t].column + ( _high - f.foot ) / 2 );
                mark( i, true );
                continue;
            }
            const int from = f.row;
            while ( f.row > 0 && !fits( f.foot, f.row, f.column, -1 ) )
                --f.row;
            if ( !f.row )
                f.row = static_cast<int16_t>( from );
            while ( fits( f.foot, f.row + 1, f.column, -1 ) )
                ++f.row;
            if ( !f.is( SHOOTS ) && !f.casts() && !f.hero() )
                for ( int back = 4; back; --back )
                    if ( fits( f.foot, f.row - back, f.column, -1 ) ) {
                        f.row = static_cast<int16_t>( f.row - back );
                        break;
                    }
            mark( i, true );
        }
    }

    int Battle::towerAt( const int foot, const int row, const int column ) const
    {
        for ( int i = 0; i < _towers; ++i ) {
            const Tower & t = _tower[i];
            if ( row >= t.row + _high || row + foot <= t.row || column >= t.column + _high || column + foot <= t.column )
                continue;
            for ( int r = std::max<int>( row, t.row ); r < std::min<int>( row + foot, t.row + _high ); ++r )
                for ( int c = std::max<int>( column, t.column ); c < std::min<int>( column + foot, t.column + _high ); ++c )
                    if ( covers( foot, r - row, c - column ) && covers( _high, r - t.row, c - t.column ) )
                        return i;
        }
        return -1;
    }
    bool Battle::climb( const int tower, int & row, int & column ) const
    {
        if ( _acting < 0 || tower < 0 || tower >= _towers || _f[_acting].tower == tower )
            return false;
        const Fighter & f = _f[_acting];
        const Tower & t = _tower[tower];
        int best = 1 << 30;
        for ( int r = t.row - f.foot; r <= t.row + _high; ++r )
            for ( int c = t.column - f.foot; c <= t.column + _high; ++c )
                if ( costTo( r, c ) < best && lands( r, c ) && towerAt( f.foot, r, c ) == tower ) {
                    best = costTo( r, c );
                    row = r;
                    column = c;
                }
        return best < 1 << 30;
    }

    bool Battle::atGate( const int foot, const int row, const int column ) const
    {
        return _gate.most && row < _gate.row + 2 && row + foot > _gate.row && column < _gate.column + _gate.columns && column + foot > _gate.column;
    }
    bool Battle::inWater( const Fighter & f ) const
    {
        if ( _level < 2 || f.tower >= 0 )
            return false;
        for ( int r = 0; r < f.foot; ++r )
            for ( int c = 0; c < f.foot; ++c )
                if ( covers( f.foot, r, c ) && cell( f.row + r, f.column + c ) & MOAT )
                    return true;
        return false;
    }
    int Battle::over( const Fighter & a, const Fighter & b ) const
    {
        if ( !_level )
            return 0;
        const float r = middle( a.row, a.foot ), c = middle( a.column, a.foot ), y = middle( b.row, b.foot ) - r, x = middle( b.column, b.foot ) - c;
        const int n = static_cast<int>( std::max( fabsf( y ), fabsf( x ) ) );
        for ( int i = 1; i <= n; ++i ) {
            const int at_r = static_cast<int>( r + y * static_cast<float>( i ) / static_cast<float>( n ) ), at_c = static_cast<int>( c + x * static_cast<float>( i ) / static_cast<float>( n ) );
            if ( at_r < 0 || at_c < 0 || at_r >= SIZE || at_c >= SIZE )
                continue;
            if ( const uint8_t is = cell( at_r, at_c ); is & WALL || ( is & GATE && shut() ) )
                return y < 0 ? 1 : 2;
        }
        return 0;
    }
    bool Battle::guards( const Fighter & f ) const
    {
        return _level && f.row < _inside;
    }

    bool Battle::reaches( const int whom ) const
    {
        if ( _acting < 0 || whom < 0 || !canShoot( _acting ) )
            return false;
        const Fighter &f = _f[_acting], &t = _f[whom];
        int hidden = 0;
        return f.is( AREA ) || f.is( GREAT_AREA ) ? aimed( _acting, static_cast<float>( t.row + t.foot / 2 ) + 0.5f, static_cast<float>( t.column + t.foot / 2 ) + 0.5f, -1, hidden ) : harms( _acting, whom ) > 0;
    }

    /* ---- the gate ---- */
    void Battle::opens()
    {
        _gate.open = true;
        Act & a = tell( Act::GATE, _acting );
        a.dead = 1;
        a.left = _gate.left;
    }
    void Battle::shuts()
    {
        if ( !_gate.open || _gate.left <= 0 )
            return;
        for ( int r = _gate.row; r < _gate.row + 7; ++r )
            for ( int c = _gate.column; c < _gate.column + _gate.columns; ++c )
                if ( _who[r * SIZE + c] != 255 )
                    return;
        _gate.open = false;
        Act & a = tell( Act::GATE, _acting );
        a.dead = 2;
        a.left = _gate.left;
    }
    bool Battle::besets( int & row, int & column ) const
    {
        return _acting >= 0 && shut() && !commander( _acting ) && atItsFoot( true, row, column );
    }
    /* the nearest place from where to strike the gate; now: in this turn */
    bool Battle::atItsFoot( const bool now, int & row, int & column ) const
    {
        const Fighter & f = _f[_acting];
        const int reach = f.range() + 1;
        int best = 1 << 30;
        for ( int r = _gate.row - f.foot - reach; r <= _gate.row + 2 + reach; ++r )
            for ( int c = _gate.column - f.foot - reach; c <= _gate.column + _gate.columns + reach; ++c ) {
                const float y = middle( r, f.foot ), x = middle( c, f.foot );
                const float dy = y - std::clamp( y, static_cast<float>( _gate.row ), static_cast<float>( _gate.row + 2 ) ), dx = x - std::clamp( x, static_cast<float>( _gate.column ), static_cast<float>( _gate.column + _gate.columns ) );
                const float far = static_cast<float>( reach ) + static_cast<float>( f.foot ) * 0.5f;
                if ( costTo( r, c ) < best && dy * dy + dx * dx < far * far && ( now ? lands( r, c ) : costTo( r, c ) < 65535 && !inTheWay( f.foot, r, c, _sum ) ) && towerAt( f.foot, r, c ) < 0 ) {
                    best = costTo( r, c );
                    row = r;
                    column = c;
                }
            }
        return best < 1 << 30;
    }
    bool Battle::breach( const int row, const int column )
    {
        int r, c;
        if ( !besets( r, c ) || r != row || c != column )
            return false;
        const int who = _acting;
        Fighter & f = _f[who];
        const int homeRow = f.row, homeColumn = f.column, homeTower = f.tower;
        acts_( f );
        go( row, column );
        Fighter gate_ = {}; /* it has no strength of its own */
        gate_.many = 1;
        gate_.tower = -1;
        gate_.alignment = TOWNS;
        gate_.foot = 2;
        gate_.row = _gate.row;
        gate_.column = static_cast<int16_t>( std::clamp<int>( f.column + f.foot / 2 - 1, _gate.column, _gate.column + _gate.columns - 2 ) );
        gate_.defence[0] = gate_.defence[1] = gate_.skin = 1;
        gate_.side = 1;
        for ( int left = 1 + f.is( TWO_BLOWS ) + ( f.ill[QUICK] != 0 ); left-- > 0 && _gate.left > 0; ) {
            f.facing = static_cast<uint8_t>( facingTo( f, gate_ ) );
            const int32_t is = std::min( { roll( f, gate_, false, _far ), static_cast<int32_t>( BLOW ), static_cast<int32_t>( _gate.left ) } );
            tell( Act::STRIKE, who );
            _gate.left = static_cast<int16_t>( _gate.left - is );
            Act & a = tell( Act::GATE, who );
            a.n = is;
            a.left = _gate.left;
        }
        take( f, BERSERK );
        if ( f.is( RETURNS ) )
            home( who, homeRow, homeColumn, homeTower, -1 );
        done();
        return true;
    }
    /* who strikes and returns */
    void Battle::home( const int who, const int row, const int column, const int tower, const int whom )
    {
        const Fighter & f = _f[who];
        if ( !f.awake() || f.ill[BOUND] || ( f.row == row && f.column == column ) )
            return;
        ways();
        int r = row, c = column;
        if ( tower >= 0 ) {
            int best = 65535;
            for ( int y = _tower[tower].row - f.foot; y <= _tower[tower].row + _high; ++y )
                for ( int x = _tower[tower].column - f.foot; x <= _tower[tower].column + _high; ++x )
                    if ( costTo( y, x ) < best && towerAt( f.foot, y, x ) == tower ) {
                        best = costTo( y, x );
                        r = y;
                        c = x;
                    }
        }
        if ( costTo( r, c ) == 65535 || inTheWay( f.foot, r, c, _sum ) )
            return;
        go( r, c );
        if ( whom >= 0 )
            face( who, whom );
        tell( Act::TURNS, who );
    }

    /* ---- the computer ---- */
    bool Battle::keeps( const int who ) const
    {
        if ( turn() > 40 )
            return false; /* the others find no way to the gate: then out to them */
        if ( !_level || !commander( who ) || !shut() || !guards( _f[who] ) || _f[who].poison )
            return false;
        double worth[2] = {};
        for ( int i = 0; i < _n; ++i ) {
            const Fighter & f = _f[i];
            if ( !f.alive() )
                continue;
            if ( commander( i ) && !guards( f ) )
                return false; /* friends are outside already */
            worth[commander( i )] += static_cast<double>( f.hits() ) / f.health * f.worth;
        }
        return worth[1] < worth[0] * 3;
    }
    bool Battle::manTheWall()
    {
        const Fighter & f = _f[_acting];
        if ( f.tower >= 0 || !( f.is( SHOOTS ) || f.casts() ) )
            return false;
        int r = 0, c = 0, best = 1 << 30, y = 0, x = 0;
        for ( int i = 0; i < _towers; ++i )
            if ( climb( i, y, x ) && costTo( y, x ) < best ) {
                best = costTo( y, x );
                r = y;
                c = x;
            }
        if ( best < 1 << 30 )
            return walk( r, c );
        /* as near to the wall as it can come in this turn */
        int front = f.row;
        best = 1 << 30;
        for ( y = f.row + 1; y + f.foot <= _inside; ++y )
            for ( x = 0; x + f.foot <= SIZE; ++x )
                if ( costTo( y, x ) < 65535 && lands( y, x ) && towerAt( f.foot, y, x ) < 0 && ( y > front || costTo( y, x ) < best ) ) {
                    front = y;
                    best = costTo( y, x );
                    r = y;
                    c = x;
                }
        return best < 1 << 30 && walk( r, c );
    }
    bool Battle::advance()
    {
        const Fighter & f = _f[_acting];
        if ( !shut() || commander( _acting ) )
            return false;
        if ( int r, c; atItsFoot( false, r, c ) ) { /* as far on the way as it comes */
            int at = r * SIZE + c;
            while ( _node[at].cost && !( lands( at / SIZE, at % SIZE ) && towerAt( f.foot, at / SIZE, at % SIZE ) < 0 ) )
                at = _node[at].from;
            if ( _node[at].cost && walk( at / SIZE, at % SIZE ) )
                return true;
        }
        const float y = static_cast<float>( _gate.row + 2 ), x = middle( _gate.column, _gate.columns );
        const auto far = [&]( const int r, const int c ) { return std::max( fabsf( middle( r, f.foot ) - y ), fabsf( middle( c, f.foot ) - x ) ); };
        float best = far( f.row, f.column ) - 0.5f;
        int row = -1, column = 0, cost = 0;
        for ( int r = 0; r + f.foot <= SIZE; ++r )
            for ( int c = 0; c + f.foot <= SIZE; ++c ) {
                const int is = costTo( r, c );
                if ( is == 65535 || r < _gate.row || !lands( r, c ) )
                    continue;
                if ( const float d = far( r, c ); d < best || ( row >= 0 && d == best && is < cost ) ) {
                    best = d;
                    row = r;
                    column = c;
                    cost = is;
                }
            }
        return row >= 0 && walk( row, column );
    }
}
