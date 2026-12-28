/*
 * pico-heroes - see h4.h: what the player has seen of a map. A cell is dark, known (seen once: who walks there now is not told) or seen
 * now. One looks in a circle; the rest is the picture's part (View::veil).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstring>

namespace h4
{
    bool Fog::open( const Map & m, const bool several )
    {
        close();
        _cell = static_cast<uint8_t *>( bigAlloc( m.cells() * m.levels ) );
        if ( !_cell ) {
            lastError = "no memory for the fog";
            return false;
        }
        memset( _cell, 0, m.cells() * m.levels );
        if ( m.playing & ( m.playing - 1 ) ) {
            _other = static_cast<uint8_t *>( bigAlloc( ( m.cells() * m.levels >> 2 ) + 1 ) );
            if ( !_other ) {
                close();
                lastError = "no memory for the fog";
                return false;
            }
            memset( _other, 0, ( m.cells() * m.levels >> 2 ) + 1 );
        }
        if ( several ) {
            _mans = static_cast<uint8_t *>( bigAlloc( m.cells() * m.levels ) );
            if ( !_mans ) {
                close();
                lastError = "no memory for the fog";
                return false;
            }
            memset( _mans, 0, m.cells() * m.levels );
        }
        _map = &m;
        return true;
    }
    void Fog::turns( const int from, const int to, View & v )
    {
        if ( !_mans || from == to )
            return;
        for ( int l = 0; l < _map->levels; ++l )
            for ( int r = 0; r < _map->size; ++r )
                for ( int c = 0; c < _map->size; ++c ) {
                    const int i = _map->index( r, c );
                    if ( i < 0 )
                        continue;
                    uint8_t &is = _cell[_map->cells() * l + i], &all = _mans[_map->cells() * l + i];
                    const uint8_t was = is & 3, now = all >> to & 1 ? KNOWN : DARK;
                    all = static_cast<uint8_t>( ( all & ~( 1 << from ) ) | ( was ? 1 << from : 0 ) );
                    is = static_cast<uint8_t>( now | now << 2 );
                    if ( now != was && !lifted )
                        v.changed( r, c, l );
                }
    }
    void Fog::close()
    {
        bigFree( _cell );
        bigFree( _other );
        bigFree( _mans );
        _cell = _other = _mans = nullptr;
        who = NOBODY;
        _map = nullptr;
        lifted = false; /* the next game has its own */
    }

    /* the low two bits are what is, the next two what will be */
    void Fog::begin()
    {
        if ( who < PLAYERS )
            return;
        for ( uint32_t i = 0, n = _map->cells() * _map->levels; i < n; ++i )
            _cell[i] = static_cast<uint8_t>( ( _cell[i] & 3 ) | ( _cell[i] & 3 ? KNOWN << 2 : 0 ) );
    }

    /* around the middle of so many cells; measured in half cells */
    void Fog::look( const int row, const int column, const int rows, const int columns, const int level, const int range, const Seen how, const Which which )
    {
        const int r0 = 2 * row + rows - 1, c0 = 2 * column + columns - 1, most = 2 * range;
        for ( int r = ( r0 - most ) / 2 - 1; r <= ( r0 + most ) / 2 + 1; ++r )
            for ( int c = ( c0 - most ) / 2 - 1; c <= ( c0 + most ) / 2 + 1; ++c ) {
                const int a = 2 * r - r0, b = 2 * c - c0;
                if ( a * a + b * b > most * most )
                    continue;
                const int i = _map->index( r, c );
                if ( i < 0 )
                    continue;
                if ( which != ALL && ( ( _map->cell( r, c, level )->ground & 31 ) == WATER ) != ( which == SEA ) )
                    continue;
                if ( who < PLAYERS ) {
                    uint8_t & known = _other[( _map->cells() * level + i ) >> 2];
                    known = static_cast<uint8_t>( known | 1 << who );
                    continue;
                }
                uint8_t & is = _cell[_map->cells() * level + i];
                if ( ( is >> 2 ) < how )
                    is = static_cast<uint8_t>( ( is & 3 ) | how << 2 );
            }
    }

    int Fog::end( View & v )
    {
        int changed = 0;
        if ( who < PLAYERS )
            return 0;
        for ( int l = 0; l < _map->levels; ++l )
            for ( int r = 0; r < _map->size; ++r )
                for ( int c = 0; c < _map->size; ++c ) {
                    const int i = _map->index( r, c );
                    if ( i < 0 )
                        continue;
                    uint8_t & is = _cell[_map->cells() * l + i];
                    if ( ( is & 3 ) == is >> 2 )
                        continue;
                    is >>= 2;
                    ++changed;
                    if ( !lifted )
                        v.changed( r, c, l );
                }
        return changed;
    }
}
