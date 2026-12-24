/*
 * pico-heroes3 - LOD archives.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstring>
#include <strings.h>

#include <zlib.h>

#include "h3.h"

namespace h3
{
    Stats stats;
    const char * lastError = "";

    bool inflateAll( const uint8_t * in, const uint32_t inSize, uint8_t * out, const uint32_t outSize, const bool gzip )
    {
        z_stream z;
        memset( &z, 0, sizeof z );
        z.zalloc = []( void *, const uInt items, const uInt size ) -> void * { return scratch( items * size ); }; /* 7 KB, one block */
        z.zfree = []( void *, void * ) {};
        if ( inflateInit2( &z, gzip ? 31 : 15 ) != Z_OK ) {
            lastError = "no memory for zlib";
            return false;
        }
        z.next_in = const_cast<uint8_t *>( in );
        z.avail_in = inSize;
        z.next_out = out;
        z.avail_out = outSize;
        const uint64_t t = nowUs();
        const int r = inflate( &z, Z_FINISH ); /* in one go: no window to allocate */
        stats.inflateUs += nowUs() - t;
        stats.inflatedBytes += z.total_out;
        inflateEnd( &z );
        if ( r != Z_STREAM_END || z.total_out != outSize ) {
            lastError = "bad zlib data";
            return false;
        }
        return true;
    }

    uint32_t inflateSome( const uint8_t * in, const uint32_t inSize, uint8_t * out, const uint32_t outSize )
    {
        z_stream z;
        memset( &z, 0, sizeof z );
        /* its state only: the window it asks for on stopping half way is not given, all is out by then */
        z.zalloc = []( void *, const uInt items, const uInt size ) -> void * { return items * size > 16384 ? nullptr : scratch( items * size ); };
        z.zfree = []( void *, void * ) {};
        if ( inflateInit2( &z, 31 ) != Z_OK )
            return 0;
        z.next_in = const_cast<uint8_t *>( in );
        z.avail_in = inSize;
        z.next_out = out;
        z.avail_out = outSize;
        inflate( &z, Z_SYNC_FLUSH );
        const uint32_t n = outSize - z.avail_out;
        inflateEnd( &z );
        return n;
    }

    bool Lod::open( const char * name )
    {
        close();
        _file = fileOpen( name, false );
        uint32_t head[3];
        if ( !_file || !fileRead( _file, 0, head, sizeof head ) || memcmp( head, "LOD", 4 ) || head[2] > 20000 ) {
            lastError = "no LOD archive";
            close();
            return false;
        }
        _count = head[2];
        _dir = static_cast<Entry *>( bigAlloc( _count * sizeof( Entry ) ) );
        if ( !_dir || !fileRead( _file, 92, _dir, _count * sizeof( Entry ) ) ) {
            lastError = "LOD directory not read";
            close();
            return false;
        }
        return true;
    }

    void Lod::close()
    {
        if ( _file )
            fileClose( _file );
        bigFree( _dir );
        _file = nullptr;
        _dir = nullptr;
        _count = 0;
    }

    int Lod::find( const char * name ) const
    {
        int lo = 0;
        int hi = static_cast<int>( _count ) - 1;
        while ( lo <= hi ) {
            const int mid = ( lo + hi ) / 2;
            const int c = strncasecmp( name, _dir[mid].name, sizeof _dir[mid].name );
            if ( c == 0 )
                return mid;
            if ( c < 0 )
                hi = mid - 1;
            else
                lo = mid + 1;
        }
        return -1;
    }

    uint32_t Lod::stamp() const
    {
        uint32_t h = 2166136261u ^ _count;
        const uint32_t * p = reinterpret_cast<const uint32_t *>( _dir );
        for ( uint32_t i = 0; i < _count * sizeof( Entry ) / 4; ++i )
            h = ( h ^ p[i] ) * 16777619u;
        return h;
    }

    bool Lod::begin( const char * name, void * const to, const uint32_t n ) const
    {
        const int i = find( name );
        return i >= 0 && !_dir[i].packed && n <= _dir[i].size && fileRead( _file, _dir[i].offset, to, n );
    }

    uint8_t * Lod::load( const char * name, uint32_t & size ) const
    {
        const int i = find( name );
        if ( i < 0 ) {
            lastError = "not in the archive";
            return nullptr;
        }
        const Entry & e = _dir[i];
        const uint32_t stored = e.packed ? e.packed : e.size;
        uint8_t * in = static_cast<uint8_t *>( bigAlloc( stored ) );
        if ( !in ) {
            lastError = "no memory";
            return nullptr;
        }
        const uint64_t t = nowUs();
        const bool ok = fileRead( _file, e.offset, in, stored );
        stats.readUs += nowUs() - t;
        stats.readBytes += stored;
        alive();
        size = e.size;
        if ( ok && !e.packed )
            return in;
        uint8_t * out = ok ? static_cast<uint8_t *>( bigAlloc( e.size ) ) : nullptr;
        if ( !out )
            lastError = ok ? "no memory" : "card read failed";
        else if ( !inflateAll( in, stored, out, e.size, false ) ) {
            bigFree( out );
            out = nullptr;
        }
        bigFree( in );
        alive();
        return out;
    }
}
