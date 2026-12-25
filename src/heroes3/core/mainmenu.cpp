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
        } buttons[3][MENU_ITEMS] = { { { "mmenung.def", 540, 10, {}, nullptr },
                                 { "mmenulg.def", 532, 132, {}, nullptr },
                                 { "mmenuhs.def", 524, 251, {}, nullptr },
                                 { "mmenucr.def", 557, 359, {}, nullptr },
                                 { "mmenuqt.def", 586, 468, {}, nullptr } },
                                 { { "gtsingl.def", 545, 4, {}, nullptr },
                                 { "gtmulti.def", 568, 120, {}, nullptr },
                                 { "gtcampn.def", 541, 233, {}, nullptr },
                                 { "gttutor.def", 545, 358, {}, nullptr },
                                 { "gtback.def", 582, 464, {}, nullptr } },
                                 { { "csssod.def", 534, 8, {}, nullptr },
                                 { "cssroe.def", 494, 116, {}, nullptr },
                                 { "cssarm.def", 486, 242, {}, nullptr },
                                 { "csscus.def", 554, 358, {}, nullptr },
                                 { "cssexit.def", 576, 464, {}, nullptr } } };
        Button * button = buttons[0]; /* of the page seen */
        MenuPage seen;
        /* the pages' titles: what of the picture is another there, the first page's as it is */
        constexpr int TITLE_X = 114, TITLE_Y = 312, TITLE_W = 300, TITLE_H = 48;
        constexpr Rect TITLE = { TITLE_X * 4 / 5, TITLE_Y * 4 / 5, ( TITLE_X + TITLE_W ) * 4 / 5 + 1 - TITLE_X * 4 / 5, ( TITLE_Y + TITLE_H ) * 4 / 5 + 1 - TITLE_Y * 4 / 5 };
        constexpr int TITLE_BYTES = TITLE.w * TITLE.h * 3, TITLES = 3;
        uint8_t * titles;
        Canvas page;
        int state[MENU_ITEMS]; /* what is shown */
        bool whole;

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
                good = defFrame( def, size, s, full, w, h );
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

        /* art with the title over it, as small as the page */
        bool loadTitle( uint8_t * to, const Lod & pictures, const char * name, const Picture & art )
        {
            Picture t;
            const bool good = t.pcx( pictures, name ) && t.w == TITLE_W && t.h == TITLE_H;
            for ( int y = TITLE.y; good && y < TITLE.y + TITLE.h; ++y )
                for ( int x = TITLE.x; x < TITLE.x + TITLE.w; ++x, to += 3 ) {
                    uint32_t sum[3] = {};
                    for ( int v = y * 5; v < y * 5 + 5; ++v )
                        for ( int u = x * 5; u < x * 5 + 5; ++u ) {
                            const int tx = u / 4 - TITLE_X, ty = v / 4 - TITLE_Y;
                            const bool on = tx >= 0 && ty >= 0 && tx < TITLE_W && ty < TITLE_H;
                            on ? t.get( tx, ty, sum, 1 ) : art.get( u / 4, v / 4, sum, 1 );
                        }
                    for ( int k = 0; k < 3; ++k )
                        to[k] = static_cast<uint8_t>( sum[k] / 25 );
                }
            t.drop();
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
        titles = static_cast<uint8_t *>( bigAlloc( TITLE_BYTES * TITLES ) );
        good = good && titles && art.w == 800 && art.h == 600 && loadTitle( titles + TITLE_BYTES, pictures, "newgame.pcx", art )
               && loadTitle( titles + 2 * TITLE_BYTES, pictures, "loadgame.pcx", art );
        art.drop();
        for ( int y = 0; good && y < TITLE.h; ++y )
            memcpy( titles + y * TITLE.w * 3, at( TITLE.x, TITLE.y + y ), TITLE.w * 3 );
        for ( auto & page : buttons )
            for ( Button & b : page )
                good = good && loadButton( b, sprites );
        if ( !good ) {
            paletteEnd( false );
            menuDrop();
            lastError = "the main menu's pictures cannot be read";
            return false;
        }
        for ( int i = 0; i < W * H; ++i )
            paletteCount( page.px[i * 3], page.px[i * 3 + 1], page.px[i * 3 + 2], 1 );
        for ( int i = 0; i < TITLE_BYTES * TITLES; i += 3 )
            paletteCount( titles[i], titles[i + 1], titles[i + 2], 1 );
        for ( int & s : state )
            s = PLAIN;
        for ( int i = 0; i < 3 * MENU_ITEMS; ++i )
            for ( int s = 0; s < STATES; ++s )
                button = buttons[i / MENU_ITEMS], compose( i % MENU_ITEMS, s, []( int, int, const int c[3] ) { paletteCount( c[0], c[1], c[2], 1 ); } );
        button = buttons[0];
        seen = PAGE_MAIN;
        countSkin();
        paletteEnd( false );
        alive();
        return true;
    }

    void menuDrop()
    {
        bigFree( page.px );
        page.px = nullptr;
        bigFree( titles );
        titles = nullptr;
        for ( auto & page : buttons )
            for ( Button & b : page ) {
                bigFree( b.px );
                b.px = nullptr;
            }
        menuTouch();
    }

    void menuShow( const MenuPage to )
    {
        if ( !titles || to == seen )
            return;
        canvas = page;
        for ( int y = 0; y < TITLE.h; ++y )
            memcpy( at( TITLE.x, TITLE.y + y ), titles + ( to == PAGE_SETS ? PAGE_NEW : to ) * TITLE_BYTES + y * TITLE.w * 3, TITLE.w * 3 );
        seen = to;
        button = buttons[to == PAGE_SETS ? 2 : to != PAGE_MAIN];
        menuTouch();
    }
    MenuPage menuPage()
    {
        return seen;
    }
    int menuHelp( const int item )
    {
        static const uint8_t KINDS[MENU_ITEMS] = { 10, 12, 11, 13, 14 };
        static const int16_t SETS[MENU_ITEMS] = { -735, -726, -725, -727, -728 };
        if ( seen == PAGE_SETS )
            return SETS[item];
        return seen == PAGE_MAIN ? 3 + item : KINDS[item];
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

    bool menuUnder( uint8_t * const to, const int x, const int w )
    {
        if ( !page.px )
            return false;
        canvas = page;
        for ( int v = 0; v < H; ++v )
            for ( int u = 0; u < w; ++u ) {
                const uint8_t * const p = at( x + u, v );
                int c[3] = { p[0], p[1], p[2] };
                to[v * w + u] = shown( x + u, v, c );
            }
        return true;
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
