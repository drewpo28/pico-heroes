/* pico-heroes3 - see paint.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "paint.h"

namespace h3::paint
{
    Canvas canvas;
    Skin skin;

    namespace
    {
        uint8_t pal2[768] H3_COLD; /* HoMM2's colours outlive its archive */
    }

    /* a frame of an unpacked DEF into full[]: a colour's number a pixel, 0 a hole */
    bool defFrame( const uint8_t * def, const uint32_t size, const uint32_t index, uint8_t * full, const uint32_t w, const uint32_t h )
    {
        memset( full, 0, w * h );
        const uint32_t count = le( def + 788 ), offsets = 800 + count * 13;
        if ( index >= count || offsets + count * 4 > size )
            return false;
        const uint32_t at = le( def + offsets + index * 4 );
        if ( at + 32 > size || le( def + at + 4 ) != 1 )
            return false;
        const uint32_t fw = le( def + at + 16 ), fh = le( def + at + 20 ), fx = le( def + at + 24 ), fy = le( def + at + 28 ), rows = at + 32;
        if ( fw > w || fh > h || fx > w - fw || fy > h - fh || rows + fh * 4 > size )
            return false;
        for ( uint32_t y = 0; y < fh; ++y ) {
            uint32_t p = rows + le( def + rows + y * 4 );
            uint8_t * to = full + ( fy + y ) * w + fx;
            for ( uint32_t x = 0; x < fw; ) {
                if ( p + 2 > size )
                    return false;
                const uint8_t code = def[p];
                const uint32_t n = def[p + 1] + 1u;
                p += 2;
                if ( x + n > fw || ( code == 255 && p + n > size ) )
                    return false;
                if ( code == 255 ) {
                    memcpy( to + x, def + p, n );
                    p += n;
                }
                else
                    memset( to + x, code, n );
                x += n;
            }
        }
        return true;
    }

    namespace
    {
        constexpr uint32_t SIDE = 64, FRAMES = 8, TICKS = 4; /* the frame's pieces, a button's looks */
        constexpr const char * TICK[2] = { "iokay.def", "icancel.def" };

        void drop()
        {
            for ( Font * const i : { &skin.big, &skin.small, &skin.text } ) {
                bigFree( i->raw );
                *i = {};
            }
            skin.wall.drop();
            bigFree( skin.frame );
            skin.frame = nullptr;
        }

        /* the frame's pieces as they are, the buttons already as small as the picture is */
        bool loadFrame( const Lod & sprites )
        {
            constexpr uint32_t PIECES = SIDE * SIDE * FRAMES, BUTTON = SKIN_BUTTON_W * SKIN_BUTTON_H * 3, W5 = SKIN_BUTTON_W / 4 * 5, H5 = SKIN_BUTTON_H / 4 * 5;
            skin.frame = static_cast<uint8_t *>( bigAlloc( PIECES + 768 + 2 * TICKS * BUTTON + 768 ) );
            uint8_t * const full = static_cast<uint8_t *>( bigAlloc( 64 * 30 ) );
            uint32_t size = 0;
            uint8_t * def = sprites.load( "dialgbox.def", size );
            bool good = skin.frame && full && def && size > 800;
            for ( uint32_t i = 0; good && i < FRAMES; ++i )
                good = defFrame( def, size, i, skin.frame + i * SIDE * SIDE, SIDE, SIDE );
            if ( good )
                memcpy( skin.frame + PIECES + 768 + 2 * TICKS * BUTTON, def + 16, 768 );
            bigFree( def );
            skin.button = skin.frame + PIECES + 768;
            for ( uint32_t b = 0; good && b < 2; ++b ) {
                def = sprites.load( TICK[b], size );
                good = def && size > 800;
                for ( uint32_t i = 0; good && i < TICKS; ++i )
                    if ( ( good = defFrame( def, size, i, full, 64, 30 ) ) )
                        shrink( skin.button + ( b * TICKS + i ) * BUTTON, SKIN_BUTTON_W, W5, H5, [&]( const int x, const int y, int c[3] ) {
                            const uint8_t * const from = def + 16 + full[y * 64 + std::min( x, 63 )] * 3;
                            for ( int k = 0; k < 3; ++k )
                                c[k] = from[k];
                        } );
                bigFree( def );
            }
            bigFree( full );
            if ( good )
                skinDress();
            return good;
        }
    }

    void skinDress()
    {
        if ( !skin.frame )
            return;
        uint8_t * const pal = skin.frame + SIDE * SIDE * FRAMES;
        memcpy( pal, pal + 768 + 2 * TICKS * SKIN_BUTTON_W * SKIN_BUTTON_H * 3, 768 );
        livery( pal );
    }

    bool skinLoad( const Lod * heroes3, const char * heroes2, const Lod * sprites )
    {
        if ( skin.small.raw && ( skin.frame || !heroes3 || !sprites ) )
            return true;
        drop();
        if ( heroes3 ) {
            skin.big.raw = heroes3->load( "bigfont.fnt", skin.big.size );
            skin.small.raw = heroes3->load( "medfont.fnt", skin.small.size );
            if ( skin.big.raw && skin.small.raw ) {
                if ( skin.wall.pcx( *heroes3, "diboxbck.pcx" ) && sprites
                     && !( ( skin.text.raw = heroes3->load( "smalfont.fnt", skin.text.size ) ) && loadFrame( *sprites ) ) ) {
                    bigFree( skin.frame );
                    skin.frame = nullptr; /* the windows are painted */
                }
                return true;
            }
            drop();
        }
        Agg agg;
        if ( agg.open( heroes2 ) ) {
            memcpy( pal2, agg.pal, sizeof pal2 );
            for ( Font * const i : { &skin.big, &skin.small } ) {
                i->raw = agg.load( "FONT.ICN", i->size );
                i->pal = pal2;
            }
            if ( agg.picture( "STONEBAK.ICN", skin.wall ) )
                skin.wall.pal = pal2;
        }
        agg.close();
        return skin.big.raw && skin.small.raw;
    }

    void windowDraw( const Rect & r )
    {
        const int w = r.w / 4 * 5, h = r.h / 4 * 5, right = w - static_cast<int>( SIDE ), low = h - static_cast<int>( SIDE );
        const uint8_t * const pal = skin.frame + SIDE * SIDE * FRAMES;
        const auto part = [&]( const int i, const int x, const int y ) { return skin.frame[( i * SIDE + y ) * SIDE + x]; };
        shrink( at( r.x - canvas.x, r.y - canvas.y ), canvas.w, w, h, [&]( const int x, const int y, int c[3] ) {
            const bool l = x < static_cast<int>( SIDE ), t = y < static_cast<int>( SIDE ), e = x >= right, d = y >= low;
            uint8_t k = 0;
            if ( ( l || e ) && ( t || d ) )
                k = part( ( t ? 0 : 2 ) + !l, l ? x : x - right, t ? y : y - low );
            else if ( l || e )
                k = part( l ? 4 : 5, l ? x : x - right, y % SIDE );
            else if ( t || d )
                k = part( t ? 6 : 7, x % SIDE, t ? y : y - low );
            if ( k ) {
                for ( int i = 0; i < 3; ++i )
                    c[i] = pal[k * 3 + i];
                return;
            }
            uint32_t sum[3] = {};
            skin.wall.get( x % skin.wall.w, y % skin.wall.h, sum, 1 );
            for ( int i = 0; i < 3; ++i )
                c[i] = static_cast<int>( sum[i] );
        } );
    }

    void buttonDraw( const int x, const int y, const bool no, const int look )
    {
        const uint8_t * p = skin.button + ( no * TICKS + look ) * SKIN_BUTTON_W * SKIN_BUTTON_H * 3;
        for ( int v = 0; v < SKIN_BUTTON_H; ++v )
            for ( int u = 0; u < SKIN_BUTTON_W; ++u, p += 3 )
                put( x + u, y + v, p[0], p[1], p[2] );
    }

    void tile( const Rect & r, const Picture & wall )
    {
        for ( int y = r.y; y < r.y + r.h; ++y ) {
            for ( int x = r.x; x < r.x + r.w; ++x ) {
                uint32_t c[3] = { 74, 46, 26 };
                if ( wall.raw ) {
                    c[0] = c[1] = c[2] = 0;
                    wall.get( x % wall.w, y % wall.h, c, 1 );
                }
                put( x, y, static_cast<int>( c[0] ), static_cast<int>( c[1] ), static_cast<int>( c[2] ) );
            }
            if ( !( y & 15 ) )
                alive();
        }
    }

    void countSkin()
    {
    for ( int y = 0; y < 128; ++y )
        for ( int x = 0; x < 128; ++x ) {
            uint32_t c[3] = { 74, 46, 26 };
            if ( skin.wall.raw ) {
                c[0] = c[1] = c[2] = 0;
                skin.wall.get( x % skin.wall.w, y % skin.wall.h, c, 1 );
            }
            const uint32_t dark = skin.frame ? 256 : 216;
            paletteCount( c[0] * dark / 256, c[1] * dark / 256, c[2] * dark / 256, 2 );
        }
    if ( skin.frame ) {
        const uint8_t * const pal = skin.frame + SIDE * SIDE * FRAMES;
        for ( uint32_t i = 0; i < SIDE * SIDE * FRAMES; i += 3 )
            if ( const uint8_t * const c = pal + skin.frame[i] * 3; skin.frame[i] )
                paletteCount( c[0], c[1], c[2], 3 );
        for ( uint32_t i = 0; i < 2 * TICKS * SKIN_BUTTON_W * SKIN_BUTTON_H; i += 4 )
            paletteCount( skin.button[i * 3], skin.button[i * 3 + 1], skin.button[i * 3 + 2], 2 );
        paletteCount( SKIN_YELLOW[0], SKIN_YELLOW[1], SKIN_YELLOW[2], 2000 );
        return;
    }
    for ( int v = 16; v < 256; v += 16 )
        paletteCount( v * 250 >> 8, v * 200 >> 8, v * 96 >> 8, 300 );
    }

    void dim( const Rect & r, const int alpha )
    {
        for ( int y = r.y; y < r.y + r.h; ++y )
            for ( int x = r.x; x < r.x + r.w; ++x )
                put( x, y, 0, 0, 0, alpha );
    }

    void frame( const Rect & r )
    {
        static const uint8_t tone[EDGE] = { 24, 120, 235, 190, 130, 90, 20 };
        for ( int i = 0; i < EDGE; ++i ) {
            const int x0 = r.x + i, y0 = r.y + i, x1 = r.x + r.w - 1 - i, y1 = r.y + r.h - 1 - i;
            const auto dot = [&]( const int x, const int y, const bool lit ) {
                const int t = lit ? tone[i] : tone[EDGE - 1 - i] * 3 / 4;
                const int grain = ( ( x * 7 + y * 13 ) ^ ( x * y >> 4 ) ) & 15;
                const int v = std::max( 0, t - grain );
                put( x, y, v * 250 >> 8, v * 200 >> 8, v * 96 >> 8 );
            };
            for ( int x = x0; x <= x1; ++x ) {
                dot( x, y0, true );
                dot( x, y1, false );
            }
            for ( int y = y0; y <= y1; ++y ) {
                dot( x0, y, true );
                dot( x1, y, false );
            }
        }
    }

    void shadow( const Rect & r )
    {
        for ( int i = 1; i <= 6; ++i )
            dim( { static_cast<int16_t>( r.x + i ), static_cast<int16_t>( r.y + i ), r.w, r.h }, 44 );
    }

    Rect inside( const Rect & r )
    {
        return { static_cast<int16_t>( r.x + EDGE ), static_cast<int16_t>( r.y + EDGE ), static_cast<int16_t>( r.w - 2 * EDGE ),
                 static_cast<int16_t>( r.h - 2 * EDGE ) };
    }

    void fill( const Rect & r, const Picture & p, const int sx )
    {
        const int sw = std::min( p.w, p.h * r.w / r.h );
        p.draw( r, std::min( sx, p.w - sw ), 0, sw, p.h );
    }

    void finish( uint8_t * out )
    {
        const uint8_t * p = canvas.px;
        for ( int y = canvas.y; y < canvas.y + canvas.h; ++y ) {
            for ( int x = canvas.x; x < canvas.x + canvas.w; ++x, p += 3 ) {
                int c[3] = { p[0], p[1], p[2] };
                out[y * W + x] = shown( x, y, c );
            }
            if ( !( y & 15 ) )
                alive();
        }
    }
}
