/*
 * pico-heroes - see film.h
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "film.h"
#include "sound.h"
#include "window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "filmdata.h"

#ifdef __ARM_FEATURE_SIMD32
#include <arm_acle.h>
#endif

namespace h4
{
    using namespace film;
    namespace
    {
        char archive[120] H3_COLD;

        uint32_t four( const uint8_t * const p )
        {
            uint32_t v;
            memcpy( &v, p, 4 );
            return v;
        }
        /* the lowest bit of each byte comes first. Behind the end there are zeros */
        struct Bits
        {
            const uint8_t * from;
            uint32_t at, end; /* in bits */
            inline uint32_t look() const /* 25 of them at least */
            {
                return four( from + ( at >> 3 ) ) >> ( at & 7 );
            }
            inline uint32_t get( const uint32_t n )
            {
                const uint32_t v = look() & ( ( 1u << n ) - 1 );
                at += n;
                if ( at > end )
                    at = end;
                return v;
            }
            inline bool one()
            {
                return get( 1 );
            }
            inline int32_t sign( const uint32_t v )
            {
                return one() ? -static_cast<int32_t>( v ) : static_cast<int32_t>( v );
            }
            void word()
            {
                at = std::min( ( at + 31 ) & ~31u, end );
            }
        };

        enum
        {
            KINDS,
            BIG_KINDS,
            TONES,
            PATTERN,
            ACROSS,
            DOWN,
            WHOLE_FIRST,
            CHANGE_FIRST,
            RUNS,
            LISTS
        };
        enum
        {
            SAME,
            BIG,
            MOVED,
            RUN,
            REST,
            COSINES,
            FILLED,
            MOVED_COSINES,
            TWO,
            RAW
        };
        struct Tree
        {
            uint8_t which, is[16];
        };
        /* what is read ahead for a row of blocks, or for some */
        struct List
        {
            uint8_t *room, *put, *got; /* put: nullptr, there will be no more in this picture */
            uint32_t size;
            int bits;
            Tree tree;
        };

        constexpr int QUARTER = 2896, A2 = 2217, A3 = 3784, A4 = -5352;
        inline int times( const int a, const int b )
        {
            return static_cast<int>( static_cast<uint32_t>( a ) * static_cast<uint32_t>( b ) ) >> 11;
        }
        template <int STEP, typename OUT> inline void turn( const int32_t * const s, const OUT & out )
        {
            const int a0 = s[0] + s[4 * STEP], a1 = s[0] - s[4 * STEP], a2 = s[2 * STEP] + s[6 * STEP], a3 = times( QUARTER, s[2 * STEP] - s[6 * STEP] );
            const int a4 = s[5 * STEP] + s[3 * STEP], a5 = s[5 * STEP] - s[3 * STEP], a6 = s[STEP] + s[7 * STEP], a7 = s[STEP] - s[7 * STEP];
            const int b0 = a4 + a6, b1 = times( A3, a5 + a7 ), b2 = times( A4, a5 ) - b0 + b1, b3 = times( QUARTER, a6 - a4 ) - b2, b4 = times( A2, a7 ) + b3 - b1;
            out( 0, a0 + a2 + b0 );
            out( 1, a1 + a3 - a2 + b2 );
            out( 2, a1 - a3 + a2 + b3 );
            out( 3, a0 - a2 - b4 );
            out( 4, a0 - a2 + b4 );
            out( 5, a1 - a3 + a2 - b3 );
            out( 6, a1 + a3 - a2 - b2 );
            out( 7, a0 + a2 - b0 );
        }
        template <bool ADDS> void cosines( const int32_t * const in, uint8_t * to, const int stride )
        {
            int32_t half[64];
            for ( int i = 0; i < 8; ++i ) {
                const int32_t * const s = in + i;
                if ( !( s[8] | s[16] | s[24] | s[32] | s[40] | s[48] | s[56] ) )
                    for ( int k = 0; k < 64; k += 8 )
                        half[i + k] = s[0];
                else
                    turn<8>( s, [&half, i]( const int k, const int v ) __attribute__( ( always_inline ) ) { half[i + k * 8] = v; } );
            }
            for ( int j = 0; j < 8; ++j, to += stride )
                turn<1>( half + j * 8, [to]( const int k, const int v ) __attribute__( ( always_inline ) ) { to[k] = static_cast<uint8_t>( ( ADDS ? to[k] : 0 ) + ( ( v + 0x7F ) >> 8 ) ); } );
        }
        inline void copy8( uint8_t * to, const int stride, const uint8_t * from, const int wide )
        {
            for ( int j = 0; j < 8; ++j, to += stride, from += wide ) {
                uint32_t v[2];
                memcpy( v, from, 8 );
                memcpy( to, v, 8 );
            }
        }
        /* whole words from the frame and to it: it is past the cache, where each access smaller than that costs as much */
        inline void fetch( uint8_t * const to_, const uint8_t * const from_, const int words )
        {
            const uint32_t off = ( reinterpret_cast<uintptr_t>( from_ ) & 3 ) * 8;
            const uint32_t * from = reinterpret_cast<const uint32_t *>( from_ - off / 8 );
            uint32_t *to = reinterpret_cast<uint32_t *>( to_ ), *const end = to + words;
            if ( !off ) {
                for ( ; to < end; to += 2, from += 2 ) {
                    const uint32_t a = from[0], b = from[1];
                    to[0] = a, to[1] = b;
                }
                return;
            }
            for ( uint32_t last = *from++; to < end; to += 2, from += 2 ) {
                const uint32_t a = from[0], b = from[1];
                to[0] = last >> off | a << ( 32 - off );
                to[1] = a >> off | b << ( 32 - off );
                last = b;
            }
        }
        inline void store( uint8_t * const to_, const uint8_t * const from_, const int words )
        {
            const uint32_t * from = reinterpret_cast<const uint32_t *>( from_ );
            for ( uint32_t *to = reinterpret_cast<uint32_t *>( to_ ), *const end = to + words; to < end; to += 2, from += 2 ) {
                const uint32_t a = from[0], b = from[1];
                to[0] = a, to[1] = b;
            }
        }
        inline void fill( uint8_t * to, const int stride, const int n, const uint8_t v )
        {
            for ( int j = 0; j < n; ++j, to += stride )
                memset( to, v, n );
        }

        /* the coefficients come from the highest bit to the lowest, and which there are as a tree of fours. found( place in the scan, sign, bit ) is a new one */
        struct Known
        {
            uint8_t at[128], how[128];
            int from = 64, to = 64;
            void add( const int a, const int h )
            {
                at[to] = static_cast<uint8_t>( a );
                how[to++] = static_cast<uint8_t>( h );
            }
        };
        template <typename F> inline bool search( Bits & b, Known & k, const F & found )
        {
            for ( int i = k.from; i < k.to; ) {
                if ( !( k.at[i] | k.how[i] ) || !b.one() ) {
                    ++i;
                    continue;
                }
                int c = k.at[i];
                const int how = k.how[i];
                if ( how == 1 ) {
                    k.how[i] = 2;
                    for ( int n = 0; n < 3 && k.to < 128; ++n )
                        k.add( c += 4, 2 );
                }
                else if ( how == 3 ) {
                    k.at[i] = k.how[i] = 0;
                    ++i;
                    if ( !found( c ) )
                        return false;
                }
                else {
                    if ( how == 0 ) {
                        k.at[i] = static_cast<uint8_t>( c + 4 );
                        k.how[i] = 1;
                    }
                    else {
                        k.at[i] = k.how[i] = 0;
                        ++i;
                    }
                    for ( int n = 0; n < 4; ++n, ++c )
                        if ( b.one() ) {
                            if ( k.from > 0 ) {
                                k.at[--k.from] = static_cast<uint8_t>( c );
                                k.how[k.from] = 3;
                            }
                        }
                        else if ( !found( c ) )
                            return false;
                }
            }
            return true;
        }
        void coefficients( Bits & b, int32_t * const block, const int32_t * const by )
        {
            Known k;
            k.add( 4, 0 ), k.add( 24, 0 ), k.add( 44, 0 ), k.add( 1, 3 ), k.add( 2, 3 ), k.add( 3, 3 );
            uint8_t have[64];
            int n = 0;
            for ( int bit = static_cast<int>( b.get( 4 ) ) - 1; bit >= 0; --bit )
                search( b, k, [&]( const int c ) __attribute__( ( always_inline ) ) {
                    const uint32_t v = bit ? b.get( bit ) | 1u << bit : 1;
                    block[SCAN[c & 63]] = b.sign( v );
                    if ( n < 64 )
                        have[n++] = static_cast<uint8_t>( c & 63 );
                    return true;
                } );
            const int32_t * const q = by + 64 * b.get( 4 );
            block[0] = static_cast<int32_t>( static_cast<uint32_t>( block[0] ) * static_cast<uint32_t>( q[0] ) ) >> 11;
            for ( int i = 0; i < n; ++i ) {
                int32_t & v = block[SCAN[have[i]]];
                v = static_cast<int32_t>( static_cast<uint32_t>( v ) * static_cast<uint32_t>( q[have[i]] ) ) >> 11;
            }
        }
        /* what is added to a block that was moved */
        void rest( Bits & b, uint8_t * to, const int stride )
        {
            int16_t block[64] = {};
            Known k;
            k.add( 4, 0 ), k.add( 24, 0 ), k.add( 44, 0 ), k.add( 0, 2 );
            uint8_t have[64];
            int n = 0, left = static_cast<int>( b.get( 7 ) );
            for ( int bit = 1 << b.get( 3 ); bit; bit >>= 1 ) {
                bool goes = true;
                for ( int i = 0; i < n && goes; ++i )
                    if ( b.one() ) {
                        int16_t & v = block[have[i]];
                        v = static_cast<int16_t>( v < 0 ? v - bit : v + bit );
                        goes = --left >= 0;
                    }
                if ( !goes || !search( b, k, [&]( const int c ) __attribute__( ( always_inline ) ) {
                         const uint8_t is = SCAN[c & 63];
                         if ( n < 64 )
                             have[n++] = is;
                         block[is] = static_cast<int16_t>( b.sign( bit ) );
                         return --left >= 0;
                     } ) )
                    break;
            }
            for ( int j = 0; j < 8; ++j, to += stride )
                for ( int i = 0; i < 8; ++i )
                    to[i] = static_cast<uint8_t>( to[i] + block[j * 8 + i] );
        }
    }

    constexpr int QUEUE = 64;
    constexpr uint32_t HELD = 512 * 1024; /* more than a second of the logos */
    struct Film::Rest /* its long functions are in one section with plane() */
    {
        h3::File * file;
        uint32_t base, size, most; /* of the film in the archive; its biggest picture */
        uint32_t * index;          /* where each picture begins, and the end */
        uint8_t * packed; /* pictures as they are in the file, one after another and round again */
        uint32_t held;    /* room there */
        struct
        {
            uint32_t at, n, sound; /* sound: what of it is before the picture */
        } queue[QUEUE];
        int had; /* pictures that were read */
        uint64_t news[600 / 16 + 1]; /* what paintNew() has to do: blocks of sixteen, a bit each */
        uint8_t *frame, *frameAt; /* luma, then the two others; past the cache, and as it was given */
        /* blocks that are other than in the picture before: a bit each */
        uint32_t fresh[3][600 / 8][( WIDEST / 8 + 31 ) / 32];
        int wide[3], high[3], at[3]; /* of a plane, in whole blocks */
        uint16_t * canvas;
        Bits bits;
        List list[LISTS];
        Tree high_[16]; /* of a colour's upper half, by the last one */
        uint8_t lastHigh;
        uint8_t code[16 * 128]; /* seven bits: what it is and how long << 4 */
        Took took;
        /* sound */
        int rate, length, bands, heard; /* length: of a transform, both sides by turns; heard: frames in pcm */
        bool stereo, first;
        uint16_t band[26];
        float by[96], before[MOST_SOUND / 16];
        float * turns; /* cosines and sines of a whole circle in length steps */
        int16_t * pcm;
        uint32_t room; /* of it, in frames */

        uint8_t code4( Tree & t )
        {
            const uint8_t is = code[t.which << 7 | ( bits.look() & 127 )];
            bits.at = std::min( bits.at + ( is >> 4 ), bits.end );
            return t.is[is & 15];
        }
        void read( Tree & t )
        {
            t.which = static_cast<uint8_t>( bits.get( 4 ) );
            uint8_t a[16], b[16];
            if ( !t.which ) {
                for ( int i = 0; i < 16; ++i )
                    t.is[i] = static_cast<uint8_t>( i );
            }
            else if ( bits.one() ) {
                uint32_t had = 0;
                int n = static_cast<int>( bits.get( 3 ) ) + 1;
                for ( int i = 0; i < n; ++i )
                    had |= 1u << ( t.is[i] = static_cast<uint8_t>( bits.get( 4 ) ) );
                for ( int i = 0; i < 16 && n < 16; ++i )
                    if ( !( had >> i & 1 ) )
                        t.is[n++] = static_cast<uint8_t>( i );
            }
            else { /* sorted by merging, a bit says from which half */
                const int deep = static_cast<int>( bits.get( 2 ) ) + 1;
                uint8_t *in = a, *out = b;
                for ( int i = 0; i < 16; ++i )
                    in[i] = static_cast<uint8_t>( i );
                for ( int d = 0; d < deep; ++d ) {
                    const int size = 1 << d;
                    uint8_t * to = out;
                    for ( int i = 0; i < 16; i += size * 2 ) {
                        const uint8_t *p = in + i, *q = p + size;
                        const uint8_t *const pe = q, *const qe = q + size;
                        while ( p < pe && q < qe )
                            *to++ = bits.one() ? *q++ : *p++;
                        while ( p < pe )
                            *to++ = *p++;
                        while ( q < qe )
                            *to++ = *q++;
                    }
                    std::swap( in, out );
                }
                memcpy( t.is, in, 16 );
            }
        }
        /* how many come now; 0: enough is there, or there are no more */
        uint32_t more( List & l, const uint32_t bytes = 1 )
        {
            if ( !l.put || l.put > l.got )
                return 0;
            const uint32_t n = bits.get( l.bits );
            if ( !n ) {
                l.put = nullptr;
                return 0;
            }
            l.put = l.got = l.room;
            return std::min( n, l.size / bytes );
        }
        void kinds( List & l )
        {
            const uint32_t n = more( l );
            if ( !n )
                return;
            if ( bits.one() ) {
                memset( l.put, static_cast<int>( bits.get( 4 ) ), n );
                l.put += n;
                return;
            }
            static const uint8_t RUNS_[4] = { 4, 8, 12, 32 };
            uint8_t last = 0;
            for ( uint8_t * const end = l.put + n; l.put < end; ) {
                const uint8_t v = code4( l.tree );
                if ( v < 12 )
                    *l.put++ = last = v;
                else {
                    const int run = std::min<int>( RUNS_[v - 12], static_cast<int>( end - l.put ) );
                    memset( l.put, last, run );
                    l.put += run;
                }
            }
        }
        void colours( List & l )
        {
            const uint32_t n = more( l );
            if ( !n )
                return;
            const bool all = bits.one();
            for ( uint8_t * const end = l.put + n; l.put < end; ) {
                lastHigh = code4( high_[lastHigh] );
                const uint8_t v = static_cast<uint8_t>( lastHigh << 4 | code4( l.tree ) );
                if ( all ) {
                    memset( l.put, v, n );
                    l.put = end;
                }
                else
                    *l.put++ = v;
            }
        }
        void patterns( List & l )
        {
            const uint32_t n = more( l );
            if ( !n )
                return;
            for ( uint8_t * const end = l.put + n; l.put < end; ) {
                const uint8_t low = code4( l.tree );
                *l.put++ = static_cast<uint8_t>( low | code4( l.tree ) << 4 );
            }
        }
        void fours( List & l, const bool sign )
        {
            const uint32_t n = more( l );
            if ( !n )
                return;
            const bool all = bits.one();
            for ( uint8_t * const end = l.put + n; l.put < end; ) {
                const uint32_t v = all ? bits.get( 4 ) : code4( l.tree );
                const uint8_t is = static_cast<uint8_t>( sign && v ? bits.sign( v ) : static_cast<int32_t>( v ) );
                if ( all ) {
                    memset( l.put, is, n );
                    l.put = end;
                }
                else
                    *l.put++ = is;
            }
        }
        void firsts( List & l, const bool sign )
        {
            const uint32_t n = more( l, 2 );
            if ( !n )
                return;
            const uint32_t is = bits.get( sign ? 10 : 11 );
            int32_t v = sign && is ? bits.sign( is ) : static_cast<int32_t>( is );
            int16_t * to = reinterpret_cast<int16_t *>( l.put );
            *to++ = static_cast<int16_t>( v );
            for ( uint32_t i = 1; i < n; i += 8 ) {
                const uint32_t wide_ = bits.get( 4 );
                for ( uint32_t k = std::min<uint32_t>( 8, n - i ); k--; *to++ = static_cast<int16_t>( v ) )
                    if ( const uint32_t d = wide_ ? bits.get( wide_ ) : 0 )
                        v += bits.sign( d );
            }
            l.put = reinterpret_cast<uint8_t *>( to );
        }
        uint8_t next( const int l )
        {
            return *list[l].got++;
        }
        int next2( const int l )
        {
            int16_t v;
            memcpy( &v, list[l].got, 2 );
            list[l].got += 2;
            return v;
        }
        bool runs( uint8_t * const to, const int stride )
        {
            const uint8_t * scan = PATTERNS + 64 * bits.get( 4 );
            int i = 0;
            const auto put = [&]( const uint8_t v ) {
                const uint8_t at_ = *scan++;
                to[( at_ >> 3 ) * stride + ( at_ & 7 )] = v;
            };
            do {
                const int run = next( RUNS ) + 1;
                if ( ( i += run ) > 64 )
                    return false;
                const bool all = bits.one();
                uint8_t v = all ? next( TONES ) : 0;
                for ( int k = 0; k < run; ++k )
                    put( all ? v : next( TONES ) );
            } while ( i < 63 );
            if ( i == 63 )
                put( next( TONES ) );
            return true;
        }
        void two( uint8_t * to, const int stride )
        {
            const uint8_t a = next( TONES ), b = next( TONES );
            for ( int j = 0; j < 8; ++j, to += stride ) {
                uint32_t v = next( PATTERN );
                for ( int i = 0; i < 8; ++i, v >>= 1 )
                    to[i] = v & 1 ? b : a;
            }
        }
        void whole( uint8_t * const to, const int stride, const int first_, const int32_t * const by_, const bool adds )
        {
            int32_t block[64] = {};
            block[0] = next2( first_ );
            coefficients( bits, block, by_ );
            adds ? cosines<true>( block, to, stride ) : cosines<false>( block, to, stride );
        }
    };

    /* ---- the archive ---- */
    void Film::from( const char * const folder )
    {
        snprintf( archive, sizeof archive, "%s/movies.h4r", folder );
    }
    namespace
    {
        h3::File * find( const char * const name, uint32_t & at, uint32_t & size )
        {
            h3::File * const f = archive[0] ? h3::fileOpen( archive, 0 ) : nullptr;
            uint8_t head[8], b[1024];
            if ( f && h3::fileStream( f, 0, head, 8 ) && !memcmp( head, "H4R\5", 4 ) ) {
                char is[64];
                const int n = snprintf( is, sizeof is, "bink.%s.h4d", name );
                uint32_t p = four( head + 4 );
                const uint32_t end = h3::fileSize( f ), have = p < end ? std::min<uint32_t>( sizeof b, end - p ) : 0;
                if ( have > 4 && h3::fileStream( f, p, b, 4 ) )
                    for ( uint32_t left = std::min<uint32_t>( four( b ), 1000 ), k = ( p += 4, left ); k--; ) {
                        /* four numbers, three words with their length, how it is packed */
                        const uint32_t most = p < end ? std::min<uint32_t>( sizeof b, end - p ) : 0;
                        if ( most < 26 || !h3::fileStream( f, p, b, most ) )
                            break;
                        uint32_t q = 16, length = 0;
                        for ( int w = 0; w < 3 && q + 2 <= most; ++w ) {
                            const uint32_t l = b[q] | b[q + 1] << 8;
                            if ( !w )
                                length = l;
                            q += 2 + l;
                        }
                        if ( q + 4 > most )
                            break;
                        at = four( b );
                        size = four( b + 4 );
                        if ( length == static_cast<uint32_t>( n ) && !memcmp( b + 18, is, length ) && four( b + q ) == 1 && size > 44 && at < end && size <= end - at )
                            return f;
                        p += q + 4;
                    }
            }
            if ( f )
                h3::fileClose( f );
            lastError = f ? "the film is not in movies.h4r" : "no movies.h4r";
            return nullptr;
        }
    }
    bool Film::there( const char * const name )
    {
        uint32_t at, size;
        h3::File * const f = find( name, at, size );
        if ( f )
            h3::fileClose( f );
        return f;
    }

    bool Film::open( const char * const name, uint16_t * const canvas )
    {
        close();
        uint32_t at = 0, size = 0;
        h3::File * const f = find( name, at, size );
        if ( !f )
            return false;
        _r = static_cast<Rest *>( bigAlloc( sizeof( Rest ) ) );
        const auto fails = [this, f]( const char * const why ) {
            if ( !_r )
                h3::fileClose( f );
            close();
            lastError = why;
            return false;
        };
        if ( !_r )
            return fails( "no memory for a film" );
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        Rest & r = *_r;
        r.file = f;
        r.base = at;
        r.size = size;
        r.canvas = canvas;
        uint8_t h[56];
        if ( !h3::fileStream( f, at, h, 44 ) || memcmp( h, "BIKi", 4 ) )
            return fails( "a film of another kind" );
        _n = static_cast<int>( four( h + 8 ) );
        r.most = four( h + 12 );
        _w = static_cast<int>( four( h + 20 ) );
        _h = static_cast<int>( four( h + 24 ) );
        _num = four( h + 28 );
        _den = four( h + 32 );
        const uint32_t tracks = four( h + 40 );
        if ( _n < 1 || _n > 20000 || _w < 16 || _w > WIDEST || _h < 16 || _h > 600 || !_num || !_den || r.most > ( 1u << 20 ) || tracks > 1 || four( h + 36 ) & 0x120000 )
            return fails( "a film of another kind" );
        uint32_t p = 44;
        if ( tracks ) { /* its biggest piece, the rate and how, a number */
            if ( !h3::fileStream( f, at + p, h, 12 ) )
                return fails( "a film is broken" );
            r.rate = h[4] | h[5] << 8;
            r.room = std::min<uint32_t>( four( h ), 1u << 20 ) / 4; /* the first picture brings most of a second */
            const int how = h[6] | h[7] << 8;
            r.stereo = how & 0x2000;
            if ( how & 0x1000 || ( r.rate != 22050 && r.rate != 44100 ) || !r.stereo )
                return fails( "a film with sound of another kind" );
            p += 12;
        }
        r.index = static_cast<uint32_t *>( bigAlloc( ( _n + 1 ) * 4 ) );
        r.held = std::max( r.most + 16, std::min( size, HELD ) );
        r.packed = static_cast<uint8_t *>( bigAlloc( r.held ) );
        if ( !r.packed )
            r.packed = static_cast<uint8_t *>( bigAlloc( r.held = r.most + 16 ) );
        for ( int k = 0; k < 3; ++k ) {
            r.wide[k] = k ? ( _w + 15 ) / 16 * 8 : ( _w + 7 ) / 8 * 8;
            r.high[k] = k ? ( _h + 15 ) / 16 * 8 : ( _h + 7 ) / 8 * 8;
            r.at[k] = k ? r.at[k - 1] + r.wide[k - 1] * r.high[k - 1] : 0;
        }
        const uint32_t all = r.at[2] + r.wide[2] * r.high[2];
        if ( ( r.frameAt = static_cast<uint8_t *>( bigAlloc( all + 8 ) ) ) ) { /* the last row is read in whole words, a little too far */
            r.frame = static_cast<uint8_t *>( h3::bigPast( r.frameAt, all + 8 ) );
            memset( r.frame, 0, r.at[1] );
            memset( r.frame + r.at[1], 128, all - r.at[1] );
        }
        const int across = r.wide[0] / 8;
        const auto deep = []( const int v ) { return 32 - __builtin_clz( static_cast<unsigned>( v + 511 ) ); };
        bool memory = r.index && r.packed && r.frameAt;
        for ( int k = 0; k < LISTS; ++k ) {
            List & l = r.list[k];
            l.size = ( 1u << deep( k == TONES ? across * 64 : k == PATTERN ? across * 8 : k == RUNS ? across * 48 : across ) ) * ( k == WHOLE_FIRST || k == CHANGE_FIRST ? 2 : 1 );
            memory = ( l.room = static_cast<uint8_t *>( bigAlloc( l.size * 2 ) ) ) && memory;
            if ( l.room )
                memset( l.room, 0, l.size * 2 ); /* a broken film may read a row too far */
        }
        if ( tracks ) {
            r.length = r.rate == 22050 ? 2048 : 4096;
            const int half = r.rate; /* half of the rate of both sides together */
            static const uint16_t EDGES[25] = { 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 24500 };
            for ( r.bands = 1; r.bands < 25 && half > EDGES[r.bands - 1]; )
                ++r.bands;
            r.band[0] = 2;
            for ( int i = 1; i < r.bands; ++i )
                r.band[i] = static_cast<uint16_t>( ( EDGES[i - 1] * r.length / half ) & ~1 );
            r.band[r.bands] = static_cast<uint16_t>( r.length );
            const float root = 2.0f / std::sqrt( static_cast<float>( r.length ) );
            for ( int i = 0; i < 96; ++i )
                r.by[i] = std::exp( static_cast<float>( i ) * 0.15289164787221953823f ) * root;
            const int n = r.length;
            r.room = r.room / ( r.rate / 22050 ) + r.length;
            r.turns = static_cast<float *>( bigAlloc( n * 2 * sizeof( float ) ) );
            r.pcm = static_cast<int16_t *>( bigAlloc( r.room * 4 ) );
            if ( !r.turns || !r.pcm )
                memory = false;
            else
                for ( int i = 0; i < n * 2; i += 2 ) {
                    const float a = 3.14159265358979f * static_cast<float>( i ) / static_cast<float>( n );
                    r.turns[i] = std::cos( a );
                    r.turns[i + 1] = std::sin( a );
                }
        }
        if ( !memory )
            return fails( "no memory for a film" );
        if ( !h3::fileStream( f, at + p, r.index, _n * 4 ) )
            return fails( "a film is broken" );
        r.index[_n] = size;
        for ( int i = 0; i < _n; ++i ) {
            r.index[i] &= ~1u; /* whether it needs no other */
            if ( i && ( r.index[i] <= r.index[i - 1] || r.index[i] - r.index[i - 1] > r.most ) )
                return fails( "a film is broken" );
        }
        if ( r.index[_n] <= r.index[_n - 1] || r.index[_n] - r.index[_n - 1] > r.most )
            return fails( "a film is broken" );
        for ( int t = 0; t < 16; ++t )
            for ( int s = 0; s < 16; ++s )
                for ( int v = TREE_BITS[t * 16 + s], n = TREE_LENGTH[t * 16 + s]; v < 128; v += 1 << n )
                    r.code[t << 7 | v] = static_cast<uint8_t>( s | n << 4 );
        again();
        return true;
    }
    void Film::close()
    {
        if ( _r ) {
            h3::fileClose( _r->file );
            for ( List & l : _r->list )
                bigFree( l.room );
            for ( void * const p : { static_cast<void *>( _r->index ), static_cast<void *>( _r->packed ), static_cast<void *>( _r->frameAt ), static_cast<void *>( _r->turns ), static_cast<void *>( _r->pcm ), static_cast<void *>( _r ) } )
                bigFree( p );
        }
        _r = nullptr;
        _at = -1;
    }
    void Film::again()
    {
        _at = -1;
        _r->had = 0;
        memset( _r->news, 255, sizeof _r->news );
        memset( _r->fresh, 255, sizeof _r->fresh ); /* nothing is known of the frames */
        _r->first = true;
    }

    /* ---- a picture ---- */
    Film::Took Film::all H3_COLD;
    int Film::read() const
    {
        return _r ? _r->had : 0;
    }
    bool Film::ahead()
    {
        lastError = nullptr;
        if ( !_r || _r->had >= _n )
            return false;
        Rest & r = *_r;
        const int waits = r.had - ( _at + 1 );
        const uint32_t from = r.index[r.had], n = r.index[r.had + 1] - from, wants = ( n + 8 + 7 ) & ~7u;
        uint32_t to = 0;
        if ( waits >= QUEUE )
            return false;
        if ( waits ) {
            const auto & last = r.queue[( r.had - 1 ) % QUEUE];
            const uint32_t begins = r.queue[( _at + 1 ) % QUEUE].at;
            to = ( last.at + last.n + 8 + 7 ) & ~7u;
            if ( last.at >= begins ) {
                if ( to + wants > r.held && ( to = 0, wants > begins ) )
                    return false;
            }
            else if ( to + wants > begins )
                return false;
        }
        const uint64_t t0 = h3::nowUs();
        if ( from + n > r.size || !h3::fileStream( r.file, r.base + from, r.packed + to, n ) ) {
            lastError = "a film is broken";
            return false;
        }
        const uint8_t * const packed = r.packed + to;
        memset( r.packed + to + n, 0, 8 );
        const uint64_t t1 = h3::nowUs();
        uint32_t at = 0;
        r.heard = 0;
        if ( r.rate ) {
            const uint32_t size = n >= 4 ? four( packed ) : n;
            if ( size > n - 4 ) {
                lastError = "a film is broken";
                return false;
            }
            if ( size > 4 )
                hear( packed + 4, size );
            at = 4 + size;
        }
        r.queue[r.had++ % QUEUE] = { to, n, at };
        r.took.readUs = static_cast<uint32_t>( t1 - t0 );
        r.took.soundUs = static_cast<uint32_t>( h3::nowUs() - t1 );
        all.readUs += r.took.readUs;
        all.soundUs += r.took.soundUs;
        return true;
    }
    bool Film::next()
    {
        lastError = nullptr;
        if ( !_r || _at + 1 >= _n || ( _r->had == _at + 1 && !ahead() ) )
            return false;
        Rest & r = *_r;
        const auto & q = r.queue[( _at + 1 ) % QUEUE];
        const uint64_t t2 = h3::nowUs();
        r.bits = { r.packed + q.at + q.sound, 32, ( q.n - q.sound ) * 8 };
        for ( int k = 0; k < 3; ++k )
            if ( r.bits.at < r.bits.end && !plane( k ? 3 - k : 0 ) ) { /* the second colour comes first */
                lastError = "a film is broken";
                return false;
            }
        ++_at;
        for ( int k = 0; k < 3; ++k )
            for ( int j = 0; j < r.high[k] / 8; ++j )
                for ( int w = 0; w < ( WIDEST / 8 + 31 ) / 32; ++w )
                    for ( uint32_t v = r.fresh[k][j][w]; v; v &= v - 1 )
                        if ( const int n = ( w * 32 + __builtin_ctz( v ) ) >> ( k ? 0 : 1 ); n < 64 ) /* a broken film may name one beside the picture */
                            r.news[k ? j : j / 2] |= 1ull << n;
        r.took.pictureUs = static_cast<uint32_t>( h3::nowUs() - t2 );
        r.took.bytes = q.n;
        all.pictureUs += r.took.pictureUs;
        ++all.bytes;
        return true;
    }

    bool Film::plane( const int which )
    {
        Rest & r = *_r;
        const int wide = r.wide[which], high = r.high[which], across = wide / 8, down = high / 8;
        uint8_t * const frame = r.frame + r.at[which];
        /* there is one frame. What is new is made in the fast memory and goes there when nothing can be moved from below it any more: four rows of blocks
           by turns, the last of them where nothing is read meanwhile */
        static_assert( CANVAS * sizeof( uint16_t ) >= 3 * 8 * WIDEST );
        uint8_t * const spare = static_cast<uint8_t *>( h3::scratch( 8 * WIDEST ) );
        const auto ring = [&]( const int k ) { return ( k & 3 ) == 3 ? spare : reinterpret_cast<uint8_t *>( r.canvas ) + ( k & 3 ) * 8 * wide; };
        auto & is_ = r.fresh[which];
        const auto marks = []( uint32_t * const row, const int x ) { row[x >> 5] |= 1u << ( x & 31 ); };
        uint32_t put[4][( WIDEST / 8 + 31 ) / 32] = {}; /* what the rows have */
        const auto gives = [&]( const int k ) {
            uint32_t * const have = put[k & 3];
            const auto has = [have]( const int x ) { return have[x >> 5] >> ( x & 31 ) & 1; };
            const uint8_t * const from = ring( k );
            for ( int x = 0; x < across; ++x ) {
                if ( !has( x ) )
                    continue;
                const int first = x;
                while ( x < across && has( x ) )
                    ++x;
                for ( int j = 0; j < 8; ++j )
                    store( frame + ( k * 8 + j ) * wide + first * 8, from + j * wide + first * 8, ( x - first ) * 2 );
            }
            memset( have, 0, sizeof put[0] );
        };
        for ( auto & row : is_ )
            memset( row, 0, sizeof row );
        for ( int k = 0; k < LISTS; ++k ) {
            List & l = r.list[k];
            const auto deep = []( const int v ) { return 32 - __builtin_clz( static_cast<unsigned>( v + 511 ) ); };
            l.bits = deep( k == TONES ? across * 64 : k == PATTERN ? across * 8 : k == RUNS ? across * 48 : k == BIG_KINDS ? ( ( which ? _w / 2 : _w ) + 7 ) / 8 * 8 / 16 : ( ( which ? _w / 2 : _w ) + 7 ) / 8 );
            if ( k == TONES ) {
                for ( Tree & t : r.high_ )
                    r.read( t );
                r.lastHigh = 0;
            }
            if ( k != WHOLE_FIRST && k != CHANGE_FIRST )
                r.read( l.tree );
            l.put = l.got = l.room;
        }
        for ( int by = 0; by < down; ++by ) {
            r.kinds( r.list[KINDS] );
            r.kinds( r.list[BIG_KINDS] );
            r.colours( r.list[TONES] );
            r.patterns( r.list[PATTERN] );
            r.fours( r.list[ACROSS], true );
            r.fours( r.list[DOWN], true );
            r.firsts( r.list[WHOLE_FIRST], false );
            r.firsts( r.list[CHANGE_FIRST], true );
            r.fours( r.list[RUNS], false );
            for ( const List & l : r.list )
                if ( l.got > l.room + l.size )
                    return false;
            uint8_t *const row = ring( by ), *const under = ring( by + 1 );
            /* what was moved. Blocks that went the same way go together, a row of them at a time: each new place in the PSRAM costs as much as sixteen
               bytes, and what follows is nearly free. There: how far of this row it is done */
            int there = 0;
            const auto moved = [&]( const int bx ) {
                const uint8_t *way = r.list[ACROSS].got++, *tall = r.list[DOWN].got++;
                if ( bx < there )
                    return true;
                const uint8_t dx = *way++, dy = *tall++;
                const int most = ( ( down - 1 ) * wide + across - 1 ) * 8, at = ( by * 8 + static_cast<int8_t>( dy ) ) * wide + bx * 8 + static_cast<int8_t>( dx );
                const auto fits = [&]( const int i ) { return i >= 0 && i <= most && i + 7 * wide + 8 <= wide * high; };
                if ( !fits( at ) )
                    return false;
                int n = 1;
                for ( const uint8_t * next = r.list[KINDS].got; bx + n < across && ( *next == MOVED || *next == REST || *next == MOVED_COSINES ) && *way == dx && *tall == dy && fits( at + n * 8 ); ++n )
                    ++next, ++way, ++tall;
                there = bx + n;
                const uint8_t * from = frame + at;
                uint8_t * to = row + bx * 8;
                for ( int j = 0; j < 8; ++j, from += wide, to += wide )
                    fetch( to, from, n * 2 );
                return true;
            };
            for ( int bx = 0; bx < across; ++bx ) {
                uint8_t * const to = row + bx * 8;
                const int kind = r.next( KINDS );
                if ( kind == SAME )
                    continue;
                if ( kind != BIG || !( ( by | bx ) & 1 ) ) {
                    for ( int j = 0; j < ( kind == BIG ? 2 : 1 ) && by + j < down; ++j )
                        for ( int i = 0; i < ( kind == BIG ? 2 : 1 ); ++i ) {
                            marks( put[( by + j ) & 3], bx + i );
                            marks( is_[by + j], bx + i );
                        }
                }
                if ( kind == BIG && ( ( by | bx ) & 1 ) ) { /* it was painted with the row above */
                    ++bx;
                    continue;
                }
                bool good = true;
                switch ( kind ) {
                case BIG: {
                    uint8_t small[64];
                    const int is = r.next( BIG_KINDS );
                    if ( bx + 1 >= across )
                        return false;
                    uint8_t * const low = under + bx * 8;
                    if ( is == FILLED ) {
                        const uint8_t v = r.next( TONES );
                        for ( int j = 0; j < 8; ++j )
                            memset( to + j * wide, v, 16 ), memset( low + j * wide, v, 16 );
                    }
                    else {
                        if ( is == RUN )
                            good = r.runs( small, 8 );
                        else if ( is == COSINES )
                            r.whole( small, 8, WHOLE_FIRST, WHOLE, false );
                        else if ( is == TWO )
                            r.two( small, 8 );
                        else if ( is == RAW )
                            for ( uint8_t & v : small )
                                v = r.next( TONES );
                        else
                            return false;
                        for ( int j = 0; j < 8; ++j )
                            for ( int i = 0; i < 8; ++i ) {
                                uint8_t * const p = ( j < 4 ? to : low ) + ( j & 3 ) * 2 * wide + i * 2;
                                p[0] = p[1] = p[wide] = p[wide + 1] = small[j * 8 + i];
                            }
                    }
                    ++bx;
                    break;
                }
                case MOVED:
                    good = moved( bx );
                    break;
                case RUN:
                    good = r.runs( to, wide );
                    break;
                case REST:
                    if ( ( good = moved( bx ) ) )
                        rest( r.bits, to, wide );
                    break;
                case COSINES:
                    r.whole( to, wide, WHOLE_FIRST, WHOLE, false );
                    break;
                case FILLED:
                    fill( to, wide, 8, r.next( TONES ) );
                    break;
                case MOVED_COSINES:
                    if ( ( good = moved( bx ) ) )
                        r.whole( to, wide, CHANGE_FIRST, CHANGE, true );
                    break;
                case TWO:
                    r.two( to, wide );
                    break;
                case RAW:
                    copy8( to, wide, r.list[TONES].got, 8 );
                    r.list[TONES].got += 64;
                    break;
                default:
                    return false;
                }
                if ( !good )
                    return false;
            }
            /* nobody looks further up than fifteen rows */
            for ( int k = by - 2; k >= 0 && k <= ( by + 1 == down ? by : by - 2 ); ++k )
                gives( k );
            if ( by + 1 == down && by < 2 )
                for ( int k = 0; k <= by; ++k )
                    gives( k );
        }
        r.bits.word();
        h3::alive();
        return true;
    }

    namespace
    {
        /* BT.601, 16 to 235. A colour is three numbers of 13 bits, eight of them below the five that count; red and blue are in one word */
        struct Three
        {
            uint32_t both, green;
        };
        struct Hue /* what a pair of colours adds */
        {
            uint32_t both, green; /* red above; the green twice */
            Hue() = default;
            Hue( const int u, const int v )
            {
                const auto low = []( const int w ) { return static_cast<uint32_t>( w >> 3 ) & 0xFFFF; };
                both = low( 409 * ( v - 128 ) + 128 ) << 16 | low( 516 * ( u - 128 ) + 128 );
                green = low( -100 * ( u - 128 ) - 208 * ( v - 128 ) + 128 ) * 0x10001;
            }
        };
        /* two numbers of 16 bits in a word, as the processor has it */
#ifdef __ARM_FEATURE_SIMD32
        inline uint32_t added( const uint32_t a, const uint32_t b )
        {
            return static_cast<uint32_t>( __usat16( __sadd16( static_cast<int16x2_t>( a ), static_cast<int16x2_t>( b ) ), 13 ) );
        }
        inline int summed( const uint32_t a, const uint32_t b, const int c )
        {
            return __smlad( static_cast<int16x2_t>( a ), static_cast<int16x2_t>( b ), c );
        }
#else
        inline uint32_t added( const uint32_t a, const uint32_t b )
        {
            const auto fits = []( const int w ) { return static_cast<uint32_t>( w < 0 ? 0 : w > 8191 ? 8191 : w ); };
            return fits( static_cast<int16_t>( a >> 16 ) + static_cast<int16_t>( b >> 16 ) ) << 16 | fits( static_cast<int16_t>( a ) + static_cast<int16_t>( b ) );
        }
        inline int summed( const uint32_t a, const uint32_t b, const int c )
        {
            return static_cast<int16_t>( a >> 16 ) * static_cast<int16_t>( b >> 16 ) + static_cast<int16_t>( a ) * static_cast<int16_t>( b ) + c;
        }
#endif
        inline uint32_t halves( const uint32_t high, const uint32_t low ) /* the upper half of each */
        {
            return ( high & 0xFFFF0000 ) | low >> 16;
        }
        inline Three mixed( const int light, const Hue & h )
        {
            const uint32_t two = static_cast<uint32_t>( light ) << 16 | ( static_cast<uint32_t>( light ) & 0xFFFF );
            return { added( two, h.both ), added( two, h.green ) & 0xFFFF };
        }
        inline int lit( const int by25 ) /* the light of a pixel, by 25 */
        {
            return static_cast<int>( static_cast<uint32_t>( by25 ) * 763 >> 9 ) - 596;
        }

        /* the rows of a film as the screen wants them. Each is fetched from the slow memory and made narrower once, though two rows of the screen need it */
        class Rows
        {
        public:
            Rows( const uint8_t * const light, const uint8_t * const u, const uint8_t * const v, const int wide, const int wide2, const int from, const int till )
                : _grey( light ), _blue( u ), _red( v ), _wide( wide ), _wide2( wide2 ), _first( from >> 2 ), _last( ( till + 3 ) >> 2 )
            {
            }
            void at( const int j )
            {
                const int down = j & 3, row = j / 4 * 5 + down;
                weights = static_cast<uint32_t>( ( down + 1 ) * 763 * 8 ) << 16 | ( 4 - down ) * 763 * 8;
                up = narrow( row );
                low = narrow( row + 1 );
                const int is = ( row + down / 2 ) / 2;
                if ( is == _hue )
                    return;
                _hue = is;
                const int k0 = _first * 5 / 2, n = std::min( _last * 5 / 2 + 1, _wide2 ) - k0;
                const uint8_t *const u = whole( _fetched, _blue + is * _wide2 + k0, n ), *const v = whole( _fetched + ( WIDEST_ / 2 + 8 ), _red + is * _wide2 + k0, n );
                for ( int k = 0; k < n; ++k )
                    hue[k0 + k] = Hue( u[k], v[k] );
            }
            static int hueOf( const int i )
            {
                return ( i >> 2 ) * 5 + ( i & 3 ) + ( i >> 1 & 1 );
            }
            int light( const int i ) const
            {
                return ( summed( static_cast<uint32_t>( low[i] ) << 16 | up[i], weights, 0 ) >> 16 ) - 596; /* as lit() */
            }
            const uint16_t * up = nullptr, * low = nullptr; /* by 80 */
            uint32_t weights = 0; /* of low and up */
            Hue hue[Film::WIDEST / 2 + 1];

        private:
            static constexpr int WIDEST_ = Film::WIDEST;
            /* from there to fast memory, where it is told; in whole words, as fetch() */
            static const uint8_t * whole( uint8_t * const to, const uint8_t * const from, const int n )
            {
                const int off = static_cast<int>( reinterpret_cast<uintptr_t>( from ) & 3 );
                fetch( to, from - off, ( ( n + off + 7 ) >> 3 ) * 2 );
                return to + off;
            }
            const uint16_t * narrow( const int row )
            {
                uint16_t * const out = _light[row & 1];
                if ( _has[row & 1] == row )
                    return out;
                _has[row & 1] = row;
                const uint8_t * p = whole( _fetched, _grey + row * _wide + _first * 5, std::min( _last * 5, _wide ) - _first * 5 );
                for ( uint16_t *to = out + _first * 4, *const end = out + std::min( _last * 4, WIDEST_ * 4 / 5 ); to < end; to += 4, p += 5 ) {
                    const uint32_t p1 = p[1], p2 = p[2], p3 = p[3], p4 = p[4];
                    to[0] = static_cast<uint16_t>( ( p[0] * 4u + p1 ) * 16 );
                    to[1] = static_cast<uint16_t>( ( p1 * 3 + p2 * 2 ) * 16 );
                    to[2] = static_cast<uint16_t>( ( p2 * 2 + p3 * 3 ) * 16 );
                    to[3] = static_cast<uint16_t>( ( p3 + p4 * 4 ) * 16 );
                }
                return out;
            }
            const uint8_t *_grey, *_blue, *_red;
            int _wide, _wide2, _first, _last, _hue = -1, _has[2] = { -1, -1 };
            alignas( 4 ) uint8_t _fetched[WIDEST_ + 24];
            uint16_t _light[2][WIDEST_ * 4 / 5];
        };
    }
    Box Film::changed( const int x, const int y ) const
    {
        const Rest & r = *_r;
        Box b{ 100, 100, 0, 0 }; /* in blocks of sixteen */
        for ( int k = 0; k < 3; ++k )
            for ( int j = 0; j < r.high[k] / 8; ++j )
                for ( int w = 0; w < ( WIDEST / 8 + 31 ) / 32; ++w )
                    if ( const uint32_t v = r.fresh[k][j][w] ) {
                        const int from = w * 32 + __builtin_ctz( v ), to = w * 32 + 31 - __builtin_clz( v ), by = k ? 0 : 1;
                        b = { std::min( b.x0, from >> by ), std::min( b.y0, j >> by ), std::max( b.x1, ( to >> by ) + 1 ), std::max( b.y1, ( j >> by ) + 1 ) };
                    }
        if ( b.empty() )
            return {};
        return Box{ x + b.x0 * 64 / 5 - 1, y + b.y0 * 64 / 5 - 1, x + ( b.x1 * 64 + 4 ) / 5, y + ( b.y1 * 64 + 4 ) / 5 }.cut( box( x, y ) );
    }
    void Film::draw( const Canvas & c, const int x, const int y ) const
    {
        const Box b = box( x, y ).cut( c.box() );
        if ( !_r || _at < 0 || b.empty() )
            return;
        const Rest & r = *_r;
        const uint8_t * const f = r.frame;
        Rows rows( f, f + r.at[1], f + r.at[2], r.wide[0], r.wide[1], b.x0 - x, b.x1 - x );
        for ( int j = b.y0; j < b.y1; ++j ) {
            rows.at( j - y );
            uint16_t * to = c.at( b.x0, j );
            for ( int i = b.x0 - x; i < b.x1 - x; ++i ) {
                const Three t = mixed( rows.light( i ), rows.hue[Rows::hueOf( i ) >> 1] );
                *to++ = static_cast<uint16_t>( ( t.both >> 13 & 0xF800 ) | t.green >> 7 << 5 | ( t.both >> 8 & 31 ) );
            }
        }
    }
    void Film::paint( uint8_t * const screen, const Box & where, const int x, const int y ) const
    {
        const Box b = box( x, y ).cut( where ).cut( { 0, 0, SHOW_W, SHOW_H } );
        if ( !_r || _at < 0 || b.empty() )
            return;
        static const uint8_t PATTERN_[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
        const Rest & r = *_r;
        const uint8_t *const f = r.frame, *const table = h3::blendTo;
        const int from = b.x0 - x, till = b.x1 - x;
        Rows rows( f, f + r.at[1], f + r.at[2], r.wide[0], r.wide[1], from, till );
        for ( int j = b.y0; j < b.y1; ++j ) {
            rows.at( j - y );
            uint8_t * to = screen + j * SHOW_W + b.x0;
            int add[4]; /* a part of a step of five bits; in lit()'s 596 already */
            for ( int k = 0; k < 4; ++k )
                add[k] = ( PATTERN_[j & 3][( k + x ) & 3] * 16 + 8 - 596 ) * 65536;
            const uint32_t weights = rows.weights;
            const uint16_t *up = rows.up + from, *low = rows.low + from;
            const auto colour = [table]( const uint32_t both, const uint32_t green ) __attribute__( ( always_inline ) ) -> uint32_t { return table[( both >> 14 & 0x7C00 ) | ( green & 0x3E0 ) | ( both >> 8 & 31 )]; };
            /* two pixels: their lights come in the upper halves */
            const auto two = [&]( const int d0, const int d1, const Hue & a, const Hue & b ) __attribute__( ( always_inline ) ) -> uint32_t {
                uint32_t u, l;
                memcpy( &u, up, 4 );
                memcpy( &l, low, 4 );
                up += 2, low += 2;
                const uint32_t p = static_cast<uint32_t>( summed( ( u & 0xFFFF ) | l << 16, weights, d0 ) ), q = static_cast<uint32_t>( summed( halves( l, u ), weights, d1 ) );
                const uint32_t green = added( halves( q, p ), ( a.green & 0xFFFF ) | ( b.green & 0xFFFF0000 ) );
                return colour( added( halves( p, p ), a.both ), green >> 3 ) | colour( added( halves( q, q ), b.both ), green >> 19 ) << 8;
            };
            const auto one = [&]( const int i ) {
                const Three t = mixed( ( summed( static_cast<uint32_t>( *low++ ) << 16 | *up++, weights, add[i & 3] ) >> 16 ), rows.hue[Rows::hueOf( i ) >> 1] );
                *to++ = static_cast<uint8_t>( colour( t.both, t.green >> 3 ) );
            };
            int i = from;
            while ( i < till && i & 7 )
                one( i++ );
            /* eight are ten of the film and five of its colours */
            for ( const Hue * h = rows.hue + ( i >> 3 ) * 5; i + 8 <= till; i += 8, h += 5, to += 8 ) {
                const uint32_t v = two( add[0], add[1], h[0], h[0] ), w = two( add[2], add[3], h[1], h[2] );
                const uint32_t v4 = v | w << 16;
                memcpy( to, &v4, 4 );
                const uint32_t y_ = two( add[0], add[1], h[2], h[3] ), z = two( add[2], add[3], h[4], h[4] );
                const uint32_t w4 = y_ | z << 16;
                memcpy( to + 4, &w4, 4 );
            }
            while ( i < till )
                one( i++ );
        }
    }

    /* ---- the colours of all films ---- */
    namespace
    {
        const char * const KNOWN_[] = { "3do_logo", "nwc_logo", "intro", "win_game", "lose_game", "capture_town_intro", "capture_town_loop", "defend_town_intro", "defend_town_loop", "lose_battle_intro",
                                        "lose_battle_loop", "retreat_intro", "retreat_loop", "surrender_loop", "townportal_intro", "townportal_loop", "win_battle_intro", "win_battle_loop" };
        constexpr int MANY = sizeof KNOWN_ / sizeof *KNOWN_;
        constexpr uint32_t MARK = 0x32463448, HEAD = 8; /* and how big the archive was. 2: a file of 1 could have a film nearly black (win_game on DV, 2026-12-31) */
        char learnt[80] H3_COLD;
    }
    void Film::colours() const /* some of each picture */
    {
        const Rest & r = *_r;
        const uint8_t * const f = r.frame;
        alignas( 4 ) uint8_t row[3][WIDEST];
        for ( int j = 0; j < _h / 2; j += 2 ) {
            fetch( row[0], f + j * 2 * r.wide[0], r.wide[0] / 4 );
            for ( int k = 1; k < 3; ++k )
                fetch( row[k], f + r.at[k] + j * r.wide[k], r.wide[k] / 4 );
            for ( int i = j >> 1 & 1; i < _w / 2; i += 2 ) {
                const Three t = mixed( lit( row[0][i * 2] * 25 ), Hue( row[1][i], row[2][i] ) );
                h3::paletteCount( t.both >> 21, t.green >> 5, t.both >> 5 & 255, 1 );
            }
        }
    }
    bool Film::learn( const char * const file, uint16_t * const canvas, void ( *const told )( int done, int all ) )
    {
        learnt[0] = 0;
        h3::File * f = archive[0] ? h3::fileOpen( archive, 0 ) : nullptr;
        if ( !f ) {
            lastError = "no movies.h4r";
            return false;
        }
        const uint32_t head[2] = { MARK, h3::fileSize( f ) };
        h3::fileClose( f );
        uint32_t was[2] = {};
        if ( ( f = h3::fileOpen( file, 0 ) ) ) {
            const bool good = h3::fileSize( f ) >= HEAD + MANY * 768 && h3::fileRead( f, 0, was, HEAD ) && was[0] == head[0] && was[1] == head[1];
            h3::fileClose( f );
            if ( good ) {
                snprintf( learnt, sizeof learnt, "%s", file );
                return true;
            }
        }
        void * const kept = h3::paletteKeep();
        f = kept ? h3::fileOpen( file, HEAD + MANY * 768 ) : nullptr;
        was[0] = 0;
        bool good = f && h3::fileWrite( f, 0, was, HEAD );
        for ( int i = 0; i < MANY && good; ++i ) {
            if ( told )
                told( i, MANY );
            Film film;
            good = h3::paletteBegin();
            if ( good && film.open( KNOWN_[i], canvas ) ) /* one that is not there: black */
                while ( film.next() ) {
                    if ( film._n < 60 || film._at % 3 == 1 )
                        film.colours();
                    h3::alive();
                }
            h3::paletteEnd( false );
            good = good && h3::fileWrite( f, HEAD + i * 768, h3::palette, 768 );
        }
        /* it counts only when all is there */
        good = good && h3::fileSync( f ) && h3::fileWrite( f, 0, head, HEAD ) && h3::fileSync( f );
        if ( f )
            h3::fileClose( f );
        if ( kept )
            h3::paletteBack( kept );
        if ( good )
            snprintf( learnt, sizeof learnt, "%s", file );
        else
            lastError = kept ? "the films' colours cannot be written" : "no memory for the films' colours";
        return good;
    }
    bool Film::count( const char * const name, const uint32_t weight )
    {
        if ( !name || !learnt[0] )
            return false;
        for ( int i = 0; i < MANY; ++i )
            if ( !strcmp( KNOWN_[i], name ) ) {
                h3::File * const f = h3::fileOpen( learnt, 0 );
                uint8_t rgb[256][3];
                const bool good = f && h3::fileRead( f, HEAD + i * 768, rgb, sizeof rgb );
                if ( f )
                    h3::fileClose( f );
                for ( int k = 0; k < 256 && good; ++k )
                    h3::paletteCount( rgb[k][0], rgb[k][1], rgb[k][2], weight );
                return good;
            }
        return false;
    }

    void Film::paintNew( uint8_t * const screen, const Box & where, const int x, const int y )
    {
        if ( !_r )
            return;
        const int rows = ( _h + 15 ) / 16;
        for ( int j = 0; j < rows; ++j ) {
            int high = 1; /* rows that are alike go together */
            while ( j + high < rows && _r->news[j + high] == _r->news[j] )
                ++high;
            for ( uint64_t v = _r->news[j]; v; ) {
                const int from = __builtin_ctzll( v );
                int to = from + 1;
                while ( to < 64 && v >> to & 15 ) /* a small gap is painted, too */
                    ++to;
                v = to < 64 ? v >> to << to : 0;
                paint( screen, Box{ x + from * 64 / 5 - 1, y + j * 64 / 5 - 1, x + ( to * 64 + 4 ) / 5, y + ( ( j + high ) * 64 + 4 ) / 5 }.cut( where ), x, y );
            }
            j += high - 1;
        }
        memset( _r->news, 0, sizeof _r->news );
    }

    /* ---- in time ---- */
    bool Reel::open( const char * const first, const char * const round, uint16_t * const canvas )
    {
        close();
        _canvas = canvas;
        _round = round;
        _goesRound = !( first && film.open( first, canvas ) );
        if ( _goesRound && !( round && film.open( round, canvas ) ) )
            return false;
        soundFilm( true );
        return true;
    }
    void Reel::close()
    {
        if ( film.is() )
            soundFilm( false );
        film.close();
        _began = _over = false;
        _heard = 0;
        late = worst = 0;
    }
    bool Reel::hears()
    {
        if ( !film.ahead() )
            return false;
        int frames;
        const int16_t * const s = film.sound( frames );
        soundFilmPut( s, frames );
        _heard += frames;
        return true;
    }
    constexpr uint32_t AHEAD = 1000; /* ms */
    bool Reel::step( const uint32_t ms )
    {
        if ( !film.is() || _over )
            return false;
        if ( !_began ) {
            _began = true;
            _from = ms;
            _heard = 0;
        }
        /* the sound is far ahead of the pictures: these may be late, it may not. A little at a time, unless it is needed at once */
        const uint32_t before = soundFilmLeft();
        for ( int n = 0; n < 12 && film.read() < film.pictures() && film.whenUs( film.read() ) / 1000 < ms - _from + AHEAD; ++n )
            if ( !hears() || ( n >= 2 && soundFilmLeft() > 22050 / 2 ) )
                break;
        if ( const uint32_t told = static_cast<uint32_t>( _heard * 1000 / 22050 ), left = soundFilmLeft(); !before && left && ms - _from > told - left / 22 + 40 )
            _from = ms - ( told - left / 22 ); /* there was silence for a while: the pictures go with what is heard */
        bool other = false;
        _changed = {};
        for ( int n = 0; n < 6; ++n ) { /* what comes too late is only read */
            if ( film.at() + 1 >= film.pictures() ) {
                const uint32_t whole = film.whenUs( film.pictures() ) / 1000;
                if ( ms - _from < whole )
                    break;
                if ( !_round ) {
                    _over = true;
                    break;
                }
                if ( !_goesRound ) {
                    if ( !film.open( _round, _canvas ) ) {
                        _over = true;
                        soundFilm( false );
                        break;
                    }
                    _goesRound = true;
                }
                else
                    film.again();
                _from = ms;
                _heard = 0;
            }
            if ( ms - _from < film.whenUs( film.at() + 1 ) / 1000 )
                break;
            const uint64_t t = h3::nowUs();
            if ( ( film.read() == film.at() + 1 && !hears() ) || !film.next() ) {
                _over = true;
                break;
            }
            const Box is = film.at() ? film.changed( 0, 0 ) : film.box( 0, 0 );
            _changed = _changed.empty() ? is : is.empty() ? _changed : _changed.with( is );
            worst = std::max( worst, static_cast<uint32_t>( h3::nowUs() - t ) );
            late += other;
            other = true;
        }
        /* much too late: it goes on from here, slower than it should */
        if ( const uint32_t is = film.whenUs( film.at() + 1 ) / 1000; other && film.at() + 1 < film.pictures() && ms - _from > is + ( _heard ? 4000 : 200 ) )
            _from = ms - is;
        return other;
    }

    /* ---- the sound ---- */
    const int16_t * Film::sound( int & frames ) const
    {
        frames = _r ? _r->heard : 0;
        return _r ? _r->pcm : nullptr;
    }
    const uint8_t * Film::look( const int plane, int & wide, int & high ) const
    {
        wide = _r->wide[plane];
        high = _r->high[plane];
        return _r->frame + _r->at[plane];
    }
    Film::Took Film::took() const
    {
        return _r ? _r->took : Took{};
    }
    namespace
    {
        /* n numbers of two parts each, n a power of two, turned the way back; t: a circle in twice n steps */
        void circles( float * const d, const int n, const float * const t )
        {
            for ( int i = 1, j = 0; i < n; ++i ) {
                int bit = n >> 1;
                for ( ; j & bit; bit >>= 1 )
                    j ^= bit;
                j ^= bit;
                if ( i < j ) {
                    std::swap( d[i * 2], d[j * 2] );
                    std::swap( d[i * 2 + 1], d[j * 2 + 1] );
                }
            }
            for ( int size = 2; size <= n; size *= 2 ) {
                const int half = size, step = n / size * 4;
                for ( int k = 0; k < size / 2; ++k ) {
                    const float cr = t[k * step], ci = t[k * step + 1];
                    for ( float *a = d + k * 2, *const end = d + n * 2; a < end; a += size * 2 ) {
                        float * const b = a + half;
                        const float xr = b[0] * cr - b[1] * ci, xi = b[0] * ci + b[1] * cr;
                        b[0] = a[0] - xr;
                        b[1] = a[1] - xi;
                        a[0] += xr;
                        a[1] += xi;
                    }
                }
            }
        }
    }
    void Film::hear( const uint8_t * const p, const uint32_t bytes )
    {
        Rest & r = *_r;
        const int n = r.length, over = n / 16;
        float * const x = reinterpret_cast<float *>( r.canvas ); /* n + 2 of them */
        static_assert( CANVAS * sizeof( uint16_t ) >= ( MOST_SOUND + 2 ) * sizeof( float ) );
        Bits b{ p, 32, bytes * 8 };
        while ( b.at + 58 + r.bands * 8 < b.end ) {
            const auto number = [&b]() {
                const int power = static_cast<int>( b.get( 5 ) );
                const float v = std::ldexp( static_cast<float>( b.get( 23 ) ), power - 23 );
                return b.one() ? -v : v;
            };
            const float root = r.by[0];
            x[0] = number() * root;
            x[1] = number() * root;
            float by[25];
            for ( int i = 0; i < r.bands; ++i )
                by[i] = r.by[std::min<uint32_t>( b.get( 8 ), 95 )];
            float q = by[0];
            for ( int i = 2, k = 0; i < n; ) {
                static const uint8_t RUNS_[16] = { 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64 };
                const int to = std::min( n, i + ( b.one() ? RUNS_[b.get( 4 )] * 8 : 8 ) );
                if ( const uint32_t wide = b.get( 4 ) )
                    for ( ; i < to; ++i ) {
                        if ( r.band[k] == i )
                            q = by[k++];
                        const uint32_t v = b.get( wide );
                        x[i] = v ? q * static_cast<float>( b.sign( v ) ) : 0;
                    }
                else {
                    std::fill( x + i, x + to, 0.0f );
                    i = to;
                    while ( r.band[k] < i )
                        q = by[k++];
                }
            }
            /* half of the numbers, the others mirror them: a transform of half the length gives all */
            const float top = x[1];
            const float dc = x[0];
            x[0] = ( dc + top ) * 0.5f;
            x[1] = ( dc - top ) * 0.5f;
            for ( int i = 1; i <= n / 4; ++i ) {
                float *const a = x + i * 2, *const z = x + n - i * 2;
                /* the signs of the second parts are the other way round in the file */
                const float ar = a[0], ai = -a[1], zr = z[0], zi = -z[1];
                const float er = ( ar + zr ) * 0.5f, ei = ( ai - zi ) * 0.5f, dr = ( ar - zr ) * 0.5f, di = ( ai + zi ) * 0.5f;
                const float wr = r.turns[i * 2], wi = r.turns[i * 2 + 1];
                const float or_ = dr * wr - di * wi, oi = dr * wi + di * wr;
                a[0] = er - oi;
                a[1] = ei + or_;
                z[0] = er + oi;
                z[1] = or_ - ei;
            }
            circles( x, n / 2, r.turns );
            /* the end of the last piece fades into the beginning of this one */
            if ( !r.first )
                for ( int i = 0; i < over; ++i )
                    x[i] = ( r.before[i] * static_cast<float>( over - i ) + x[i] * static_cast<float>( i ) ) / static_cast<float>( over );
            memcpy( r.before, x + n - over, over * sizeof( float ) );
            r.first = false;
            const int step = r.rate == 22050 ? 2 : 4;
            int16_t * to = r.pcm + r.heard * 2;
            for ( int i = 0; i + step <= n - over && static_cast<uint32_t>( r.heard ) < r.room; i += step, ++r.heard )
                for ( int k = 0; k < 2; ++k ) {
                    const float v = step == 2 ? x[i + k] : ( x[i + k] + x[i + 2 + k] ) * 0.5f;
                    *to++ = static_cast<int16_t>( std::clamp( v, -32768.0f, 32767.0f ) );
                }
            b.word();
        }
    }

    /* ---- the whole screen ---- */
    namespace
    {
        const char * const FRAMES[] = { "layers.dialog.win_lose.logo_800", "layers.dialog.win_lose.prologue_800" };
        const char * const SIDE[] = { "Top", "Left", "Bottom", "Right" };
    }
    bool Cinema::prepare( Pack & p )
    {
        for ( const char * const g : FRAMES ) {
            Head * const h = p.group( g, 4, 5 );
            if ( !h )
                return false;
            bigFree( h );
        }
        return true;
    }
    bool Cinema::open( Pack & p, const char * const name, const Frame f, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        paintUs = 0;
        _screen = screen;
        _canvas = canvas;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a film";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        if ( !_reel.open( name, nullptr, canvas ) ) {
            close();
            return false;
        }
        _at = _reel.film.box( 0, 0 );
        if ( f != NONE )
            if ( Head * const h = p.group( FRAMES[f], 4, 5 ) ) {
                Part place = {};
                if ( partRead( p, place, h, hashed( "Animation" ) ) && !place.ref.box().empty() )
                    _at = _at.moved( place.ref.box().x0, place.ref.box().y0 );
                bigFree( place.data );
                for ( int i = 0; i < SIDES; ++i )
                    partRead( p, _r->side[i], h, hashed( SIDE[i] ) );
                bigFree( h );
            }
        /* what of the film no side of the frame reaches */
        _free = _at;
        for ( const Part & side : _r->side ) {
            const Box is = side.data ? side.ref.box().cut( _free ) : Box{};
            if ( is.empty() )
                continue;
            const int cuts[] = { is.x1 - _free.x0, _free.x1 - is.x0, is.y1 - _free.y0, _free.y1 - is.y0 }; /* the least that is lost: from the left, the right, above, below */
            const int best = static_cast<int>( std::min_element( cuts, cuts + 4 ) - cuts );
            ( best == 0 ? _free.x0 : best == 1 ? _free.x1 : best == 2 ? _free.y0 : _free.y1 ) = best == 0 ? is.x1 : best == 1 ? is.x0 : best == 2 ? is.y1 : is.y0;
        }
        if ( h3::paletteCounting() ) {
            Film::count( name, 1200 );
            all();
        }
        return true;
    }
    void Cinema::close()
    {
        _reel.close();
        if ( _r )
            for ( Part & s : _r->side )
                bigFree( s.data );
        bigFree( _r );
        _r = nullptr;
    }
    void Cinema::draw( const Canvas & c ) const
    {
        const Box in = _at.cut( c.box() );
        if ( _reel.film.at() < 0 || in.x0 != c.x || in.y0 != c.y || in.x1 != c.x + c.w || in.y1 != c.y + c.h )
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        _reel.film.draw( c, _at.x0, _at.y0 );
        for ( const Part & s : _r->side )
            if ( s.data )
                put( c, c.box(), s, 0, 0 );
    }
    void toPaletteFast( const Canvas & c, uint8_t * out, int stride ); /* show.cpp */
    void Cinema::all()
    {
        pieces( { 0, 0, SHOW_W, SHOW_H }, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
        if ( !h3::paletteCounting() )
            _reel.film.paint( _screen, _free, _at.x0, _at.y0 );
    }
    bool Cinema::step( const uint32_t ms )
    {
        if ( !_reel.step( ms ) )
            return !_reel.over();
        /* not by pieces(): the next picture is soon there, so nothing waits for the beam */
        const uint64_t t = h3::nowUs();
        const Box b = _reel.changed( _at.x0, _at.y0 ), in = b.cut( _free );
        const auto framed = [&]( const Box & is ) { /* where the frame lies over it */
            const int wide = is.x1 - is.x0;
            for ( int y = is.y0; y < is.y1 && wide > 0; ) {
                const Canvas c{ _canvas, is.x0, y, wide, std::min<int>( CANVAS / wide, is.y1 - y ) };
                draw( c );
                toPaletteFast( c, _screen + y * SHOW_W + is.x0, SHOW_W );
                y += c.h;
            }
        };
        if ( in.empty() )
            framed( b );
        else {
            framed( { b.x0, b.y0, b.x1, in.y0 } );
            _reel.film.paintNew( _screen, in, _at.x0, _at.y0 );
            framed( { b.x0, in.y0, in.x0, in.y1 } );
            framed( { in.x1, in.y0, b.x1, in.y1 } );
            framed( { b.x0, in.y1, b.x1, b.y1 } );
        }
        paintUs += static_cast<uint32_t>( h3::nowUs() - t );
        return !_reel.over();
    }
}
