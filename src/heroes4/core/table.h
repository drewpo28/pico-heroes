/*
 * pico-heroes - see h4.h: the tables of the game, which its texts are in, too.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

#include <cstdio>

namespace h4
{
    /* a table of the game: rows of words */
    class Table
    {
    public:
        Table( const Store & s, const char * const name )
            : _p( s.load( name, _size ) )
            , _b( _p, _size )
        {
            again();
        }
        ~Table()
        {
            bigFree( _p );
        }
        void again() /* from the first row */
        {
            _b = Bytes( _p, _size );
            _done = 0;
            rows = _p ? _b.u32() : 0;
        }
        bool row() /* the next one */
        {
            if ( _done == rows || !_b.ok )
                return false;
            ++_done;
            _cells = _b.u16();
            for ( uint32_t i = 0; i < _cells; ++i ) {
                const Word w = word( _b );
                if ( i < MOST )
                    _cell[i] = w;
                if ( i == HELP )
                    _last = w;
                if ( i == HELP + 1 )
                    longer = w;
            }
            return _b.ok;
        }
        Word cell( const uint32_t i ) const
        {
            return i < _cells && i < MOST ? _cell[i] : Word{ "", 0 };
        }
        Word last() const /* the shorter help of a creature: there are more columns than are kept */
        {
            return _last;
        }
        uint32_t cells() const
        {
            return _cells;
        }
        uint32_t number( const uint32_t i ) const
        {
            uint32_t n = 0;
            const Word w = cell( i );
            for ( uint32_t k = 0; k < w.n && w.s[k] >= '0' && w.s[k] <= '9'; ++k )
                n = n * 10 + w.s[k] - '0';
            return n;
        }
        uint32_t rows;
        Word longer = {}; /* the longer help of a creature */

    private:
        static constexpr uint32_t MOST = 42, HELP = 26;
        uint32_t _size = 0, _done = 0, _cells = 0;
        uint8_t * _p;
        Bytes _b;
        Word _cell[MOST] = {}, _last = { "", 0 };
    };
    inline void copy( char * const to, const size_t room, const Word & w )
    {
        snprintf( to, room, "%.*s", static_cast<int>( w.n ), w.s );
    }
}
