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
    }

    bool framesRead( Bytes & b, uint32_t sequence, Object & o, Box & image, Box & shadow );

    bool layerRead( Bytes & b, Layer & to )
    {
        const uint32_t colours = b.u16(), version = b.u16();
        to.many = static_cast<int>( colours );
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
        o.triggers = b.take( edges ? bits( left ) + bits( right ) : bits( cells ) );
        if ( !edges )
            o.triggers = nullptr;
        if ( version >= 6 ) {
            o.walls = b.take( bits( left * 2 ) + bits( right * 2 ) );
            o.heights = b.take( ( o.rows + 1 ) * ( o.columns + 1 ) );
        }
        if ( version >= 2 && b.u16() == 0 )
            for ( int i = 0; i < 3; ++i ) {
                b.u16();
                word( b );
            }
        o.flat = version >= 4 ? static_cast<int>( b.u8() ) : cells > 1;
        if ( version >= 5 && b.u8() ) {
            o.flagged = true;
            o.flagX = b.i32();
            o.flagY = b.i32();
        }
        o.lies = b.u8() != 0;
        const uint32_t layering = version >= 1 ? b.u16() : 0;
        const uint32_t sequence = layering && b.u16() ? b.u16() : 0; /* that there is a version, and the version */
        Box image, shadow;
        if ( !framesRead( b, sequence, o, image, shadow ) )
            return false;
        if ( !o.lies ) {
            /* the oldest files count the shadow's columns, too */
            const Box all = layering < 2 ? image.with( shadow ) : image;
            const uint32_t deep = b.u32();
            o.depths = b.take( deep * 2 );
            o.deep = static_cast<int>( deep );
            o.first = ( all.x0 + o.dx ) >> 5;
        }
        return b.ok;
    }

    /* a figure's: one thing it does in one direction */
    bool sequenceRead( const uint8_t * const p, const uint32_t n, Object & o, const bool bare )
    {
        Bytes b( p, n );
        const uint32_t version = bare ? 1 : b.u16();
        o = {};
        Box image, shadow;
        return version <= 2 && framesRead( b, version ? b.u16() : 0, o, image, shadow );
    }

    bool framesRead( Bytes & b, const uint32_t sequence, Object & o, Box & image, Box & shadow )
    {
        if ( sequence >= 3 )
            b.take( 6 );
        o.layers = static_cast<int>( b.u16() );
        o.layer = b.p;
        image = shadow = {};
        for ( int i = 0; i < o.layers; ++i ) {
            Layer l;
            if ( !layerRead( b, l ) )
                return false;
            if ( l.name.starts( "frame " ) || l.name.is( "base_frame" ) )
                image = image.with( l.box );
            else if ( l.name.starts( "shadow " ) || l.name.is( "base_shadow" ) )
                shadow = shadow.with( l.box );
        }
        o.end = b.p;
        o.dx = b.i32();
        o.dy = b.i32();
        if ( sequence == 1 )
            word( b ); /* whose it is */
        return b.ok;
    }

    namespace
    {
        inline __attribute__( ( always_inline ) ) void copied( uint16_t * to, const uint16_t * from, int n )
        {
            if ( n > 0 && reinterpret_cast<uintptr_t>( from ) & 2 )
                *to++ = *from++, --n;
            for ( ; n >= 4; n -= 4, to += 4, from += 4 ) {
                const uint32_t a = reinterpret_cast<const uint32_t *>( from )[0], b = reinterpret_cast<const uint32_t *>( from )[1];
                __builtin_memcpy( to, &a, 4 );
                __builtin_memcpy( to + 2, &b, 4 );
            }
            while ( n-- > 0 )
                *to++ = *from++;
        }
        /* the half bytes from "at" on, in the fast memory: they begin with the byte of "at" */
        inline __attribute__( ( always_inline ) ) const uint8_t * through( uint32_t * const kept, const uint8_t * const alpha, const uint32_t at, const int n )
        {
            const uint32_t *from = reinterpret_cast<const uint32_t *>( alpha + ( at / 2 & ~3u ) ), *const end = reinterpret_cast<const uint32_t *>( alpha + ( ( ( at + n + 1 ) / 2 + 3 ) & ~3u ) );
            for ( uint32_t * to = kept; from < end; )
                *to++ = *from++;
            return reinterpret_cast<const uint8_t *>( kept ) + ( at / 2 & 3 );
        }
    }
    void H3_FAST( skinDraw )( const Canvas & c, const Box & clip, const Ref & r, const uint8_t * data, const bool direct, const int x, const int y, const int light )
    {
        const Box seen = r.box().moved( x, y ).cut( clip ).cut( c.box() );
        if ( seen.empty() || !data )
            return;
        const uint32_t colours = *reinterpret_cast<const uint32_t *>( data ), h = r.y1 - r.y0;
        const uint16_t * colour = reinterpret_cast<const uint16_t *>( data + 4 );
        const uint8_t * const rows = data + 4 + ( colours + 1 ) / 2 * 4;
        const uint8_t * const index = rows + h * 8;
        const uint32_t size = whole( rows + h * 8 - 4 ) + half( rows + h * 8 - 6 ) - half( rows + h * 8 - 8 );
        const uint8_t * const alpha = index + ( ( direct ? size * 2 : size ) + 3 ) / 4 * 4;
        uint32_t kept[SHOW_W / 8 + 3];
        uint16_t brighter[256];
        if ( light != 16 && !direct ) {
            for ( uint32_t i = 0; i < colours && i < 256; ++i )
                brighter[i] = lit( colour[i], light );
            colour = brighter;
        }
        for ( int j = seen.y0; j < seen.y1; ++j ) {
            const uint8_t * const row = rows + ( j - y - r.y0 ) * 8;
            const int left = r.x0 + x, from = left + static_cast<int>( half( row ) ), to = left + static_cast<int>( half( row + 2 ) );
            const int a = std::max( from, seen.x0 ), e = std::min( to, seen.x1 );
            if ( a >= e )
                continue;
            uint32_t at = whole( row + 4 ) + a - from;
            uint16_t *out = c.at( a, j ), *const end = out + e - a;
            if ( direct ) {
                const uint16_t * p = reinterpret_cast<const uint16_t *>( index ) + at;
                if ( light == 16 && r.kind != 4 ) {
                    copied( out, p, end - out );
                    continue;
                }
                if ( light == 16 ) { /* first how much of each is seen, then the colours: from the slow memory one after another is read twice as fast */
                    const uint8_t * how = through( kept, alpha, at, end - out );
                    uint32_t k = at & 1;
                    while ( out < end ) {
                        const uint32_t two = how[k / 2];
                        if ( !( k & 1 ) && ( two == 0xFF || !two ) ) { /* as far as it goes on so */
                            const uint32_t most = static_cast<uint32_t>( end - out ), same = two * 0x01010101u;
                            uint32_t n = 2;
                            while ( n < most ) {
                                uint32_t four;
                                __builtin_memcpy( &four, how + ( k + n ) / 2, 4 );
                                if ( n + 8 <= most && four == same )
                                    n += 8;
                                else if ( how[( k + n ) / 2] == two )
                                    n += 2;
                                else
                                    break;
                            }
                            n = n < most ? n : most;
                            if ( two )
                                copied( out, p, static_cast<int>( n ) );
                            out += n, p += n, k += n;
                            continue;
                        }
                        const uint32_t v = two >> ( k % 2 * 4 ) & 15;
                        if ( v )
                            *out = v == 15 ? *p : mix( *out, *p, v );
                        ++out, ++p, ++k;
                    }
                    continue;
                }
                for ( ; out < end; ++out, ++p, ++at ) {
                    const uint32_t v = r.kind == 4 ? alpha[at / 2] >> ( at % 2 * 4 ) & 15 : 15;
                    if ( v ) {
                        const uint16_t is = light == 16 ? *p : lit( *p, light );
                        *out = v == 15 ? is : mix( *out, is, v );
                    }
                }
                continue;
            }
            const uint8_t * p = index + at;
            if ( r.kind == 0 )
                while ( out < end )
                    *out++ = colour[*p++];
            else if ( r.kind == 1 )
                for ( ; out < end; ++out, ++p ) {
                    if ( *p )
                        *out = colour[*p];
                }
            else
                for ( ; out < end; ++out, ++p, ++at ) {
                    const uint32_t v = alpha[at / 2] >> ( at % 2 * 4 ) & 15;
                    if ( v == 15 )
                        *out = colour[*p];
                    else if ( v )
                        *out = mix( *out, colour[*p], v );
                }
        }
    }

    bool skinSeen( const Ref & r, const uint8_t * const data, const bool direct, const int x, const int y )
    {
        if ( !data || x < r.x0 || x >= r.x1 || y < r.y0 || y >= r.y1 )
            return false;
        /* drawn twice on one pixel, on black and on white: what is there does not let through what is under */
        uint16_t px[2] = { 0, 0xFFFF };
        for ( uint16_t & p : px )
            skinDraw( { &p, x, y, 1, 1 }, { x, y, x + 1, y + 1 }, r, data, direct, 0, 0 );
        return ( px[1] >> 11 ) - ( px[0] >> 11 ) < 16;
    }

    template <typename F> static void recolour( Part & p, const F & grey )
    {
        if ( !p.data || p.ref.y0 >= p.ref.y1 )
            return;
        const uint32_t colours = whole( p.data ), h = p.ref.y1 - p.ref.y0;
        uint16_t * const colour = reinterpret_cast<uint16_t *>( p.data + 4 );
        for ( uint32_t i = 0; i < colours; ++i )
            grey( colour[i] );
        if ( colours )
            return;
        const uint8_t * const last = p.data + 4 + h * 8 - 8; /* a picture of another size has its colours itself */
        const uint32_t size = whole( last + 4 ) + half( last + 2 ) - half( last );
        for ( uint32_t i = 0; i < size; ++i )
            grey( reinterpret_cast<uint16_t *>( p.data + 4 + h * 8 )[i] );
    }
    void partGrey( Part & p )
    {
        recolour( p, []( uint16_t & c ) {
            const uint32_t light = ( ( c >> 11 ) * 2u * 5 + ( c >> 5 & 63 ) * 9u + ( c & 31 ) * 2u * 2 ) / 16; /* of 63 */
            c = static_cast<uint16_t>( light >> 1 << 11 | light << 5 | light >> 1 );
        } );
    }
    void partFade( Part & p, const uint16_t to )
    {
        recolour( p, [to]( uint16_t & c ) {
            const auto mix = [&c, to]( const int at, const int most ) { return ( ( c >> at & most ) + 3 * ( to >> at & most ) ) / 4 << at; };
            c = static_cast<uint16_t>( mix( 11, 31 ) | mix( 5, 63 ) | mix( 0, 31 ) );
        } );
    }

    /* ---- letters ---- */
    bool Font::open( const Store & s, const char * const name )
    {
        close();
        uint32_t size = 0;
        _data = s.load( name, size );
        if ( !_data )
            return false;
        Bytes b( _data, size );
        const uint32_t version = b.u16();
        _levels = version > 0 && version < 0x100;
        if ( version >= 0x100 ) {
            _first = static_cast<int>( version & 255 );
            _height = static_cast<int>( version >> 8 );
        }
        else {
            _first = static_cast<int>( b.u8() );
            _height = static_cast<int>( b.u8() );
        }
        b.take( 2 );
        _count = static_cast<int>( b.u8() );
        _letter = static_cast<uint16_t *>( bigAlloc( _count * 4 + 4 ) );
        uint32_t * const at = reinterpret_cast<uint32_t *>( _letter );
        for ( int i = 0; i < _count && at; ++i ) {
            at[i] = static_cast<uint32_t>( b.p - _data );
            const uint32_t w = b.u32(), h = b.u32();
            b.take( 8 );
            b.take( w < 256 && h < 256 ? w * h : 1u << 30 );
        }
        if ( !b.ok || !at ) {
            lastError = "a font is broken, or no memory for it";
            close();
            return false;
        }
        return true;
    }
    void Font::close()
    {
        bigFree( _data );
        bigFree( _letter );
        *this = {};
    }
    bool Font::shape( const char ch, Shape & to ) const
    {
        const int i = static_cast<uint8_t>( ch ) - _first;
        if ( i < 0 || i >= _count )
            return false;
        const uint8_t * const p = _data + reinterpret_cast<const uint32_t *>( _letter )[i];
        to = { static_cast<int>( whole( p ) ), static_cast<int>( whole( p + 4 ) ), static_cast<int>( whole( p + 8 ) ), static_cast<int>( whole( p + 12 ) ), p + 16 };
        return true;
    }
    int Font::width( const char * s ) const
    {
        int w = 0;
        Shape l;
        for ( bool first = true; *s; ++s )
            if ( shape( *s, l ) ) {
                w += ( first ? 0 : l.before ) + l.w + l.behind;
                first = false;
            }
        return w;
    }
    void Font::draw( const Canvas & c, int x, const int y, const char * s, const uint16_t colour, const uint16_t shade ) const
    {
        Shape l;
        for ( bool first = true; *s; ++s ) {
            if ( !shape( *s, l ) )
                continue;
            x += first ? 0 : l.before;
            first = false;
            for ( int j = std::max( y, c.y ); j < std::min( y + l.h, c.y + c.h ); ++j )
                for ( int i = std::max( x, c.x ); i < std::min( x + l.w, c.x + c.w ); ++i ) {
                    int p = l.p[( j - y ) * l.w + i - x];
                    if ( !_levels )
                        p = p == 1 ? 0x0F : p == 2 ? 0xF0 : p;
                    uint16_t & out = *c.at( i, j );
                    if ( p & 15 )
                        out = mix( out, shade, p & 15 );
                    if ( p >> 4 )
                        out = mix( out, colour, p >> 4 );
                }
            x += l.w + l.behind;
        }
    }
}
