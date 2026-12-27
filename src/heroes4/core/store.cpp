/*
 * pico-heroes - see h4.h: the archives.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <zlib.h>

namespace h4
{
    namespace
    {
        char small( const char c )
        {
            return c >= 'A' && c <= 'Z' ? static_cast<char>( c + 32 ) : c;
        }
        /* the later hides the earlier. movies are not opened: nothing is taken from them */
        const char * const NAMES[Store::MOST] = { "heroes4", "text", "storm", "x2", "updates", "storm_override", "x2_override", "music" };

        /* a file that is read from its beginning to its end, by pieces */
        struct Stream
        {
            File * f;
            uint32_t at, end;
            uint8_t * room;
            bool ok;
            uint32_t have = 0, used = 0;
            static constexpr uint32_t PIECE = 8192;

            uint32_t byte()
            {
                if ( used == have ) {
                    have = std::min( PIECE, end - at );
                    used = 0;
                    if ( !have || !fileRead( f, at, room, have ) ) {
                        have = 0;
                        ok = false;
                        return 0;
                    }
                    at += have;
                }
                return room[used++];
            }
            uint32_t u16()
            {
                const uint32_t low = byte();
                return low | byte() << 8;
            }
            uint32_t u32()
            {
                const uint32_t low = u16();
                return low | u16() << 16;
            }
            uint32_t name( uint32_t & n ) /* its hash */
            {
                n = u16();
                uint32_t h = Store::hash( nullptr, 0 );
                for ( uint32_t i = 0; i < n && ok; ++i ) {
                    const char c = static_cast<char>( byte() );
                    h = Store::hash( &c, 1, h );
                }
                return h;
            }
        };
    }

    bool Word::is( const char * const other ) const
    {
        return strlen( other ) == n && starts( other );
    }
    bool Word::starts( const char * const with ) const
    {
        const uint32_t m = static_cast<uint32_t>( strlen( with ) );
        for ( uint32_t i = 0; i < m; ++i )
            if ( i >= n || small( s[i] ) != small( with[i] ) )
                return false;
        return true;
    }
    Word word( Bytes & b )
    {
        const uint32_t n = b.u16();
        const uint8_t * const s = b.take( n );
        return { reinterpret_cast<const char *>( s ), s ? n : 0 };
    }

    uint32_t Store::hash( const char * s, const uint32_t n, uint32_t h )
    {
        for ( uint32_t i = 0; i < n; ++i )
            h = ( h ^ static_cast<uint8_t>( small( s[i] ) ) ) * 16777619u;
        return h;
    }

    bool Store::open( const char * const folder )
    {
        close();
        uint32_t all = 0;
        for ( int i = 0; i < MOST; ++i ) {
            char name[200];
            snprintf( name, sizeof name, "%s/%s.h4r", folder, NAMES[i] );
            _file[i] = h3::fileOpen( name, false );
            uint8_t head[8], count[4];
            if ( !_file[i] )
                continue; /* the game without its additions */
            if ( !fileRead( _file[i], 0, head, 8 ) || memcmp( head, "H4R\5", 4 ) || !fileRead( _file[i], Bytes( head + 4, 4 ).u32(), count, 4 ) ) {
                h3::fileClose( _file[i] );
                _file[i] = nullptr;
                continue;
            }
            all += Bytes( count, 4 ).u32();
        }
        if ( !_file[0] || all > 100000 ) {
            lastError = "no heroes4.h4r, or not the game's";
            close();
            return false;
        }
        _room = all;
        _list = static_cast<Entry *>( bigAlloc( all * sizeof( Entry ) ) );
        for ( int i = 0; i < MOST; ++i )
            if ( _file[i] && ( !_list || !list( i ) ) ) {
                lastError = _list ? "a list of an archive is broken" : "no memory for the archives' lists";
                close();
                return false;
            }
        /* of the same name only the last one stays */
        std::stable_sort( _list, _list + _count, []( const Entry & a, const Entry & b ) { return a.hash < b.hash; } );
        uint32_t n = 0;
        for ( uint32_t i = 0; i < _count; ++i )
            if ( i + 1 == _count || _list[i].hash != _list[i + 1].hash )
                _list[n++] = _list[i];
        _count = n;
        return true;
    }

    bool Store::list( const int archive )
    {
        uint8_t head[4];
        if ( !fileRead( _file[archive], 4, head, 4 ) )
            return false;
        uint8_t * const room = static_cast<uint8_t *>( bigAlloc( Stream::PIECE ) );
        Stream s{ _file[archive], Bytes( head, 4 ).u32(), h3::fileSize( _file[archive] ), room, room != nullptr };
        for ( uint32_t left = s.ok ? s.u32() : 0; left-- && s.ok; ) {
            Entry e;
            uint32_t n, folder, other;
            e.at = s.u32();
            e.packed = s.u32();
            e.size = s.u32();
            s.u32(); /* when it was made */
            e.hash = s.name( n );
            s.name( folder );
            const uint32_t is = s.name( other );
            const uint32_t how = s.u32();
            if ( other ) {
                e.at = is;
                e.size = static_cast<uint32_t>( ALIAS ) << 28;
            }
            else if ( e.size >> 28 || _count >= _room || ( how != 3 && how != 1 ) )
                s.ok = false;
            else {
                if ( how == 1 )
                    e.packed = 0;
                e.size |= static_cast<uint32_t>( archive ) << 28;
            }
            if ( s.ok && _count < _room )
                _list[_count++] = e;
        }
        bigFree( room );
        return s.ok;
    }

    void Store::close()
    {
        for ( File *& f : _file ) {
            if ( f )
                h3::fileClose( f );
            f = nullptr;
        }
        bigFree( _list );
        _list = nullptr;
        _count = _room = 0;
    }

    const Store::Entry * Store::find( uint32_t h ) const
    {
        for ( int deep = 0; deep < 8; ++deep ) {
            const Entry * const e = std::lower_bound( _list, _list + _count, h, []( const Entry & a, const uint32_t b ) { return a.hash < b; } );
            if ( e == _list + _count || e->hash != h )
                break;
            if ( e->size >> 28 != ALIAS )
                return e;
            h = e->at;
        }
        lastError = "not in the archives";
        return nullptr;
    }

    /* what is packed comes in pieces: slower, but only 56 KB beside what comes out */
    static bool pour( File * const f, const uint32_t at, const uint32_t packed, uint8_t * const out, const uint32_t size )
    {
        constexpr uint32_t PIECE = 16384;
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( PIECE ) );
        z_stream z;
        memset( &z, 0, sizeof z );
        z.zalloc = []( void *, const uInt items, const uInt n ) -> void * { return bigAlloc( items * n ); };
        z.zfree = []( void *, void * const p ) { bigFree( p ); };
        if ( !in || inflateInit2( &z, 31 ) != Z_OK ) {
            lastError = "no memory";
            bigFree( in );
            return false;
        }
        z.next_out = out;
        z.avail_out = size;
        int r = Z_OK;
        lastError = "bad zlib data";
        for ( uint32_t i = 0; i < packed && r == Z_OK; i += PIECE ) {
            const uint32_t n = std::min( PIECE, packed - i );
            if ( !fileRead( f, at + i, in, n ) ) {
                lastError = "card read failed";
                break;
            }
            z.next_in = in;
            z.avail_in = n;
            r = inflate( &z, Z_NO_FLUSH );
            h3::alive();
        }
        const bool ok = r == Z_STREAM_END && z.total_out == size;
        inflateEnd( &z );
        bigFree( in );
        return ok;
    }
    uint8_t * Store::load( const Entry & e, uint32_t & size ) const
    {
        File * const f = _file[e.size >> 28];
        size = e.size & 0xFFFFFFF;
        uint8_t * const out = static_cast<uint8_t *>( h3::roomAlloc( size ? size : 1 ) );
        uint8_t * const in = out && e.packed ? static_cast<uint8_t *>( h3::roomAlloc( e.packed ) ) : nullptr;
        bool ok = out;
        if ( !ok )
            lastError = "no memory";
        else if ( e.packed && !in )
            ok = pour( f, e.at, e.packed, out, size );
        else if ( !fileRead( f, e.at, in ? in : out, in ? e.packed : size ) ) {
            lastError = "card read failed";
            ok = false;
        }
        else if ( in )
            ok = h3::inflateAll( in, e.packed, out, size, true );
        bigFree( in );
        if ( ok )
            return out;
        bigFree( out );
        return nullptr;
    }
    bool Store::head( const uint32_t h, uint8_t * const to, const uint32_t n ) const
    {
        const Entry * const e = find( h );
        uint8_t in[600];
        if ( !e )
            return false;
        if ( !e->packed )
            return fileRead( _file[e->size >> 28], e->at, to, n );
        const uint32_t some = std::min<uint32_t>( e->packed, sizeof in );
        return fileRead( _file[e->size >> 28], e->at, in, some ) && h3::inflateSome( in, some, to, n ) == n;
    }
    uint8_t * Store::load( const char * const first, const Word & rest, uint32_t & size ) const
    {
        const Entry * const e = find( hash( ".h4d", 4, hash( rest.s, rest.n, hash( first, static_cast<uint32_t>( strlen( first ) ) ) ) ) );
        return e ? load( *e, size ) : nullptr;
    }
    uint8_t * Store::load( const char * const name, uint32_t & size ) const
    {
        return load( name, Word{ nullptr, 0 }, size );
    }
}
