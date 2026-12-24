/*
 * pico-heroes3 - see film.h. The format as libsmacker (Greg Kennedy, LGPL-2.1-or-later) reads it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "film.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>

#include "sound.h"

namespace h3
{
    namespace
    {
        constexpr uint32_t PIPE = 128 * 1024; /* the first frame brings more than a second of sound */
        constexpr uint32_t BRANCH = 1u << 31, LAST = 1u << 30, HEAD = 104;
        enum
        {
            MONO_MAP,
            MONO_COLOUR,
            FULL,
            TYPE
        };
        inline uint32_t le32( const uint8_t * p )
        {
            return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
        }
        inline uint32_t right( const uint32_t node )
        {
            return node & ~BRANCH;
        }
    }

    struct Film::Bits
    {
        const uint8_t *p, *end;
        uint32_t have = 0;
        int n = 0, over = 0; /* over: bytes read after the end, as zeros */

        void want( const int k )
        {
            for ( ; n < k; n += 8 ) {
                if ( p < end )
                    have |= static_cast<uint32_t>( *p++ ) << n;
                else
                    ++over;
            }
        }
        uint32_t get( const int k )
        {
            want( k );
            const uint32_t v = have & ( ( 1u << k ) - 1 );
            skip( k );
            return v;
        }
        void skip( const int k )
        {
            have >>= k;
            n -= k;
        }
        bool right() const
        {
            return over < 5;
        }
    };

    /* a tree as the file has it: a set bit is a branch, its left part first; leaf() reads the rest */
    template <class Node, class Bits, class Leaf>
    static bool growTree( Node * const node, const uint32_t room, uint32_t & size, const Node branch, Bits & b, Leaf leaf )
    {
        static uint32_t waits[512] H3_COLD;
        int depth = 0;
        for ( size = 0; size < room && b.right(); ) {
            if ( b.get( 1 ) ) {
                if ( depth == 512 )
                    return false;
                waits[depth++] = size++;
                continue;
            }
            node[size++] = leaf();
            if ( !depth )
                return true;
            node[waits[--depth]] = static_cast<Node>( branch | size );
        }
        return false;
    }

    /* the trees of two bytes are written with two of one, and with three values that stand for the last ones met */
    bool Film::plant( Tree & t, Bits & b, const uint32_t bytes )
    {
        struct Small
        {
            uint16_t node[512];
            uint32_t size;
        };
        static Small half[2] H3_COLD;
        t.quick = static_cast<uint32_t *>( bigAlloc( 256 * sizeof( uint32_t ) ) );
        const uint32_t room = std::max<uint32_t>( bytes / 4, 1 );
        t.node = room < 1u << 20 ? static_cast<uint32_t *>( bigAlloc( room * sizeof( uint32_t ) ) ) : nullptr;
        if ( !t.node || !t.quick ) {
            lastError = "no memory for the film";
            return false;
        }
        lastError = "the film cannot be read";
        t.node[0] = 0;
        t.size = 1;
        if ( b.get( 1 ) ) {
            for ( Small & s : half ) {
                s.node[0] = 0;
                if ( b.get( 1 ) && !growTree<uint16_t>( s.node, 511, s.size, 0x8000, b, [&b] { return static_cast<uint16_t>( b.get( 8 ) ); } ) )
                    return false;
                if ( b.get( 1 ) )
                    return false;
            }
            uint32_t mark[3];
            for ( uint32_t & i : mark )
                i = b.get( 16 );
            const auto byte = [&b]( const Small & s ) {
                uint32_t i = 0;
                while ( s.node[i] & 0x8000 )
                    i = b.get( 1 ) ? s.node[i] & 0x7FFF : i + 1;
                return static_cast<uint32_t>( s.node[i] );
            };
            if ( !growTree<uint32_t>( t.node, room, t.size, BRANCH, b, [&] {
                     uint32_t v = byte( half[0] );
                     v |= byte( half[1] ) << 8;
                     for ( uint32_t k = 0; k < 3; ++k )
                         if ( v == mark[k] )
                             return LAST | k;
                     return v;
                 } ) )
                return false;
            if ( b.get( 1 ) )
                return false;
            alive();
        }
        for ( uint32_t i = 0; i < 256; ++i ) {
            uint32_t at = 0, used = 0;
            for ( ; used < 8 && t.node[at] & BRANCH; ++used )
                at = i >> used & 1 ? right( t.node[at] ) : at + 1;
            t.quick[i] = at << 4 | used;
        }
        return true;
    }

    inline uint32_t Film::pick( Tree & t, Bits & b )
    {
        b.want( 8 );
        const uint32_t q = t.quick[b.have & 255];
        b.skip( static_cast<int>( q & 15 ) );
        uint32_t at = q >> 4, v;
        while ( ( v = t.node[at] ) & BRANCH )
            at = b.get( 1 ) ? right( v ) : at + 1;
        if ( v & LAST )
            v = t.last[v & 3];
        if ( v != t.last[0] ) {
            t.last[2] = t.last[1];
            t.last[1] = t.last[0];
            t.last[0] = static_cast<uint16_t>( v );
        }
        return v;
    }

    bool Film::open( const char * dir, const char * name )
    {
        drop();
        lastError = "there is no such film";
        char path[200];
        snprintf( path, sizeof path, "%s/%s", dir, name );
        if ( ( _file = fileOpen( path, false ) ) ) {
            if ( head( 0, fileSize( _file ) ) )
                return true;
        }
        else {
            snprintf( path, sizeof path, "%s/VIDEO.VID", dir );
            _file = fileOpen( path, false );
            uint8_t e[44 * 2];
            if ( _file && fileRead( _file, 0, e, 4 ) )
                for ( uint32_t i = 0, n = std::min<uint32_t>( le32( e ), 1000 ); i < n; ++i ) {
                    if ( !fileRead( _file, 4 + i * 44, e, i + 1 < n ? 88 : 44 ) )
                        break;
                    e[39] = 0;
                    if ( strcasecmp( reinterpret_cast<const char *>( e ), name ) )
                        continue;
                    const uint32_t at = le32( e + 40 ), end = i + 1 < n ? le32( e + 84 ) : fileSize( _file );
                    if ( at < end && head( at, end - at ) )
                        return true;
                    break;
                }
        }
        const char * const why = lastError;
        drop();
        lastError = why;
        return false;
    }

    bool Film::head( const uint32_t at, const uint32_t bytes )
    {
        lastError = "the film cannot be read";
        uint8_t e[HEAD];
        if ( bytes < HEAD || !fileRead( _file, at, e, HEAD ) || memcmp( e, "SMK2", 4 ) )
            return false;
        w = static_cast<int>( le32( e + 4 ) );
        h = static_cast<int>( le32( e + 8 ) );
        frames = static_cast<int>( le32( e + 12 ) );
        const int32_t rate = static_cast<int32_t>( le32( e + 16 ) );
        ms = rate > 0 ? rate : rate < 0 ? -rate / 100 : 100;
        _round = le32( e + 20 ) & 1;
        const uint32_t all = static_cast<uint32_t>( frames ) + _round, trees = le32( e + 52 );
        if ( w <= 0 || h <= 0 || w > 1024 || h > ROW * ROWS || w % 4 || h % 4 || frames <= 0 || frames > 20000 || trees > 1u << 20 || HEAD + all * 5 + trees > bytes )
            return false;
        px = static_cast<uint8_t *>( bigAlloc( w * h ) );
        _size = static_cast<uint32_t *>( bigAlloc( all * 4 ) );
        _type = static_cast<uint8_t *>( bigAlloc( all ) );
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( trees + 1 ) );
        if ( !px || !_size || !_type || !in ) {
            bigFree( in );
            lastError = "no memory for the film";
            return false;
        }
        memset( px, 0, w * h );
        memset( rgb, 0, sizeof rgb );
        _data = at + HEAD + all * 5 + trees;
        bool good = fileRead( _file, at + HEAD, _size, all * 4 ) && fileRead( _file, at + HEAD + all * 4, _type, all ) && fileRead( _file, at + HEAD + all * 5, in, trees );
        uint64_t sum = 0;
        for ( uint32_t i = 0; i < all && good; ++i ) {
            _size[i] &= ~3u;
            sum += _size[i];
            _room = std::max( _room, _size[i] );
        }
        good = good && sum <= bytes - HEAD - all * 5 - trees;
        Bits b = { in, in + trees };
        for ( int i = 0; i < 4 && good; ++i )
            good = plant( _tree[i], b, le32( e + 56 + i * 4 ) );
        bigFree( in );
        if ( good && !( _chunk = static_cast<uint8_t *>( bigAlloc( _room + 1 ) ) ) ) {
            lastError = "no memory for the film";
            return false;
        }
        /* the first track: the rate and what it is: 0x40 there, 0x80 packed, 0x20 of 16 bits, 0x10 stereo; without it the film is silent */
        const uint32_t track = le32( e + 72 );
        if ( good && ( track >> 28 & 7 ) == 7 && !( track >> 26 & 3 ) && ( track & 0xFFFFFF ) == SOUND_RATE && ( _pipe.ring = static_cast<uint8_t *>( bigAlloc( PIPE ) ) ) ) {
            _pipe.size = PIPE;
            _packed = track >> 31;
        }
        return good;
    }

    void Film::drop()
    {
        if ( _file )
            fileClose( _file );
        _file = nullptr;
        if ( _pipe.ring )
            soundFilm( nullptr );
        bigFree( _pipe.ring );
        _pipe.ring = nullptr;
        _pipe.size = 0;
        _pipe.put = _pipe.got = 0;
        for ( Tree & t : _tree ) {
            bigFree( t.node );
            bigFree( t.quick );
            t = {};
        }
        bigFree( px );
        bigFree( _size );
        bigFree( _type );
        bigFree( _chunk );
        px = _type = _chunk = nullptr;
        _size = nullptr;
        _room = 0;
        _at = w = h = frames = 0;
        _round = _around = _heard = false;
    }

    bool Film::next()
    {
        if ( !_chunk || ( _at >= frames && !_around ) )
            return false;
        if ( !_at )
            _where = _data;
        const bool around = _around;
        _around = false;
        const uint32_t n = _size[_at];
        const uint8_t type = _type[_at++];
        fresh = false;
        for ( int i = 0; i < ROWS; ++i ) {
            from[i] = static_cast<int16_t>( w );
            to[i] = 0;
        }
        lastError = "the film cannot be read";
        if ( !fileRead( _file, _where, _chunk, n ) )
            return false;
        _where += n;
        if ( around ) { /* the first one is there, the second is the next */
            _at = 1;
            _where = _data + _size[0];
        }
        const uint8_t *p = _chunk, * const end = p + n;
        if ( type & 1 && n ) { /* the colours: some stay, some are moved, some are new */
            const uint8_t * const stop = p + p[0] * 4;
            if ( stop > end || stop == p )
                return false;
            static uint8_t old[256][3] H3_COLD;
            memcpy( old, rgb, sizeof old );
            ++p;
            for ( int i = 0; i < 256 && p < stop; ) {
                const int c = *p++;
                if ( c & 0x80 )
                    i += ( c & 0x7F ) + 1;
                else if ( c & 0x40 ) {
                    const int count = ( c & 0x3F ) + 1, first = p < stop ? *p++ : 0;
                    if ( first + count > 256 || i + count > 256 )
                        return false;
                    memcpy( rgb[i], old[first], count * 3 );
                    i += count;
                }
                else {
                    if ( p + 2 > stop )
                        return false;
                    const uint8_t v[3] = { static_cast<uint8_t>( c ), *p, p[1] };
                    p += 2;
                    for ( int k = 0; k < 3; ++k )
                        rgb[i][k] = static_cast<uint8_t>( ( v[k] & 63 ) << 2 | ( v[k] & 63 ) >> 4 );
                    ++i;
                }
            }
            p = stop;
            fresh = memcmp( old, rgb, sizeof old ); /* a round of the loop has the same ones */
        }
        if ( _pipe.size && !_heard && _at > 1 ) { /* with the second picture: the first one is made ready long before it is seen */
            _heard = true;
            soundFilm( &_pipe );
        }
        for ( int i = 1; i < 8; ++i ) /* the sound */
            if ( type >> i & 1 ) {
                if ( end - p < 4 || le32( p ) > static_cast<uint32_t>( end - p ) || le32( p ) < 4 )
                    return false;
                if ( i == 1 && _pipe.size )
                    heard( p + 4, le32( p ) - 4 );
                p += le32( p );
            }
        return p == end || picture( p, static_cast<uint32_t>( end - p ) );
    }

    /* a frame's sound: differences, each byte of them in a tree of its own */
    void Film::heard( const uint8_t * p, uint32_t n )
    {
        uint32_t put = _pipe.put.load();
        const auto out = [&]( const int v ) {
            _pipe.ring[put & ( PIPE - 1 )] = static_cast<uint8_t>( v );
            _pipe.ring[( put + 1 ) & ( PIPE - 1 )] = static_cast<uint8_t>( v >> 8 );
            put += 2;
        };
        if ( !_packed ) {
            if ( n > _pipe.room() )
                return;
            for ( uint32_t i = 0; i + 4 <= n; i += 2 )
                out( p[i] | p[i + 1] << 8 );
            _pipe.put.store( put & ~3u, std::memory_order_release );
            return;
        }
        if ( n < 4 )
            return;
        const uint32_t samples = le32( p ) / 2;
        Bits b = { p + 4, p + n };
        if ( samples * 2 > _pipe.room() || samples < 2 || samples & 1 || !b.get( 1 ) || !b.get( 1 ) || !b.get( 1 ) ) /* there is some; stereo; 16 bits */
            return;
        struct Bytes
        {
            uint16_t node[512];
            uint32_t size;
        };
        static Bytes tree[4] H3_COLD;
        for ( Bytes & t : tree ) {
            t.node[0] = 0;
            if ( ( b.get( 1 ) && !growTree<uint16_t>( t.node, 511, t.size, 0x8000, b, [&b] { return static_cast<uint16_t>( b.get( 8 ) ); } ) ) || b.get( 1 ) )
                return;
        }
        const auto byte = [&b]( const Bytes & t ) {
            uint32_t i = 0;
            while ( t.node[i] & 0x8000 )
                i = b.get( 1 ) ? t.node[i] & 0x7FFF : i + 1;
            return static_cast<int>( t.node[i] );
        };
        int side[2];
        for ( const int k : { 1, 0 } ) {
            side[k] = static_cast<int>( b.get( 8 ) ) << 8;
            side[k] |= static_cast<int>( b.get( 8 ) );
        }
        out( side[0] );
        out( side[1] );
        for ( uint32_t i = 2; i < samples && b.right(); ++i ) {
            const int low = byte( tree[2 * ( i & 1 )] );
            out( side[i & 1] += low | byte( tree[2 * ( i & 1 ) + 1] ) << 8 );
        }
        _pipe.put.store( put & ~3u, std::memory_order_release );
    }

    bool Film::picture( const uint8_t * const p, const uint32_t n )
    {
        Bits b = { p, p + n };
        for ( Tree & t : _tree )
            memset( t.last, 0, sizeof t.last );
        const int blocks = w / 4 * ( h / 4 ), across = w / 4;
        for ( int i = 0, x = 0, y = 0; i < blocks; ) {
            const uint32_t what = pick( _tree[TYPE], b );
            int run = static_cast<int>( what >> 2 & 63 );
            run = std::min( run < 59 ? run + 1 : 128 << ( run - 59 ), blocks - i );
            i += run;
            if ( !b.right() )
                return false;
            if ( ( what & 3 ) == 2 ) { /* as they are */
                x += run;
                y += x / across;
                x %= across;
                continue;
            }
            for ( ; run; --run ) {
                uint8_t * t = px + ( y * w + x ) * 4;
                const int row = y * 4 / ROW;
                from[row] = static_cast<int16_t>( std::min<int>( from[row], x * 4 ) );
                to[row] = static_cast<int16_t>( std::max<int>( to[row], x * 4 + 4 ) );
                switch ( what & 3 ) {
                case 0: {
                    const uint32_t c = pick( _tree[MONO_COLOUR], b );
                    uint32_t map = pick( _tree[MONO_MAP], b );
                    for ( int k = 0; k < 4; ++k, t += w )
                        for ( int l = 0; l < 4; ++l, map >>= 1 )
                            t[l] = static_cast<uint8_t>( map & 1 ? c >> 8 : c );
                    break;
                }
                case 1:
                    for ( int k = 0; k < 4; ++k, t += w ) {
                        const uint32_t second = pick( _tree[FULL], b ), first = pick( _tree[FULL], b );
                        t[0] = static_cast<uint8_t>( first );
                        t[1] = static_cast<uint8_t>( first >> 8 );
                        t[2] = static_cast<uint8_t>( second );
                        t[3] = static_cast<uint8_t>( second >> 8 );
                    }
                    break;
                default:
                    for ( int k = 0; k < 4; ++k, t += w )
                        memset( t, static_cast<int>( what >> 8 ), 4 );
                }
                if ( ++x == across ) {
                    x = 0;
                    ++y;
                }
            }
        }
        return b.right();
    }
}
