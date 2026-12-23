/*
 * pico-heroes3 - one 256-colour palette for a screen.
 *
 * Each sprite of the game has 256 colours of its own and the original mixes them in 16 bits;
 * the board's 640x480 picture is 8 bits with one palette. The colours the screen's sprites
 * use are counted, weighed and cut into boxes (median cut, then a few rounds of k-means).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cmath>
#include <cstring>

#include "h3.h"

namespace h3
{
    uint8_t palette[256][3];
    uint8_t shade[2][256];
    uint32_t blendRgb[256];
    uint8_t blendTo[32768];

    namespace
    {
        struct Colour
        {
            uint8_t c[3];
            uint8_t box;
            float weight;
            uint32_t count;
        };
        constexpr int CELLS = 32768;
        uint32_t * counts;
        bool counting; /* from paletteBegin() to paletteEnd(): afterwards the memory is paletteQuick()'s */
        float psnr;

        inline int distance( const uint8_t * p, const int r, const int g, const int b )
        {
            const int dr = p[0] - r, dg = p[1] - g, db = p[2] - b;
            return 2 * dr * dr + 4 * dg * dg + 3 * db * db;
        }

        /* the free entries only: the players' colours are for flags */
        int H3_FAST( nearestOf )( const int r, const int g, const int b, const int from, const int to )
        {
            int best = from;
            int bestD = 1 << 30;
            for ( int i = from; i < to; ++i ) {
                const int d = distance( palette[i], r, g, b );
                if ( d < bestD ) {
                    bestD = d;
                    best = i;
                }
            }
            return best;
        }

        void blendColours()
        {
            for ( int i = 0; i < 256; ++i )
                blendRgb[i] = ( ( palette[i][0] >> 2 ) + BLEND_LOW ) << 20 | ( ( palette[i][1] >> 2 ) + BLEND_LOW ) << 10 | ( ( palette[i][2] >> 2 ) + BLEND_LOW );
        }

        struct Box
        {
            int first, count, axis;
            float cost;
        };

        void measure( Box & box, const Colour * list )
        {
            float sum[3] = {}, sq[3] = {}, w = 0;
            for ( int i = box.first; i < box.first + box.count; ++i ) {
                w += list[i].weight;
                for ( int k = 0; k < 3; ++k ) {
                    const float v = list[i].c[k];
                    sum[k] += v * list[i].weight;
                    sq[k] += v * v * list[i].weight;
                }
            }
            static const float scale[3] = { 2, 4, 3 };
            box.axis = 0;
            box.cost = 0;
            for ( int k = 0; k < 3; ++k ) {
                const float v = scale[k] * ( sq[k] - sum[k] * sum[k] / w );
                if ( v > box.cost ) {
                    box.cost = v;
                    box.axis = k;
                }
            }
            if ( box.count < 2 )
                box.cost = 0;
        }
    }

    bool paletteBegin()
    {
        if ( !counts )
            counts = static_cast<uint32_t *>( bigAlloc( CELLS * sizeof( uint32_t ) ) );
        if ( !counts ) {
            lastError = "no memory for the palette";
            return false;
        }
        memset( counts, 0, CELLS * sizeof( uint32_t ) );
        counting = true;
        return true;
    }

    void paletteCount( const int r, const int g, const int b, const uint32_t n )
    {
        if ( counting )
            counts[( r >> 3 ) << 10 | ( g >> 3 ) << 5 | b >> 3] += n;
    }

    uint8_t paletteNearest( const int r, const int g, const int b )
    {
        return static_cast<uint8_t>( nearestOf( r, g, b, PAL_FREE, 256 ) );
    }

    /* the counters' memory: they are done with when this is used */
    uint8_t paletteQuick( const int r, const int g, const int b )
    {
        const int cell = ( r >> 3 ) << 10 | ( g >> 3 ) << 5 | b >> 3;
        uint8_t & k = reinterpret_cast<uint8_t *>( counts )[cell]; /* 0: not looked for yet, and never an answer */
        if ( !k )
            k = paletteNearest( ( r & 0xF8 ) | r >> 5, ( g & 0xF8 ) | g >> 5, ( b & 0xF8 ) | b >> 5 );
        return k;
    }

    bool paletteCounting()
    {
        return counting;
    }

    void * paletteKeep()
    {
        uint8_t * p = static_cast<uint8_t *>( bigAlloc( sizeof palette + sizeof shade + sizeof blendTo ) );
        if ( p ) {
            memcpy( p, palette, sizeof palette );
            memcpy( p + sizeof palette, shade, sizeof shade );
            memcpy( p + sizeof palette + sizeof shade, blendTo, sizeof blendTo );
        }
        return p;
    }

    void paletteBack( void * kept )
    {
        const uint8_t * p = static_cast<const uint8_t *>( kept );
        if ( !p )
            return;
        memcpy( palette, p, sizeof palette );
        memcpy( shade, p + sizeof palette, sizeof shade );
        memcpy( blendTo, p + sizeof palette + sizeof shade, sizeof blendTo );
        blendColours();
        bigFree( kept );
        memset( counts, 0, CELLS );
        counting = false;
    }

    float palettePsnr()
    {
        return psnr;
    }

    void paletteEnd( const bool withMix )
    {
        static const uint8_t fixed[PAL_FREE][3] = { { 0, 0, 0 }, { 255, 0, 0 }, { 49, 82, 255 }, { 156, 115, 82 }, { 66, 148, 41 },
                                                    { 255, 132, 0 }, { 140, 41, 165 }, { 8, 156, 165 }, { 198, 123, 140 }, { 132, 132, 132 } };
        memset( palette, 0, sizeof palette );
        memcpy( palette, fixed, sizeof fixed );
        memset( palette[PAL_WHITE], 255, 3 );
        /* PAL_FREE stays black, so that dark colours find one */
        constexpr int FIRST = PAL_FREE + 1, WANT = PAL_WHITE - FIRST;

        int n = 0;
        for ( int i = 0; i < CELLS; ++i )
            n += counts[i] != 0;
        Colour * list = n ? static_cast<Colour *>( bigAlloc( n * sizeof( Colour ) ) ) : nullptr;
        static Box box[WANT] H3_COLD;
        int boxes = 0;
        if ( list ) {
            n = 0;
            for ( int i = 0; i < CELLS; ++i )
                if ( counts[i] ) {
                    const int c[3] = { i >> 10, ( i >> 5 ) & 31, i & 31 };
                    for ( int k = 0; k < 3; ++k )
                        list[n].c[k] = static_cast<uint8_t>( c[k] << 3 | c[k] >> 2 );
                    list[n].count = counts[i];
                    list[n++].weight = std::sqrt( static_cast<float>( counts[i] ) ); /* small things must keep their colours */
                }
            box[0] = { 0, n, 0, 0 };
            measure( box[0], list );
            boxes = 1;
            while ( boxes < WANT ) {
                Box * b = std::max_element( box, box + boxes, []( const Box & l, const Box & r ) { return l.cost < r.cost; } );
                if ( b->cost <= 0 )
                    break;
                const int axis = b->axis;
                std::sort( list + b->first, list + b->first + b->count, [axis]( const Colour & l, const Colour & r ) { return l.c[axis] < r.c[axis]; } );
                float sum = 0, w = 0;
                for ( int i = b->first; i < b->first + b->count; ++i ) {
                    sum += list[i].c[axis] * list[i].weight;
                    w += list[i].weight;
                }
                int cut = 1;
                while ( cut < b->count - 1 && list[b->first + cut].c[axis] <= sum / w )
                    ++cut;
                Box & fresh = box[boxes++];
                fresh = { b->first + cut, b->count - cut, 0, 0 };
                b->count = cut;
                measure( *b, list );
                measure( fresh, list );
                alive();
            }
            for ( int i = 0; i < boxes; ++i )
                for ( int j = box[i].first; j < box[i].first + box[i].count; ++j )
                    list[j].box = static_cast<uint8_t>( i );
            static float acc[WANT][4] H3_COLD;
            for ( int round = 0; round < 4; ++round ) {
                memset( acc, 0, sizeof acc );
                for ( int i = 0; i < n; ++i ) {
                    float * a = acc[list[i].box];
                    for ( int k = 0; k < 3; ++k )
                        a[k] += list[i].c[k] * list[i].weight;
                    a[3] += list[i].weight;
                }
                for ( int i = 0; i < boxes; ++i )
                    if ( acc[i][3] > 0 )
                        for ( int k = 0; k < 3; ++k )
                            palette[FIRST + i][k] = static_cast<uint8_t>( acc[i][k] / acc[i][3] + 0.5f );
                if ( round == 3 )
                    break;
                for ( int i = 0; i < n; ++i ) {
                    list[i].box = static_cast<uint8_t>( nearestOf( list[i].c[0], list[i].c[1], list[i].c[2], FIRST, FIRST + boxes ) - FIRST );
                    if ( !( i & 1023 ) )
                        alive();
                }
            }
            double error = 0, total = 0;
            for ( int i = 0; i < n; ++i ) {
                const uint8_t * p = palette[paletteNearest( list[i].c[0], list[i].c[1], list[i].c[2] )];
                for ( int k = 0; k < 3; ++k )
                    error += static_cast<double>( list[i].count ) * ( p[k] - list[i].c[k] ) * ( p[k] - list[i].c[k] );
                total += 3.0 * list[i].count;
                if ( !( i & 1023 ) )
                    alive();
            }
            psnr = error > 0 ? static_cast<float>( 10 * std::log10( 255.0 * 255.0 * total / error ) ) : 99;
            bigFree( list );
        }
        memset( counts, 0, CELLS );
        counting = false;
        for ( int i = 0; i < 256; ++i ) {
            const uint8_t * p = palette[i];
            shade[0][i] = paletteNearest( p[0] * 3 / 4, p[1] * 3 / 4, p[2] * 3 / 4 );
            shade[1][i] = paletteNearest( p[0] / 2, p[1] / 2, p[2] / 2 );
        }
        if ( withMix ) {
            for ( int i = 0; i < CELLS; ++i ) {
                if ( !( i & 255 ) )
                    alive();
                blendTo[i] = paletteNearest( ( i >> 10 ) << 3 | 4, ( i >> 5 & 31 ) << 3 | 4, ( i & 31 ) << 3 | 4 );
            }
            for ( int i = 1; i < 256; ++i ) /* what is one colour stays it */
                blendTo[( palette[i][0] >> 3 ) << 10 | ( palette[i][1] >> 3 ) << 5 | palette[i][2] >> 3] = static_cast<uint8_t>( i );
            blendColours();
        }
    }
}
