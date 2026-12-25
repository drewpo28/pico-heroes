/*
 * pico-heroes2 - the engine's zipped chunk (engine/zzlib.cpp: raw size, zipped size, version,
 * two unused bytes, a zlib stream) written and read piece by piece. A saved world is about
 * 1.5 MB before zlib: this way it is never in memory whole. The files are the same as upstream's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <new>
#include <vector>

#include <zlib.h>

#include "serialize.h"

namespace h2zip
{
    constexpr size_t PIECE = 4096;
    constexpr size_t HEADER = 12;

    /* zlib's memory is the engine's heap: the sprite cache makes room for it */
    inline voidpf take( voidpf, uInt n, uInt size )
    {
        return ::operator new( static_cast<size_t>( n ) * size, std::nothrow );
    }
    inline void give( voidpf, voidpf p )
    {
        ::operator delete( p );
    }
}

/* What is written here goes zipped to the file, from its current position. finish() ends it. */
class H2ZipOut final : public OStreamBase
{
public:
    explicit H2ZipOut( StreamFile & file )
        : _file( file )
        , _start( file.tell() )
        , _buf( new uint8_t[2 * h2zip::PIECE] )
    {
        setBigendian( true );
        _z.zalloc = h2zip::take;
        _z.zfree = h2zip::give;
        /* a window of 8 KB: 100 KB of memory in place of 268 */
        _ready = deflateInit2( &_z, Z_BEST_SPEED, Z_DEFLATED, 13, 7, Z_DEFAULT_STRATEGY ) == Z_OK;
        if ( !_ready ) {
            setFail();
        }
        const uint8_t empty[h2zip::HEADER] = {};
        _file.putRaw( empty, sizeof empty ); /* finish() fills it in */
    }

    H2ZipOut( const H2ZipOut & ) = delete;
    H2ZipOut & operator=( const H2ZipOut & ) = delete;

    ~H2ZipOut() override
    {
        if ( _ready ) {
            deflateEnd( &_z );
        }
    }

    bool finish()
    {
        push( Z_FINISH );
        if ( fail() || _file.fail() ) {
            return false;
        }
        const size_t end = _file.tell();
        _file.seek( _start );
        _file.put32( static_cast<uint32_t>( _z.total_in ) );
        _file.put32( static_cast<uint32_t>( _z.total_out ) );
        _file.put16( 0 ); /* FORMAT_VERSION_0 */
        _file.put16( 0 );
        _file.seek( end );
        return !_file.fail();
    }

    void putBE16( uint16_t v ) override
    {
        put8( static_cast<uint8_t>( v >> 8 ) );
        put8( static_cast<uint8_t>( v ) );
    }
    void putLE16( uint16_t v ) override
    {
        put8( static_cast<uint8_t>( v ) );
        put8( static_cast<uint8_t>( v >> 8 ) );
    }
    void putBE32( uint32_t v ) override
    {
        putBE16( static_cast<uint16_t>( v >> 16 ) );
        putBE16( static_cast<uint16_t>( v ) );
    }
    void putLE32( uint32_t v ) override
    {
        putLE16( static_cast<uint16_t>( v ) );
        putLE16( static_cast<uint16_t>( v >> 16 ) );
    }
    void putRaw( const void * ptr, size_t size ) override
    {
        const uint8_t * p = static_cast<const uint8_t *>( ptr );
        while ( size-- > 0 ) {
            put8( *p++ );
        }
    }

private:
    void put8( const uint8_t v ) override
    {
        _buf[_n++] = v;
        if ( _n == h2zip::PIECE ) {
            push( Z_NO_FLUSH );
        }
    }

    void push( const int flush )
    {
        _z.next_in = _buf.get();
        _z.avail_in = static_cast<uInt>( _n );
        _n = 0;
        if ( fail() ) {
            return;
        }
        uint8_t * out = _buf.get() + h2zip::PIECE;
        int r = Z_OK;
        do {
            _z.next_out = out;
            _z.avail_out = h2zip::PIECE;
            r = deflate( &_z, flush );
            _file.putRaw( out, h2zip::PIECE - _z.avail_out );
        } while ( _z.avail_out == 0 && r == Z_OK );
        if ( _file.fail() || r == Z_STREAM_ERROR || ( flush == Z_FINISH && r != Z_STREAM_END ) ) {
            setFail();
        }
    }

    StreamFile & _file;
    const size_t _start;
    std::unique_ptr<uint8_t[]> _buf; /* what goes in, then what comes out */
    size_t _n{ 0 };
    z_stream _z{};
    bool _ready{ false };
};

/* The zipped chunk at the file's current position, read as if it were unzipped. check() goes
 * through all of it (the sizes and zlib's checksum) and comes back to its beginning. */
class H2ZipIn final : public IStreamBase
{
public:
    explicit H2ZipIn( StreamFile & file )
        : _file( file )
        , _buf( new uint8_t[2 * h2zip::PIECE] )
    {
        setBigendian( true );
        _rawSize = _file.get32();
        _zipSize = _file.get32();
        const uint16_t version = _file.get16();
        _file.skip( 2 );
        _start = _file.tell();
        const size_t size = _file.size();
        _z.zalloc = h2zip::take;
        _z.zfree = h2zip::give;
        if ( _file.fail() || version != 0 || _zipSize == 0 || size < _start || _zipSize > size - _start ) {
            setFail();
            return;
        }
        _ready = inflateInit( &_z ) == Z_OK;
        if ( !_ready ) {
            setFail();
        }
    }

    H2ZipIn( const H2ZipIn & ) = delete;
    H2ZipIn & operator=( const H2ZipIn & ) = delete;

    ~H2ZipIn() override
    {
        if ( _ready ) {
            inflateEnd( &_z );
        }
    }

    bool check()
    {
        if ( fail() ) {
            return false;
        }
        while ( more() ) {
        }
        if ( fail() || !_ended || _z.total_out != _rawSize || _z.total_in != _zipSize ) {
            setFail();
            return false;
        }
        _file.seek( _start );
        if ( _file.fail() || inflateReset( &_z ) != Z_OK ) {
            setFail();
            return false;
        }
        _z.avail_in = 0;
        _taken = 0;
        _pos = _end = 0;
        _ended = false;
        return true;
    }

    void skip( size_t size ) override
    {
        while ( size > 0 && ( _pos < _end || more() ) ) {
            const size_t n = std::min( size, _end - _pos );
            _pos += n;
            size -= n;
        }
    }

    uint16_t getBE16() override
    {
        const uint16_t v = get8();
        return static_cast<uint16_t>( ( v << 8 ) | get8() );
    }
    uint16_t getLE16() override
    {
        const uint16_t v = get8();
        return static_cast<uint16_t>( v | ( get8() << 8 ) );
    }
    uint32_t getBE32() override
    {
        const uint32_t v = getBE16();
        return ( v << 16 ) | getBE16();
    }
    uint32_t getLE32() override
    {
        const uint32_t v = getLE16();
        return v | ( static_cast<uint32_t>( getLE16() ) << 16 );
    }

    /* zero: all that is left */
    std::vector<uint8_t> getRaw( size_t size ) override
    {
        const size_t left = _rawSize - std::min<size_t>( _rawSize, _z.total_out - ( _end - _pos ) );
        std::vector<uint8_t> v( size > 0 ? size : left, 0 );
        size_t done = 0;
        while ( done < v.size() && ( _pos < _end || more() ) ) {
            const size_t n = std::min( v.size() - done, _end - _pos );
            std::copy_n( _buf.get() + h2zip::PIECE + _pos, n, v.data() + done );
            _pos += n;
            done += n;
        }
        return v;
    }

private:
    uint8_t get8() override
    {
        if ( _pos == _end && !more() ) {
            setFail();
            return 0;
        }
        return _buf[h2zip::PIECE + _pos++];
    }

    /* the next piece; false at the end and on an error */
    bool more()
    {
        _pos = _end = 0;
        while ( !fail() && !_ended && _end == 0 ) {
            if ( _z.avail_in == 0 && _taken < _zipSize ) {
                const size_t n = std::min<size_t>( h2zip::PIECE, _zipSize - _taken );
                const std::vector<uint8_t> piece = _file.getRaw( n );
                if ( piece.size() != n ) {
                    setFail();
                    break;
                }
                std::copy( piece.begin(), piece.end(), _buf.get() );
                _taken += n;
                _z.next_in = _buf.get();
                _z.avail_in = static_cast<uInt>( n );
            }
            _z.next_out = _buf.get() + h2zip::PIECE;
            _z.avail_out = h2zip::PIECE;
            const int r = inflate( &_z, Z_NO_FLUSH );
            _end = h2zip::PIECE - _z.avail_out;
            if ( r == Z_STREAM_END ) {
                _ended = true;
            }
            else if ( r != Z_OK ) { /* Z_BUF_ERROR too: the file ends before the stream */
                setFail();
            }
        }
        return _end > 0;
    }

    StreamFile & _file;
    std::unique_ptr<uint8_t[]> _buf; /* zipped, then unzipped */
    size_t _start{ 0 };
    size_t _rawSize{ 0 };
    size_t _zipSize{ 0 };
    size_t _taken{ 0 };
    size_t _pos{ 0 };
    size_t _end{ 0 };
    z_stream _z{};
    bool _ready{ false };
    bool _ended{ false };
};
