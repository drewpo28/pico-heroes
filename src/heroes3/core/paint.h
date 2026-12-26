/*
 * pico-heroes - drawing in 24 bits for the start screen and the windows: the games' own
 * pictures and letters, gilded frames. A canvas is a piece of the 640x480 picture; done, it is
 * turned into the palette's colours with a light ordered dither.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <algorithm>
#include <cstring>

#include "h3.h"

namespace h3::paint
{
    constexpr int W = 640, H = 480;
    struct Rect
    {
        int16_t x, y, w, h;
    };
    constexpr int EDGE = 7; /* a frame's width */

    struct Canvas
    {
        uint8_t * px; /* w * h * 3, RGB */
        int x, y, w, h;
    };
    extern Canvas canvas; /* where everything goes */

    inline uint32_t le( const uint8_t * p )
    {
        return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
    }
    inline uint32_t le2( const uint8_t * p )
    {
        return p[0] | p[1] << 8;
    }
    inline uint8_t * at( const int x, const int y )
    {
        return canvas.px + ( y * canvas.w + x ) * 3;
    }
    inline void put( int x, int y, const int r, const int g, const int b, const int alpha = 256 )
    {
        x -= canvas.x;
        y -= canvas.y;
        if ( x < 0 || y < 0 || x >= canvas.w || y >= canvas.h )
            return;
        uint8_t * p = at( x, y );
        const int c[3] = { r, g, b };
        for ( int k = 0; k < 3; ++k )
            p[k] = static_cast<uint8_t>( p[k] + ( ( std::min( c[k], 255 ) - p[k] ) * alpha >> 8 ) );
    }

    /* ---- a picture in 24 bits, whatever it came from ---- */
    struct Picture
    {
        int w = 0, h = 0;
        uint8_t * raw = nullptr;       /* what was read */
        const uint8_t * px = nullptr;  /* bytes a pixel: 1 or 3 (BGR) */
        const uint8_t * pal = nullptr; /* RGB */
        void drop()
        {
            bigFree( raw );
            raw = nullptr;
            w = h = 0;
        }
        void get( const int x, const int y, uint32_t sum[3], const uint32_t weight ) const
        {
            if ( pal ) {
                const uint8_t * c = pal + px[y * w + x] * 3;
                for ( int k = 0; k < 3; ++k )
                    sum[k] += c[k] * weight;
            }
            else {
                const uint8_t * c = px + ( y * w + x ) * 3;
                for ( int k = 0; k < 3; ++k )
                    sum[k] += c[2 - k] * weight;
            }
        }
        /* the piece sx, sy, sw, sh of it into r: each pixel the mean of what falls on it */
        void draw( const Rect & r, const int sx, const int sy, const int sw, const int sh ) const
        {
            for ( int y = 0; y < r.h; ++y ) {
                const int y0 = y * sh * 16 / r.h, y1 = std::max( ( y + 1 ) * sh * 16 / r.h, y0 + 1 );
                for ( int x = 0; x < r.w; ++x ) {
                    const int x0 = x * sw * 16 / r.w, x1 = std::max( ( x + 1 ) * sw * 16 / r.w, x0 + 1 );
                    uint32_t sum[3] = {}, total = 0;
                    for ( int v = y0 / 16; v * 16 < y1; ++v )
                        for ( int u = x0 / 16; u * 16 < x1; ++u ) {
                            const uint32_t part = ( std::min( y1, v * 16 + 16 ) - std::max( y0, v * 16 ) ) * ( std::min( x1, u * 16 + 16 ) - std::max( x0, u * 16 ) );
                            get( std::min( sx + u, w - 1 ), std::min( sy + v, h - 1 ), sum, part );
                            total += part;
                        }
                    for ( int k = 0; k < 3; ++k )
                        at( r.x + x, r.y + y )[k] = static_cast<uint8_t>( sum[k] / total );
                }
                alive();
            }
        }
        bool pcx( const Lod & lod, const char * name )
        {
            uint32_t size = 0;
            raw = lod.load( name, size );
            if ( !raw )
                return false;
            w = static_cast<int>( le( raw + 4 ) );
            h = static_cast<int>( le( raw + 8 ) );
            const uint32_t n = static_cast<uint32_t>( w * h );
            const bool deep = le( raw ) != n;
            px = raw + 12;
            pal = deep ? nullptr : px + n;
            if ( w > 0 && h > 0 && w <= 2048 && h <= 2048 && size >= 12 + ( deep ? n * 3 : n + 768 ) )
                return true;
            drop();
            return false;
        }
    };

    /* ---- HoMM2's archive: what little of it is needed here ---- */
    class Agg
    {
    public:
        uint8_t pal[768];

        /* Heroes I's is the same but for the list: 14 bytes an entry, and no offsets there: the files follow one another */
        bool open( const char * name, const bool first = false )
        {
            _entry = first ? 14 : 12;
            _file = fileOpen( name, false );
            uint8_t n[2];
            if ( !_file || !fileRead( _file, 0, n, 2 ) )
                return false;
            _count = le2( n );
            _dir = static_cast<uint8_t *>( bigAlloc( _count * ( _entry + 15 ) ) );
            if ( !_dir || fileSize( _file ) < _count * ( _entry + 15 ) || !fileRead( _file, 2, _dir, _count * _entry )
                 || !fileRead( _file, fileSize( _file ) - _count * 15, _dir + _count * _entry, _count * 15 ) )
                return false;
            uint32_t size;
            uint8_t * p = load( first ? "kb.pal" : "KB.PAL", size );
            const bool good = p && size >= 768;
            for ( int i = 0; good && i < 768; ++i )
                pal[i] = static_cast<uint8_t>( p[i] << 2 | p[i] >> 4 );
            bigFree( p );
            return good;
        }
        void close()
        {
            if ( _file )
                fileClose( _file );
            bigFree( _dir );
            _file = nullptr;
            _dir = nullptr;
        }
        uint8_t * load( const char * name, uint32_t & size ) const
        {
            uint32_t at = 2 + _count * _entry;
            for ( uint32_t i = 0; i < _count; ++i ) {
                const uint8_t * e = _dir + i * _entry;
                if ( !strncmp( reinterpret_cast<const char *>( _dir + _count * _entry + i * 15 ), name, 13 ) ) {
                    size = le( e + _entry - 4 );
                    uint8_t * p = size < 4u << 20 ? static_cast<uint8_t *>( bigAlloc( size ) ) : nullptr;
                    if ( p && fileRead( _file, _entry == 14 ? at : le( e + 4 ), p, size ) )
                        return p;
                    bigFree( p );
                    break;
                }
                at += le( e + _entry - 4 );
            }
            return nullptr;
        }
        /* Heroes I's: a head of 6 bytes, then the pixels */
        bool bitmap( const char * name, Picture & to ) const
        {
            uint32_t size = 0;
            to.raw = load( name, size );
            to.w = to.raw && size > 6 ? static_cast<int>( le2( to.raw + 2 ) ) : 0;
            to.h = to.w ? static_cast<int>( le2( to.raw + 4 ) ) : 0;
            to.px = to.raw + 6;
            to.pal = pal;
            if ( to.h && size >= 6 + static_cast<uint32_t>( to.w * to.h ) )
                return true;
            to.drop();
            return false;
        }
        /* the ICN's first sprite */
        bool picture( const char * name, Picture & to ) const
        {
            uint32_t size = 0;
            uint8_t * icn = load( name, size );
            const uint32_t w = icn && size > 19 ? le2( icn + 10 ) : 0, h = w ? le2( icn + 12 ) : 0;
            to.raw = w && h && w * h <= 1u << 20 ? static_cast<uint8_t *>( bigAlloc( w * h ) ) : nullptr;
            if ( to.raw ) {
                to.w = static_cast<int>( w );
                to.h = static_cast<int>( h );
                to.px = to.raw;
                to.pal = pal;
                memset( to.raw, 0, w * h );
                sprite( icn, size, 0, [&]( const uint32_t x, const uint32_t y, const uint8_t c ) { to.raw[y * w + x] = c; } );
            }
            bigFree( icn );
            return to.raw != nullptr;
        }
        /* pixel( x, y, colour ) for each one that is not a hole or a shadow */
        template <class F>
        static void sprite( const uint8_t * icn, const uint32_t size, const uint32_t index, F pixel )
        {
            const uint8_t * head = icn + 6 + index * 13;
            if ( size < 19 + index * 13 )
                return;
            const uint32_t w = le2( head + 4 ), h = le2( head + 6 );
            uint32_t p = 6 + le( head + 9 ), x = 0, y = 0;
            const auto one = [&]( const uint8_t c ) {
                if ( x < w )
                    pixel( x, y, c );
                ++x;
            };
            while ( y < h && p + 2 < size ) {
                const uint8_t c = icn[p++];
                if ( c == 0 ) {
                    x = 0;
                    ++y;
                }
                else if ( c < 0x80 ) {
                    for ( int i = 0; i < c && p < size; ++i )
                        one( icn[p++] );
                }
                else if ( c == 0x80 )
                    break;
                else if ( c < 0xC0 )
                    x += c - 0x80;
                else if ( c == 0xC0 ) {
                    uint32_t n = icn[p++] & 3;
                    if ( !n )
                        n = icn[p++];
                    x += n;
                }
                else {
                    const uint32_t n = c == 0xC1 ? icn[p++] : c - 0xC0;
                    const uint8_t v = icn[p++];
                    for ( uint32_t i = 0; i < n; ++i )
                        one( v );
                }
            }
        }

    private:
        File * _file = nullptr;
        uint8_t * _dir = nullptr;
        uint32_t _count = 0, _entry = 12;
    };

    constexpr int SKIN_YELLOW[3] = { 229, 215, 123 };

    /* ---- letters: HoMM3's font, or HoMM2's when that is all there is ---- */
    struct Font
    {
        uint8_t * raw = nullptr;
        uint32_t size = 0;
        const uint8_t * pal = nullptr; /* HoMM2's */

        int height() const
        {
            return !raw ? 0 : pal ? 14 : raw[5];
        }
        int width( const char * s ) const
        {
            int w = 0;
            for ( ; raw && *s; ++s )
                w += pal ? wide2( *s ) : wide3( *s );
            return w;
        }
        /* gold from light at the top to dark, or the colour given */
        void draw( const int x, const int y, const char * s, const bool gold ) const
        {
            const int h = std::max( height(), 1 );
            const auto ink = [&]( const int px, const int py, const int light ) {
                const int t = gold ? ( py - y ) * 256 / h : 0;
                put( px, py, ( gold ? 255 - t * 45 / 256 : 236 ) * light >> 8, ( gold ? 236 - t * 96 / 256 : 226 ) * light >> 8, ( gold ? 150 - t * 110 / 256 : 204 ) * light >> 8 );
            };
            write( x, y, s, ink );
        }
        void plain( const int x, const int y, const char * s, const bool yellow ) const /* as the game writes */
        {
            write( x, y, s, [&]( const int px, const int py, int ) {
                yellow ? put( px, py, SKIN_YELLOW[0], SKIN_YELLOW[1], SKIN_YELLOW[2] ) : put( px, py, 255, 255, 255 );
            } );
        }
        template <class F>
        void write( int x, const int y, const char * s, F ink ) const
        {
            const int h = std::max( height(), 1 );
            for ( ; raw && *s; ++s ) {
                const uint32_t c = static_cast<uint8_t>( *s );
                if ( pal ) {
                    const uint8_t * e = raw + 6 + ( c - 32 ) * 13;
                    if ( c > 32 && c < 32 + le2( raw ) )
                        Agg::sprite( raw, size, c - 32, [&]( const uint32_t u, const uint32_t v, const uint8_t k ) {
                            const int px = x + static_cast<int>( u ), py = y + static_cast<int16_t>( le2( e + 2 ) ) + static_cast<int>( v );
                            put( px + 1, py + 1, 0, 0, 0, 160 );
                            ink( px, py, std::max( { pal[k * 3], pal[k * 3 + 1], pal[k * 3 + 2] } ) );
                        } );
                    x += wide2( *s );
                    continue;
                }
                const uint8_t * m = raw + 32 + c * 12;
                const int w = static_cast<int>( le( m + 4 ) );
                const uint32_t from = 32 + 256 * 16 + le( raw + 32 + 256 * 12 + c * 4 );
                x += static_cast<int>( le( m ) );
                if ( from + w * h <= size )
                    for ( int v = 0; v < h; ++v )
                        for ( int u = 0; u < w; ++u ) {
                            const uint8_t k = raw[from + v * w + u];
                            if ( k == 255 )
                                ink( x + u, y + v, 256 );
                            else if ( k )
                                put( x + u, y + v, 0, 0, 0 );
                        }
                x += w + static_cast<int>( le( m + 8 ) );
            }
        }
        void middle( const int x, const int y, const char * s, const bool gold ) const
        {
            draw( x - width( s ) / 2, y, s, gold );
        }

    private:
        int wide2( const char ch ) const
        {
            const uint32_t c = static_cast<uint8_t>( ch );
            return c <= 32 || c >= 32 + le2( raw ) ? 6 : static_cast<int>( le2( raw + 6 + ( c - 32 ) * 13 + 4 ) ) + 1;
        }
        int wide3( const char ch ) const
        {
            const uint8_t * m = raw + 32 + static_cast<uint8_t>( ch ) * 12;
            return static_cast<int>( le( m ) + le( m + 4 ) + le( m + 8 ) );
        }
    };

    /* ---- the frames ---- */
    void dim( const Rect & r, int alpha );
    void frame( const Rect & r );  /* a moulding of gilded metal, EDGE wide: light comes from the upper left */
    void shadow( const Rect & r ); /* the one a thing throws on the wall */
    Rect inside( const Rect & r );
    void fill( const Rect & r, const Picture & p, int sx ); /* the piece of a picture that fills a panel, starting at sx */

    /* five pixels into four, both ways, w x h of them (fives), as the game's picture is made (scene.cpp): pixel( x, y, colour ) */
    template <class F>
    void shrink( uint8_t * to, const int stride, const int w, const int h, F pixel )
    {
        static const int8_t part[4][5] = { { 7, 2, -1, 0, 0 }, { 0, 5, 4, -1, 0 }, { 0, -1, 4, 5, 0 }, { 0, 0, -1, 2, 7 } };
        for ( int y = 0; y < h; y += 5, to += 4 * stride * 3 ) {
            for ( int x = 0; x < w; x += 5 ) {
                int half[5][4][3];
                for ( int v = 0; v < 5; ++v ) {
                    int row[5][3];
                    for ( int u = 0; u < 5; ++u )
                        pixel( x + u, y + v, row[u] );
                    for ( int u = 0; u < 4; ++u )
                        for ( int k = 0; k < 3; ++k ) {
                            half[v][u][k] = 0;
                            for ( int i = 0; i < 5; ++i )
                                half[v][u][k] += row[i][k] * part[u][i];
                        }
                }
                for ( int v = 0; v < 4; ++v )
                    for ( int u = 0; u < 4; ++u )
                        for ( int k = 0; k < 3; ++k ) {
                            int sum = 32;
                            for ( int i = 0; i < 5; ++i )
                                sum += half[i][u][k] * part[v][i];
                            to[( v * stride + x / 5 * 4 + u ) * 3 + k] = static_cast<uint8_t>( std::clamp( sum >> 6, 0, 255 ) );
                        }
            }
            alive();
        }
    }

    /* the palette's number for a colour at a place */
    inline uint8_t shown( const int x, const int y, int c[3] )
    {
        static const int8_t dither[4][4] = { { -7, 1, -5, 3 }, { 5, -3, 7, -1 }, { -4, 4, -6, 2 }, { 8, 0, 6, -2 } };
        const int d = dither[y & 3][x & 3] / 2;
        for ( int k = 0; k < 3; ++k )
            c[k] = std::max( 0, std::min( 255, c[k] + d ) );
        return paletteQuick( c[0], c[1], c[2] );
    }
    void finish( uint8_t * out ); /* the canvas into the picture */

    /* ---- letters and the windows' leather, from whichever game is there; loaded once ---- */
    struct Skin
    {
        Font big, small;
        Picture wall; /* a tile; raw is nullptr: plain brown */
        /* HoMM3's own window; nullptr: its files are not there, and it is painted */
        uint8_t * frame = nullptr; /* 8 pieces of 64x64, their palette, the buttons */
        uint8_t * button = nullptr;
        Font text;
    };
    constexpr int SKIN_BUTTON_W = 52, SKIN_BUTTON_H = 24;
    extern Skin skin;
    /* H3bitmap.lod or nullptr, HEROES2.AGG, H3sprite.lod for the windows; false: no letters */
    void skinDress(); /* the frame in the player's colour, see livery() */
    bool skinLoad( const Lod * heroes3, const char * heroes2, const Lod * sprites = nullptr );
    void windowDraw( const Rect & r );                                     /* the game's leather in its frame; sides of fours */
    void buttonDraw( int x, int y, bool no, int look );                    /* the tick or the cross: as it is, pressed, off, chosen */
    bool defFrame( const uint8_t * def, uint32_t size, uint32_t index, uint8_t * full, uint32_t w, uint32_t h );
    void tile( const Rect & r, const Picture & wall );
    void countSkin(); /* the colours of the windows that will open over a screen, before its paletteEnd() */
}
