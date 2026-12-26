/*
 * pico-heroes - see h4.h: layers and the objects made of them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdlib>

namespace h4
{
    namespace
    {
        uint32_t half( const uint8_t * const p )
        {
            return p[0] | p[1] << 8;
        }
        uint32_t whole( const uint8_t * const p )
        {
            return half( p ) | half( p + 2 ) << 16;
        }
        uint32_t bits( const uint32_t n )
        {
            return ( n + 7 ) / 8;
        }

        /* "frame 1 2", "shadow 3": 0 for a picture, 1 for a shadow, -1 for what is not drawn; number -1: under every frame */
        int part( const Word & w, const int number )
        {
            if ( number < 0 )
                return w.is( "base_frame" ) ? 0 : w.is( "base_shadow" ) ? 1 : -1;
            const int is = w.starts( "frame " ) ? 0 : w.starts( "shadow " ) ? 1 : -1;
            for ( uint32_t i = is ? 7 : 6; is >= 0 && i < w.n; ++i ) {
                int n = 0;
                for ( ; i < w.n && w.s[i] >= '0' && w.s[i] <= '9'; ++i )
                    n = n * 10 + w.s[i] - '0';
                if ( n == number )
                    return is;
            }
            return -1;
        }
        int highest( const Word & w )
        {
            int most = 0, n = 0;
            for ( uint32_t i = 0; i < w.n; ++i ) {
                n = w.s[i] >= '0' && w.s[i] <= '9' ? n * 10 + w.s[i] - '0' : 0;
                most = std::max( most, n );
            }
            return w.starts( "frame " ) || w.starts( "shadow " ) ? most : 0;
        }
        void around( Box & a, const Box & b )
        {
            if ( b.empty() )
                return;
            a = a.empty() ? b : Box{ std::min( a.x0, b.x0 ), std::min( a.y0, b.y0 ), std::max( a.x1, b.x1 ), std::max( a.y1, b.y1 ) };
        }
    }

    bool layerRead( Bytes & b, Layer & to )
    {
        const uint32_t colours = b.u16(), version = b.u16();
        to.colours = b.take( colours * 3 );
        to.name = word( b );
        to.depth = static_cast<int>( b.u8() );
        to.box.x0 = b.i32();
        to.box.y0 = b.i32();
        to.box.x1 = b.i32();
        to.box.y1 = b.i32();
        to.rows = to.index = to.alpha = nullptr;
        const int h = to.box.y1 - to.box.y0;
        if ( !b.ok || h <= 0 )
            return b.ok;
        if ( h > 8192 || to.box.x1 - to.box.x0 > 8192 || !( to.rows = b.take( h * 8 ) ) )
            return b.ok = false;
        const uint8_t * const last = to.rows + ( h - 1 ) * 8;
        const uint32_t size = whole( last + 4 ) + half( last + 2 ) - half( last );
        to.index = b.take( size );
        if ( to.depth >= 4 ) {
            to.alpha = b.take( ( size + 1 ) / 2 );
            if ( version )
                b.take( ( size + 131 ) / 128 );
        }
        return b.ok;
    }

    void layerDraw( const Canvas & c, const Box & clip, const Layer & l, const int x, const int y )
    {
        const Box seen = l.box.moved( x, y ).cut( clip ).cut( { 0, 0, c.w, c.h } );
        if ( seen.empty() || !l.rows || ( l.depth != 0 && l.depth != 1 && l.depth != 4 ) )
            return;
        uint16_t colour[256];
        const int colours = static_cast<int>( std::min<uint32_t>( 256, static_cast<uint32_t>( reinterpret_cast<const uint8_t *>( l.name.s ) - 2 - l.colours ) / 3 ) );
        for ( int i = 0; i < 256; ++i ) {
            const uint8_t * const p = l.colours + i * 3;
            colour[i] = i < colours ? static_cast<uint16_t>( ( p[2] >> 3 ) << 11 | ( p[1] >> 2 ) << 5 | p[0] >> 3 ) : 0;
        }
        const int left = l.box.x0 + x;
        for ( int j = seen.y0; j < seen.y1; ++j ) {
            const uint8_t * const row = l.rows + ( j - y - l.box.y0 ) * 8;
            const int from = left + static_cast<int>( half( row ) ), to = left + static_cast<int>( half( row + 2 ) );
            const int a = std::max( from, seen.x0 ), e = std::min( to, seen.x1 );
            uint32_t at = whole( row + 4 ) + a - from;
            uint16_t * out = c.px + j * c.w + a;
            if ( l.depth == 0 )
                for ( int i = a; i < e; ++i )
                    *out++ = colour[l.index[at++]];
            else if ( l.depth == 1 )
                for ( int i = a; i < e; ++i, ++out, ++at ) {
                    if ( l.index[at] )
                        *out = colour[l.index[at]];
                }
            else
                for ( int i = a; i < e; ++i, ++out, ++at ) {
                    const uint32_t v = l.alpha[at / 2] >> ( at % 2 * 4 ) & 15;
                    if ( v == 15 )
                        *out = colour[l.index[at]];
                    else if ( v )
                        *out = mix( *out, colour[l.index[at]], v );
                }
        }
    }

    bool Object::flatCell( const int row, const int column ) const
    {
        const int bit = column * rows + row;
        return flat == 2 || ( flat == 1 && blocked[bit / 8] >> ( bit % 8 ) & 1 );
    }

    bool objectRead( const uint8_t * const p, const uint32_t n, Object & o )
    {
        Bytes b( p, n );
        const uint32_t version = b.u16();
        o = {};
        o.fps = static_cast<int>( b.u8() );
        const bool edges = version >= 3 && b.u16();
        o.rows = static_cast<int>( b.u16() );
        o.columns = static_cast<int>( b.u16() );
        const uint32_t cells = o.rows * o.columns, left = o.rows * ( o.columns + 1 ), right = o.columns * ( o.rows + 1 );
        if ( version > 6 || o.rows > 64 || o.columns > 64 )
            return false;
        o.blocked = b.take( bits( cells ) );
        b.take( edges ? bits( left ) + bits( right ) : bits( cells ) );
        if ( version >= 6 )
            b.take( bits( left * 2 ) + bits( right * 2 ) + ( o.rows + 1 ) * ( o.columns + 1 ) );
        if ( version >= 2 && b.u16() == 0 )
            for ( int i = 0; i < 3; ++i ) {
                b.u16();
                word( b );
            }
        o.flat = version >= 4 ? static_cast<int>( b.u8() ) : cells > 1;
        if ( version >= 5 && b.u8() )
            b.take( 8 );
        o.lies = b.u8() != 0;
        const uint32_t layering = version >= 1 ? b.u16() : 0;
        const uint32_t sequence = layering && b.u16() ? b.u16() : 0; /* that there is a version, and the version */
        if ( sequence >= 3 )
            b.take( 6 );
        o.layers = static_cast<int>( b.u16() );
        o.layer = b.p;
        for ( int i = 0; i < o.layers; ++i ) {
            Layer l;
            if ( !layerRead( b, l ) )
                return false;
            o.frames = std::max( o.frames, highest( l.name ) );
            if ( l.name.starts( "frame " ) || l.name.is( "base_frame" ) )
                around( o.image, l.box );
            else if ( l.name.starts( "shadow " ) || l.name.is( "base_shadow" ) )
                around( o.shadow, l.box );
        }
        o.end = b.p;
        o.dx = b.i32();
        o.dy = b.i32();
        if ( sequence == 1 )
            word( b ); /* whose it is */
        o.image = o.image.moved( o.dx, o.dy );
        o.shadow = o.shadow.moved( o.dx, o.dy );
        if ( !o.lies ) {
            /* the oldest files count the shadow's columns, too */
            Box all = o.image;
            if ( layering < 2 )
                around( all, o.shadow );
            const uint32_t deep = b.u32();
            o.depths = b.take( deep * 2 );
            o.columnsDeep = static_cast<int>( deep );
            o.first = all.x0 >> 5;
        }
        return b.ok;
    }

    void objectDraw( const Canvas & c, const Box & clip, const Object & o, const bool shadow, const int frame, const int x, const int y )
    {
        for ( const int number : { -1, frame + 1 } ) {
            Bytes b( o.layer, static_cast<uint32_t>( o.end - o.layer ) );
            for ( int i = 0; i < o.layers; ++i ) {
                Layer l;
                if ( !layerRead( b, l ) )
                    return;
                if ( part( l.name, number ) == ( shadow ? 1 : 0 ) )
                    layerDraw( c, clip, l, x + o.dx, y + o.dy );
            }
        }
    }
}
