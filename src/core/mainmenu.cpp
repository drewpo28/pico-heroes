/*
 * pico-heroes3 - see mainmenu.h. The picture is kept in 24 bits, a button's three looks beside it,
 * both scaled once; a button that changes is put together anew.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "mainmenu.h"

#include "paint.h"

namespace h3
{
    using namespace paint;

    namespace
    {
        enum State
        {
            PLAIN,
            DOWN,
            LIT,
            STATES
        };
        struct Button
        {
            const char * def;
            int16_t x, y;       /* of 800x600 */
            Rect r;             /* of 640x480 */
            uint8_t * px;       /* STATES pictures, RGB and how much of the pixel is there */
        } button[MENU_ITEMS] = { { "mmenung.def", 540, 10, {}, nullptr },
                                 { "mmenulg.def", 532, 132, {}, nullptr },
                                 { "mmenuhs.def", 524, 251, {}, nullptr },
                                 { "mmenucr.def", 557, 359, {}, nullptr },
                                 { "mmenuqt.def", 586, 468, {}, nullptr } };
        Canvas page;
        int state[MENU_ITEMS]; /* what is shown */
        bool whole;

        /* a frame of an unpacked DEF into full[]: a colour's number a pixel, 0 a hole */
        bool unpack( const uint8_t * def, const uint32_t size, const uint32_t index, uint8_t * full, const uint32_t w, const uint32_t h )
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

        bool loadButton( Button & b, const Lod & lod )
        {
            uint32_t size = 0;
            uint8_t * def = lod.load( b.def, size );
            const uint32_t w = def && size > 800 ? le( def + 4 ) : 0, h = w ? le( def + 8 ) : 0;
            bool good = w && h && w <= 400 && h <= 300 && le( def + 12 ) && le( def + 788 ) <= 64;
            uint8_t * full = good ? static_cast<uint8_t *>( bigAlloc( w * h ) ) : nullptr;
            b.r.x = static_cast<int16_t>( b.x * 4 / 5 );
            b.r.y = static_cast<int16_t>( b.y * 4 / 5 );
            b.r.w = static_cast<int16_t>( ( b.x + static_cast<int>( w ) ) * 4 / 5 + 1 - b.r.x );
            b.r.h = static_cast<int16_t>( ( b.y + static_cast<int>( h ) ) * 4 / 5 + 1 - b.r.y );
            b.px = full ? static_cast<uint8_t *>( bigAlloc( b.r.w * b.r.h * 4 * STATES ) ) : nullptr;
            good = good && b.px;
            uint8_t * to = b.px;
            for ( uint32_t s = 0; good && s < STATES; ++s ) {
                good = unpack( def, size, s, full, w, h );
                const uint8_t * const pal = def + 16;
                for ( int v = 0; good && v < b.r.h; ++v )
                    for ( int u = 0; u < b.r.w; ++u, to += 4 ) {
                        /* a pixel of 640x480 is 5x5 quarters of a pixel of 800x600 */
                        const int x0 = ( b.r.x + u ) * 5 - b.x * 4, y0 = ( b.r.y + v ) * 5 - b.y * 4;
                        uint32_t sum[3] = {}, solid = 0, there = 0;
                        for ( int y = y0; y < y0 + 5; ++y )
                            for ( int x = x0; x < x0 + 5; ++x ) {
                                if ( x < 0 || y < 0 || x / 4 >= static_cast<int>( w ) || y / 4 >= static_cast<int>( h ) )
                                    continue;
                                const uint8_t c = full[y / 4 * w + x / 4];
                                if ( !c )
                                    continue;
                                if ( c < 8 ) { /* the format's shadows: light at the rim, else dark */
                                    there += c == 1 || c == 2 || c == 3 || c == 6 ? 64 : 128;
                                    continue;
                                }
                                for ( int k = 0; k < 3; ++k )
                                    sum[k] += pal[c * 3 + k];
                                ++solid;
                            }
                        there += solid * 255;
                        /* premultiplied: the shadow is black */
                        for ( int k = 0; k < 3; ++k )
                            to[k] = static_cast<uint8_t>( sum[k] / 25 );
                        to[3] = static_cast<uint8_t>( there / 25 );
                    }
                alive();
            }
            bigFree( full );
            bigFree( def );
            return good;
        }

        inline void over( const uint8_t * p, int c[3] )
        {
            for ( int k = 0; k < 3; ++k )
                c[k] = std::min( 255, p[k] + ( c[k] * ( 255 - p[3] ) + 127 ) / 255 );
        }

        inline const uint8_t * pixel( const Button & b, const int s, const int x, const int y )
        {
            return b.px + ( ( b.r.h * s + y - b.r.y ) * b.r.w + x - b.r.x ) * 4;
        }

        /* each( x, y, colour ) of a button in a state */
        template <class F>
        void compose( const int i, const int s, F each )
        {
            const Rect & r = button[i].r;
            for ( int y = r.y; y < std::min( r.y + r.h, H ); ++y )
                for ( int x = r.x; x < std::min( r.x + r.w, W ); ++x ) {
                    const uint8_t * p = at( x, y );
                    int c[3] = { p[0], p[1], p[2] };
                    for ( int k = std::max( i - 1, 0 ); k <= std::min<int>( i + 1, MENU_ITEMS - 1 ); ++k ) { /* the neighbours' edges reach into it */
                        const Rect & o = button[k].r;
                        if ( x >= o.x && y >= o.y && x < o.x + o.w && y < o.y + o.h )
                            over( pixel( button[k], k == i ? s : state[k], x, y ), c );
                    }
                    each( x, y, c );
                }
        }
    }

    bool menuLoad( const Lod & sprites, const Lod & pictures )
    {
        menuDrop();
        page = { static_cast<uint8_t *>( bigAlloc( W * H * 3 ) ), 0, 0, W, H };
        canvas = page;
        if ( !page.px || !paletteBegin() ) {
            menuDrop();
            lastError = "no memory for the main menu";
            return false;
        }
        Picture art;
        bool good = art.pcx( pictures, "gamselbk.pcx" );
        if ( good )
            art.draw( { 0, 0, W, H }, 0, 0, art.w, art.h );
        art.drop();
        for ( Button & b : button )
            good = good && loadButton( b, sprites );
        if ( !good ) {
            paletteEnd( false );
            menuDrop();
            lastError = "the main menu's pictures cannot be read";
            return false;
        }
        for ( int i = 0; i < W * H; ++i )
            paletteCount( page.px[i * 3], page.px[i * 3 + 1], page.px[i * 3 + 2], 1 );
        for ( int & s : state )
            s = PLAIN;
        for ( int i = 0; i < MENU_ITEMS; ++i )
            for ( int s = 0; s < STATES; ++s )
                compose( i, s, []( int, int, const int c[3] ) { paletteCount( c[0], c[1], c[2], 1 ); } );
        /* the windows that open here: their leather, their gold */
        for ( int y = 0; y < 128; ++y )
            for ( int x = 0; x < 128; ++x ) {
                uint32_t c[3] = { 74, 46, 26 };
                if ( skin.wall.raw ) {
                    c[0] = c[1] = c[2] = 0;
                    skin.wall.get( x % skin.wall.w, y % skin.wall.h, c, 1 );
                }
                paletteCount( c[0] * 216 / 256, c[1] * 216 / 256, c[2] * 216 / 256, 2 );
            }
        for ( int v = 16; v < 256; v += 16 )
            paletteCount( v * 250 >> 8, v * 200 >> 8, v * 96 >> 8, 300 );
        paletteEnd( false );
        alive();
        return true;
    }

    void menuDrop()
    {
        bigFree( page.px );
        page.px = nullptr;
        for ( Button & b : button ) {
            bigFree( b.px );
            b.px = nullptr;
        }
        menuTouch();
    }

    void menuTouch()
    {
        whole = false;
    }

    void menuDraw( uint8_t * out, const int chosen, const bool pressed )
    {
        if ( !page.px )
            return;
        canvas = page;
        if ( !whole )
            finish( out );
        bool changed[MENU_ITEMS];
        for ( int i = 0; i < MENU_ITEMS; ++i ) {
            const int s = i != chosen ? PLAIN : pressed ? DOWN : LIT;
            changed[i] = !whole || s != state[i];
            state[i] = s;
        }
        for ( int i = 0; i < MENU_ITEMS; ++i ) {
            if ( !changed[i] )
                continue;
            compose( i, state[i], [out]( const int x, const int y, int c[3] ) { out[y * W + x] = shown( x, y, c ); } );
        }
        whole = true;
    }

    int menuAt( const int x, const int y )
    {
        for ( int i = 0; i < MENU_ITEMS; ++i ) {
            const Rect & r = button[i].r;
            if ( button[i].px && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h && pixel( button[i], PLAIN, x, y )[3] > 40 )
                return i;
        }
        return -1;
    }
}
