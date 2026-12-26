/*
 * pico-heroes - LOD archives.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstring>
#include <strings.h>

#include <zlib.h>

#include "h3.h"

namespace h3
{
    bool ( *makeRoom )( int step );
    void * roomAlloc( const size_t n )
    {
        void * p = bigAlloc( n );
        for ( int step = 0; !p && makeRoom && makeRoom( step ); ++step )
            p = bigAlloc( n );
        return p;
    }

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

    bool Lod::pour( const char * name, void * const with, bool ( *const to )( void *, const uint8_t *, uint32_t ) ) const
    {
        const int i = find( name );
        if ( i < 0 ) {
            lastError = "not in the archive";
            return false;
        }
        const Entry & e = _dir[i];
        constexpr uint32_t WINDOW = 32768, STATE = 12288; /* zlib's; its state is in the fast memory, but for the time of a reading */
        uint8_t * const block = static_cast<uint8_t *>( roomAlloc( 2 * PIECE + WINDOW + STATE ) );
        if ( !block ) {
            lastError = "no memory";
            return false;
        }
        uint8_t * const out = block + PIECE;
        struct Room
        {
            uint8_t * window;
            void * state;
            uint32_t bytes;
        } room = { block + 2 * PIECE, nullptr, 0 };
        z_stream z;
        memset( &z, 0, sizeof z );
        z.opaque = &room;
        z.zalloc = []( void * const with, const uInt items, const uInt size ) -> void * {
            Room & r = *static_cast<Room *>( with );
            if ( items * size == WINDOW )
                return r.window;
            r.bytes = items * size;
            return r.state = r.bytes > STATE ? nullptr : scratch( r.bytes );
        };
        z.zfree = []( void *, void * ) {};
        bool ok = !e.packed || inflateInit2( &z, 15 ) == Z_OK;
        if ( !ok )
            lastError = "no memory for zlib";
        const bool begun = ok && e.packed;
        const uint32_t stored = e.packed ? e.packed : e.size;
        uint32_t read = 0, had = 0;
        const auto next = [&]() -> uint32_t { /* from the card */
            const uint32_t n = std::min( PIECE, stored - read );
            const uint64_t t = nowUs();
            uint8_t * const aside = room.window + WINDOW;
            if ( room.state )
                memcpy( aside, room.state, room.bytes );
            if ( n && !fileRead( _file, e.offset + read, block, n ) ) {
                lastError = "card read failed";
                return 0;
            }
            if ( room.state )
                memcpy( room.state, aside, room.bytes );
            stats.readUs += nowUs() - t;
            stats.readBytes += n;
            read += n;
            alive();
            return n;
        };
        while ( ok && had < e.size ) {
            if ( !e.packed ) {
                const uint32_t n = next();
                ok = n && to( with, block, n );
                had += n;
                continue;
            }
            const uint32_t want = std::min( PIECE, e.size - had );
            z.next_out = out;
            z.avail_out = want;
            while ( ok && z.avail_out ) {
                if ( !z.avail_in ) {
                    z.next_in = block;
                    z.avail_in = next();
                    ok = z.avail_in;
                    if ( !ok ) {
                        if ( read == stored )
                            lastError = "bad zlib data";
                        break;
                    }
                }
                const uint64_t t = nowUs();
                const int r = inflate( &z, Z_NO_FLUSH );
                stats.inflateUs += nowUs() - t;
                if ( r != Z_OK && !( r == Z_STREAM_END && !z.avail_out && had + want == e.size ) ) {
                    lastError = "bad zlib data";
                    ok = false;
                }
            }
            stats.inflatedBytes += want;
            had += want;
            ok = ok && to( with, out, want );
        }
        if ( begun )
            inflateEnd( &z );
        bigFree( block );
        return ok;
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
        uint8_t * in = static_cast<uint8_t *>( roomAlloc( stored ) );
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
        uint8_t * out = ok ? static_cast<uint8_t *>( roomAlloc( e.size ) ) : nullptr;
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
