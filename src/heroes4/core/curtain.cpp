/*
 * pico-heroes - see curtain.h
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "curtain.h"

#include <algorithm>
#include <cstring>

namespace h4
{
    void toPaletteFast( const Canvas & c, uint8_t * out, int stride ); /* show.cpp */
    namespace
    {
        constexpr uint32_t SIZE = SHOW_W * SHOW_H, ROOMS[] = { 320u << 10, 160u << 10, 80u << 10, 32u << 10 };
        constexpr uint32_t COLUMN = 20, TOUCHED = SHOW_H * 4;
        static_assert( SHOW_W <= COLUMN * 32 );
        struct
        {
            uint8_t *whole, *part, *screen; /* part: rows of { where, how many bytes } and the bytes, filled up to fours */
            uint32_t * touched; /* behind it: a bit for each COLUMN of a row where something is kept */
            uint32_t n, room;
            bool waited;
        } it H3_COLD;

        void H3_FAST( moved )( uint8_t * const to, const uint8_t * const from, const uint32_t n ) /* in fours */
        {
            uint32_t * t = reinterpret_cast<uint32_t *>( to );
            const uint32_t *f = reinterpret_cast<const uint32_t *>( from ), *const end = f + n / 4;
            while ( f < end )
                *t++ = *f++;
        }
        void shows()
        {
            if ( !it.n )
                return;
            if ( !it.waited )
                h3::nextFrame();
            it.waited = true; /* there was no room for all: the rest is seen as it comes */
            for ( uint32_t i = 0; i < it.n; ) {
                uint32_t head[2];
                memcpy( head, it.part + i, sizeof head );
                if ( head[1] < 4 )
                    memcpy( it.screen + head[0], it.part + i + 8, head[1] );
                else
                    moved( it.screen + head[0], it.part + i + 8, head[1] );
                i += 8 + ( ( head[1] + 3 ) & ~3u );
            }
            it.n = 0;
            memset( it.touched, 0, TOUCHED );
        }
        /* in fours from a place in fours, or less than four */
        void keeps( const uint32_t where, const uint8_t * const px, const uint32_t bytes )
        {
            const uint32_t head[2] = { where, bytes };
            if ( it.n + 12 + bytes > it.room )
                shows();
            memcpy( it.part + it.n, head, sizeof head );
            h3::bigPut( it.part + it.n + 8, px, bytes );
            it.n += 8 + ( ( bytes + 3 ) & ~3u );
        }
    }

    bool curtainFalls( uint8_t * const screen )
    {
        if ( !it.whole )
            it.whole = static_cast<uint8_t *>( bigAlloc( SIZE ) );
        it.screen = screen;
        const uint32_t nothing[SHOW_W / 4] = {};
        for ( uint32_t at = 0; it.whole && at < SIZE; at += SHOW_W )
            h3::bigPut( it.whole + at, nothing, SHOW_W );
        return it.whole;
    }
    bool curtainIs()
    {
        return it.whole;
    }
    uint8_t * curtainAt( uint8_t * const screen )
    {
        return it.whole ? it.whole : screen;
    }
    void curtainRises()
    {
        if ( !it.whole )
            return;
        moved( it.screen, it.whole, SIZE );
        curtainDrops();
    }
    void curtainDrops()
    {
        bigFree( it.whole );
        it.whole = nullptr;
    }

    bool curtainTakes( const Canvas & c, uint8_t * const out, const int stride )
    {
        if ( ( !it.whole && !it.part ) || stride != SHOW_W || out < it.screen || out >= it.screen + SIZE )
            return false;
        const uint32_t at = static_cast<uint32_t>( out - it.screen );
        if ( it.whole ) {
            uint32_t line[SHOW_W / 4 + 1];
            uint8_t * const as = reinterpret_cast<uint8_t *>( line ) + ( at & 3 );
            for ( int j = 0; j < c.h; ++j ) {
                toPaletteFast( { c.px + j * c.w, c.x, c.y + j, c.w, 1 }, as, SHOW_W );
                h3::bigPut( it.whole + at + j * SHOW_W, as, c.w );
            }
            return true;
        }
        uint32_t row[SHOW_W / 4 + 2];
        for ( int j = 0; j < c.h; ++j ) {
            const uint32_t from = at + j * SHOW_W, to = from + c.w, first = from & ~3u, words = ( ( to + 3 ) / 4 * 4 - first ) / 4;
            const uint32_t * const was = reinterpret_cast<const uint32_t *>( it.screen + first );
            /* only the words at the ends may be shared with other pieces: those pixels are as they were, and are not kept */
            row[0] = was[0];
            row[words - 1] = was[words - 1];
            toPaletteFast( { c.px + j * c.w, c.x, c.y + j, c.w, 1 }, reinterpret_cast<uint8_t *>( row ) + ( from - first ), SHOW_W );
            /* what was painted here before is not on the screen yet: nothing can be compared with it */
            const uint32_t x0 = from % SHOW_W / COLUMN, x1 = ( from % SHOW_W + c.w - 1 ) / COLUMN, bits = ( 2u << x1 ) - ( 1u << x0 );
            const bool again = it.touched[from / SHOW_W] & bits;
            bool any = false;
            const uint32_t left = from > first ? 1 : 0, right = ( to & 3 ) && words > left ? words - 1 : words;
            if ( left && ( again || row[0] != was[0] ) )
                any = true, keeps( from, reinterpret_cast<const uint8_t *>( row ) + ( from - first ), std::min<uint32_t>( first + 4, to ) - from );
            for ( uint32_t i = left; i < right; ) {
                if ( !again && row[i] == was[i] ) {
                    ++i;
                    continue;
                }
                uint32_t e = i + 1; /* a few words that stay go with the others */
                if ( again )
                    e = right;
                for ( uint32_t k = e; k < right && k < e + 3; ++k )
                    if ( row[k] != was[k] )
                        e = k + 1;
                keeps( first + i * 4, reinterpret_cast<const uint8_t *>( row + i ), ( e - i ) * 4 );
                any = true;
                i = e;
            }
            if ( right < words && ( again || row[right] != was[right] ) )
                any = true, keeps( first + right * 4, reinterpret_cast<const uint8_t *>( row + right ), to & 3 );
            if ( any )
                it.touched[from / SHOW_W] |= bits;
        }
        return true;
    }

    Change::Change( const Box & b, uint8_t * const screen, const int least )
    {
        if ( it.whole || it.part || h3::paletteCounting() || b.empty() || ( b.x1 - b.x0 ) * ( b.y1 - b.y0 ) < least )
            return;
        for ( const uint32_t room : ROOMS )
            if ( ( it.part = static_cast<uint8_t *>( bigAlloc( room ) ) ) ) {
                it.room = room - TOUCHED;
                it.touched = reinterpret_cast<uint32_t *>( it.part + it.room );
                memset( it.touched, 0, TOUCHED );
                break;
            }
        it.n = 0;
        it.waited = false;
        it.screen = screen;
        _mine = it.part;
    }
    Change::~Change()
    {
        if ( !_mine )
            return;
        shows();
        bigFree( it.part );
        it.part = nullptr;
    }
}
