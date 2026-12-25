/*
 * pico-heroes3 - the first screen, see start.h.
 *
 * It is put together in 24 bits (paint.h): two games' pictures share 256 colours here. The game that is not
 * chosen is dimmed.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "start.h"

#include "paint.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    using namespace paint;

    namespace
    {
        /* with the frames around them */
        constexpr Rect place[START_ITEMS] = { { 20, 58, 292, 366 }, { 328, 58, 292, 366 }, { 230, 435, 180, 32 } };
        Canvas page;
        bool has[START_ITEMS];
        int drawn = -1;

        /* how bright a pixel is with this choice, of 256; the chosen one's frame glows */
        int light( const int item, const int chosen, const Rect & r, const int x, const int y )
        {
            if ( item == START_ITEMS )
                return 256;
            const int edge = std::min( { x - r.x, y - r.y, r.x + r.w - 1 - x, r.y + r.h - 1 - y } );
            if ( item == chosen )
                return edge < EDGE ? 300 : 256;
            return item == START_BOARD ? 200 : 140;
        }

        void colour( const uint8_t * p, const int bright, int c[3] )
        {
            for ( int k = 0; k < 3; ++k )
                c[k] = std::min( p[k] * bright >> 8, 255 );
        }

        void count( const Rect & r, const int item )
        {
            for ( int y = r.y; y < r.y + r.h; ++y ) {
                for ( int x = r.x; x < r.x + r.w; ++x )
                    for ( const int chosen : { item, -1 } ) {
                        int c[3];
                        colour( at( x, y ), light( item, chosen, r, x, y ), c );
                        paletteCount( c[0], c[1], c[2], 1 );
                    }
                if ( !( y & 15 ) )
                    alive();
            }
        }

        void convert( uint8_t * out, const Rect & r, const int item, const int chosen )
        {
            for ( int y = r.y; y < r.y + r.h; ++y ) {
                for ( int x = r.x; x < r.x + r.w; ++x ) {
                    int c[3];
                    colour( at( x, y ), light( item, chosen, r, x, y ), c );
                    out[y * W + x] = shown( x, y, c );
                }
                if ( !( y & 15 ) )
                    alive();
            }
        }
    }

    bool startLoad( const StartFacts & f )
    {
        startDrop();
        page = { static_cast<uint8_t *>( bigAlloc( W * H * 3 ) ), 0, 0, W, H };
        canvas = page;
        if ( !page.px || !paletteBegin() ) {
            startDrop();
            lastError = "no memory for the first screen";
            return false;
        }
        const Font & big = skin.big, & small = skin.small;
        Agg agg;
        Picture art2, art3, wall;
        const bool two = !f.need2 && agg.open( f.heroes2 );
        has[START_HEROES2] = two && agg.picture( "HEROES.ICN", art2 );
        has[START_HEROES3] = !f.need3 && f.heroes3 && art3.pcx( *f.heroes3, "gamselbk.pcx" );
        has[START_BOARD] = true;

        /* the wall: HoMM2's stone, HoMM3's leather, or a plain brown */
        const Rect all = { 0, 0, W, H };
        if ( two && agg.picture( "STONEBAK.ICN", wall ) )
            wall.draw( all, 0, 0, wall.w, wall.h );
        else
            tile( all, skin.wall );
        wall.drop();
        for ( int y = 0; y < H; ++y ) /* darker to the sides, as if lit from the middle */
            for ( int x = 0; x < W; ++x ) {
                const int dx = ( x - W / 2 ) * 256 / ( W / 2 ), dy = ( y - H / 2 ) * 256 / ( H / 2 );
                put( x, y, 0, 0, 0, std::min( 200, 60 + ( dx * dx + dy * dy ) / 900 ) );
            }
        alive();
        frame( all );
        big.middle( W / 2, 22, "Choose your game", true );

        const char * const files[2] = { f.need2 ? f.need2 : f.heroes2, f.need3 ? f.need3 : "H3bitmap.lod" };
        const char * const title[2] = { "Heroes II", "Heroes III" };
        for ( int i = 0; i < 2; ++i ) {
            shadow( place[i] );
            const Rect r = inside( place[i] );
            if ( has[i] )
                fill( r, i ? art3 : art2, i ? 6 : 56 );
            else {
                dim( r, 170 );
                big.middle( r.x + r.w / 2, r.y + 120, title[i], true );
                small.middle( r.x + r.w / 2, r.y + 160, "Not on the card. Copy", false );
                small.middle( r.x + r.w / 2, r.y + 182, files[i], false );
            }
            frame( place[i] );
            if ( has[i] ) { /* a plate with what there is to play */
                const Rect plate = { r.x, static_cast<int16_t>( r.y + r.h - 28 ), r.w, 28 };
                dim( plate, 185 );
                for ( int x = plate.x; x < plate.x + plate.w; ++x )
                    put( x, plate.y, 190, 150, 70 );
                char s[40];
                snprintf( s, sizeof s, "%d maps", i ? f.maps3 : f.maps2 );
                small.middle( plate.x + plate.w / 2, plate.y + ( plate.h - small.height() ) / 2 + 1, s, true );
            }
            alive();
        }
        const Rect & b = place[START_BOARD];
        shadow( b );
        dim( b, 110 );
        frame( b );
        small.middle( b.x + b.w / 2, b.y + ( b.h - small.height() ) / 2 + 1, "Board settings", true );
        small.draw( W - 24 - small.width( f.version ), b.y + 9, f.version, false );

        art2.drop();
        art3.drop();
        agg.close();

        count( all, START_ITEMS );
        for ( int i = 0; i < START_ITEMS; ++i )
            count( place[i], i );
        paletteEnd( false );
        return true;
    }

    void startDrop()
    {
        bigFree( page.px );
        page.px = nullptr;
        drawn = -1;
    }

    bool startHas( const StartItem i )
    {
        return has[i];
    }

    void startDraw( uint8_t * out, const StartItem chosen )
    {
        if ( !page.px || drawn == chosen )
            return;
        canvas = page;
        if ( drawn < 0 )
            convert( out, { 0, 0, W, H }, START_ITEMS, chosen );
        for ( int i = 0; i < START_ITEMS; ++i )
            if ( drawn < 0 || i == drawn || i == chosen )
                convert( out, place[i], i, chosen );
        drawn = chosen;
    }

    void startTouch()
    {
        drawn = -1;
    }

    int startAt( const int x, const int y )
    {
        for ( int i = 0; i < START_ITEMS; ++i )
            if ( x >= place[i].x && x < place[i].x + place[i].w && y >= place[i].y && y < place[i].y + place[i].h )
                return i;
        return -1;
    }
}
