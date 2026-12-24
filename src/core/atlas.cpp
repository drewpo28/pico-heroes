/*
 * pico-heroes3 - see atlas.h. Places of things follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "atlas.h"

#include "cues.h"

#include <algorithm>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int L = 7, T = 7, W = 594, H = 546; /* the map's window */
        constexpr int PX = 605, PY = 195, SIGNS = 19, MARKS = 4096, LINES = 15;
        constexpr int SIZE[3] = { 7, 11, 16 };
        /* the buffer: whole tiles, one more than the window has room for */
        constexpr int STRIDE = W + 16, ROWS = H + 16;
        constexpr int MINI_X = 630, MINI_Y = 26, MINI = 144;

        struct State
        {
            bool open, done, bare, riddle;
            int spell, zoom, x, y; /* the first tile */
            int oldX, oldY, oldZ, mark, marks, armed; /* armed: 1 the level, 2 the end, 3 the puzzle */
            uint32_t cache;
            uint8_t * small;
            Mark * sign;
            Image panel;
            Sprite *signs, *mag[3], *puzzle, *level[2], *okay;
            char line[LINES][24];
        };
        State t H3_COLD;

        int across( const int room ) /* whole tiles */
        {
            return room / SIZE[t.zoom];
        }
        /* where the first tile is drawn: a small map lies in the middle */
        int leftOf( const int room )
        {
            return std::max( 0, ( room - map().size * SIZE[t.zoom] ) / 2 );
        }
        int inside( const int at, const int room )
        {
            return std::max( 0, std::min( at, map().size - across( room ) ) );
        }

        void render( const int x, const int y, const int w, const int h ) /* tiles from the first one */
        {
            const int s = SIZE[t.zoom];
            for ( int i = 0; i < h * s && ( t.x + x + w > map().size || t.y + y + h > map().size ); ++i )
                memset( t.small + ( y * s + i ) * STRIDE + x * s, PAL_BLACK, w * s ); /* beside the map there is nothing */
            sceneShrunk( t.small + y * s * STRIDE + x * s, STRIDE, t.x + x, t.y + y, w, h, s, t.bare );
        }
        void where()
        {
            sceneFrame( t.x * 32, t.y * 32, std::min( W * 32 / SIZE[t.zoom], map().size * 32 ), std::min( H * 32 / SIZE[t.zoom], map().size * 32 ) );
            touch( L, T, W, H );
            touch( MINI_X, MINI_Y, MINI, MINI );
        }
        void renderAll()
        {
            memset( t.small, PAL_BLACK, STRIDE * ROWS );
            render( 0, 0, across( W ) + 1, across( H ) + 1 );
            where();
        }
        void goTo( const int x, const int y )
        {
            const int nx = inside( x, W ), ny = inside( y, H ), dx = nx - t.x, dy = ny - t.y;
            const int s = SIZE[t.zoom], w = across( W ) + 1, h = across( H ) + 1;
            if ( !dx && !dy )
                return;
            t.x = nx;
            t.y = ny;
            if ( std::abs( dx ) >= w / 2 || std::abs( dy ) >= h / 2 )
                return renderAll();
            /* what stays moves, the rest is made */
            const int wide = ( w - std::abs( dx ) ) * s, high = ( h - std::abs( dy ) ) * s;
            const int toX = std::max( 0, -dx ) * s, toY = std::max( 0, -dy ) * s;
            for ( int i = 0; i < high; ++i ) {
                uint8_t * const to = t.small + ( toY + ( dy > 0 ? i : high - 1 - i ) ) * STRIDE + toX;
                memmove( to, to + ( dy * STRIDE + dx ) * s, wide );
            }
            if ( dx )
                render( dx > 0 ? w - dx : 0, 0, std::abs( dx ), h );
            if ( dy )
                render( 0, dy > 0 ? h - dy : 0, w, std::abs( dy ) );
            where();
        }

        void drawPanel( const Band & b )
        {
            textCover( PX, PY, 190, 381 );
            t.panel.draw( b.cut( PX, PY, 190, 381 ), PX, PY );
            const auto line = [&]( const int x, const int y, const char * s ) { textDraw( b, PX + x, PY + y, s, PAL_WHITE ); };
            const int own = world().player * SIGNS;
            textMiddle( b, PX + 94, PY + 2, t.line[0], inkYellow, MEDIUM );
            for ( int i = 0; i < 3; ++i ) {
                draw( b, *t.mag[i], 0, PX + 1 + ( i ? 63 * i + ( i > 1 ) : 0 ), PY + 23 );
                if ( i == t.zoom )
                    frameDraw( b, PX + 1 + ( i ? 63 * i + ( i > 1 ) : 0 ), PY + 23, 60, 32, inkYellow );
            }
            for ( int i = 0; i < 5; ++i ) {
                draw( b, *t.signs, own + i, PX + 5, PY + 59 + 20 * i );
                line( 43, 67 + 20 * i, t.line[1 + i] );
            }
            line( 7, 170, t.line[6] );
            line( 185 - textWidth( t.line[7] ), 170, t.line[7] );
            for ( int i = 0; i < 7; ++i ) {
                draw( b, *t.signs, own + 5 + i, PX + 5, PY + 183 + 20 * i );
                draw( b, *t.signs, own + 12 + i, PX + 154, PY + 183 + 20 * i );
                textMiddle( b, PX + 96, PY + 191 + 20 * i, t.line[8 + i], PAL_WHITE );
            }
            draw( b, *t.puzzle, t.armed == 3, PX + 5, PY + 343 );
            if ( map().levels > 1 )
                draw( b, *t.level[viewZ()], t.armed == 1, PX + 79, PY + 343 );
            draw( b, *t.okay, t.armed == 2, PX + 119, PY + 343 );
        }

        void drawAtlas( const Band & all )
        {
            sceneUnder( all );
            drawPanel( all );
            textCover( L, T, W, H );
            const Band b = all.cut( L, T, W, H );
            if ( !b.w || !b.h )
                return;
            const int s = SIZE[t.zoom], ox = leftOf( W ), oy = leftOf( H );
            for ( int y = 0; y < b.h; ++y ) {
                uint8_t * const to = b.px + y * b.stride;
                const int v = b.y + y - T - oy, u = b.x - L - ox;
                if ( v < 0 ) {
                    memset( to, PAL_BLACK, b.w );
                    continue;
                }
                const int none = std::min( std::max( 0, -u ), b.w );
                memset( to, PAL_BLACK, none );
                memcpy( to + none, t.small + v * STRIDE + u + none, b.w - none );
            }
            for ( int i = 0; i < t.marks; ++i ) {
                const Mark & m = t.sign[i];
                const int x = L + ox + ( m.x - t.x ) * s + s / 2 - 16, y = T + oy + ( m.y - t.y ) * s + s / 2 - 16;
                if ( x < b.x + b.w && y < b.y + b.h && x + 32 > b.x && y + 32 > b.y )
                    draw( b, *t.signs, m.owner * SIGNS + m.what, x, y );
            }
        }

        void look()
        {
            t.marks = worldMarks( viewZ(), t.spell, t.sign, MARKS );
        }
        void centre( const int x, const int y )
        {
            t.x = inside( x - across( W ) / 2, W );
            t.y = inside( y - across( H ) / 2, H );
        }
        void arm( const int what )
        {
            if ( what != t.armed )
                touch( PX + 1, PY + 340, 189, 38 );
            if ( what && what != t.armed )
                buttonSound();
            t.armed = what;
        }
    }

    bool atlasOpen( const Archives & a, const int spell )
    {
        t = {};
        t.cache = cacheLend( 1024 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        t.spell = spell;
        t.bare = spell == VIEW_EARTH && worldMastery( world().hero(), spell ) == 3;
        t.zoom = 1;
        t.oldX = viewX();
        t.oldY = viewY();
        t.oldZ = viewZ();
        lastError = nullptr;
        t.small = static_cast<uint8_t *>( bigAlloc( STRIDE * ROWS ) );
        t.sign = static_cast<Mark *>( bigAlloc( MARKS * sizeof( Mark ) ) );
        bool ok = t.small && t.sign && t.panel.load( a.pictures, "vworld.pcx" );
        const struct
        {
            Sprite ** to;
            const char * name;
        } list[] = { { &t.signs, "vwsymbol.def" }, { &t.mag[0], "vwmag1.def" }, { &t.mag[1], "vwmag2.def" }, { &t.mag[2], "vwmag4.def" }, { &t.puzzle, "vwpuz.def" },
                     { &t.level[0], "iam010.def" }, { &t.level[1], "iam003.def" }, { &t.okay, "iokay32.def" } };
        for ( const auto & l : list )
            ok = ok && ( *l.to = spriteLoad( a.sprites, l.name ) );
        if ( !ok || !swapSync() ) {
            const char * const why = lastError;
            atlasClose();
            lastError = why ? why : "there is no room for the small map, or a picture of it is missing";
            return false;
        }
        t.panel.remap();
        cacheGive( t.cache );
        static const int lines[LINES] = { 612, 613, 614, 615, 616, 617, 618, 619, 620, 621, 622, 623, 624, 625, 626 };
        worldLine( a.pictures, lines, LINES, t.line[0], sizeof t.line[0] );
        for ( char( &s )[24] : t.line )
            for ( char * c = s; *c; ++c )
                if ( static_cast<uint8_t>( *c ) < ' ' )
                    *c = 0;
        centre( ( viewX() + W / 2 ) / 32, ( viewY() + H / 2 ) / 32 );
        look();
        renderAll();
        touch( PX, PY, 190, 381 );
        sceneWindow( drawAtlas, L, T, W, H );
        return true;
    }

    void atlasClose()
    {
        if ( !t.open )
            return;
        sceneFrame( 0, 0, 0, 0 );
        viewSet( t.oldX, t.oldY, t.oldZ );
        sceneCover( nullptr );
        touchAll();
        bigFree( t.small );
        bigFree( t.sign );
        t.panel.drop();
        const uint32_t bytes = t.cache;
        spritesRelease( t.mark );
        t = {};
        cacheGive( bytes );
    }

    void atlasMove( const int dx, const int dy )
    {
        goTo( t.x + dx, t.y + dy );
    }

    void atlasZoom( const int step )
    {
        const int to = std::max( 0, std::min( step, 2 ) );
        if ( to == t.zoom )
            return;
        const int x = t.x + across( W ) / 2, y = t.y + across( H ) / 2;
        t.zoom = to;
        centre( x, y );
        renderAll();
        touch( PX, PY + 20, 190, 38 );
    }

    void atlasLevel()
    {
        if ( map().levels < 2 )
            return;
        viewSet( viewX(), viewY(), !viewZ() );
        look();
        renderAll();
        touchAll();
    }

    void atlasEnd()
    {
        t.done = true;
    }

    void atlasMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        const auto in = [x, y]( const int l, const int u, const int w, const int h ) { return x >= l && x < l + w && y >= u && y < u + h; };
        const int button = in( PX + 79, PY + 343, 32, 32 ) ? 1 : in( PX + 119, PY + 343, 66, 32 ) ? 2 : in( PX + 5, PY + 343, 66, 32 ) ? 3 : 0;
        if ( wheel )
            atlasZoom( t.zoom + ( wheel > 0 ? 1 : -1 ) );
        if ( click ) {
            arm( button );
            for ( int i = 0; i < 3; ++i )
                if ( in( PX + 64 * i, PY + 23, 60, 32 ) )
                    atlasZoom( i );
            if ( in( L, T, W, H ) ) /* what was clicked comes to the middle */
                goTo( t.x + ( x - L - leftOf( W ) ) / SIZE[t.zoom] - across( W ) / 2, t.y + ( y - T - leftOf( H ) ) / SIZE[t.zoom] - across( H ) / 2 );
        }
        if ( held && !t.armed && in( MINI_X, MINI_Y, MINI, MINI ) )
            goTo( ( x - MINI_X ) * map().size / MINI - across( W ) / 2, ( y - MINI_Y ) * map().size / MINI - across( H ) / 2 );
        if ( t.armed && !held && !click ) {
            const int was = t.armed;
            arm( 0 );
            if ( button == was && was == 1 )
                atlasLevel();
            else if ( button == was ) {
                t.riddle = was == 3;
                atlasEnd();
            }
        }
    }

    bool atlasPuzzle()
    {
        return t.riddle;
    }

    bool atlasDone()
    {
        return t.done;
    }
}
