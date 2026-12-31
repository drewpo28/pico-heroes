/*
 * pico-heroes - one 256-colour palette for a screen.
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

        /* The colours are looked for in their part of the cube only, one of 8x8x8: who can be the nearest to
         * something in it is found once for each. It is exact: of the equal ones the first, too. */
        constexpr int PARTS = 512, SOME = 63;
        struct Near
        {
            uint8_t n, who[SOME]; /* n 0: they are too many, all are looked at */
        };
        Near near[PARTS] H3_COLD;
        int nearFrom, nearTo;

        void nearFind( const int from, const int to )
        {
            nearFrom = from;
            nearTo = to;
            /* along each axis, for each of its eighths: the least it can be from each colour and the most */
            static int least[3][8][256] H3_COLD, most[3][8][256] H3_COLD;
            static const int scale[3] = { 2, 4, 3 };
            for ( int k = 0; k < 3; ++k )
                for ( int e = 0; e < 8; ++e )
                    for ( int i = from; i < to; ++i ) {
                        const int a = ( e << 5 ) - palette[i][k], b = a + 31; /* both its ends from the colour */
                        const int in = a > 0 ? a : b < 0 ? b : 0, out = -a > b ? a : b;
                        least[k][e][i] = scale[k] * in * in;
                        most[k][e][i] = scale[k] * out * out;
                    }
            for ( int two = 0; two < 64; ++two ) {
                int low[256], high[256];
                for ( int i = from; i < to; ++i ) {
                    low[i] = least[0][two >> 3][i] + least[1][two & 7][i];
                    high[i] = most[0][two >> 3][i] + most[1][two & 7][i];
                }
                for ( int e = 0; e < 8; ++e ) {
                    const int * const l = least[2][e], * const m = most[2][e];
                    int sure = 1 << 30, n = 0; /* one of them surely is not beyond it */
                    for ( int i = from; i < to; ++i )
                        sure = std::min( sure, high[i] + m[i] );
                    Near o;
                    for ( int i = from; i < to && n <= SOME; ++i )
                        if ( low[i] + l[i] <= sure ) {
                            if ( n < SOME )
                                o.who[n] = static_cast<uint8_t>( i );
                            ++n;
                        }
                    o.n = static_cast<uint8_t>( n > SOME ? 0 : n );
                    near[two << 3 | e] = o;
                }
            }
            alive();
        }

        /* the free entries only: the players' colours are for flags. nearFind() was before it */
        int H3_FAST( nearestOf )( const int r, const int g, const int b )
        {
            const Near & o = near[( r >> 5 ) << 6 | ( g >> 5 ) << 3 | b >> 5];
            int best = nearFrom, bestD = 1 << 30;
            const int n = o.n ? o.n : nearTo - nearFrom;
            for ( int k = 0; k < n; ++k ) {
                const int i = o.n ? o.who[k] : nearFrom + k;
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

    /* blendTo[]: by the parts, each cut again into eight of 2x2x2 cells */
    static void H3_FAST( blendCells )()
    {
        for ( int p = 0; p < PARTS; ++p ) {
            const int n = near[p].n ? near[p].n : nearTo - nearFrom;
            uint8_t who[256], c[256][3];
            for ( int k = 0; k < n; ++k ) {
                who[k] = static_cast<uint8_t>( near[p].n ? near[p].who[k] : nearFrom + k );
                memcpy( c[k], palette[who[k]], 3 );
            }
            const int pr = p >> 6 << 2, pg = ( p >> 3 & 7 ) << 2, pb = ( p & 7 ) << 2; /* in cells */
            for ( int s = 0; s < 8; ++s ) {
                const int r = pr + ( s >> 2 ) * 2, g = pg + ( s >> 1 & 1 ) * 2, b = pb + ( s & 1 ) * 2;
                /* the middle of the eight points is no further than 4 along each axis from them: what is
                 * further than the nearest by more than that can give is none's */
                const int mr = r * 8 + 8, mg = g * 8 + 8, mb = b * 8 + 8;
                int best = 1 << 30, far[256];
                for ( int k = 0; k < n; ++k ) {
                    const int dr = std::abs( c[k][0] - mr ), dg = std::abs( c[k][1] - mg ), db = std::abs( c[k][2] - mb );
                    const int in = 2 * std::max( 0, dr - 4 ) * std::max( 0, dr - 4 ) + 4 * std::max( 0, dg - 4 ) * std::max( 0, dg - 4 ) + 3 * std::max( 0, db - 4 ) * std::max( 0, db - 4 );
                    const int out = 2 * ( dr + 4 ) * ( dr + 4 ) + 4 * ( dg + 4 ) * ( dg + 4 ) + 3 * ( db + 4 ) * ( db + 4 );
                    far[k] = in;
                    best = std::min( best, out );
                }
                uint8_t some[256];
                int m = 0;
                for ( int k = 0; k < n; ++k )
                    if ( far[k] <= best )
                        some[m++] = static_cast<uint8_t>( k );
                for ( int e = 0; e < 8; ++e ) {
                    const int x = r + ( e >> 2 ), y = g + ( e >> 1 & 1 ), z = b + ( e & 1 );
                    int d = 1 << 30, is = 0;
                    for ( int k = 0; k < m; ++k ) {
                        const int v = distance( c[some[k]], x << 3 | 4, y << 3 | 4, z << 3 | 4 );
                        if ( v < d ) {
                            d = v;
                            is = some[k];
                        }
                    }
                    blendTo[x << 10 | y << 5 | z] = who[is];
                }
            }
            if ( !( p & 15 ) )
                alive();
        }
    }

    bool paletteBegin()
    {
        if ( !counts )
            counts = static_cast<uint32_t *>( roomAlloc( CELLS * sizeof( uint32_t ) ) );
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
        return static_cast<uint8_t>( nearestOf( r, g, b ) );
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
        uint8_t * p = static_cast<uint8_t *>( roomAlloc( sizeof palette + sizeof shade + sizeof blendTo ) );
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
        nearFind( PAL_FREE, 256 );
        bigFree( kept );
        memset( counts, 0, CELLS );
        counting = false;
    }

    float palettePsnr()
    {
        return psnr;
    }

    bool paletteFits()
    {
        int n = 0;
        for ( int i = 0; counts && i < CELLS; ++i )
            n += counts[i] != 0;
        void * const list = n ? bigAlloc( n * sizeof( Colour ) ) : nullptr;
        bigFree( list );
        return !n || list;
    }

    void paletteEnd( const bool withMix )
    {
        const uint64_t began = nowUs();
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
                float sum = 0, w = 0;
                for ( int i = b->first; i < b->first + b->count; ++i ) {
                    sum += list[i].c[axis] * list[i].weight;
                    w += list[i].weight;
                }
                const float middle = sum / w;
                const auto part = std::partition( list + b->first, list + b->first + b->count, [axis, middle]( const Colour & l ) { return l.c[axis] <= middle; } );
                const int cut = std::max( 1, std::min( b->count - 1, static_cast<int>( part - list ) - b->first ) );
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
                nearFind( FIRST, FIRST + boxes );
                for ( int i = 0; i < n; ++i ) {
                    list[i].box = static_cast<uint8_t>( nearestOf( list[i].c[0], list[i].c[1], list[i].c[2] ) - FIRST );
                    if ( !( i & 1023 ) )
                        alive();
                }
            }
            nearFind( PAL_FREE, 256 );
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
        else
            nearFind( PAL_FREE, 256 );
        memset( counts, 0, CELLS );
        counting = false;
        for ( int i = 0; i < 256; ++i ) {
            const uint8_t * p = palette[i];
            shade[0][i] = paletteNearest( p[0] * 3 / 4, p[1] * 3 / 4, p[2] * 3 / 4 );
            shade[1][i] = paletteNearest( p[0] / 2, p[1] / 2, p[2] / 2 );
        }
        if ( withMix ) {
            blendCells();
            for ( int i = 1; i < 256; ++i ) /* what is one colour stays it */
                blendTo[( palette[i][0] >> 3 ) << 10 | ( palette[i][1] >> 3 ) << 5 | palette[i][2] >> 3] = static_cast<uint8_t>( i );
            blendColours();
        }
        stats.paletteUs += nowUs() - began;
    }
}
