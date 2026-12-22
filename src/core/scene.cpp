/*
 * pico-heroes3 - four screens of the game.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "scene.h"

namespace h3
{
    const char * const screenNames[SCREENS] = { "adventure map", "town", "battle", "hero" };

    namespace
    {
        /* where the adventure screen keeps the map */
        constexpr int MAP_X = 7, MAP_Y = 7, MAP_W = 594, MAP_H = 546;
        constexpr int MINI_X = 630, MINI_Y = 26, MINI = 144;

        Screen now = SCREENS;
        Map theMap;
        uint32_t clockMs;
        int camX, camY, camZ;

        Image back, bar, extra;
        uint8_t * mini;

        Sprite * terrain[10];
        Sprite * roads[4];
        Sprite * rivers[5];

        struct Button
        {
            Sprite * s;
            int16_t x, y, frame;
        };
        Button buttons[64];
        int buttonCount;

        constexpr int MAX_VISIBLE = 1500;
        uint16_t visible[MAX_VISIBLE];
        int visibleCount;
        bool stale;

        struct Stack
        {
            Sprite * s;
            int row, from, to; /* hexes; the first group is walking, the second standing */
            uint32_t start;
            uint16_t amount;
            bool left;
        };
        Stack stacks[14];
        int stackCount;

        uint8_t * font;
        uint32_t fontBytes;

        const char * const TERRAIN[10] = { "DIRTTL.def", "SANDTL.def", "GRASTL.def", "SNOWTL.def", "SWMPTL.def",
                                           "ROUGTL.def", "SUBBTL.def", "LAVATL.def", "WATRTL.def", "ROCKTL.def" };
        const char * const ROADS[4] = { nullptr, "DIRTRD.def", "GRAVRD.def", "COBBRD.def" };
        const char * const RIVERS[5] = { nullptr, "CLRRVR.def", "ICYRVR.def", "MUDRVR.def", "LAVRVR.def" };

        void button( const Lod & lod, const char * name, const int x, const int y, const int frame = 0 )
        {
            Sprite * s = spriteLoad( lod, name );
            if ( s && frame < s->frames && buttonCount < 64 )
                buttons[buttonCount++] = { s, static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( frame ) };
        }

        bool loadAdventure( const Archives & a, const char * mapFile )
        {
            if ( !theMap.load( mapFile ) )
                return false;
            bool used[10] = {}, road[4] = {}, river[5] = {};
            for ( int i = 0; i < theMap.size * theMap.size * theMap.levels; ++i ) {
                used[theMap.tile[i].terrain % 10] = true;
                road[theMap.tile[i].road & 3] = true;
                river[theMap.tile[i].river % 5] = true;
            }
            for ( int i = 0; i < 10; ++i )
                if ( used[i] && !( terrain[i] = spriteLoad( a.sprites, TERRAIN[i] ) ) )
                    return false;
            for ( int i = 1; i < 4; ++i )
                if ( road[i] )
                    roads[i] = spriteLoad( a.sprites, ROADS[i] );
            for ( int i = 1; i < 5; ++i )
                if ( river[i] )
                    rivers[i] = spriteLoad( a.sprites, RIVERS[i] );
            /* only what stands on the map: a template may be listed and not used */
            for ( int i = 0; i < theMap.things; ++i ) {
                Kind & k = theMap.kind[theMap.thing[i].kind];
                if ( !k.sprite )
                    k.sprite = spriteLoad( a.sprites, k.def );
            }
            if ( !back.load( a.pictures, "advmap.pcx" ) )
                return false;
            bar.load( a.pictures, "aresbar.pcx" );
            static const struct
            {
                const char * name;
                int16_t x, y;
            } list[] = { { "iam002.def", 679, 196 }, { "iam003.def", 711, 196 }, { "iam004.def", 679, 228 }, { "iam005.def", 711, 228 },
                         { "iam006.def", 679, 260 }, { "iam007.def", 711, 260 }, { "iam008.def", 679, 292 }, { "iam009.def", 711, 292 },
                         { "iam000.def", 679, 324 }, { "iam001.def", 679, 356 } };
            for ( const auto & b : list )
                button( a.sprites, b.name, b.x, b.y );
            mini = static_cast<uint8_t *>( bigAlloc( MINI * MINI ) );
            viewSet( 0, 0, 0 );
            /* start where there is something to see: at the first town */
            for ( int i = 0; i < theMap.things; ++i ) {
                const Thing & t = theMap.thing[i];
                if ( theMap.kind[t.kind].id == 98 ) {
                    viewSet( t.x * 32 - MAP_W / 2, t.y * 32 - MAP_H / 2, t.z );
                    break;
                }
            }
            return true;
        }

        void makeMini()
        {
            static const uint8_t colours[10][3] = { { 82, 56, 8 },     { 222, 207, 140 }, { 0, 65, 0 },    { 181, 199, 198 }, { 74, 134, 107 },
                                                    { 132, 113, 49 }, { 132, 48, 0 },    { 74, 73, 74 }, { 8, 81, 148 },    { 0, 0, 0 } };
            uint8_t lut[10];
            for ( int i = 0; i < 10; ++i )
                lut[i] = paletteNearest( colours[i][0], colours[i][1], colours[i][2] );
            for ( int y = 0; mini && y < MINI; ++y )
                for ( int x = 0; x < MINI; ++x )
                    mini[y * MINI + x] = lut[theMap.at( x * theMap.size / MINI, y * theMap.size / MINI, camZ ).terrain % 10];
        }

        bool loadTown( const Archives & a )
        {
            if ( !back.load( a.pictures, "tbcsback.pcx" ) || !bar.load( a.pictures, "townscrn.pcx" ) )
                return false;
            /* the garrison's creatures and the hero, in the panel's own cells */
            for ( int i = 0; i < 7; ++i )
                button( a.sprites, "twcrport.def", 305 + 62 * i, 387, 2 + i * 2 );
            for ( int i = 0; i < 7; ++i )
                button( a.sprites, "twcrport.def", 305 + 62 * i, 483, 16 + i );
            extra.load( a.pictures, "hpl000kn.pcx" );
            return true;
        }

        bool loadHero( const Archives & a )
        {
            if ( !back.load( a.pictures, "advmap.pcx" ) || !bar.load( a.pictures, "heroscr4.pcx" ) )
                return false;
            extra.load( a.pictures, "hpl000kn.pcx" );
            static const int16_t slot[][2] = { { 509, 30 },  { 567, 240 }, { 509, 80 },  { 383, 68 },  { 564, 183 }, { 509, 130 }, { 431, 68 },
                                               { 610, 183 }, { 515, 295 }, { 383, 143 }, { 399, 194 }, { 415, 245 }, { 431, 296 } };
            for ( int i = 0; i < 13; ++i )
                button( a.sprites, "artifact.def", slot[i][0], slot[i][1], 10 + i * 5 );
            for ( int i = 0; i < 4; ++i )
                button( a.sprites, "pskil42.def", 64 + 32 + 70 * i, 7 + 111, i );
            for ( int i = 0; i < 7; ++i )
                button( a.sprites, "twcrport.def", 64 + 15 + 66 * i, 7 + 485, 2 + i * 2 );
            return true;
        }

        bool loadBattle( const Archives & a )
        {
            if ( !back.load( a.pictures, "cmbkgrtr.pcx" ) || !bar.load( a.pictures, "cbar.pcx" ) )
                return false;
            static const char * const left[7] = { "cpkman.def", "clcbow.def", "cgriff.def", "csword.def", "cmonkk.def", "ccavlr.def", "cangel.def" };
            static const char * const right[7] = { "cimp.def", "cgog.def", "chhoun.def", "cohdem.def", "cpfien.def", "cefree.def", "cadevl.def" };
            for ( int i = 0; i < 14; ++i ) {
                const bool l = i >= 7;
                const int row = ( i % 7 ) * 10 / 6;
                Sprite * s = spriteLoad( a.sprites, l ? right[i - 7] : left[i] );
                if ( !s )
                    return false;
                stacks[stackCount++] = { s, row, l ? 15 : 1, l ? 10 : 6, static_cast<uint32_t>( 700 * ( i % 7 ) ), static_cast<uint16_t>( 7 + 13 * i ), l };
            }
            return true;
        }

        void drawTile( const Band & b, Sprite * s, const uint8_t frame, const int x, const int y, const int mirror )
        {
            if ( s && frame < s->frames ) {
                Look look;
                look.mirrorX = mirror & 1;
                look.mirrorY = mirror & 2;
                draw( b, *s, frame, x, y, look );
            }
        }

        void findVisible()
        {
            visibleCount = 0;
            stale = false;
            for ( int i = 0; i < theMap.things && visibleCount < MAX_VISIBLE; ++i ) {
                const Thing & t = theMap.thing[i];
                if ( t.z != camZ )
                    continue;
                const int right = ( t.x + 1 ) * 32 - camX, bottom = ( t.y + 1 ) * 32 - camY;
                /* the largest things are 8x6 cells; whole tiles of margin, as the list serves a tile of movement */
                if ( right <= -32 || bottom <= -32 || right > MAP_W + 288 || bottom > MAP_H + 224 )
                    continue;
                if ( theMap.kind[t.kind].sprite )
                    visible[visibleCount++] = static_cast<uint16_t>( i );
            }
        }

        void drawMap( const Band & all )
        {
            const Band b = all.cut( MAP_X, MAP_Y, MAP_W, MAP_H );
            if ( !b.w || !b.h )
                return;
            /* the map's pixel at the screen's 0,0 */
            const int ox = camX - MAP_X, oy = camY - MAP_Y;
            const int x0 = ( b.x + ox ) >> 5, x1 = ( b.x + b.w - 1 + ox ) >> 5;
            const int y0 = ( b.y + oy ) >> 5, y1 = ( b.y + b.h - 1 + oy ) >> 5;
            for ( int y = std::max( 0, y0 ); y <= std::min( y1, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const Tile & t = theMap.at( x, y, camZ );
                    drawTile( b, terrain[t.terrain % 10], t.view, x * 32 - ox, y * 32 - oy, t.mirror );
                    if ( t.river )
                        drawTile( b, rivers[t.river % 5], t.riverDir, x * 32 - ox, y * 32 - oy, t.mirror >> 2 );
                }
            /* roads lie half a tile lower */
            for ( int y = std::max( 0, y0 - 1 ); y <= std::min( y1, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const Tile & t = theMap.at( x, y, camZ );
                    if ( t.road )
                        drawTile( b, roads[t.road & 3], t.roadDir, x * 32 - ox, y * 32 - oy + 16, t.mirror >> 4 );
                }
            if ( stale )
                findVisible();
            for ( int i = 0; i < visibleCount; ++i ) {
                const Thing & t = theMap.thing[visible[i]];
                const Kind & k = theMap.kind[t.kind];
                Sprite & s = *k.sprite;
                const int y = ( t.y + 1 ) * 32 - oy - s.fullH;
                if ( y >= b.y + b.h || y + s.fullH <= b.y )
                    continue;
                const Group & g = s.group[0];
                if ( !g.count )
                    continue;
                Look look;
                look.flag = static_cast<uint8_t>( t.owner < 8 ? PAL_PLAYER + t.owner : PAL_NEUTRAL );
                draw( b, s, g.first + ( clockMs / 180 + t.phase ) % g.count, ( t.x + 1 ) * 32 - ox - s.fullW, y, look );
            }
        }

        void drawBattle( const Band & b )
        {
            back.draw( b, 0, 0 );
            bar.draw( b, 0, 556 );
            for ( int i = 0; i < stackCount; ++i ) {
                /* the rows from the far one to the near one */
                const Stack & t = stacks[( i & 1 ) * 7 + i / 2];
                const Group * move = t.s->find( 0 );
                const Group * hold = t.s->find( 2 );
                if ( !hold )
                    hold = move;
                if ( !move || !move->count )
                    move = hold;
                if ( !hold || !hold->count )
                    continue;
                /* there, a rest, back, a rest: a cycle of the walk is a hex, or the feet slide */
                const int hexes = std::abs( t.to - t.from );
                const uint32_t hex = 80u * move->count, walk = hex * hexes, rest = 2000;
                const uint32_t at = ( clockMs + t.start ) % ( 2 * ( walk + rest ) );
                const bool back2 = at >= walk + rest;
                const uint32_t in = back2 ? at - walk - rest : at;
                const bool walking = in < walk;
                const int dir = ( t.to > t.from ? 1 : -1 ) * ( back2 ? -1 : 1 );
                const int start = back2 ? t.to : t.from;
                const int moved = walking ? static_cast<int>( in * 44 / hex ) : 44 * hexes;
                Look look;
                look.mirrorX = walking ? dir < 0 : t.left;
                const int hx = 44 * start + dir * moved + 22 * ( ( t.row + 1 ) % 2 );
                const int x = ( look.mirrorX ? -219 : -190 ) + hx, y = -139 + 42 * t.row;
                const Group & g = walking ? *move : *hold;
                draw( b, *t.s, g.first + static_cast<int>( ( walking ? in / 80 : clockMs / 120 + i ) % g.count ), x, y, look );
                char s[8];
                snprintf( s, sizeof s, "%d", t.amount );
                const int lx = hx + ( look.mirrorX ? -31 : 42 ), ly = 86 + 42 * t.row + 34;
                const Band plate = b.cut( lx, ly, 30, 12 );
                for ( int k = 0; k < plate.h; ++k )
                    memset( plate.px + k * plate.stride, t.left ? PAL_PLAYER + 1 : PAL_PLAYER, plate.w );
                textDraw( b, lx + ( 30 - textWidth( s ) ) / 2, ly - 1, s, PAL_WHITE );
            }
        }

        void drawButtons( const Band & b )
        {
            for ( int i = 0; i < buttonCount; ++i )
                draw( b, *buttons[i].s, buttons[i].frame, buttons[i].x, buttons[i].y );
        }

        inline int le( const uint8_t * p )
        {
            return static_cast<int>( p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24 );
        }
    }

    bool Archives::open( const char * dir )
    {
        char name[256];
        snprintf( name, sizeof name, "%s/H3sprite.lod", dir );
        if ( !sprites.open( name ) )
            return false;
        snprintf( name, sizeof name, "%s/H3bitmap.lod", dir );
        return pictures.open( name );
    }

    void screenDrop()
    {
        now = SCREENS;
        theMap.drop();
        back.drop();
        bar.drop();
        extra.drop();
        bigFree( mini );
        mini = nullptr;
        buttonCount = stackCount = visibleCount = 0;
        for ( Sprite *& s : terrain )
            s = nullptr;
        for ( Sprite *& s : roads )
            s = nullptr;
        for ( Sprite *& s : rivers )
            s = nullptr;
        swapReset();
    }

    bool screenLoad( const Archives & a, const Screen s, const char * mapFile, const bool withMix )
    {
        screenDrop();
        if ( !paletteBegin() )
            return false;
        bool ok = false;
        switch ( s ) {
        case ADVENTURE:
            ok = loadAdventure( a, mapFile );
            break;
        case TOWN:
            ok = loadTown( a );
            break;
        case BATTLE:
            ok = loadBattle( a );
            break;
        case HERO:
            ok = loadHero( a );
            break;
        default:
            break;
        }
        if ( !ok ) {
            screenDrop();
            return false;
        }
        spriteLoad( a.sprites, "cradvntr.def" ); /* the cursor */
        paletteEnd( withMix );
        spritesRemap();
        back.remap();
        bar.remap();
        extra.remap();
        clockMs = 0;
        now = s;
        if ( s == ADVENTURE )
            makeMini();
        return true;
    }

    Screen screenNow()
    {
        return now;
    }

    const Map & map()
    {
        return theMap;
    }

    void screenStep( const uint32_t ms )
    {
        clockMs += ms;
    }

    void viewSet( const int x, const int y, const int z )
    {
        const int oldX = camX >> 5, oldY = camY >> 5, oldZ = camZ;
        camZ = z < theMap.levels ? z : 0;
        camX = std::max( 0, std::min( x, theMap.size * 32 - MAP_W ) );
        camY = std::max( 0, std::min( y, theMap.size * 32 - MAP_H ) );
        if ( oldX != camX >> 5 || oldY != camY >> 5 || oldZ != camZ || !visibleCount )
            stale = true;
        if ( oldZ != camZ && now == ADVENTURE )
            makeMini();
    }
    void viewMove( const int dx, const int dy )
    {
        viewSet( camX + dx, camY + dy, camZ );
    }
    int viewX()
    {
        return camX;
    }
    int viewY()
    {
        return camY;
    }
    int viewZ()
    {
        return camZ;
    }

    void screenDraw( const Band & b )
    {
        switch ( now ) {
        case ADVENTURE:
            back.draw( b, 0, 0 );
            bar.draw( b, 3, 575 );
            drawMap( b );
            if ( mini ) {
                const Band m = b.cut( MINI_X, MINI_Y, MINI, MINI );
                for ( int y = 0; m.w && y < m.h; ++y )
                    memcpy( m.px + y * m.stride, mini + ( m.y + y - MINI_Y ) * MINI + m.x - MINI_X, m.w );
                const int side = theMap.size * 32;
                frameDraw( m, MINI_X + camX * MINI / side, MINI_Y + camY * MINI / side, MAP_W * MINI / side, MAP_H * MINI / side, PAL_PLAYER + 7 );
            }
            drawButtons( b );
            textDraw( b, 10, 556, theMap.name, PAL_WHITE );
            break;
        case TOWN:
            back.draw( b, 0, 0 );
            bar.draw( b, 0, 374 );
            drawButtons( b );
            extra.draw( b, 241, 387 );
            break;
        case BATTLE:
            drawBattle( b );
            break;
        case HERO:
            back.draw( b, 0, 0 );
            bar.draw( b, 64, 7 );
            drawButtons( b );
            extra.draw( b, 64 + 19, 7 + 19 );
            textDraw( b, 64 + 100, 7 + 30, "Christian, level 5 Knight", PAL_WHITE );
            break;
        default:
            for ( int y = 0; y < b.h; ++y )
                memset( b.px + y * b.stride, 0, b.w );
        }
    }

    namespace
    {
        __attribute__( ( noinline ) ) void H3_FAST( scaleRow )( const uint8_t * s, uint8_t * d, const int w )
        {
            for ( int x = 0; x < w; x += 5, s += 5, d += 4 ) {
                d[0] = s[0];
                d[1] = mix[s[1]][s[2]];
                d[2] = mix[s[2]][s[3]];
                d[3] = s[4];
            }
        }
        __attribute__( ( noinline ) ) void H3_FAST( mixRows )( const uint8_t * a, const uint8_t * b, uint8_t * d, const int w )
        {
            for ( int x = 0; x < w; ++x )
                d[x] = mix[a[x]][b[x]];
        }
    }

    void present( uint8_t * out, uint8_t * band, const Fit fit, const int winX, const int winY, void ( *over )( const Band & ) )
    {
        if ( fit == WINDOW ) {
            for ( int y = 0; y < OUT_H; y += BAND_H ) {
                Band b = { band, OUT_W, winX, winY + y, OUT_W, BAND_H };
                screenDraw( b );
                b.x = 0;
                b.y = y;
                if ( over )
                    over( b );
                memcpy( out + y * OUT_W, band, OUT_W * BAND_H );
            }
            return;
        }
        for ( int y = 0; y < GAME_H; y += BAND_H ) {
            const Band b = { band, GAME_W, 0, y, GAME_W, BAND_H };
            screenDraw( b );
            /* in place: 5 rows into 4, 5 pixels into 4 */
            uint8_t * d = band;
            for ( int i = 0; i < BAND_H; i += 5 ) {
                uint8_t * r = band + i * GAME_W;
                for ( int k = 0; k < 5; ++k )
                    scaleRow( r + k * GAME_W, r + k * GAME_W, GAME_W );
                memmove( d, r, OUT_W );
                mixRows( r + GAME_W, r + 2 * GAME_W, d + OUT_W, OUT_W );
                mixRows( r + 2 * GAME_W, r + 3 * GAME_W, d + 2 * OUT_W, OUT_W );
                memmove( d + 3 * OUT_W, r + 4 * GAME_W, OUT_W );
                d += 4 * OUT_W;
            }
            constexpr int H = BAND_H * 4 / 5;
            if ( over )
                over( { band, OUT_W, 0, y * 4 / 5, OUT_W, H } );
            memcpy( out + y * 4 / 5 * OUT_W, band, OUT_W * H );
        }
    }

    /* a .fnt: 32 bytes (the height is the sixth), 256 x { left, width, right }, 256 offsets, a byte a pixel: 0, 1 shadow, 255 */
    bool textLoad( const Lod & pictures, const char * name )
    {
        bigFree( font );
        font = pictures.load( name, fontBytes );
        if ( font && fontBytes < 32 + 256 * 16 ) {
            bigFree( font );
            font = nullptr;
        }
        return font != nullptr;
    }

    int textWidth( const char * s )
    {
        int w = 0;
        for ( ; font && *s; ++s ) {
            const uint8_t * m = font + 32 + static_cast<uint8_t>( *s ) * 12;
            w += le( m ) + le( m + 4 ) + le( m + 8 );
        }
        return w;
    }

    void textDraw( const Band & b, int x, const int y, const char * s, const uint8_t colour )
    {
        if ( !font )
            return;
        const int h = font[5];
        if ( y >= b.y + b.h || y + h <= b.y )
            return;
        for ( ; *s; ++s ) {
            const uint8_t c = static_cast<uint8_t>( *s );
            const uint8_t * m = font + 32 + c * 12;
            const int w = le( m + 4 );
            const uint32_t at = 32 + 256 * 16 + le( font + 32 + 256 * 12 + c * 4 );
            x += le( m );
            const Band p = b.cut( x, y, w, h );
            if ( at + w * h <= fontBytes )
                for ( int i = 0; i < p.h; ++i ) {
                    const uint8_t * from = font + at + ( p.y + i - y ) * w + p.x - x;
                    uint8_t * to = p.px + i * p.stride;
                    for ( int k = 0; k < p.w; ++k )
                        if ( from[k] )
                            to[k] = from[k] == 255 ? colour : PAL_BLACK;
                }
            x += w + le( m + 8 );
        }
    }

    void frameDraw( const Band & b, const int x, const int y, const int w, const int h, const uint8_t colour )
    {
        const int box[4][4] = { { x, y, w, 1 }, { x, y + h - 1, w, 1 }, { x, y, 1, h }, { x + w - 1, y, 1, h } };
        for ( const auto & r : box ) {
            const Band c = b.cut( r[0], r[1], r[2], r[3] );
            for ( int i = 0; c.w && i < c.h; ++i )
                memset( c.px + i * c.stride, colour, c.w );
        }
    }
}
