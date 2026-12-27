/* pico-heroes - see h1.h: the archive, the palette and the sprites. SPDX-License-Identifier: GPL-2.0-or-later */
#include "h1.h"

#include <algorithm>
#include <cstring>

namespace h1
{
    bool Agg::open( const char * const name )
    {
        constexpr uint32_t INFO = 14, NAME = 15;
        close();
        _file = h3::fileOpen( name, false );
        if ( !_file ) {
            lastError = "HEROES.AGG is not there";
            return false;
        }
        lastError = "HEROES.AGG is not that of Heroes I";
        const uint32_t size = h3::fileSize( _file );
        uint8_t head[2];
        if ( size < 2 || !h3::fileRead( _file, 0, head, 2 ) )
            return close(), false;
        const uint32_t n = le2( head );
        if ( !n || 2 + n * ( INFO + NAME ) > size )
            return close(), false;
        uint8_t * const list = static_cast<uint8_t *>( bigAlloc( n * ( INFO + NAME ) ) );
        _entry = static_cast<Entry *>( bigAlloc( n * sizeof( Entry ) ) );
        const uint32_t names = size - n * NAME;
        bool ok = list && _entry && h3::fileRead( _file, 2, list, n * INFO ) && h3::fileRead( _file, names, list + n * INFO, n * NAME );
        uint32_t at = 2 + n * INFO;
        for ( uint32_t i = 0; ok && i < n; ++i ) {
            Entry & e = _entry[i];
            memset( e.name, 0, sizeof e.name );
            memcpy( e.name, list + n * INFO + i * NAME, 13 );
            for ( char & c : e.name )
                c = c >= 'A' && c <= 'Z' ? static_cast<char>( c + 32 ) : c;
            e.at = at;
            e.size = le4( list + i * INFO + 6 );
            ok = e.size <= names - at;
            at += e.size;
        }
        bigFree( list );
        if ( !ok || at != names )
            return close(), false;
        _count = static_cast<int>( n );
        lastError = nullptr;
        return true;
    }
    void Agg::close()
    {
        if ( _file )
            h3::fileClose( _file );
        bigFree( _entry );
        _file = nullptr;
        _entry = nullptr;
        _count = 0;
    }
    int Agg::find( const char * const name ) const
    {
        for ( int i = 0; i < _count; ++i )
            if ( !strcmp( _entry[i].name, name ) )
                return i;
        return -1;
    }
    uint8_t * Agg::load( const char * const name, uint32_t & size ) const
    {
        const int i = find( name );
        if ( i < 0 ) {
            lastError = "a file is missing in HEROES.AGG";
            return nullptr;
        }
        size = _entry[i].size;
        uint8_t * const p = static_cast<uint8_t *>( bigAlloc( size + 1 ) );
        if ( !p )
            lastError = "no memory for a file of HEROES.AGG";
        else if ( !h3::fileRead( _file, _entry[i].at, p, size ) ) {
            bigFree( p );
            lastError = "HEROES.AGG cannot be read";
            return nullptr;
        }
        return p;
    }

    uint32_t Agg::sizeOf( const char * const name ) const
    {
        const int i = find( name );
        return i < 0 ? 0 : _entry[i].size;
    }
    bool Agg::read( const char * const name, uint8_t * const to, const uint32_t size ) const
    {
        const int i = find( name );
        return i >= 0 && size <= _entry[i].size && h3::fileStream( _file, _entry[i].at, to, size );
    }

    bool paletteRead( const Agg & a, uint8_t to[256][3] )
    {
        uint32_t size = 0;
        uint8_t * const p = a.load( "kb.pal", size );
        const bool ok = p && size >= 768;
        for ( int i = 0; ok && i < 768; ++i )
            to[i / 3][i % 3] = static_cast<uint8_t>( std::min( p[i] * 4, 255 ) );
        bigFree( p );
        return ok;
    }

    /* ---- sprites ---- */
    constexpr uint32_t HEAD = 6, RECORD = 12;

    bool Icn::load( const Agg & a, const char * const name )
    {
        drop();
        _raw = a.load( name, _size );
        const uint32_t n = _raw && _size >= HEAD ? le2( _raw ) : 0;
        bool ok = n && HEAD + n * RECORD <= _size && le4( _raw + 2 ) == _size - HEAD;
        for ( uint32_t i = 0; ok && i < n; ++i ) {
            const uint8_t * const r = _raw + HEAD + i * RECORD;
            ok = le4( r + 8 ) < _size - HEAD && le2( r + 4 ) <= 640 && le2( r + 6 ) <= 480;
        }
        if ( !ok ) {
            if ( _raw )
                lastError = "a sprite of HEROES.AGG is not one";
            drop();
            return false;
        }
        _raw[_size] = 0x80; /* for draw(): it ends */
        _count = static_cast<int>( n );
        return true;
    }
    void Icn::drop()
    {
        bigFree( _raw );
        _raw = nullptr;
        _size = 0;
        _count = 0;
    }
    Frame Icn::frame( const int i ) const
    {
        const uint8_t * const r = _raw + HEAD + i * RECORD;
        return { static_cast<int16_t>( le2( r ) ), static_cast<int16_t>( le2( r + 2 ) ), static_cast<int>( le2( r + 4 ) ), static_cast<int>( le2( r + 6 ) ), _raw + HEAD + le4( r + 8 ) };
    }
    bool Icn::sound( const int i, const bool plain ) const
    {
        const Frame f = frame( i );
        const uint8_t * end = _raw + _size;
        for ( int k = 0; k < _count; ++k )
            if ( const uint8_t * const p = frame( k ).code; p > f.code && p < end )
                end = p;
        int x = 0, y = 0;
        for ( const uint8_t * p = f.code; p < end; ) {
            const int n = *p++;
            if ( !n )
                x = 0, ++y;
            else if ( n == 0x80 )
                return p == end;
            else if ( n > 0x80 )
                x += n - 0x80;
            else {
                if ( y >= f.h || x + n > f.w )
                    return false;
                x += n;
                p += plain ? 0 : n;
            }
            if ( x > f.w )
                return false;
        }
        return false;
    }

    void H3_FAST( draw )( const Canvas & c, const Frame & f, int left, int top )
    {
        left += f.x;
        top += f.y;
        const Box & b = c.box;
        if ( left >= b.x1 || top >= b.y1 || left + f.w <= b.x0 || top + f.h <= b.y0 )
            return;
        uint8_t * line = c.px + ( top - b.y0 ) * c.stride - b.x0;
        const uint8_t * p = f.code;
        int x = left, y = top;
        for ( ;; ) {
            const int n = *p++;
            if ( !n ) {
                if ( ++y >= b.y1 )
                    return;
                line += c.stride;
                x = left;
            }
            else if ( n == 0x80 )
                return;
            else if ( n > 0x80 )
                x += n - 0x80;
            else {
                if ( y >= b.y0 ) {
                    const int from = std::max( x, b.x0 ), to = std::min( x + n, b.x1 );
                    if ( from < to )
                        memcpy( line + from, p + from - x, to - from );
                }
                p += n;
                x += n;
            }
        }
    }

    void H3_FAST( drawMirror )( const Canvas & c, const Frame & f, int right, int top )
    {
        right -= f.x;
        top += f.y;
        const Box & b = c.box;
        if ( right < b.x0 || top >= b.y1 || right - f.w >= b.x1 || top + f.h <= b.y0 )
            return;
        const uint8_t * p = f.code;
        int x = right, y = top;
        for ( ;; ) {
            const int n = *p++;
            if ( !n ) {
                if ( ++y >= b.y1 )
                    return;
                x = right;
            }
            else if ( n == 0x80 )
                return;
            else if ( n > 0x80 )
                x -= n - 0x80;
            else {
                if ( y >= b.y0 ) {
                    uint8_t * const line = c.px + ( y - b.y0 ) * c.stride - b.x0;
                    for ( int i = 0; i < n; ++i )
                        if ( x - i >= b.x0 && x - i < b.x1 )
                            line[x - i] = p[i];
                }
                p += n;
                x -= n;
            }
        }
    }

    void drawPlain( const Canvas & c, const Frame & f, int left, int top, const uint8_t colour )
    {
        left += f.x;
        top += f.y;
        const Box & b = c.box;
        if ( left >= b.x1 || top >= b.y1 || left + f.w <= b.x0 || top + f.h <= b.y0 )
            return;
        const uint8_t * p = f.code;
        int x = left, y = top;
        for ( ;; ) {
            const int n = *p++;
            if ( !n ) {
                if ( ++y >= b.y1 )
                    return;
                x = left;
            }
            else if ( n == 0x80 )
                return;
            else if ( n > 0x80 )
                x += n - 0x80;
            else {
                const int from = std::max( x, b.x0 ), to = std::min( x + n, b.x1 );
                if ( y >= b.y0 && from < to )
                    memset( c.px + ( y - b.y0 ) * c.stride + from - b.x0, colour, to - from );
                x += n;
            }
        }
    }

    int Font::width( const char * s ) const
    {
        int w = 0;
        for ( ; *s; ++s ) {
            const int i = static_cast<uint8_t>( *s ) - 32;
            if ( i >= 0 && i < _icn.count() ) {
                const Frame f = _icn.frame( i );
                w += f.x + f.w + 1;
            }
        }
        return w;
    }
    void Font::text( const Canvas & c, int x, const int base, const char * s, const uint8_t colour ) const
    {
        for ( ; *s; ++s ) {
            const int i = static_cast<uint8_t>( *s ) - 32;
            if ( i < 0 || i >= _icn.count() )
                continue;
            const Frame f = _icn.frame( i );
            if ( i ) /* the space has a box for a picture */
                drawPlain( c, f, x, base, colour );
            x += f.x + f.w + 1;
        }
    }
}
