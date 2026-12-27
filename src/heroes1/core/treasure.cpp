/*
 * pico-heroes - see h1.h: the ultimate artifact: where it lies in the ground, what the obelisks tell of it, digging, and where the
 * computers believe it to be.
 *
 * The rules, their numbers and the words are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote
 * them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace h1
{
    namespace
    {
        constexpr int LEAST = 9, MOST = 62;       /* it lies between these lines */
        constexpr uint8_t HOLES = 7, A_HOLE = 1;  /* the group and the picture in it */
        constexpr int TRUSTS_FROM = 11, EACH = 4; /* the computer: so many pieces are not enough, and percent for one more */
    }

    /* nothing stands or lies there and one can stand on it */
    bool World::clear( const int x, const int y ) const
    {
        if ( !Map::in( x, y ) )
            return false;
        const Cell & c = _map->at( x, y );
        return c.sprite1 == NO_SPRITE && c.sprite2 == NO_SPRITE && !( c.second & BLOCKED ) && c.kind < 128 && _map->ground( x, y ) != WATERY;
    }

    /* before the first day; _flag and _route are not needed yet */
    void World::bury()
    {
        _buried = -1;
        _lies = false;
        _finder = -1;
        _ultimate = static_cast<uint8_t>( setup.mission == THE_EYE ? 0 : _map->chance( ULTIMATES ) );
        std::fill( _guess, _guess + PLAYERS, static_cast<int16_t>( -1 ) );
        std::fill( _trust, _trust + PLAYERS, static_cast<int8_t>( 0 ) );

        int n = 0, humans = 0, homeX = 0, homeY = 0;
        const auto come = [&]( const int x, const int y ) {
            if ( Map::in( x, y ) && !_flag[x * SIZE + y] && _map->ground( x, y ) != WATERY ) {
                _flag[x * SIZE + y] = 1;
                _route[n++] = static_cast<uint16_t>( x * SIZE + y );
            }
        };
        for ( int p = 0; p < PLAYERS; ++p )
            humans += _kingdom[p].human && _kingdom[p].plays;
        for ( int i = _heroes - 1; i >= 0; --i ) {
            come( _hero[i].x, _hero[i].y );
            if ( _kingdom[_hero[i].owner].human ) {
                homeX = _hero[i].x;
                homeY = _hero[i].y;
            }
        }
        for ( int i = 0; i < _map->towns; ++i )
            come( _map->town[i].x, _map->town[i].y );
        for ( int k = 0; k < n; ++k )
            for ( int d = 0; d < 8; ++d )
                if ( const int x = _route[k] / SIZE, y = _route[k] % SIZE; open( x, y, d ) )
                    come( x + DX[d], y + DY[d] );

        for ( int i = 0; i < 20000; ++i ) {
            const int x = LEAST + static_cast<int>( _map->chance( MOST - LEAST + 1 ) ), y = LEAST + static_cast<int>( _map->chance( MOST - LEAST + 1 ) );
            if ( !_flag[x * SIZE + y] || !clear( x, y ) || heroAt( x, y ) >= 0 )
                continue;
            bool walls = false; /* nor right beside a town */
            for ( int t = 0; t < _map->towns; ++t )
                walls = walls || ( x >= _map->town[t].x - 3 && x <= _map->town[t].x + 2 && y >= _map->town[t].y - 3 && y <= _map->town[t].y + 1 );
            if ( walls )
                continue;
            _lies = true;
            const bool first = _buried < 0;
            if ( first )
                _buried = static_cast<int16_t>( x * SIZE + y );
            const int far = 3 + static_cast<int>( _map->chance( 20 ) + _map->chance( 20 ) + _map->chance( 30 ) );
            if ( humans == 1 && far >= std::abs( homeX - x ) + std::abs( homeY - y ) )
                continue;
            _buried = static_cast<int16_t>( x * SIZE + y );
            break;
        }
        memset( _flag, 0, SIZE * SIZE );
    }

    int World::obelisks() const
    {
        int n = 0;
        for ( int i = 0; i < _sites; ++i )
            n += _site[i].kind == AN_OBELISK;
        return n;
    }
    /* of an old map in PUZZLE pieces */
    int World::piecesOf( const int player ) const
    {
        const int all = obelisks();
        return all ? std::min( static_cast<int>( standing( player, 6 ) ) * PUZZLE / all, PUZZLE ) : 0;
    }
    /* in which order the pieces come to him: some steps ahead each, and in the end any that is left */
    void World::puzzle( const int player, uint8_t to[PUZZLE] ) const
    {
        uint32_t seed = ( static_cast<uint32_t>( _buried + 1 ) * 8 + static_cast<uint32_t>( player ) ) * 2654435761u | 1;
        const auto roll = [&seed]( const uint32_t n ) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            return static_cast<int>( static_cast<uint64_t>( seed ) * n >> 32 );
        };
        bool shown[PUZZLE] = {};
        for ( int n = 0; n < PUZZLE; ++n ) {
            int k = 0;
            while ( k < PUZZLE && shown[k] )
                k += 1 + roll( 5 );
            while ( k >= PUZZLE || shown[k] )
                k = roll( PUZZLE );
            shown[k] = true;
            to[n] = static_cast<uint8_t>( k );
        }
    }

    /* the chosen one, for a whole day */
    bool World::dig()
    {
        unearthed = -1;
        tale.say( false, "%s", "" );
        if ( chosen < 0 || _walking )
            return false;
        Hero & h = _hero[chosen];
        Cell & c = _map->at( h.x, h.y );
        const bool here = _lies && _buried == h.x * SIZE + h.y;
        if ( h.left < mostOf( h ) )
            tale.say( false, "Digging for artifacts requires a whole day, try again tomorrow." );
        else if ( c.sprite1 != NO_SPRITE || c.sprite2 != NO_SPRITE )
            tale.say( false, "Try searching on clear ground." );
        else if ( h.sails() || _map->ground( h.x, h.y ) == WATERY )
            tale.say( false, "Try looking on land!!!" );
        else if ( !clear( h.x, h.y ) )
            tale.say( false, "Try searching on clear ground." );
        else if ( here && !h.takes( _ultimate ) )
            tale.say( false, "You have no room to carry another artifact!" );
        else {
            h.left = 0;
            c.group1 = HOLES;
            c.sprite1 = A_HOLE;
            c.flags &= static_cast<uint8_t>( ~( FLAT | MOVES1 | LOADED ) );
            touchCell( h.x, h.y );
            if ( heard( h.x, h.y ) )
                sound( "digsound.82m" );
            if ( here ) {
                _lies = false;
                _finder = static_cast<int8_t>( h.owner );
                unearthed = _ultimate;
                tale.say( false, "Congratulations! After spending many hours digging here, you have uncovered the %s", RELIC[_ultimate].name );
                if ( setup.mission == THE_EYE )
                    tale.say( false, "After spending many hours digging here, you have uncovered the Eye of Goros!!!!" );
            }
            else
                tale.say( false, "Nothing here.\nWhere could it be?" );
            for ( int p = 0; p < PLAYERS; ++p )
                guess( p );
            return true;
        }
        return false;
    }

    /* where a computer would dig, and how sure it is, in percent */
    void World::guess( const int player )
    {
        _guess[player] = -1;
        _trust[player] = 0;
        const int pieces = piecesOf( player );
        if ( _kingdom[player].human || !_kingdom[player].plays || !_lies || pieces < TRUSTS_FROM )
            return;
        _trust[player] = static_cast<int8_t>( ( pieces - TRUSTS_FROM ) * EACH ); /* with nearly all of them it is below 0: the original's */
        _guess[player] = _buried;
        if ( 1 + static_cast<int>( _map->chance( 100 ) ) <= _trust[player] )
            return;
        const auto off = [this] {
            for ( ;; )
                if ( const int v = 3 - static_cast<int>( _map->chance( 3 ) + _map->chance( 3 ) + _map->chance( 3 ) ); v )
                    return v;
        };
        for ( int i = 0; i < 200; ++i ) {
            const int x = _buried / SIZE + off(), y = _buried % SIZE + off();
            if ( clear( x, y ) ) {
                _guess[player] = static_cast<int16_t>( x * SIZE + y );
                return;
            }
        }
    }
}
