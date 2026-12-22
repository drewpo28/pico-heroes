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
        int exactX, exactY;   /* where the view was put */
        int camX, camY, camZ; /* where it is drawn: whole fives, which scale into whole pixels */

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
        struct Visible /* a thing near the view: what of it is drawn and where, on the screen */
        {
            int16_t x, y;                /* of the full size */
            int16_t left, top, right, bottom; /* of the frame */
            uint16_t thing, frame;
        };
        Visible visible[MAX_VISIBLE] H3_COLD;
        int visibleCount;
        bool stale;
        /* the same by rows of blocks: going through all of them for each piece drawn takes longer than the drawing */
        uint8_t rowsOf[MAX_VISIBLE][2];
        uint16_t close[MAX_VISIBLE / 3];
        int closeCount, closeFrom = -1, closeTo = -1;

        /* what is to be drawn anew: blocks of 20x20, a word of them a row */
        constexpr int BLOCK = 20, COLS = GAME_W / BLOCK, ROWS = GAME_H / BLOCK;
        static_assert( BLOCK % BAND_H == 0, "a band is in one row of blocks" );
        uint64_t dirty[ROWS];
        constexpr uint64_t ALL = ( 1ull << COLS ) - 1;
        struct
        {
            bool whole; /* the picture has nothing of this screen */
            int x, y, z;
            uint32_t ms;
            Over over[4];
            int overs;
        } shown = { false, 0, 0, 0, 0, {}, 0 };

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

        /* they do not all move at the same moment: a few of them in each picture */
        inline int frameOf( const Thing & t, const Group & g, const uint32_t ms )
        {
            return g.first + static_cast<int>( ( ms + t.phase * 29u ) / 180 + t.phase ) % g.count;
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
                const Sprite * s = theMap.kind[t.kind].sprite;
                if ( s && s->group[0].count )
                    visible[visibleCount++].thing = static_cast<uint16_t>( i );
            }
        }

        /* the things' frames and places for this moment; those that moved since the last picture are to be drawn */
        void placeVisible()
        {
            if ( stale )
                findVisible();
            closeFrom = -1;
            for ( int i = 0; i < visibleCount; ++i ) {
                Visible & v = visible[i];
                const Thing & t = theMap.thing[v.thing];
                const Sprite & s = *theMap.kind[t.kind].sprite;
                const Group & g = s.group[0];
                const int now = frameOf( t, g, clockMs );
                const Frame & f = s.frame[now];
                v.x = static_cast<int16_t>( ( t.x + 1 ) * 32 - camX + MAP_X - s.fullW );
                v.y = static_cast<int16_t>( ( t.y + 1 ) * 32 - camY + MAP_Y - s.fullH );
                v.left = static_cast<int16_t>( v.x + f.x );
                v.top = static_cast<int16_t>( v.y + f.y );
                v.right = static_cast<int16_t>( v.left + f.w );
                v.bottom = static_cast<int16_t>( v.top + f.h );
                v.frame = static_cast<uint16_t>( now );
                const bool seen = v.bottom > MAP_Y && v.top < MAP_Y + MAP_H && v.right > MAP_X && v.left < MAP_X + MAP_W;
                rowsOf[i][0] = static_cast<uint8_t>( seen ? std::max<int>( v.top, 0 ) / BLOCK : 255 );
                rowsOf[i][1] = static_cast<uint8_t>( seen ? ( v.bottom - 1 ) / BLOCK : 0 );
                if ( g.count == 1 || !shown.whole )
                    continue;
                const Frame & was = s.frame[frameOf( t, g, shown.ms )];
                if ( was.swapAt == f.swapAt )
                    continue;
                /* only what is seen: a thing may lie beside the map's window */
                const int l = std::max<int>( std::min<int>( v.left, v.x + was.x ), MAP_X ), u = std::max<int>( std::min<int>( v.top, v.y + was.y ), MAP_Y );
                const int e = std::min<int>( std::max<int>( v.right, v.x + was.x + was.w ), MAP_X + MAP_W );
                const int d = std::min<int>( std::max<int>( v.bottom, v.y + was.y + was.h ), MAP_Y + MAP_H );
                touch( l, u, e - l, d - u );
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
            if ( x1 >= theMap.size || y1 >= theMap.size )
                for ( int i = 0; i < b.h; ++i )
                    memset( b.px + i * b.stride, PAL_BLACK, b.w );
            for ( int y = std::max( 0, y0 ); y <= std::min( y1, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const Tile & t = theMap.at( x, y, camZ );
                    drawTile( b, terrain[t.terrain % 10], t.view, x * 32 - ox, y * 32 - oy, t.mirror );
                    if ( t.river )
                        drawTile( b, rivers[t.river % 5], t.riverDir, x * 32 - ox, y * 32 - oy, t.mirror >> 2 );
                }
            /* roads lie half a tile lower */
            for ( int y = std::max( 0, ( b.y + oy - 16 ) >> 5 ); y <= std::min( ( b.y + b.h - 17 + oy ) >> 5, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const Tile & t = theMap.at( x, y, camZ );
                    if ( t.road )
                        drawTile( b, roads[t.road & 3], t.roadDir, x * 32 - ox, y * 32 - oy + 16, t.mirror >> 4 );
                }
            const int right = b.x + b.w, bottom = b.y + b.h;
            const int from = b.y / BLOCK, to = ( bottom - 1 ) / BLOCK;
            if ( from != closeFrom || to != closeTo ) {
                closeFrom = from;
                closeTo = to;
                closeCount = 0;
                for ( int i = 0; i < visibleCount; ++i )
                    if ( rowsOf[i][0] <= to && rowsOf[i][1] >= from && closeCount < static_cast<int>( sizeof close / sizeof close[0] ) )
                        close[closeCount++] = static_cast<uint16_t>( i );
            }
            for ( int i = 0; i < closeCount; ++i ) {
                const Visible * v = &visible[close[i]];
                if ( v->top >= bottom || v->bottom <= b.y || v->left >= right || v->right <= b.x )
                    continue;
                const Thing & t = theMap.thing[v->thing];
                Look look;
                look.flag = static_cast<uint8_t>( t.owner < 8 ? PAL_PLAYER + t.owner : PAL_NEUTRAL );
                draw( b, *theMap.kind[t.kind].sprite, v->frame, v->x, v->y, look );
            }
        }

        /* the screen's picture around the map: under it there is nothing to see */
        void drawAround( const Band & b )
        {
            back.draw( b.cut( 0, 0, GAME_W, MAP_Y ), 0, 0 );
            back.draw( b.cut( 0, MAP_Y, MAP_X, MAP_H ), 0, 0 );
            back.draw( b.cut( MAP_X + MAP_W, MAP_Y, GAME_W - MAP_X - MAP_W, MAP_H ), 0, 0 );
            back.draw( b.cut( 0, MAP_Y + MAP_H, GAME_W, GAME_H - MAP_Y - MAP_H ), 0, 0 );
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
        spritesDrop();
        touchAll();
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
        spriteLoad( a.sprites, "cradvntr.def" ); /* the cursor */
        ok = swapSync() && ok;
        if ( !ok ) {
            screenDrop();
            return false;
        }
        const uint64_t t = nowUs();
        paletteEnd( withMix );
        const uint64_t t2 = nowUs();
        spritesRemap();
        back.remap();
        bar.remap();
        extra.remap();
        stats.paletteUs += t2 - t;
        stats.remapUs += nowUs() - t2;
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
        /* up to four pixels past the map's end, so that the last ones are seen */
        exactX = std::max( 0, std::min( x, ( theMap.size * 32 - MAP_W + 4 ) / 5 * 5 ) );
        exactY = std::max( 0, std::min( y, ( theMap.size * 32 - MAP_H + 4 ) / 5 * 5 ) );
        camX = exactX / 5 * 5;
        camY = exactY / 5 * 5;
        if ( oldX != camX >> 5 || oldY != camY >> 5 || oldZ != camZ || !visibleCount )
            stale = true;
        if ( oldZ != camZ && now == ADVENTURE )
            makeMini();
    }
    void viewMove( const int dx, const int dy )
    {
        viewSet( exactX + dx, exactY + dy, camZ );
    }
    int viewX()
    {
        return exactX;
    }
    int viewY()
    {
        return exactY;
    }
    int viewZ()
    {
        return camZ;
    }

    static void drawPiece( const Band & b )
    {
        switch ( now ) {
        case ADVENTURE:
            drawAround( b );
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

    void screenDraw( const Band & b )
    {
        if ( now == ADVENTURE )
            placeVisible();
        drawPiece( b );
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

    void touchAll()
    {
        shown.whole = false;
    }

    void touch( const int x, const int y, const int w, const int h )
    {
        const int l = std::max( 0, x ) / BLOCK, r = ( std::min( GAME_W, x + w ) - 1 ) / BLOCK;
        const int t = std::max( 0, y ) / BLOCK, b = ( std::min( GAME_H, y + h ) - 1 ) / BLOCK;
        if ( w <= 0 || h <= 0 || x >= GAME_W || y >= GAME_H || x + w <= 0 || y + h <= 0 )
            return;
        const uint64_t bits = ( ALL >> ( COLS - 1 - r + l ) ) << l;
        for ( int i = t; i <= b; ++i )
            dirty[i] |= bits;
    }

    namespace
    {
        /* a piece of the screen, all in fives, drawn and scaled into the picture; no higher than a band */
        void drawScaled( uint8_t * out, uint8_t * band, const int x, const int y, const int w, const int h, void ( *over )( const Band & ) )
        {
            drawPiece( { band, w, x, y, w, h } );
            /* in place: 5 rows into 4, 5 pixels into 4 */
            const int to = w * 4 / 5;
            uint8_t * d = band;
            for ( int i = 0; i < h; i += 5 ) {
                uint8_t * r = band + i * w;
                for ( int k = 0; k < 5; ++k )
                    scaleRow( r + k * w, r + k * w, w );
                memmove( d, r, to );
                mixRows( r + w, r + 2 * w, d + to, to );
                mixRows( r + 2 * w, r + 3 * w, d + 2 * to, to );
                memmove( d + 3 * to, r + 4 * w, to );
                d += 4 * to;
            }
            const int ox = x * 4 / 5, oy = y * 4 / 5, rows = h * 4 / 5;
            if ( over )
                over( { band, to, ox, oy, to, rows } );
            for ( int i = 0; i < rows; ++i )
                memcpy( out + ( oy + i ) * OUT_W + ox, band + i * to, to );
        }

        struct Piece
        {
            int x, y, w, h;
        };

        void touchOver( const Over & o, const int dx, const int dy )
        {
            const int x = ( o.x + dx ) * 5 / 4 - 5, y = ( o.y + dy ) * 5 / 4 - 5;
            touch( x, y, o.w * 5 / 4 + 10, o.h * 5 / 4 + 10 );
        }

        /* The map's window in the picture moves with the view; what comes in, and the window's
         * edges, which are not whole fives, are left to be drawn. */
        int scroll( uint8_t * out, Piece * piece )
        {
            constexpr int L = ( MAP_X + 4 ) / 5 * 5, T = ( MAP_Y + 4 ) / 5 * 5, R = ( MAP_X + MAP_W ) / 5 * 5, B = ( MAP_Y + MAP_H ) / 5 * 5;
            const int dx = camX - shown.x, dy = camY - shown.y;
            if ( !dx && !dy )
                return 0;
            touch( MINI_X, MINI_Y, MINI, MINI );
            if ( std::abs( dx ) > ( R - L ) / 2 || std::abs( dy ) > ( B - T ) / 2 ) {
                touch( MAP_X, MAP_Y, MAP_W, MAP_H );
                return 0;
            }
            const int w = ( R - L - std::abs( dx ) ) * 4 / 5, h = ( B - T - std::abs( dy ) ) * 4 / 5;
            const int toX = ( L + std::max( 0, -dx ) ) * 4 / 5, toY = ( T + std::max( 0, -dy ) ) * 4 / 5;
            for ( int i = 0; i < h; ++i ) {
                const int y = toY + ( dy > 0 ? i : h - 1 - i );
                uint8_t * to = out + y * OUT_W + toX;
                memmove( to, to + ( dy * OUT_W + dx ) * 4 / 5, w );
            }
            for ( int i = 0; i < shown.overs; ++i ) /* they went with it */
                touchOver( shown.over[i], -dx * 4 / 5, -dy * 4 / 5 );
            int n = 0;
            piece[n++] = { L - 5, T - 5, 5 + std::max( 0, -dx ), B - T + 10 };
            piece[n++] = { R - std::max( 0, dx ), T - 5, 5 + std::max( 0, dx ), B - T + 10 };
            piece[n++] = { L, T - 5, R - L, 5 + std::max( 0, -dy ) };
            piece[n++] = { L, B - std::max( 0, dy ), R - L, 5 + std::max( 0, dy ) };
            return n;
        }
    }

    void present( uint8_t * out, uint8_t * band, const Fit fit, const int winX, const int winY, void ( *over )( const Band & ), const Over * overs,
                  const int count )
    {
        const bool adventure = now == ADVENTURE;
        if ( fit == WINDOW ) {
            shown.whole = false;
            if ( adventure )
                placeVisible();
            for ( int y = 0; y < OUT_H; y += BAND_H ) {
                Band b = { band, OUT_W, winX, winY + y, OUT_W, BAND_H };
                drawPiece( b );
                b.x = 0;
                b.y = y;
                if ( over )
                    over( b );
                memcpy( out + y * OUT_W, band, OUT_W * BAND_H );
            }
            return;
        }
        if ( adventure && shown.z != camZ )
            shown.whole = false;
        if ( now == BATTLE ) /* until there is a real one */
            shown.whole = false;
        Piece piece[4];
        int pieces = 0;
        if ( shown.whole ) {
            if ( adventure )
                pieces = scroll( out, piece );
            const auto same = []( const Over & a, const Over & b ) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && !b.changed; };
            for ( int i = 0; i < std::max( count, shown.overs ); ++i ) {
                if ( i < count && i < shown.overs && same( shown.over[i], overs[i] ) && !pieces )
                    continue;
                if ( i < shown.overs )
                    touchOver( shown.over[i], 0, 0 );
                if ( i < count )
                    touchOver( overs[i], 0, 0 );
            }
        }
        if ( adventure )
            placeVisible();
        if ( !shown.whole )
            for ( uint64_t & row : dirty )
                row = ALL;

        for ( int y = 0; y < GAME_H; y += BAND_H ) {
            uint64_t row = dirty[y / BLOCK];
            row |= row << 1 & row >> 1; /* a hole of one is not worth a second go */
            while ( row ) {
                const int from = __builtin_ctzll( row );
                const uint64_t rest = ~( row >> from );
                const int n = __builtin_ctzll( rest );
                drawScaled( out, band, from * BLOCK, y, n * BLOCK, BAND_H, over );
                row &= ~( ( ALL >> ( COLS - n ) ) << from );
                stats.drawnPx += n * BLOCK * BAND_H;
            }
            for ( int i = 0; i < pieces; ++i ) {
                const int t = std::max( y, piece[i].y ), h = std::min( y + BAND_H, piece[i].y + piece[i].h ) - t;
                if ( h <= 0 )
                    continue;
                drawScaled( out, band, piece[i].x, t, piece[i].w, h, over );
                stats.drawnPx += piece[i].w * h;
            }
        }
        memset( dirty, 0, sizeof dirty );
        shown.whole = true;
        shown.x = camX;
        shown.y = camY;
        shown.z = camZ;
        shown.ms = clockMs;
        shown.overs = std::min( count, 4 );
        for ( int i = 0; i < shown.overs; ++i )
            shown.over[i] = overs[i];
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
