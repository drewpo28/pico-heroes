/*
 * pico-heroes3 - see mp3.h. The way of decoding (the tables of the codes, the transforms) is that of
 * minimp3 (github.com/lieff/minimp3, CC0).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "mp3.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "h3.h"

namespace h3
{
    namespace
    {
#include "mp3.inc"

        constexpr int HEAD = 4, KEEP = 511; /* bytes of the frames before a frame may use */
        constexpr int LONGEST = 1045;       /* a frame of 320 kbit/s */
        uint8_t stock[KEEP + LONGEST + 8] H3_COLD;

        /* 2^(x/4) */
        inline float quarters( const int x )
        {
            static const float part[4] = { 1.0f, 1.18920712f, 1.41421356f, 1.68179283f };
            const uint32_t bits = static_cast<uint32_t>( std::max( 1, 127 + ( x >> 2 ) ) ) << 23;
            float whole;
            memcpy( &whole, &bits, sizeof whole );
            return whole * part[x & 3];
        }

        float power( int x )
        {
            if ( x < 129 )
                return POWER[16 + x];
            float by = 256;
            if ( x < 1024 ) {
                by = 16;
                x <<= 3;
            }
            const int sign = 2 * x & 64;
            const float rest = static_cast<float>( ( x & 63 ) - sign ) / static_cast<float>( ( x & ~63 ) + sign );
            return POWER[16 + ( ( x + sign ) >> 6 )] * ( 1.f + rest * ( 4.f / 3 + rest * ( 2.f / 9 ) ) ) * by;
        }

        void dct9( float * y )
        {
            float s0 = y[0], s2 = y[2], s4 = y[4], s6 = y[6], s8 = y[8];
            float t0 = s0 + s6 * 0.5f;
            s0 -= s6;
            float t4 = ( s4 + s2 ) * 0.93969262f, t2 = ( s8 + s2 ) * 0.76604444f;
            s6 = ( s4 - s8 ) * 0.17364818f;
            s4 += s8 - s2;
            s2 = s0 - s4 * 0.5f;
            y[4] = s4 + s0;
            s8 = t0 - t2 + s6;
            s0 = t0 - t4 + t2;
            s4 = t0 + t4 - s6;
            float s1 = y[1], s3 = y[3], s5 = y[5], s7 = y[7];
            s3 *= 0.86602540f;
            t0 = ( s5 + s1 ) * 0.98480775f;
            t4 = ( s5 - s7 ) * 0.34202014f;
            t2 = ( s1 + s7 ) * 0.64278761f;
            s1 = ( s1 - s5 - s7 ) * 0.86602540f;
            s5 = t0 - s3 - t2;
            s7 = t4 - s3 - t0;
            s3 = t4 + s3 - t2;
            y[0] = s4 - s7;
            y[1] = s2 + s1;
            y[2] = s0 - s3;
            y[3] = s8 + s5;
            y[5] = s8 - s5;
            y[6] = s0 + s3;
            y[7] = s2 - s1;
            y[8] = s4 + s7;
        }

        void longBands( float * v, float * over, const float * slope, int bands )
        {
            for ( ; bands > 0; --bands, v += 18, over += 9 ) {
                float co[9], si[9];
                co[0] = -v[0];
                si[0] = v[17];
                for ( int i = 0; i < 4; ++i ) {
                    si[8 - 2 * i] = v[4 * i + 1] - v[4 * i + 2];
                    co[1 + 2 * i] = v[4 * i + 1] + v[4 * i + 2];
                    si[7 - 2 * i] = v[4 * i + 4] - v[4 * i + 3];
                    co[2 + 2 * i] = -( v[4 * i + 3] + v[4 * i + 4] );
                }
                dct9( co );
                dct9( si );
                for ( int i = 1; i < 8; i += 2 )
                    si[i] = -si[i];
                for ( int i = 0; i < 9; ++i ) {
                    const float was = over[i], sum = co[i] * TWIST[9 + i] + si[i] * TWIST[i];
                    over[i] = co[i] * TWIST[i] - si[i] * TWIST[9 + i];
                    v[i] = was * slope[i] - sum * slope[9 + i];
                    v[17 - i] = was * slope[9 + i] + sum * slope[i];
                }
            }
        }

        void idct3( const float a, const float b, const float c, float * to )
        {
            const float m = b * 0.86602540f, n = a - c * 0.5f;
            to[1] = a + c;
            to[0] = n + m;
            to[2] = n - m;
        }

        void imdct12( const float * x, float * to, float * over )
        {
            static const float twist[6] = { 0.79335334f, 0.92387953f, 0.99144486f, 0.60876143f, 0.38268343f, 0.13052619f };
            float co[3], si[3];
            idct3( -x[0], x[6] + x[3], x[12] + x[9], co );
            idct3( x[15], x[12] - x[9], x[6] - x[3], si );
            si[1] = -si[1];
            for ( int i = 0; i < 3; ++i ) {
                const float was = over[i], sum = co[i] * twist[3 + i] + si[i] * twist[i];
                over[i] = co[i] * twist[i] - si[i] * twist[3 + i];
                to[i] = was * twist[2 - i] - sum * twist[5 - i];
                to[5 - i] = was * twist[5 - i] + sum * twist[2 - i];
            }
        }

        void shortBands( float * v, float * over, int bands )
        {
            for ( ; bands > 0; --bands, v += 18, over += 9 ) {
                float t[18];
                memcpy( t, v, sizeof t );
                memcpy( v, over, 6 * sizeof( float ) );
                imdct12( t, v + 6, over + 6 );
                imdct12( t + 1, v + 12, over + 6 );
                imdct12( t + 2, over, over + 6 );
            }
        }

        /* the sums of x[k] cos( ( 2k + 1 ) j pi / 16 ) */
        inline __attribute__( ( always_inline ) ) void dct8( float * x )
        {
            float x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7];
            float t = x0 - x7;
            x0 += x7;
            x7 = x1 - x6;
            x1 += x6;
            x6 = x2 - x5;
            x2 += x5;
            x5 = x3 - x4;
            x3 += x4;
            x4 = x0 - x3;
            x0 += x3;
            x3 = x1 - x2;
            x1 += x2;
            x[0] = x0 + x1;
            x[4] = ( x0 - x1 ) * 0.70710677f;
            x5 += x6;
            x6 = ( x6 + x7 ) * 0.70710677f;
            x7 += t;
            x3 = ( x3 + x4 ) * 0.70710677f;
            x5 -= x7 * 0.198912367f;
            x7 += x5 * 0.382683432f;
            x5 -= x7 * 0.198912367f;
            x0 = t - x6;
            t += x6;
            x[1] = ( t + x7 ) * 0.50979561f;
            x[2] = ( x4 + x3 ) * 0.54119611f;
            x[3] = ( x0 - x5 ) * 0.60134488f;
            x[5] = ( x0 + x5 ) * 0.89997619f;
            x[6] = ( x4 - x3 ) * 1.30656302f;
            x[7] = ( t - x7 ) * 2.56291556f;
        }
    }

    struct Mp3::Bits
    {
        const uint8_t * p;
        int at; /* in bits */
        uint32_t get( const int n )
        {
            if ( !n )
                return 0;
            const uint8_t * q = p + ( at >> 3 );
            const uint32_t v = ( static_cast<uint32_t>( q[0] ) << 24 | q[1] << 16 | q[2] << 8 | q[3] ) << ( at & 7 );
            at += n;
            return v >> ( 32 - n ); /* n: at most 24 */
        }
    };

    void Mp3::start()
    {
        memset( _value, 0, sizeof _value );
        memset( _over, 0, sizeof _over );
        memset( _slot, 0, sizeof _slot );
        memset( _scale, 0, sizeof _scale );
        _next = SLOTS;
        _which = 2;
        _bytes = 0;
        _newest = 0;
        _good = false;
    }

    /* the next frame's bytes go into the stock. false: there is none yet */
    bool Mp3::frame( Pipe & p )
    {
        static const uint16_t kilobits[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
        const auto length = [&p]( const uint32_t i ) -> uint32_t { /* of the frame that begins there, 0: it does not */
            if ( p.at( i ) != 0xFF || ( p.at( i + 1 ) & 0xFE ) != 0xFA )
                return 0;
            const uint32_t c = p.at( i + 2 ), rate = c >> 4;
            return !rate || rate == 15 || c & 12 ? 0 : 144000 * kilobits[rate] / 44100 + ( c >> 1 & 1 );
        };
        uint32_t has = p.has(), n = 0;
        for ( int i = 0; i < 4096 && has > HEAD; ++i ) { /* what is no frame is passed by */
            n = length( 0 );
            if ( n ) {
                if ( has < n + HEAD && !( has >= n && p.last.load() ) )
                    return false;
                if ( has < n + HEAD || length( n ) || p.at( n ) != 0xFF ) /* the last ones may have a text after them */
                    break;
                n = 0;
            }
            p.took( 1 );
            --has;
        }
        if ( !n ) {
            if ( p.last.load() )
                p.took( p.has() );
            return false;
        }

        uint8_t side[HEAD + 2 + 32 + 4] = {};
        const int sides = ( p.at( 3 ) >> 6 ) == 3 ? 17 : 32, head = HEAD + ( p.at( 1 ) & 1 ? 0 : 2 );
        for ( int i = 0; i < head + sides; ++i )
            side[i] = p.at( i );
        _channels = sides == 17 ? 1 : 2;
        _middle = side[3] >> 6 == 1 && side[3] & 0x20;
        const int whole = std::max( 0, static_cast<int>( n ) - head - sides ), kept = std::min( _bytes, KEEP );
        memmove( stock, stock + _bytes - kept, kept );
        const uint32_t from = ( p.got.load() + head + sides ) & ( p.size - 1 ), first = std::min<uint32_t>( whole, p.size - from );
        memcpy( stock + kept, p.ring + from, first );
        memcpy( stock + kept + first, p.ring, whole - first );
        _bytes = kept + whole;
        memset( stock + _bytes, 0, 8 );
        p.took( n );

        Bits b = { side + head, 0 };
        const int back = static_cast<int>( b.get( 9 ) );
        b.get( _channels == 1 ? 5 : 3 );
        uint8_t reuse[2];
        for ( int c = 0; c < _channels; ++c )
            reuse[c] = static_cast<uint8_t>( b.get( 4 ) );
        _good = back <= kept;
        _at = ( kept - back ) * 8;
        int sum = 0;
        for ( int i = 0; i < 2; ++i )
            for ( int c = 0; c < _channels; ++c ) {
                Granule & g = _granule[i][c];
                g.bits = static_cast<uint16_t>( b.get( 12 ) );
                sum += g.bits;
                g.pairs = static_cast<uint16_t>( b.get( 9 ) );
                g.gain = static_cast<uint8_t>( b.get( 8 ) );
                g.squeeze = static_cast<uint8_t>( b.get( 4 ) );
                g.mixed = false;
                g.block = 0;
                g.low[0] = g.low[1] = g.low[2] = 0;
                g.reuse = i ? reuse[c] : 0;
                if ( b.get( 1 ) ) {
                    g.block = static_cast<uint8_t>( b.get( 2 ) );
                    g.mixed = b.get( 1 );
                    _good = _good && g.block;
                    g.region[0] = g.block == 2 && !g.mixed ? 8 : 7;
                    g.region[1] = g.region[2] = 255;
                    g.table[0] = static_cast<uint8_t>( b.get( 5 ) );
                    g.table[1] = g.table[2] = static_cast<uint8_t>( b.get( 5 ) );
                    for ( uint8_t & l : g.low )
                        l = static_cast<uint8_t>( b.get( 3 ) );
                    if ( g.block == 2 )
                        g.reuse = 0;
                }
                else {
                    for ( uint8_t & t : g.table )
                        t = static_cast<uint8_t>( b.get( 5 ) );
                    g.region[0] = static_cast<uint8_t>( b.get( 4 ) );
                    g.region[1] = static_cast<uint8_t>( b.get( 3 ) );
                    g.region[2] = 255;
                }
                g.preflag = b.get( 1 );
                g.coarse = b.get( 1 );
                g.ones = static_cast<uint8_t>( b.get( 1 ) );
                _good = _good && g.pairs <= 288;
            }
        _good = _good && _at + sum <= _bytes * 8;
        _which = 0;
        return true;
    }

    /* what the values of each band are multiplied by */
    void Mp3::bands( Bits & b, const Granule & g, uint8_t * const scale, float * const to, const bool second ) const
    {
        static const uint8_t bits[16] = { 0, 1, 2, 3, 12, 5, 6, 7, 9, 10, 11, 13, 14, 15, 18, 19 };
        static const uint8_t parts[3][4] = { { 6, 5, 5, 5 }, { 9, 9, 9, 9 }, { 8, 9, 9, 9 } }; /* long, short, mixed */
        const bool cut = g.block == 2;
        const uint8_t * const part = parts[!cut ? 0 : g.mixed ? 2 : 1];
        const int size[2] = { bits[g.squeeze] >> 2, bits[g.squeeze] & 3 };
        int n = 0;
        for ( int i = 0; i < 4; ++i ) {
            if ( second && g.reuse >> ( 3 - i ) & 1 )
                n += part[i];
            else
                for ( int k = 0; k < part[i]; ++k )
                    scale[n++] = static_cast<uint8_t>( b.get( size[i >> 1] ) );
        }
        const int all = cut ? g.mixed ? 38 : 39 : 22, whole = cut ? g.mixed ? 8 : 0 : 22, shift = g.coarse ? 2 : 1;
        const int gain = g.gain - 214 - ( _middle ? 2 : 0 );
        for ( int i = 0; i < all; ++i ) {
            int s = i < n ? scale[i] : 0;
            if ( i >= whole )
                s += g.low[( i - whole ) % 3] << ( 3 - shift );
            else if ( g.preflag && !cut && i >= 11 && i < 21 )
                s += "\1\1\1\1\2\2\3\3\3\2"[i - 11];
            to[i] = quarters( gain - ( s << shift ) );
        }
    }

    void Mp3::values( Bits & b, const Granule & g, float * const to, const float * scale, const int end )
    {
        const bool cut = g.block == 2;
        const uint8_t * band = !cut ? LONG_BANDS : g.mixed ? MIXED_BANDS : SHORT_BANDS;
        int whole = !cut ? 22 : g.mixed ? 8 : 0, window = 0, at = 0, step = 1, left = 0;
        float *p = to, by = 0;
        /* the three windows of a short band lie one between the others. false: the rest is not needed */
        const auto open = [&]() {
            left = *band++;
            if ( !left )
                return false;
            by = *scale++;
            if ( whole ) {
                --whole;
                p = to + at;
                at += left;
                return at <= KEPT;
            }
            p = to + at + window;
            step = 3;
            if ( at + 3 * left > KEPT )
                return false;
            if ( ++window == 3 ) {
                window = 0;
                at += 3 * left;
            }
            return true;
        };

        const uint8_t * next = b.p + ( b.at >> 3 );
        uint32_t have = ( static_cast<uint32_t>( next[0] ) << 24 | next[1] << 16 | next[2] << 8 | next[3] ) << ( b.at & 7 );
        int more = ( b.at & 7 ) - 8;
        next += 4;
        const uint8_t * const stop = stock + sizeof stock;
        const auto drop = [&]( const int n ) {
            have <<= n;
            more += n;
        };
        const auto fill = [&]() {
            while ( more >= 0 ) {
                have |= static_cast<uint32_t>( next < stop ? *next : 0 ) << more;
                ++next;
                more -= 8;
            }
        };

        int pairs = g.pairs;
        for ( int region = 0; pairs > 0; ++region ) {
            const int table = g.table[std::min( region, 2 )], extra = MORE_BITS[table];
            const int16_t * const codes = CODES + CODE_AT[table];
            for ( int bands = g.region[std::min( region, 2 )]; pairs > 0 && bands >= 0; --bands ) {
                if ( !open() )
                    return;
                const int n = std::min( pairs, left / 2 );
                pairs -= n;
                left -= 2 * n;
                for ( int i = 0; i < n; ++i ) {
                    int w = 5, leaf = codes[have >> 27];
                    while ( leaf < 0 ) {
                        drop( w );
                        w = leaf & 7;
                        leaf = codes[( have >> ( 32 - w ) ) - ( leaf >> 3 )];
                    }
                    drop( leaf >> 8 );
                    for ( int j = 0; j < 2; ++j, p += step, leaf >>= 4 ) {
                        int v = leaf & 15;
                        if ( v == 15 && extra ) {
                            v += static_cast<int>( have >> ( 32 - extra ) );
                            drop( extra );
                            fill();
                            *p = have >> 31 ? -by * power( v ) : by * power( v );
                        }
                        else
                            *p = POWER[16 + v - 16 * static_cast<int>( have >> 31 )] * by;
                        drop( v ? 1 : 0 );
                    }
                    fill();
                }
            }
        }

        const uint8_t * const codes = g.ones ? ONES_B : ONES_A;
        for ( ;; ) {
            int leaf = codes[have >> 28];
            if ( !( leaf & 8 ) )
                leaf = codes[( leaf >> 3 ) + ( have << 4 >> ( 32 - ( leaf & 3 ) ) )];
            drop( leaf & 7 );
            if ( ( next - b.p ) * 8 - 24 + more > end )
                return;
            for ( int k = 0; k < 4; ++k, p += step ) {
                if ( !( k & 1 ) ) {
                    if ( !left && !open() )
                        return;
                    left -= 2;
                }
                if ( leaf & 128 >> k ) {
                    *p = have >> 31 ? -by : by;
                    drop( 1 );
                }
            }
            fill();
        }
    }

    void Mp3::granule( const int i )
    {
        static const float near[2][8] = { { 0.85749293f, 0.88174200f, 0.94962865f, 0.98331459f, 0.99551782f, 0.99916056f, 0.99989920f, 0.99999316f },
                                          { 0.51449576f, 0.47173197f, 0.31337745f, 0.18191320f, 0.09457419f, 0.04096558f, 0.01419856f, 0.00369997f } };
        memset( _value, 0, sizeof _value );
        if ( _good )
            for ( int c = 0; c < _channels; ++c ) {
                const Granule & g = _granule[i][c];
                float by[40];
                Bits b = { stock, _at };
                _at += g.bits;
                bands( b, g, _scale[c], by, i );
                if ( b.at < _at )
                    values( b, g, _value[c], by, _at );
            }
        if ( _middle )
            for ( int k = 0; k < KEPT; ++k ) {
                const float a = _value[0][k], b = _value[1][k];
                _value[0][k] = a + b;
                _value[1][k] = a - b;
            }
        for ( int c = 0; c < _channels; ++c ) {
            const Granule & g = _granule[i][c];
            float * const v = _value[c];
            const bool cut = _good && g.block == 2, mixed = _good && g.mixed;
            for ( int k = cut ? mixed ? 1 : 0 : BANDS; k > 0; --k ) {
                float * const up = v + 18 * k;
                for ( int j = 0; j < 8; ++j ) {
                    const float u = up[j], d = up[-1 - j];
                    up[j] = u * near[0][j] - d * near[1][j];
                    up[-1 - j] = u * near[1][j] + d * near[0][j];
                }
            }
            const int first = mixed ? 2 : 0;
            longBands( v, _over[c], SLOPE[0], first );
            if ( cut )
                shortBands( v + 18 * first, _over[c] + 9 * first, BANDS - first );
            else
                longBands( v + 18 * first, _over[c] + 9 * first, SLOPE[_good && g.block == 3], BANDS - first );
        }
    }

    void Mp3::slot( const int c, const float * from, float * const to, const float level )
    {
        static const float half[8] = { 0.50241929f, 0.52249861f, 0.56694406f, 0.64682180f, 0.78815460f, 1.06067765f, 1.72244716f, 5.10114861f };
        const float turn = _next & 1 ? -1.0f : 1.0f; /* every second value of every second band is upside down */
        float a[8], b[8];
        for ( int k = 0; k < 8; ++k ) {
            float x = from[k * 18], y = from[( 15 - k ) * 18];
            if ( k & 1 )
                x *= turn;
            else
                y *= turn;
            a[k] = x + y;
            b[k] = ( x - y ) * half[k];
        }
        dct8( a );
        dct8( b );
        float * const now = _slot[c][_newest & 15];
        for ( int k = 0; k < 7; ++k ) {
            now[2 * k] = a[k];
            now[2 * k + 1] = b[k] + b[k + 1];
        }
        now[14] = a[7];
        now[15] = b[7];
        const float * s[16];
        for ( uint32_t i = 0; i < 16; ++i )
            s[i] = _slot[c][( _newest - i ) & 15];
        for ( int n = 0; n < FRAMES; ++n ) {
            const float * const w = WINDOW[n];
            const int even = n < 8 ? n + 8 : 24 - n, odd = n < 8 ? 8 - n : n - 8;
            float p = 0, q = 0;
            if ( n != 8 )
                for ( int i = 0; i < 16; i += 2 )
                    p += s[i][even] * w[i];
            for ( int i = 1; i < 16; i += 2 )
                q += s[i][odd] * w[i];
            to[n] = ( n < 8 ? p + q : q - p ) * level;
        }
    }

    bool Mp3::play( Pipe & p, int32_t * const left, int32_t * const right, const float level )
    {
        if ( _next == SLOTS ) {
            if ( _which == 2 && !frame( p ) )
                return false;
            granule( _which++ );
            _next = 0;
        }
        float out[FRAMES];
        ++_newest;
        for ( int c = 0; c < _channels; ++c ) {
            slot( c, _value[c] + _next, out, level );
            if ( !c || _channels == 1 )
                for ( int i = 0; i < FRAMES; ++i )
                    left[i] += static_cast<int32_t>( out[i] );
            if ( c || _channels == 1 )
                for ( int i = 0; i < FRAMES; ++i )
                    right[i] += static_cast<int32_t>( out[i] );
        }
        ++_next;
        return true;
    }
}
