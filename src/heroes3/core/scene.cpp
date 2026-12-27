/*
 * pico-heroes - four screens of the game.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "loading.h"
#include "panel.h"
#include "save.h"
#include "scene.h"
#include "words.h"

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
        Sprite * pit[8]; /* a hole somebody dug, by the terrain */
        bool pits;
        Sprite * roads[4];
        Sprite * rivers[5];

        struct Button
        {
            Sprite * s;
            int16_t x, y, frame;
        };
        Button buttons[64] H3_COLD;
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
        bool shrinking, bare; /* the map is drawn in small, and without the dark */
        bool wild; /* and as sceneBare() has it */
        uint8_t * lent; /* the band the picture is made in */
        /* the same by rows of blocks: going through all of them for each piece drawn takes longer than the drawing */
        uint8_t rowsOf[MAX_VISIBLE][2];
        uint16_t close[MAX_VISIBLE / 3];
        int closeCount, closeFrom = -1, closeTo = -1;

        /* what is to be drawn anew: blocks of 20x20, a word of them a row */
        constexpr int BLOCK = 20, COLS = GAME_W / BLOCK, ROWS = GAME_H / BLOCK;
        static_assert( BLOCK % BAND_H == 0, "a band is in one row of blocks" );
        uint64_t dirty[ROWS];
        constexpr uint64_t ALL = ( 1ull << COLS ) - 1;
        struct Actor : Visible /* thing: 1 mirrored */
        {
            Sprite * s;
            int before; /* the first visible thing drawn over it */
            uint8_t owner, row; /* row: what decides which these are */
        };
        struct
        {
            bool whole; /* false: the picture has nothing of this screen */
            bool left;  /* there was a window in it a moment ago */
            int x, y, z;
            uint32_t ms;
            Over over[4];
            int overs;
            int actors;
            int have[RESOURCES], day, points;
        } shown = {};
        constexpr int SHOWN = 24; /* other players' heroes in the view */
        constexpr int ACTORS = 3 * ( WANDERING + SHOWN ) + BOATS;
        Actor shownActor[ACTORS] H3_COLD;

        /* places the view goes to by itself, each for a while, and back */
        constexpr int MOST_SHOWS = 32;
        constexpr uint32_t SHOW_MS = 1500;
        struct
        {
            uint8_t x, y, z;
        } show[MOST_SHOWS] H3_COLD;
        bool replays; /* the others' last turn is shown */
        int shows, showing;
        uint32_t showMs;

        /* the heroes and the flags behind: they move by pixels, so they are not among the map's things */
        constexpr int HERO_TYPES = 18;
        const Archives * archives;
        const uint8_t * saved; /* the game that the next map goes on with */
        uint32_t savedBytes;
        Sprite *heroSprite[HERO_TYPES], *flagSprite[8], *arrows;
        Stranger figure[STRANGERS] H3_COLD; /* the heroes of the others */
        int figures;
        uint32_t flagTried;
        Sprite *boatSprite[3], *foam[3], *boatFlag[3][8]; /* by its type; a boat with a hero has all three */
        uint32_t boatTried, boatFlagTried;
        Sprite *darkness, *edges; /* where the player has not been: all of a tile, a part of it */
        Sprite * stone;           /* the frame around the map */
        uint32_t heroTried;
        Actor actor[ACTORS] H3_COLD;
        int actors;
        bool follows;             /* the view goes with the hero */

        /* pieces of the map that changed, in its pixels: where they are on the screen is known when it is drawn */
        struct Spot
        {
            int16_t x, y, w, h;
        };
        Spot seenFrame; /* on the small map instead of the view's; w 0: none */
        Spot spots[64] H3_COLD;
        int spotCount;
        char line[96], hint[96], typedNow[96]; /* under the map */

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

        uint8_t * font[LETTERS];
        uint32_t fontBytes[LETTERS];
        struct Later /* the texts of the piece being drawn, for after its scaling */
        {
            static constexpr int TEXTS = 64, CHARS = 2048, COVERS = 60;
            struct Cover
            {
                int16_t x0, y0, x1, y1;
                void set( const int x, const int y, const int w, const int h ) /* of the 800x600 */
                {
                    *this = { static_cast<int16_t>( x * 4 / 5 ), static_cast<int16_t>( y * 4 / 5 ), static_cast<int16_t>( ( x + w ) * 4 / 5 ), static_cast<int16_t>( ( y + h ) * 4 / 5 ) };
                }
                bool has( const int x, const int y ) const
                {
                    return x >= x0 && x < x1 && y >= y0 && y < y1;
                }
            } cover[COVERS];
            Cover part; /* what is drawn now is seen only there: a piece beside a window */
            struct Text
            {
                Cover part;
                int16_t x, y, from; /* in the output's coordinates; its first letter in chars[] */
                uint8_t n, colour, font, covers; /* covers: those before it do not hide it */
            } text[TEXTS];
            char chars[CHARS];
            int texts, used, covers;
            int top, end; /* the piece's rows, of the 800x600 */
            bool on;
        } later H3_COLD;
        void ( *cover )( const Band & );
        struct
        {
            int x, y, w, h;
        } window; /* where the cover is, and nothing else of its; w 0: all over */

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

        /* a hero's class has its own sprite: loaded when the first one of it is on the map */
        bool strangers; /* creatures came that were not on the map, or a town has a new picture: it is to be loaded */
        bool comes( const int thing )
        {
            return worldNewcomer( thing ) || theMap.kind[theMap.thing[thing].kind].id == 98;
        }
        void loadStrangers()
        {
            strangers = false;
            for ( int i = theMap.things - 1; i >= 0 && archives; --i )
                if ( Kind & k = theMap.kind[theMap.thing[i].kind]; !k.sprite && k.def[0] && comes( i ) ) {
                    k.sprite = spriteLoad( archives->sprites, k.def );
                    stale = true;
                    touchAll();
                }
        }
        void loadHeroes()
        {
            int list[WANDERING];
            bool some = false;
            figures = worldStrangers( figure );
            const auto type = [&]( const int n ) {
                if ( heroTried >> n & 1 || !archives )
                    return;
                char name[16];
                snprintf( name, sizeof name, "ah%02d_.def", n );
                heroSprite[n] = spriteLoad( archives->sprites, name );
                heroTried |= 1u << n;
                some = true;
            };
            const auto flag = [&]( const int player ) {
                if ( flagTried >> player & 1 || !archives )
                    return;
                char name[16];
                snprintf( name, sizeof name, "af%02d.def", player );
                flagSprite[player] = spriteLoad( archives->sprites, name );
                flagTried |= 1u << player;
                some = true;
            };
            const auto boat = [&]( const int type, const int player ) { /* player -1: nobody is in it */
                char name[16];
                if ( !archives )
                    return;
                if ( !( boatTried >> type & 1 ) ) {
                    boatTried |= 1u << type;
                    snprintf( name, sizeof name, "ab0%d_.def", type + 1 );
                    boatSprite[type] = spriteLoad( archives->sprites, name );
                    snprintf( name, sizeof name, "abm0%d_.def", type + 1 );
                    foam[type] = spriteLoad( archives->sprites, name );
                    some = true;
                }
                if ( player < 0 || boatFlagTried >> ( type * 8 + player ) & 1 )
                    return;
                boatFlagTried |= 1u << ( type * 8 + player );
                snprintf( name, sizeof name, "abf0%d%c.def", type + 1, "lgrdbpwk"[player] );
                boatFlag[type][player] = spriteLoad( archives->sprites, name );
                some = true;
            };
            const int own = world().player & 7;
            flag( own );
            const WorldBoat * boats;
            for ( int i = 0, n = worldBoats( boats ); i < n; ++i )
                boat( boats[i].type % 3, -1 );
            for ( int i = 0, n = worldWanderers( list ); i < n; ++i ) {
                const Hero & h = world().list[list[i]];
                type( h.type % HERO_TYPES );
                if ( h.boat )
                    boat( ( h.boat - 1 ) % 3, own );
            }
            for ( int i = 0; i < figures; ++i ) {
                type( figure[i].type % HERO_TYPES );
                flag( figure[i].owner & 7 );
                if ( figure[i].boat )
                    boat( ( figure[i].boat - 1 ) % 3, figure[i].owner & 7 );
            }
            if ( some )
                swapSync();
        }

        /* The water, the lava and three of the rivers flow: some of their colours take each other's places in turn. In a scaled
         * picture of mixed colours the hardware's palette cannot do it: the tiles' luts change, and what is seen
         * of them is drawn anew, a few rows of tiles at a time. Each row of the map has its own moment for that, so
         * what is drawn there in between fits to it */
        struct Flow
        {
            uint8_t from[3], count[3]; /* the ranges of the colours */
            Sprite * s;
            uint8_t phase; /* in the lut now */
            uint8_t base[3][14];
        };
        constexpr int FLOWS = 5, FLOW_MS = 180, FLOW_ROWS = 2, FLOW_ROUND = 252; /* after so many all are where they were */
        Flow flow[FLOWS] = { { { 229, 242, 0 }, { 12, 12, 0 }, nullptr, 0, {} }, { { 246, 0, 0 }, { 9, 0, 0 }, nullptr, 0, {} }, { { 183, 195, 0 }, { 12, 6, 0 }, nullptr, 0, {} },
                             { { 228, 183, 240 }, { 12, 6, 6 }, nullptr, 0, {} }, { { 240, 0, 0 }, { 9, 0, 0 }, nullptr, 0, {} } };
        uint8_t flowOf[256] H3_COLD; /* by the map's rows */
        uint8_t flowPhase;
        int flowRow; /* the next one of those seen */
        uint32_t flowSince;
        inline int flowTile( const uint8_t terrain ) /* which Flow; -1 */
        {
            return terrain == 8 ? 0 : terrain == 7 ? 1 : -1;
        }
        inline int flowRiver( const uint8_t river )
        {
            return river == 1 ? 2 : river == 3 ? 3 : river == 4 ? 4 : -1;
        }
        void flowBegin() /* the luts are there */
        {
            for ( Flow & f : flow ) {
                f.phase = 0;
                for ( int k = 0; k < 3 && f.s; ++k )
                    memcpy( f.base[k], f.s->lut + f.from[k], f.count[k] );
            }
            memset( flowOf, 0, sizeof flowOf );
            flowPhase = 0;
            flowRow = 0;
            flowSince = 0;
        }
        void flowTo( Flow & f, const uint8_t phase )
        {
            if ( f.phase == phase || !f.s )
                return;
            f.phase = phase;
            for ( int k = 0; k < 3; ++k )
                for ( int i = 0; i < f.count[k]; ++i )
                    f.s->lut[f.from[k] + ( i + phase ) % f.count[k]] = f.base[k][i];
        }
        void touchMap( int left, int top, int right, int bottom );
        int edgeOf( int x, int y );
        void flowStep()
        {
            if ( clockMs - flowSince > 4 * FLOW_MS ) /* something else was on the screen */
                flowSince = clockMs - FLOW_MS;
            const int top = std::max( 0, camY >> 5 ), rows = MAP_H / 32 + 2;
            const bool some = darkness && edges;
            for ( ;; ) { /* all that is due at this moment, so that a second picture of it is the same */
                const int due = static_cast<int>( ( clockMs - flowSince ) * rows / FLOW_MS );
                while ( flowRow < rows && flowRow + FLOW_ROWS <= due + 1 )
                    for ( int k = 0; k < FLOW_ROWS; ++k, ++flowRow ) {
                        const int y = top + flowRow, right = std::min( ( camX + MAP_W ) >> 5, theMap.size - 1 );
                        if ( flowRow >= rows || y >= theMap.size )
                            continue;
                        flowOf[y] = flowPhase;
                        const auto flows = [=]( const int x ) { /* under the ragged edge of the dark it is seen too */
                            const Tile & t = theMap.at( x, y, camZ );
                            return ( flowTile( t.terrain ) >= 0 || flowRiver( t.river ) >= 0 ) && !( some && edgeOf( x, y ) == 255 );
                        };
                        for ( int x = std::max( 0, camX >> 5 ); x <= right; ++x ) {
                            const int from = x;
                            while ( x <= right && flows( x ) )
                                ++x;
                            if ( x > from )
                                touchMap( from * 32 - camX + MAP_X, y * 32 - camY + MAP_Y, x * 32 - camX + MAP_X, ( y + 1 ) * 32 - camY + MAP_Y );
                        }
                    }
                if ( clockMs - flowSince < FLOW_MS || flowRow < rows )
                    break;
                flowSince += FLOW_MS;
                flowRow = 0;
                flowPhase = static_cast<uint8_t>( ( flowPhase + 1 ) % FLOW_ROUND );
            }
        }

        bool loadAdventure( const Archives & a, const char * mapFile )
        {
            if ( !theMap.load( mapFile ) )
                return false;
            loadingStep( 1, 10 );
            if ( worldStart( theMap, a.pictures, static_cast<uint32_t>( nowUs() ) ) ) {
                loadingStep( 2, 10 );
                worldLands( a.sprites );
                if ( saved && !worldLoad( saved, savedBytes ) )
                    return false;
                archives = &a;
                loadHeroes();
                arrows = spriteLoad( a.sprites, "adag.def" );
                darkness = spriteLoad( a.sprites, "tshrc.def" );
                edges = spriteLoad( a.sprites, "tshre.def" );
                stone = spriteLoad( a.sprites, "edg.def" );
            }
            loadingStep( 3, 10 );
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
            Sprite * const flowing[FLOWS] = { used[8] ? terrain[8] : nullptr, used[7] ? terrain[7] : nullptr, rivers[1], rivers[3], rivers[4] };
            for ( int i = 0; i < FLOWS; ++i )
                if ( ( flow[i].s = flowing[i] ) )
                    flow[i].s->flows = true;
            pits = false;
            for ( int i = 0; i < theMap.things && !pits; ++i )
                pits = theMap.kind[theMap.thing[i].kind].id == 57 || theMap.kind[theMap.thing[i].kind].id == 36;
            for ( int i = 0; i < 8; ++i ) {
                static const char * const PITS[8] = { "avlhold0.def", "avlhlds0.def", "avlholg0.def", "avlhlsn0.def", "avlhols0.def", "avlholr0.def", "avlholx0.def", "avlholl0.def" };
                pit[i] = pits && used[i] ? spriteLoad( a.sprites, PITS[i] ) : nullptr;
            }
            /* only what stands on the map: a template may be listed and not used */
            for ( int i = 0; i < theMap.things; ++i ) {
                Kind & k = theMap.kind[theMap.thing[i].kind];
                if ( !k.sprite && k.id != 34 && k.id != 70 && k.id != 26 ) /* heroes are drawn by themselves; an event is not seen, its picture is the editor's */
                    k.sprite = spriteLoad( a.sprites, k.def );
                loadingStep( 4 * theMap.things + 5 * i, 10 * theMap.things );
            }
            loadingStep( 9, 10 );
            liveryOf( a.pictures, worldPlays() ? world().player : -1 );
            if ( !back.load( a.pictures, "advmap.pcx" ) )
                return false;
            bar.load( a.pictures, "aresbar.pcx" );
            if ( !panelLoad( a ) )
                return false;
            mini = static_cast<uint8_t *>( bigAlloc( MINI * MINI ) );
            viewSet( 0, 0, 0 );
            if ( worldPlays() ) {
                viewHero();
                return true;
            }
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

        /* on the small map, in the map's own palette: a town's is there when its lookout tower is built. Then where one cannot go */
        uint8_t ground[10], closed[10], livery[8];
        bool miniOld;        /* something of it is another now */
        uint32_t miniHeroes; /* where they stood when it was made */
        uint32_t miniMs;
        void miniColours()
        {
            static const uint8_t colours[2][10][3] = {
                { { 82, 56, 8 }, { 222, 207, 140 }, { 0, 65, 0 }, { 181, 199, 198 }, { 74, 134, 107 }, { 132, 113, 49 }, { 132, 48, 0 }, { 74, 73, 74 }, { 8, 81, 148 }, { 0, 0, 0 } },
                { { 57, 40, 8 }, { 165, 158, 107 }, { 0, 48, 0 }, { 140, 158, 156 }, { 33, 89, 66 }, { 99, 81, 33 }, { 90, 8, 0 }, { 41, 40, 41 }, { 8, 81, 148 }, { 0, 0, 0 } }
            };
            for ( int i = 0; i < 10; ++i ) {
                ground[i] = paletteNearest( colours[0][i][0], colours[0][i][1], colours[0][i][2] );
                closed[i] = paletteNearest( colours[1][i][0], colours[1][i][1], colours[1][i][2] );
            }
            for ( int i = 0; i < 8; ++i )
                livery[i] = static_cast<uint8_t>( PAL_PLAYER + i );
        }
        uint32_t heroesStand()
        {
            uint32_t sum = 0;
            for ( int i = 0; i < world().heroes; ++i )
                sum = sum * 16777619u + ( world().list[i].x | world().list[i].y << 8 | world().list[i].z << 16 | world().list[i].owner << 24 ) + 1;
            return sum;
        }
        /* the ground, and in the colour of its owner whatever has one: the towns, the mines, the heroes. true: it is another */
        bool makeMini()
        {
            miniOld = false;
            miniHeroes = heroesStand();
            miniMs = clockMs;
            const int size = theMap.size;
            uint8_t * const tiles = mini ? static_cast<uint8_t *>( bigAlloc( static_cast<uint32_t>( size * size ) ) ) : nullptr;
            if ( !tiles )
                return false;
            for ( int y = 0; y < size; ++y )
                for ( int x = 0; x < size; ++x ) {
                    const int soil = worldSeen( x, y, camZ ) ? theMap.at( x, y, camZ ).terrain % 10 : 9;
                    tiles[y * size + x] = soil == 9 ? uint8_t( PAL_BLACK ) : worldClosed( x, y, camZ ) ? closed[soil] : ground[soil];
                }
            const auto mark = [&]( const int x, const int y, const int owner ) {
                if ( x >= 0 && y >= 0 && x < size && y < size && worldSeen( x, y, camZ ) )
                    tiles[y * size + x] = livery[owner & 7];
            };
            for ( int i = 0; i < theMap.things; ++i ) {
                const Thing & t = theMap.thing[i];
                if ( t.owner >= 8 || t.z != camZ )
                    continue;
                const Kind & k = theMap.kind[t.kind];
                for ( int r = 0; r < 6; ++r )
                    for ( int c = 0, all = k.block[r] | k.visit[r]; all >> c; ++c )
                        if ( all >> c & 1 )
                            mark( t.x - c, t.y - r, t.owner );
            }
            for ( int i = 0; i < world().heroes; ++i )
                if ( const Hero & h = world().list[i]; h.z == camZ )
                    mark( h.x, h.y, h.owner );
            bool other = false;
            for ( int y = 0, was = -1; y < MINI; ++y ) {
                uint8_t row[MINI];
                const int ty = y * size / MINI;
                if ( ty == was )
                    memcpy( row, mini + ( y - 1 ) * MINI, MINI );
                else
                    for ( int x = 0; x < MINI; ++x )
                        row[x] = tiles[ty * size + x * size / MINI];
                was = ty;
                other |= memcmp( mini + y * MINI, row, MINI ) != 0;
                memcpy( mini + y * MINI, row, MINI );
            }
            bigFree( tiles );
            return other;
        }
        void miniStep() /* before the picture; while the others play not at each step of theirs */
        {
            if ( !miniOld && heroesStand() == miniHeroes )
                return;
            if ( worldTurning() && clockMs - miniMs < 250 ) {
                miniOld = true;
                return;
            }
            if ( makeMini() )
                touch( MINI_X, MINI_Y, MINI, MINI );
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

        /* ---- what the player has not seen ---- */
        /* a tile's frame of the edges, by which of its neighbours are seen (after VCMI's table): bits from the lower
         * left one along the rows upwards. 128: mirrored; 255: all is dark there */
        const uint8_t EDGE[256] = {
            255, 150,   4,   4,  22,  23,   4,   4, 130, 130, 140, 140, 153, 153, 140, 140,
              3,  25,  12,  12,   3,  25,  12,  12,   9,   9,   6,   6,   9,   9,   6,   6,
            143, 144, 158, 158, 145, 147, 158, 158, 130, 130, 140, 140, 153, 153, 140, 140,
             26, 160,  28,  28,  26, 160,  28,  28,   9,   9,   6,   6,   9,   9,   6,   6,
              0, 152,  29,  29,  24,  33,  29,  29, 141, 141,   7,   7, 155, 155,   7,   7,
             13,  27, 135, 135,  13,  27, 135, 135,   8,   8,  10,  10,   8,   8,  10,  10,
              0, 152,  29,  29,  24,  33,  29,  29, 141, 141,   7,   7, 155, 155,   7,   7,
             13,  27, 135, 135,  13,  27, 135, 135,   8,   8,  10,  10,   8,   8,  10,  10,
             15,  17,  30,  30,  16,  19,  30,  30, 154, 154, 156, 156,  32,  32, 156, 156,
              2,  25,  12,  12,   2,  25,  12,  12,   9,   9,   6,   6,   9,   9,   6,   6,
             18, 148,  31,  31,  20,  21,  31,  31, 154, 154, 156, 156,  32,  32, 156, 156,
             26, 160,  28,  28,  26, 160,  28,  28,   9,   9,   6,   6,   9,   9,   6,   6,
              0, 152,  29,  29,  24,  33,  29,  29, 141, 141,   7,   7, 155, 155,   7,   7,
             13,  27, 135, 135,  13,  27, 135, 135,   8,   8,  10,  10,   8,   8,  10,  10,
              0, 152,  29,  29,  24,  33,  29,  29, 141, 141,   7,   7, 155, 155,   7,   7,
             13,  27, 135, 135,  13,  27, 135, 135,   8,   8,  10,  10,   8,   8,  10,  10
        };
        /* 254: it is seen */
        int edgeOf( const int x, const int y )
        {
            const auto seen = [x, y]( const int dx, const int dy ) { return worldSeen( x + dx, y + dy, camZ ); };
            if ( seen( 0, 0 ) )
                return 254;
            const bool down = seen( 0, 1 ), left = seen( -1, 0 ), right = seen( 1, 0 ), up = seen( 0, -1 );
            return EDGE[( down || left || seen( -1, 1 ) ) | down << 1 | ( down || right || seen( 1, 1 ) ) << 2 | left << 3 | right << 4 | ( left || up || seen( -1, -1 ) ) << 5
                        | up << 6 | ( right || up || seen( 1, -1 ) ) << 7];
        }

        /* no tile that the thing's picture is on is seen, nor one beside them */
        bool hidden( const Thing & t, const Sprite & s )
        {
            for ( int y = t.y - ( s.fullH - 1 ) / 32 - 1; y <= t.y + 1; ++y )
                for ( int x = t.x - ( s.fullW - 1 ) / 32 - 1; x <= t.x + 1; ++x )
                    if ( worldSeen( x, y, t.z ) )
                        return false;
            return true;
        }

        bool visited( const Kind & k ) /* it is a place to come to */
        {
            for ( const uint8_t row : k.visit )
                if ( row )
                    return true;
            return false;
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
                if ( wild && visited( theMap.kind[t.kind] ) )
                    continue;
                if ( s && s->group[0].count && !( darkness && !wild && ( !bare || visited( theMap.kind[t.kind] ) ) && hidden( t, *s ) ) ) {
                    int at = visibleCount++;
                    /* the newcomers behind what is before them; of a row the trees and the mountains first, then the places to come
                     * to. Else the map's own are in order already, and their numbers are in the saved games */
                    const bool late = worldNewcomer( i ), scenery = !late && !visited( theMap.kind[t.kind] );
                    for ( ; at && ( late || scenery ); --at ) {
                        const Thing & o = theMap.thing[visible[at - 1].thing];
                        const Kind & ok = theMap.kind[o.kind];
                        if ( late ? ok.priority || o.y <= t.y : ok.priority != theMap.kind[t.kind].priority || o.y != t.y || !visited( ok ) )
                            break;
                        visible[at].thing = visible[at - 1].thing;
                    }
                    visible[at].thing = static_cast<uint16_t>( i );
                }
            }
        }

        void spot( const int x, const int y, const int w, const int h )
        {
            if ( x + w <= shown.x || y + h <= shown.y || x >= shown.x + MAP_W || y >= shown.y + MAP_H )
                return;
            if ( spotCount < 64 )
                spots[spotCount++] = { static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( w ), static_cast<int16_t>( h ) };
            else
                touchAll();
        }

        /* a piece of the map's window */
        void touchMap( const int left, const int top, const int right, const int bottom )
        {
            const int l = std::max( left, MAP_X ), t = std::max( top, MAP_Y );
            touch( l, t, std::min( right, MAP_X + MAP_W ) - l, std::min( bottom, MAP_Y + MAP_H ) - t );
        }

        void placeActor( Sprite * s, const int group, const bool mirror, const int phase, const int x, const int y, const int owner )
        {
            const Group * g = s ? s->find( group ) : nullptr;
            if ( !g || !g->count )
                return;
            Actor & v = actor[actors++];
            v.s = s;
            v.frame = static_cast<uint16_t>( g->first + phase % g->count );
            v.thing = mirror;
            v.owner = static_cast<uint8_t>( owner );
            const Frame & f = s->frame[v.frame];
            v.x = static_cast<int16_t>( x );
            v.y = static_cast<int16_t>( y );
            v.left = static_cast<int16_t>( x + ( mirror ? s->fullW - f.x - f.w : f.x ) );
            v.top = static_cast<int16_t>( y + f.y );
            v.right = static_cast<int16_t>( v.left + f.w );
            v.bottom = static_cast<int16_t>( v.top + f.h );
        }

        /* two for each hero, the flag and then the hero; the farther ones first */
        void placeActors()
        {
            actors = 0;
            if ( !worldPlays() )
                return;
            const auto behind = [&]( const int from, const int row ) { /* what they are drawn before */
                int before = 0;
                for ( ; before < visibleCount; ++before ) {
                    const Thing & t = theMap.thing[visible[before].thing];
                    if ( !theMap.kind[t.kind].priority && t.y > row )
                        break;
                }
                for ( int k = from; k < actors; ++k )
                    actor[k].before = before, actor[k].row = static_cast<uint8_t>( row );
            };
            static const int8_t DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
            const World & w = world();
            constexpr int MOST = WANDERING + SHOWN + BOATS, FREE = 1000, THEIRS = 500;
            int list[MOST], rows[MOST], n = 0;
            const auto sorted = [&]( const int number, const int row ) {
                int at = n++;
                for ( ; at && rows[at - 1] > row; --at ) {
                    rows[at] = rows[at - 1];
                    list[at] = list[at - 1];
                }
                rows[at] = row;
                list[at] = number;
            };
            const WorldBoat * boats;
            for ( int i = 0, all = worldBoats( boats ); i < all; ++i ) /* only those in the view */
                if ( const WorldBoat & o = boats[i]; o.z == camZ && worldSeen( o.x, o.y, o.z ) && ( o.x + 2 ) * 32 > camX && ( o.x - 1 ) * 32 < camX + MAP_W && ( o.y + 1 ) * 32 > camY && ( o.y - 1 ) * 32 < camY + MAP_H )
                    sorted( FREE + i, o.y );
            int who[WANDERING];
            for ( int i = 0, all = worldWanderers( who ); i < all; ++i ) {
                const int number = who[i];
                const Hero & h = w.list[number];
                if ( h.z != camZ || !( h.boat ? boatSprite[( h.boat - 1 ) % 3] : heroSprite[h.type % HERO_TYPES] ) )
                    continue;
                const int row = h.y + ( h.done && DY[h.dir] > 0 );
                sorted( number, row );
            }
            for ( int i = 0, some = 0; i < figures && some < SHOWN; ++i )
                if ( const Stranger & o = figure[i]; o.z == camZ && ( o.x + 3 ) * 32 > camX && ( o.x - 2 ) * 32 < camX + MAP_W && ( o.y + 2 ) * 32 > camY && ( o.y - 2 ) * 32 < camY + MAP_H ) {
                    sorted( THEIRS + i, o.y + ( o.done && DY[o.dir] > 0 ) );
                    ++some;
                }
            for ( int i = 0; i < n; ++i ) {
                if ( list[i] >= FREE ) {
                    const WorldBoat & o = boats[list[i] - FREE];
                    const bool mirror = o.dir > 4;
                    const int first = actors;
                    placeActor( boatSprite[o.type % 3], mirror ? 8 - o.dir : o.dir, mirror, 0, ( o.x - 1 ) * 32 - camX + MAP_X, ( o.y - 1 ) * 32 - camY + MAP_Y, w.player );
                    behind( first, rows[i] );
                    continue;
                }
                Stranger h;
                if ( list[i] >= THEIRS )
                    h = figure[list[i] - THEIRS];
                else {
                    const Hero & o = w.list[list[i]];
                    h = { o.x, o.y, o.z, o.dir, o.type, w.player, o.boat, o.walking, o.done, o.id };
                }
                const bool mirror = h.dir > 4, follow = follows && ( worldTurning() || worldReplaying() ? h.walking : list[i] == w.now );
                const int group = ( mirror ? 8 - h.dir : h.dir ) + ( h.walking ? 5 : 0 ), first = actors;
                /* against the exact view: the drawn one goes in fives, and the hero would tremble */
                const int x = ( h.x - 1 ) * 32 + DX[h.dir] * h.done - ( follow ? exactX : camX ) + MAP_X;
                const int y = ( h.y - 1 ) * 32 + DY[h.dir] * h.done - ( follow ? exactY : camY ) + MAP_Y;
                const int flutter = static_cast<int>( clockMs / 100 ), type = ( h.boat - 1 ) % 3;
                if ( h.boat ) {
                    placeActor( boatFlag[type][h.owner & 7], group, mirror, flutter, x, y, h.owner );
                    placeActor( boatSprite[type], group, mirror, h.done / 4, x, y, h.owner );
                    placeActor( foam[type], group, mirror, h.done / 4, x, y, h.owner );
                }
                else {
                    placeActor( flagSprite[h.owner & 7], group, mirror, flutter, x, y, h.owner );
                    placeActor( heroSprite[h.type % HERO_TYPES], group, mirror, h.done / 4, x, y, h.owner );
                }
                behind( first, rows[i] );
            }
        }

        /* what of the game changed since the last picture, but for the map's things */
        void touchGame()
        {
            for ( int i = 0; i < spotCount; ++i ) {
                const int x = spots[i].x - camX + MAP_X, y = spots[i].y - camY + MAP_Y;
                touchMap( x, y, x + spots[i].w, y + spots[i].h );
            }
            spotCount = 0;
            const int dx = shown.x - camX, dy = shown.y - camY;
            for ( int i = 0; i < std::max( actors, shown.actors ); ++i ) {
                const Actor &a = actor[i], &b = shownActor[i];
                const bool is = i < actors, was = i < shown.actors;
                if ( is && was && a.x == b.x + dx && a.y == b.y + dy && a.frame == b.frame && a.thing == b.thing && a.s == b.s && a.owner == b.owner && a.row == b.row )
                    continue;
                if ( is )
                    touchMap( a.left, a.top, a.right, a.bottom );
                if ( was )
                    touchMap( b.left + dx, b.top + dy, b.right + dx, b.bottom + dy );
            }
            for ( int i = 0; i < actors; ++i )
                shownActor[i] = actor[i];
            shown.actors = actors;

            const World & w = world();
            char now[sizeof line];
            if ( typeLine()[0] )
                snprintf( now, sizeof now, "%s", typeLine() );
            else if ( w.messageMs )
                snprintf( now, sizeof now, "%s", w.message );
            else if ( hint[0] || !worldPlays() || w.now == MOST_HEROES )
                snprintf( now, sizeof now, "%s", hint[0] ? hint : theMap.name );
            else
                snprintf( now, sizeof now, "%s: movement %d of %d", theMap.name, w.hero().points, w.hero().most );
            if ( strcmp( now, line ) ) {
                strcpy( line, now );
                touch( 0, 553, 610, 20 );
            }
            if ( memcmp( shown.have, w.have, sizeof shown.have ) || shown.day != w.day ) {
                memcpy( shown.have, w.have, sizeof shown.have );
                shown.day = w.day;
                touch( 0, 572, GAME_W, 28 );
            }
        }

        /* from the first one on, those before this thing; gives the next one */
        int drawActors( const Band & b, int i, const int thing )
        {
            for ( ; i < actors && actor[i].before <= thing; ++i ) {
                const Actor & v = actor[i];
                if ( v.top >= b.y + b.h || v.bottom <= b.y || v.left >= b.x + b.w || v.right <= b.x )
                    continue;
                Look look;
                look.mirrorX = v.thing;
                look.flag = static_cast<uint8_t>( PAL_PLAYER + ( v.owner & 7 ) );
                draw( b, *v.s, v.frame, v.x, v.y, look );
            }
            return i;
        }

        /* the arrows: see docs/plan.md for the order of the frames */
        void drawPath( const Band & b )
        {
            const World & w = world();
            if ( shrinking || !arrows || arrows->frames < 50 || !worldPlays() || worldTurning() || w.hero().z != camZ )
                return;
            for ( int i = w.hero().at; i < w.hero().steps; ++i ) {
                const Step & s = w.hero().path[i];
                if ( s.dir == UNFOUND )
                    continue;
                const int x = s.x * 32 - camX + MAP_X, y = s.y * 32 - camY + MAP_Y;
                if ( x >= b.x + b.w || y >= b.y + b.h || x + 32 <= b.x || y + 32 <= b.y )
                    continue;
                int frame = 0;
                if ( i + 1 < w.hero().steps ) {
                    const int out = w.hero().path[i + 1].dir, turn = ( out - s.dir + 8 ) & 7;
                    /* the straight one, or the curve that ends the same way */
                    if ( !turn )
                        frame = 9 + out;
                    else if ( turn > 4 ) {
                        const int in = ( out + 1 ) & 7;
                        frame = in ? in : 8;
                    }
                    else {
                        const int in = ( out + 7 ) & 7;
                        frame = in == 7 ? 17 : 18 + in;
                    }
                }
                draw( b, *arrows, frame + ( s.turn ? 25 : 0 ), x, y );
            }
        }

        void drawBars( const Band & b )
        {
            textDraw( b, 10, 556, line, PAL_WHITE );
            if ( !worldPlays() )
                return;
            resourcesDraw( b, 36, 85, 610, 180 );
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
            if ( shrinking )
                return;
            placeActors();
            flowStep();
            miniStep();
            touchGame();
            panelStep( camZ, clockMs );
        }

        /* which picture of the stone lies on a tile beside the map: four of each side and a corner each, the bare stone further off */
        uint8_t stoneOf( const int x, const int y )
        {
            const int n = theMap.size, i = x & 3, k = y & 3;
            const bool left = x == -1, right = x == n, top = y == -1, bottom = y == n;
            if ( x < -1 || y < -1 || x > n || y > n )
                return static_cast<uint8_t>( i + 4 * k );
            if ( top || bottom )
                return static_cast<uint8_t>( left ? top ? 16 : 19 : right ? top ? 17 : 18 : ( top ? 20 : 28 ) + i );
            return static_cast<uint8_t>( ( right ? 24 : 32 ) + k );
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
            /* what each tile lacks */
            static uint8_t edge[MAP_H / 32 + 3][MAP_W / 32 + 3];
            const bool some = darkness && edges && !bare;
            for ( int y = y0; some && y <= y1; ++y )
                for ( int x = x0; x <= x1; ++x )
                    edge[y - y0][x - x0] = static_cast<uint8_t>( edgeOf( x, y ) );
            const auto black = [&]( const int x, const int y ) { return some && edge[y - y0][x - x0] == 255; };
            for ( int y = std::max( 0, y0 ); y <= std::min( y1, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    if ( black( x, y ) )
                        continue;
                    const Tile & t = theMap.at( x, y, camZ );
                    if ( const int f = flowTile( t.terrain ); f >= 0 )
                        flowTo( flow[f], shrinking ? 0 : flowOf[y] );
                    if ( const int f = flowRiver( t.river ); f >= 0 )
                        flowTo( flow[f], shrinking ? 0 : flowOf[y] );
                    drawTile( b, terrain[t.terrain % 10], t.view, x * 32 - ox, y * 32 - oy, t.mirror );
                    if ( t.river && !wild )
                        drawTile( b, rivers[t.river % 5], t.riverDir, x * 32 - ox, y * 32 - oy, t.mirror >> 2 );
                }
            /* roads lie half a tile lower */
            for ( int y = std::max( 0, ( b.y + oy - 16 ) >> 5 ); y <= std::min( ( b.y + b.h - 17 + oy ) >> 5, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const Tile & t = theMap.at( x, y, camZ );
                    if ( t.road && !wild )
                        drawTile( b, roads[t.road & 3], t.roadDir, x * 32 - ox, y * 32 - oy + 16, t.mirror >> 4 );
                }
            if ( pits && !wild ) { /* those who looked for the grail left them */
                const uint8_t ( *at )[3];
                for ( int i = 0, n = worldHoles( at ); i < n; ++i )
                    if ( Sprite * const s = at[i][2] == camZ ? pit[theMap.at( at[i][0], at[i][1], camZ ).terrain & 7] : nullptr )
                        draw( b, *s, 0, ( at[i][0] + 1 ) * 32 - ox - s->fullW, ( at[i][1] + 1 ) * 32 - oy - s->fullH );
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
            int there = 0, flags = 0;
            const Visible * flagged[12];
            for ( int i = 0; i < closeCount; ++i ) {
                there = drawActors( b, there, close[i] );
                const Visible * v = &visible[close[i]];
                if ( v->top >= bottom || v->bottom <= b.y || v->left >= right || v->right <= b.x )
                    continue;
                const Thing & t = theMap.thing[v->thing];
                Look look;
                look.flag = static_cast<uint8_t>( t.owner < 8 ? PAL_PLAYER + t.owner : PAL_NEUTRAL );
                draw( b, *theMap.kind[t.kind].sprite, v->frame, v->x, v->y, look );
                /* the original lets a tree before a mine hide its flag: then nobody sees whose it is. Here the flag is over the
                 * trees and the mountains, only where they are, and the heroes before it are still over it */
                if ( visited( theMap.kind[t.kind] ) ) {
                    if ( t.owner < 8 && flags < static_cast<int>( sizeof flagged / sizeof flagged[0] ) )
                        flagged[flags++] = v;
                    continue;
                }
                for ( int k = 0; k < flags; ++k ) {
                    const Visible & f = *flagged[k];
                    const int l = std::max( v->left, f.left ), u = std::max( v->top, f.top );
                    const int r = std::min( v->right, f.right ), d = std::min( v->bottom, f.bottom );
                    if ( l < r && u < d )
                        flagOver( b.cut( l, u, r - l, d - u ), *theMap.kind[theMap.thing[f.thing].kind].sprite, f.frame, f.x, f.y,
                                  static_cast<uint8_t>( PAL_PLAYER + theMap.thing[f.thing].owner ) );
                }
            }
            drawActors( b, there, visibleCount );
            /* the map's edge cuts a high picture, and a mine's flag may be on the top of it: it is seen at the edge then */
            for ( int i = 0; i < closeCount && b.y < 32 - oy; ++i ) {
                const Visible & v = visible[close[i]];
                const Thing & t = theMap.thing[v.thing];
                if ( v.y < -oy && v.left < right && v.right > b.x )
                    flagInside( b, *theMap.kind[t.kind].sprite, v.frame, v.x, v.y, static_cast<uint8_t>( t.owner < 8 ? PAL_PLAYER + t.owner : PAL_NEUTRAL ), -oy );
            }
            for ( int y = std::max( 0, y0 ); some && y <= std::min( y1, theMap.size - 1 ); ++y )
                for ( int x = std::max( 0, x0 ); x <= std::min( x1, theMap.size - 1 ); ++x ) {
                    const int e = edge[y - y0][x - x0];
                    if ( e == 255 ) /* any of its pictures, but always the same */
                        drawTile( b, darkness, static_cast<uint8_t>( ( ( x * 997 ) ^ ( y * 1009 ) ) / 101 % darkness->frames ), x * 32 - ox, y * 32 - oy, 0 );
                    else if ( e != 254 )
                        drawTile( b, edges, static_cast<uint8_t>( e & 127 ), x * 32 - ox, y * 32 - oy, e >> 7 );
                }
            /* beside the map is the stone, and nothing of the things at its edge */
            const int l = std::clamp( -ox - b.x, 0, b.w ), r = std::clamp( theMap.size * 32 - ox - b.x, 0, b.w );
            const int t = std::clamp( -oy - b.y, 0, b.h ), e = std::clamp( theMap.size * 32 - oy - b.y, 0, b.h );
            for ( int i = 0; i < b.h; ++i ) {
                uint8_t * const row = b.px + i * b.stride;
                const bool in = i >= t && i < e;
                memset( row, PAL_BLACK, in ? l : b.w );
                if ( in )
                    memset( row + r, PAL_BLACK, b.w - r );
            }
            if ( stone && !shrinking && ( x0 < 0 || y0 < 0 || x1 >= theMap.size || y1 >= theMap.size ) )
                for ( int y = y0; y <= y1; ++y )
                    for ( int x = x0; x <= x1; ++x )
                        if ( x < 0 || y < 0 || x >= theMap.size || y >= theMap.size )
                            drawTile( b, stone, stoneOf( x, y ), x * 32 - ox, y * 32 - oy, 0 );
            drawPath( b );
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
        wordsFrom( &pictures );
        return pictures.open( name );
    }

    void screenDrop()
    {
        now = SCREENS;
        liveryOf( Lod(), -1 );
        cover = nullptr;
        window = {};
        panelDrop();
        worldDrop();
        theMap.drop();
        for ( Sprite *& s : heroSprite )
            s = nullptr;
        for ( int i = 0; i < 3; ++i )
            boatSprite[i] = foam[i] = nullptr;
        memset( boatFlag, 0, sizeof boatFlag );
        memset( flagSprite, 0, sizeof flagSprite );
        boatTried = boatFlagTried = flagTried = 0;
        figures = 0;
        arrows = darkness = edges = stone = nullptr;
        shows = showing = 0;
        showMs = 0;
        replays = false;
        archives = nullptr;
        heroTried = 0;
        actors = spotCount = 0;
        follows = false;
        hint[0] = 0;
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
        for ( Flow & f : flow )
            f.s = nullptr;
        for ( Sprite *& s : rivers )
            s = nullptr;
        spritesDrop();
        touchAll();
    }

    static uint32_t taken; /* the cache's size when a loading took it, till it is given again */
    static bool giveWay( int step );

    bool screenLoad( const Archives & a, const Screen s, const char * mapFile, const bool withMix )
    {
        makeRoom = giveWay;
        taken = 0;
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
        inksCount();
        paletteEnd( withMix );
        inksFind();
        const uint64_t t2 = nowUs();
        spritesRemap();
        back.remap();
        bar.remap();
        extra.remap();
        panelRemap();
        stats.remapUs += nowUs() - t2;
        clockMs = 0;
        now = s;
        if ( s == ADVENTURE ) {
            miniColours();
            makeMini();
            flowBegin();
            loadingStep( 1, 1 );
        }
        return true;
    }

    void sceneSaved( const uint8_t * save, const uint32_t n )
    {
        saved = save;
        savedBytes = n;
    }

    Screen screenNow()
    {
        return now;
    }

    const Map & map()
    {
        return theMap;
    }

    static void viewOf( const Hero & h );

    void screenStep( const uint32_t ms )
    {
        clockMs += ms;
        if ( now != ADVENTURE || !worldPlays() )
            return;
        if ( !cover )
            loadHeroes();
        if ( !cover && strangers )
            loadStrangers();
        const Hero & h = world().hero();
        const uint8_t x = h.x, y = h.y, z = h.z;
        const bool was = h.walking;
        worldStep( ms );
        figures = worldStrangers( figure );
        if ( shows && !cover ) { /* after the window that speaks of them */
            const bool first = !showing && !showMs;
            showMs += ms;
            if ( first || showMs >= SHOW_MS ) {
                showing += !first;
                showMs = 1;
                if ( showing == shows || h.walking ) {
                    shows = showing = 0;
                    showMs = 0;
                    viewHero();
                }
                else
                    viewSet( show[showing].x * 32 - 281, show[showing].y * 32 - 257, show[showing].z );
            }
        }
        static int seenX, seenY, seenZ; /* the view before the show */
        if ( worldReplaying() && !replays )
            seenX = viewX(), seenY = viewY(), seenZ = viewZ();
        else if ( replays && !worldReplaying() )
            viewSet( seenX, seenY, seenZ );
        replays = worldReplaying();
        static bool turned;
        if ( const Hero * const o = worldMover() )
            viewOf( *o );
        else if ( turned && !worldTurning() )
            viewHero();
        else if ( h.walking || was )
            viewHero();
        else if ( x != h.x || y != h.y || z != h.z )
            viewHero();
        turned = worldTurning();
        follows = h.walking || worldMover();
    }

    /* On a tile the view is in whole fives, and between two tiles it goes evenly: the hero stands
     * where it is drawn at both ends, without a jump. */
    void viewHero()
    {
        const Hero & h = world().hero();
        if ( h.z == NOWHERE ) {
            for ( int i = 0; i < worldTowns(); ++i ) /* nobody left: a town of his */
                if ( const Town & t = worldTown( i ); t.owner == world().player ) {
                    viewSet( t.x * 32 - 297, t.y * 32 - 273, t.z );
                    break;
                }
            return;
        }
        viewOf( h );
    }
    static void viewOf( const Hero & h )
    {
        static const int8_t DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
        const int most[2] = { ( theMap.size * 32 - MAP_W + 4 ) / 5 * 5, ( theMap.size * 32 - MAP_H + 4 ) / 5 * 5 };
        const auto rest = [&]( const int tile, const int axis ) {
            return std::max( 0, std::min( most[axis], ( tile * 32 + 16 - ( axis ? MAP_H : MAP_W ) / 2 ) / 5 * 5 ) );
        };
        const int x = rest( h.x, 0 ), y = rest( h.y, 1 );
        viewSet( x + ( rest( h.x + DX[h.dir], 0 ) - x ) * h.done / 32, y + ( rest( h.y + DY[h.dir], 1 ) - y ) * h.done / 32, h.z );
    }

    static void ( *spare )();
    static bool giveWay( const int step )
    {
        if ( step < 0 ) {
            if ( taken )
                cacheGive( taken );
        }
        else if ( !step )
            wordsDrop();
        else if ( step == 1 && spare )
            spare();
        else if ( step <= 2 && cacheSize() ) {
            taken = cacheSize();
            cacheSize( 0 );
        }
        else
            return step < 2;
        return true;
    }
    void sceneSpare( void ( *const drop )() )
    {
        spare = drop;
    }

    /* as much as there is, up to what is wanted; a megabyte is left for the windows */
    void cacheGive( uint32_t bytes )
    {
        makeRoom = giveWay;
        if ( cacheSize() && cacheSize() >= bytes )
            return; /* it was not taken */
        cacheSize( 0 ); /* a small one would only stand in the middle of the room for a large one */
        void * room = bigAlloc( 1024 * 1024 );
        if ( !room || !cacheSize( bytes ) ) { /* the texts may lie in the middle of it; they are read again when they are wanted */
            bigFree( room );
            wordsDrop();
            room = bigAlloc( 1024 * 1024 );
        }
        while ( bytes > 512 * 1024 && !cacheSize( bytes ) )
            bytes -= 256 * 1024;
        bigFree( room );
        for ( uint32_t least = 512 * 1024; !cacheSize() && least >= 128 * 1024; least -= 128 * 1024 )
            cacheSize( least ); /* nothing is drawn without any */
        taken = cacheSize() ? 0 : bytes; /* else once more before the next picture */
    }

    uint32_t cacheLend( const uint32_t need )
    {
        const uint32_t bytes = cacheSize() ? cacheSize() : taken;
        void * room = bigAlloc( need );
        if ( !room ) {
            wordsDrop();
            room = bigAlloc( need );
        }
        if ( !room && spare ) {
            spare();
            room = bigAlloc( need );
        }
        bigFree( room );
        if ( !room )
            cacheSize( 0 );
        return bytes;
    }

    Cover sceneCover()
    {
        return cover;
    }

    Cover sceneCover( const Cover draw )
    {
        const Cover was = cover;
        cover = draw;
        if ( window.w ) {
            touch( window.x, window.y, window.w, window.h );
            shown.left = true;
        }
        else
            touchAll();
        window = {};
        return was;
    }

    void sceneWindow( const Cover draw, const int x, const int y, const int w, const int h )
    {
        cover = draw;
        window = { x, y, w, h };
        touch( x, y, w, h );
    }

    Under sceneOver( const Cover draw, const int x, const int y, const int w, const int h )
    {
        const Under was = { cover, window.x, window.y, window.w, window.h, true };
        sceneWindow( draw, x, y, w, h );
        return was;
    }

    void sceneBack( const Under & was )
    {
        sceneCover( was.draw );
        window = { was.x, was.y, was.w, was.h };
    }

    const Image & sceneBar()
    {
        return bar;
    }

    bool tileAt( const int x, const int y, int & tx, int & ty )
    {
        if ( now != ADVENTURE || x < MAP_X || y < MAP_Y || x >= MAP_X + MAP_W || y >= MAP_Y + MAP_H )
            return false;
        tx = ( x - MAP_X + camX ) >> 5;
        ty = ( y - MAP_Y + camY ) >> 5;
        return tx >= 0 && ty >= 0 && tx < theMap.size && ty < theMap.size;
    }

    void sceneFrame( const int x, const int y, const int w, const int h )
    {
        seenFrame = { static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( w ), static_cast<int16_t>( h ) };
    }

    /* The map's own drawing, by windows of whole tiles, and each pixel of the small one is the mean of those it stands for. */
    void sceneShrunk( uint8_t * const to, const int stride, const int tx, const int ty, const int tw, const int th, const int size, const bool withoutDark )
    {
        constexpr int WIDE = 18, HIGH = 17, STEP = BAND_H < 16 ? 8 : 16; /* rows at a time */
        const int keptX = camX, keptY = camY, right = std::min( tx + tw, theMap.size ), bottom = std::min( ty + th, theMap.size );
        const bool whole = shown.whole;
        if ( !lent )
            return;
        static_assert( WIDE * 32 * STEP + WIDE * 16 * 6 <= GAME_W * BAND_H, "the sums lie behind the rows" );
        constexpr uint32_t SUMS = WIDE * 16 * 3 * sizeof( uint16_t );
        uint16_t( *const sum )[3] = reinterpret_cast<uint16_t( * )[3]>( lent + WIDE * 32 * STEP );
        shrinking = true;
        shown.whole = false; /* nothing is to be touched */
        bare = withoutDark;
        actors = 0;
        for ( int y0 = ty; y0 < bottom; y0 += HIGH )
            for ( int x0 = tx; x0 < right; x0 += WIDE ) {
                const int w = std::min( WIDE, right - x0 ), h = std::min( HIGH, bottom - y0 );
                camX = x0 * 32;
                camY = y0 * 32;
                stale = true;
                placeVisible();
                alive();
                uint8_t * out = to + ( y0 - ty ) * size * stride + ( x0 - tx ) * size;
                int row = 0; /* of the small one, in its tile */
                memset( sum, 0, SUMS );
                for ( int y = 0; y < h * 32; y += STEP ) {
                    drawMap( { lent, w * 32, MAP_X, MAP_Y + y, w * 32, STEP } );
                    for ( int i = 0; i < STEP; ++i ) {
                        const uint8_t * p = lent + i * w * 32;
                        const int in = ( y + i ) % 32;
                        for ( int k = 0; k < w; ++k )
                            for ( int c = 0, from = 0; c < size; ++c ) {
                                uint16_t * const s = sum[k * size + c];
                                for ( const int end = ( c + 1 ) * 32 / size; from < end; ++from, ++p ) {
                                    s[0] += palette[*p][0];
                                    s[1] += palette[*p][1];
                                    s[2] += palette[*p][2];
                                }
                            }
                        if ( in + 1 < ( row + 1 ) * 32 / size )
                            continue;
                        const int rows = ( row + 1 ) * 32 / size - row * 32 / size;
                        for ( int c = 0; c < w * size; ++c ) {
                            const int at = c % size, n = 8 * rows * ( ( at + 1 ) * 32 / size - at * 32 / size );
                            out[c] = blendTo[sum[c][0] / n << 10 | sum[c][1] / n << 5 | sum[c][2] / n];
                        }
                        out += stride;
                        row = ( row + 1 ) % size;
                        memset( sum, 0, w * size * sizeof sum[0] );
                    }
                }
            }
        camX = keptX;
        camY = keptY;
        shown.whole = whole;
        shrinking = bare = false;
        stale = true;
    }

    void sceneBare( uint8_t * const to, const int stride, const int x, const int y, const int z, const int w, const int h )
    {
        const int keptX = camX, keptY = camY, keptZ = camZ;
        const bool whole = shown.whole;
        if ( !lent )
            return;
        shrinking = bare = wild = true;
        shown.whole = false; /* nothing is to be touched */
        actors = 0;
        camX = x;
        camY = y;
        camZ = z;
        stale = true;
        placeVisible();
        for ( int from = 0; from < h; from += BAND_H ) {
            const int rows = std::min( BAND_H, h - from );
            drawMap( { lent, w, MAP_X, MAP_Y + from, w, rows } );
            for ( int i = 0; i < rows; ++i )
                memcpy( to + ( from + i ) * stride, lent + i * w, w );
            alive();
        }
        camX = keptX;
        camY = keptY;
        camZ = keptZ;
        shown.whole = whole;
        shrinking = bare = wild = false;
        stale = true;
    }

    int pointerFrame( const int x, const int y )
    {
        constexpr int SIDE = 4;
        if ( now == ADVENTURE && !cover && ( worldTurning() || worldReplaying() ) )
            return 1; /* the hourglass */
        if ( now != ADVENTURE || cover || world().hero().walking )
            return 0;
        const int right = ( x > GAME_W - 1 - SIDE ) - ( x < SIDE ), down = ( y > GAME_H - 1 - SIDE ) - ( y < SIDE );
        if ( right || down ) {
            static const uint8_t scroll[3][3] = { { 39, 32, 33 }, { 38, 0, 34 }, { 37, 36, 35 } };
            return scroll[down + 1][right + 1];
        }
        int tx, ty, turn;
        if ( !tileAt( x, y, tx, ty ) )
            return 0;
        const Aim aim = worldLook( tx, ty, camZ, turn );
        const int later = std::min( turn, 3 ) * 6; /* with a 2, a 3, a 4+ */
        switch ( aim ) {
        case AIM_HERO:
            return 2;
        case AIM_TOWN:
            return 3;
        case AIM_MOVE:
            return 4 + later;
        case AIM_ATTACK:
            return 5 + later;
        case AIM_VISIT:
            return 9 + later;
        case AIM_MEET:
            return 8 + later;
        case AIM_SAIL:
            return 6 + later;
        case AIM_LAND:
            return 7 + later;
        case AIM_FLOATING:
            return 28 + later / 6;
        default:
            return 0;
        }
    }

    void pointerSpot( const int frame, int & x, int & y )
    {
        static const uint8_t kind[10][2] = { { 0, 0 }, { 0, 0 }, { 12, 10 }, { 12, 12 }, { 15, 13 }, { 13, 13 }, { 16, 32 }, { 13, 16 }, { 8, 9 }, { 14, 16 } };
        static const uint8_t cast[2] = { 20, 20 };
        static const uint8_t scroll[8][2] = { { 6, 0 }, { 17, 0 }, { 21, 6 }, { 17, 17 }, { 6, 21 }, { 0, 17 }, { 0, 6 }, { 0, 0 } };
        const uint8_t * const p = frame < 32 ? kind[frame < 10 ? frame : frame < 28 ? 4 + ( frame - 4 ) % 6 : 6] : frame == 41 || frame == 42 ? cast : frame >= 32 && frame < 40 ? scroll[frame - 32] : kind[0];
        x = p[0];
        y = p[1];
    }

    void screenHint( const char * s )
    {
        snprintf( hint, sizeof hint, "%s", s );
    }

    void typeLine( const char * const s )
    {
        if ( !strcmp( s, typedNow ) )
            return;
        snprintf( typedNow, sizeof typedNow, "%s", s );
        touch( 0, 553, GAME_W, GAME_H - 553 );
    }
    const char * typeLine()
    {
        return typedNow;
    }

    void sceneThing( const int number )
    {
        worldChanges( number );
        miniOld = true;
        const Thing & t = theMap.thing[number];
        const Sprite * s = theMap.kind[t.kind].sprite;
        strangers |= !s && comes( number );
        if ( s && t.z == shown.z ) /* the view may be elsewhere now, and back when it is drawn */
            spot( ( t.x + 1 ) * 32 - s->fullW, ( t.y + 1 ) * 32 - s->fullH, s->fullW, s->fullH );
        stale = true;
    }

    void sceneTile( const int x, const int y )
    {
        spot( x * 32, y * 32, 32, 32 );
    }

    void sceneSeen( const int y, const int x0, const int x1, const int z )
    {
        stale = true;
        if ( now != ADVENTURE )
            return;
        miniOld = true; /* made anew before the next picture */
        if ( z == shown.z && ( y + 2 ) * 32 > shown.y && ( y - 1 ) * 32 < shown.y + MAP_H ) /* with the edges, which are beside */
            spot( ( x0 - 1 ) * 32, ( y - 1 ) * 32, ( x1 - x0 + 3 ) * 32, 96 );
    }

    void sceneShow( const int x, const int y, const int z )
    {
        if ( shows < MOST_SHOWS )
            show[shows++] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), static_cast<uint8_t>( z ) };
    }

    void viewSet( const int x, const int y, const int z )
    {
        const int oldX = camX >> 5, oldY = camY >> 5, oldZ = camZ;
        camZ = z < theMap.levels ? z : 0;
        /* as in the original: what is on the map can be in the middle, and around it is the stone. The least is a whole five */
        constexpr int LEFT = -( MAP_W / 2 / 5 * 5 ), TOP = -( MAP_H / 2 / 5 * 5 );
        exactX = std::max( LEFT, std::min( x, LEFT + theMap.size * 32 ) );
        exactY = std::max( TOP, std::min( y, TOP + theMap.size * 32 ) );
        camX = LEFT + ( exactX - LEFT ) / 5 * 5;
        camY = TOP + ( exactY - TOP ) / 5 * 5;
        if ( oldX != camX >> 5 || oldY != camY >> 5 || oldZ != camZ || !visibleCount )
            stale = true;
        if ( oldZ != camZ && now == ADVENTURE && makeMini() ) /* there and back before the next picture: nothing else would tell */
            touch( MINI_X, MINI_Y, MINI, MINI );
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
        if ( cover ) {
            cover( b );
            return;
        }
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
                const Spot f = seenFrame.w ? seenFrame : Spot{ static_cast<int16_t>( camX ), static_cast<int16_t>( camY ), MAP_W, MAP_H };
                frameDraw( m, MINI_X + f.x * MINI / side, MINI_Y + f.y * MINI / side, f.w * MINI / side, f.h * MINI / side, PAL_PLAYER + 7 );
            }
            panelDraw( b );
            drawBars( b );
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

    void sceneUnder( const Band & b, const Cover under )
    {
        const Cover over = cover;
        cover = under;
        const auto draw = [&b]( const int x, const int y, const int w, const int h ) {
            const Band p = b.cut( x, y, w, h );
            if ( !p.w || !p.h )
                return;
            const Later::Cover was = later.part;
            Later::Cover & c = later.part;
            c.set( x, y, w, h );
            c = { std::max( c.x0, was.x0 ), std::max( c.y0, was.y0 ), std::min( c.x1, was.x1 ), std::min( c.y1, was.y1 ) };
            drawPiece( p );
            c = was;
        };
        /* what the window hides is not drawn */
        const int right = window.x + window.w, bottom = window.y + window.h;
        if ( !window.w )
            drawPiece( b );
        else {
            draw( 0, 0, GAME_W, window.y );
            draw( 0, window.y, window.x, window.h );
            draw( right, window.y, GAME_W - right, window.h );
            draw( 0, bottom, GAME_W, GAME_H - bottom );
        }
        cover = over;
    }

    void screenDraw( const Band & b )
    {
        if ( now == ADVENTURE )
            placeVisible();
        drawPiece( b );
    }

    namespace
    {
        /* Five pixels into four, both ways, inside the five, so that a piece drawn alone gives the
         * same. The new pixels' middles lie at 1/8, 11/8, 21/8 and 31/8 of the old; the weights are a
         * wide cubic's in eighths: 7 2 -1, 5 4 -1 and their mirrors. Three channels go in one word. */
        inline uint32_t outer( const uint32_t a, const uint32_t b, const uint32_t c )
        {
            return ( a << 3 ) - a + ( b << 1 ) - c;
        }
        inline uint32_t inner( const uint32_t a, const uint32_t b, const uint32_t c )
        {
            return a + ( ( a + b ) << 2 ) - c;
        }

        constexpr uint32_t each( const uint32_t v )
        {
            return v << 20 | v << 10 | v;
        }

        /* a field in eighths, 0 to 511: beyond it bit 9 is set, and bit 8 too when below nothing */
        inline uint8_t blended( uint32_t v )
        {
            const uint32_t out = v & each( 0x200 );
            if ( __builtin_expect( out != 0, 0 ) ) {
                const uint32_t under = out & v << 1, above = out ^ under;
                v = ( v | ( above - ( above >> 9 ) ) ) & ~( under - ( under >> 9 ) );
            }
            return blendTo[( v >> 14 & 0x7C00 ) | ( v >> 9 & 0x3E0 ) | ( v >> 4 & 0x1F )];
        }

        uint8_t four[4][OUT_W];

        /* five rows into four[]. BLEND_LOW in each colour keeps the fields above nothing between the two
         * ways; it is taken off at the end, with a half for what the first way cut off */
        __attribute__( ( noinline ) ) void H3_FAST( scaleFive )( const uint8_t * s, const int w )
        {
            constexpr uint32_t BACK = each( 4 ) - each( BLEND_LOW * 8 );
            const uint32_t * const rgb = blendRgb;
            uint8_t * d = four[0];
            for ( const uint8_t * const end = s + w; s != end; s += 5 ) {
                uint32_t half[5][4];
                const uint8_t * r = s;
                for ( uint32_t * h = half[0]; h != half[0] + 20; h += 4, r += w ) {
                    const uint32_t a = rgb[r[0]], b = rgb[r[1]], c = rgb[r[2]], e = rgb[r[3]], f = rgb[r[4]];
                    h[0] = outer( a, b, c ) >> 3 & each( 0x7F );
                    h[1] = inner( b, c, e ) >> 3 & each( 0x7F );
                    h[2] = inner( e, c, b ) >> 3 & each( 0x7F );
                    h[3] = outer( f, e, c ) >> 3 & each( 0x7F );
                }
                for ( const uint32_t * h = half[0]; h != half[0] + 4; ++h, ++d ) {
                    const uint32_t a = h[0], b = h[4], c = h[8], e = h[12], f = h[16];
                    d[0] = blended( outer( a, b, c ) + BACK );
                    d[OUT_W] = blended( inner( b, c, e ) + BACK );
                    d[2 * OUT_W] = blended( inner( e, c, b ) + BACK );
                    d[3 * OUT_W] = blended( outer( f, e, c ) + BACK );
                }
            }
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

    static void drawLater( const Band & b );

    namespace
    {
        /* a piece of the screen, all in fives, drawn and scaled into the picture; no higher than a band */
        void drawScaled( uint8_t * out, uint8_t * band, const int x, const int y, const int w, const int h, void ( *over )( const Band & ) )
        {
            later.texts = later.covers = later.used = 0;
            later.top = y;
            later.end = y + h;
            later.part = { 0, 0, OUT_W, OUT_H };
            later.on = true;
            drawPiece( { band, w, x, y, w, h } );
            later.on = false;
            /* back into the band, by way of four rows */
            const int to = w * 4 / 5;
            for ( int i = 0; i < h; i += 5 ) {
                scaleFive( band + i * w, w );
                for ( int k = 0; k < 4; ++k )
                    memcpy( band + ( i / 5 * 4 + k ) * to, four[k], to );
            }
            const int ox = x * 4 / 5, oy = y * 4 / 5, rows = h * 4 / 5;
            drawLater( { band, to, ox, oy, to, rows } );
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
        const bool adventure = now == ADVENTURE && !cover;
        lent = band;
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
        const bool moved = shown.x != camX || shown.y != camY || shown.z != camZ;
        if ( adventure ? shown.z != camZ || ( moved && shown.left ) : moved && window.w ) /* it cannot be shifted with a window in it */
            shown.whole = false;
        shown.left = false;
        if ( now == BATTLE && !cover ) /* until there is a real one */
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
    bool textLoad( const Lod & pictures )
    {
        static const char * const names[LETTERS] = { "smalfont.fnt", "medfont.fnt", "bigfont.fnt", "tiny.fnt", "hiscore.fnt" };
        for ( int l = 0; l < HIGH; ++l ) {
            bigFree( font[l] );
            font[l] = pictures.load( names[l], fontBytes[l] );
            if ( font[l] && fontBytes[l] < 32 + 256 * 16 ) {
                bigFree( font[l] );
                font[l] = nullptr;
            }
        }
        return font[SMALL] && font[MEDIUM] && font[BIG];
    }

    void textHigh( const Lod * const pictures )
    {
        bigFree( font[HIGH] );
        font[HIGH] = pictures ? pictures->load( "hiscore.fnt", fontBytes[HIGH] ) : nullptr;
        if ( font[HIGH] && fontBytes[HIGH] < 32 + 256 * 16 ) {
            bigFree( font[HIGH] );
            font[HIGH] = nullptr;
        }
    }

    int textHeight( const Letters l )
    {
        return font[l] ? font[l][5] : 0;
    }

    static bool brace( const char c ) /* the game's texts have what is yellow between them */
    {
        return c == '{' || c == '}';
    }

    static int widthOf( const uint8_t * f, const uint8_t c )
    {
        if ( brace( static_cast<char>( c ) ) )
            return 0;
        const uint8_t * m = f + 32 + c * 12;
        return le( m ) + le( m + 4 ) + le( m + 8 );
    }

    /* the font that stands for this one while a piece of the scaled picture is drawn; nullptr: itself */
    static Letters smaller( const Letters l )
    {
        return l == SMALL ? TINY : l == MEDIUM ? SMALL : l == HIGH ? BIG : MEDIUM;
    }
    static const uint8_t * instead( const Letters l )
    {
        return !later.on || l == TINY ? nullptr : font[smaller( l )];
    }

    /* the font that stands for another may be higher than its place (the Russian files' are): then its letters stand out of it,
     * and a piece beside the place has a part of them too */
    static bool beside( const Band & b, const int y, const int h )
    {
        const int out = later.on ? 5 : 0;
        return y >= b.y + b.h + out || y + h + out <= b.y;
    }

    int textWidth( const char * s, const Letters l )
    {
        const uint8_t * const own = instead( l ), * const f = own ? own : font[l];
        int w = 0;
        for ( ; f && *s; ++s )
            w += widthOf( f, static_cast<uint8_t>( *s ) );
        return own ? ( w * 5 + 3 ) / 4 : w;
    }

    /* put( x, y, w, h, pixels ) for each letter */
    template <class F>
    static void letters( const uint8_t * f, const uint32_t bytes, int x, const int y, const char * s, const int n, F put )
    {
        const int h = f[5];
        for ( int i = 0; i < n; ++i ) {
            const uint8_t c = static_cast<uint8_t>( s[i] );
            const uint8_t * m = f + 32 + c * 12;
            const int w = le( m + 4 );
            const uint32_t at = 32 + 256 * 16 + le( f + 32 + 256 * 12 + c * 4 );
            x += le( m );
            if ( at + w * h <= bytes )
                put( x, y, w, h, f + at );
            x += w + le( m + 8 );
        }
    }

    static void drawLetters( const Band & b, const int x, const int y, const char * s, const int n, const uint8_t colour, const Letters l )
    {
        const uint8_t * const f = font[l];
        if ( !f || beside( b, y, f[5] ) )
            return;
        if ( const uint8_t * const own = instead( l ) ) {
            /* a piece beside a window has only its own: there is not room for all of them in each */
            if ( x >= b.x + b.w + 5 || x + ( b.w < GAME_W ? textWidth( s, l ) : GAME_W ) + 5 <= b.x )
                return;
            if ( later.texts < Later::TEXTS && later.used + n <= Later::CHARS && n <= 255 ) {
                memcpy( later.chars + later.used, s, n );
                later.text[later.texts++] = { later.part, static_cast<int16_t>( x * 4 / 5 ), static_cast<int16_t>( y * 4 / 5 + ( f[5] * 4 / 5 - own[5] + 1 ) / 2 ),
                                              static_cast<int16_t>( later.used ), static_cast<uint8_t>( n ), colour,
                                              static_cast<uint8_t>( smaller( l ) ), static_cast<uint8_t>( later.covers ) };
                later.used += n;
                return;
            }
        }
        letters( f, fontBytes[l], x, y, s, n, [&]( const int cx, const int cy, const int w, const int h, const uint8_t * px ) {
            const Band p = b.cut( cx, cy, w, h );
            for ( int k = 0; k < p.h; ++k ) {
                const uint8_t * from = px + ( p.y + k - cy ) * w + p.x - cx;
                uint8_t * to = p.px + k * p.stride;
                for ( int j = 0; j < p.w; ++j )
                    if ( from[j] )
                        to[j] = from[j] == 255 ? colour : PAL_BLACK;
            }
        } );
    }

    /* the same with the braces; lit: a brace is open, from one line to the next */
    static void drawWords( const Band & b, int x, const int y, const char * s, const int n, const uint8_t colour, const Letters l, bool & lit )
    {
        const uint8_t * const own = instead( l ), * const f = own ? own : font[l];
        for ( int from = 0, i = 0; f && i <= n; ++i )
            if ( i == n || brace( s[i] ) ) {
                if ( i > from )
                    drawLetters( b, x, y, s + from, i - from, lit ? inkYellow : colour, l );
                int w = 0;
                for ( ; from < i; ++from )
                    w += widthOf( f, static_cast<uint8_t>( s[from] ) );
                x += own ? ( w * 5 + 3 ) / 4 : w;
                from = i + 1;
                if ( i < n )
                    lit = s[i] == '{';
            }
    }

    void textCover( const int x, const int y, const int w, const int h )
    {
        if ( !later.on || !later.texts || later.covers == Later::COVERS || y >= later.end || y + h <= later.top )
            return;
        Later::Cover c;
        c.set( x, y, w, h );
        c = { std::max( c.x0, later.part.x0 ), std::max( c.y0, later.part.y0 ), std::min( c.x1, later.part.x1 ), std::min( c.y1, later.part.y1 ) };
        if ( c.x0 < c.x1 && c.y0 < c.y1 )
            later.cover[later.covers++] = c;
    }

    static void drawLater( const Band & b )
    {
        for ( int i = 0; i < later.texts; ++i ) {
            const Later::Text & t = later.text[i];
            const Letters l = static_cast<Letters>( t.font );
            letters( font[l], fontBytes[l], t.x, t.y, later.chars + t.from, t.n, [&]( const int cx, const int cy, const int w, const int h, const uint8_t * px ) {
                const Band p = b.cut( cx, cy, w, h );
                for ( int k = 0; k < p.h; ++k )
                    for ( int j = 0; j < p.w; ++j ) {
                        const uint8_t v = px[( p.y + k - cy ) * w + p.x + j - cx];
                        if ( !v )
                            continue;
                        bool hidden = !t.part.has( p.x + j, p.y + k );
                        for ( int c = t.covers; c < later.covers && !hidden; ++c )
                            hidden = later.cover[c].has( p.x + j, p.y + k );
                        if ( !hidden )
                            p.px[k * p.stride + j] = v == 255 ? t.colour : PAL_BLACK;
                    }
            } );
        }
    }

    void textDraw( const Band & b, const int x, const int y, const char * s, const uint8_t colour, const Letters l )
    {
        bool lit = false;
        drawWords( b, x, y, s, static_cast<int>( strlen( s ) ), colour, l, lit );
    }

    void textMiddle( const Band & b, const int x, const int y, const char * s, const uint8_t colour, const Letters l )
    {
        if ( !beside( b, y, textHeight( l ) ) )
            textDraw( b, x - textWidth( s, l ) / 2, y, s, colour, l );
    }

    /* each( a line, its letters, its width in f's pixels ); gives how many */
    template <class F>
    static int wrap( const uint8_t * f, const int room, const char * s, F each )
    {
        int lines = 0;
        while ( *s ) {
            int n = 0, wide = 0, end = 0, endW = 0;
            for ( ;; ++n ) {
                if ( !s[n] || s[n] == '\n' || s[n] == ' ' ) {
                    end = n;
                    endW = wide;
                    if ( s[n] != ' ' )
                        break;
                }
                wide += widthOf( f, static_cast<uint8_t>( s[n] ) );
                if ( wide > room ) {
                    if ( !end ) { /* a word longer than the line */
                        end = std::max( n, 1 );
                        endW = room;
                    }
                    break;
                }
            }
            each( lines++, s, end, endW );
            s += end;
            while ( *s == ' ' )
                ++s;
            if ( *s == '\n' )
                ++s;
        }
        return lines;
    }

    void textBox( const Band & b, const int x, const int y, const int w, const int h, const char * s, const uint8_t colour, const Letters l )
    {
        if ( !font[l] || beside( b, y, h ) )
            return;
        const uint8_t * const own = instead( l ), * const f = own ? own : font[l];
        const int room = own ? w * 4 / 5 : w, step = font[l][5];
        const int lines = wrap( f, room, s, []( int, const char *, int, int ) {} ), top = y + std::max( 0, ( h - lines * step ) / 2 );
        bool lit = false;
        wrap( f, room, s, [&]( const int i, const char * from, const int n, const int wide ) {
            if ( top + ( i + 1 ) * step <= y + h + 2 )
                drawWords( b, x + ( w - ( own ? wide * 5 / 4 : wide ) ) / 2, top + i * step, from, n, colour, l, lit );
        } );
    }

    int textLines( const Band & b, const int x, const int y, const int w, const int h, const char * s, const uint8_t colour, const Letters l, const int first )
    {
        if ( !font[l] )
            return 0;
        const uint8_t * const own = instead( l );
        const int step = font[l][5];
        bool lit = false;
        return wrap( own ? own : font[l], own ? w * 4 / 5 : w, s, [&]( const int i, const char * from, const int n, int ) {
            if ( i >= first && ( i - first + 1 ) * step <= h )
                drawWords( b, x, y + ( i - first ) * step, from, n, colour, l, lit );
            else
                for ( int k = 0; k < n; ++k )
                    lit = brace( from[k] ) ? from[k] == '{' : lit;
        } );
    }

    uint8_t inkYellow = PAL_WHITE, inkGold = PAL_WHITE;
    void inksCount()
    {
        paletteCount( 229, 215, 123, 20000 );
        paletteCount( 173, 142, 66, 20000 );
    }
    void inksFind()
    {
        inkYellow = paletteNearest( 229, 215, 123 );
        inkGold = paletteNearest( 173, 142, 66 );
    }

    void resourcesDraw( const Band & b, const int x, const int step, const int dateX, const int dateW )
    {
        if ( b.y + b.h <= 579 || b.y >= 579 + textHeight( SMALL ) )
            return;
        const World & w = world();
        char s[40];
        for ( int i = 0; i < RESOURCES; ++i ) {
            snprintf( s, sizeof s, "%d", w.have[i] );
            textDraw( b, x + step * i, 579, s, PAL_WHITE );
        }
        snprintf( s, sizeof s, "%s: %d, %s: %d, %s: %d", phrase( 63 ), w.day / 28 + 1, phrase( 64 ), w.day / 7 % 4 + 1, phrase( 65 ), w.day % 7 + 1 );
        textMiddle( b, dateX + dateW / 2, 579, s, PAL_WHITE );
    }

    /* the bar's own pieces: the gold line before the date, the date's plain cell, the bar's end */
    void stripDraw( const Band & all, const Image & bar, const Figure * f, const int n )
    {
        const Band b = all.cut( 0, 0, OUT_W, STRIP_H );
        if ( !b.w || !b.h )
            return;
        constexpr int LINE = 602, CELL = 605, END = 787;
        const int y = textHeight( SMALL ) < STRIP_H ? ( STRIP_H - textHeight( SMALL ) ) / 2 : 0;
        int x = 0;
        for ( int i = 0; i < n; ++i ) {
            const int w = i + 1 < n ? f[i].w : OUT_W - x;
            for ( int at = 3; at < w; at += END - CELL - 20 ) { /* a cell wider than the date's goes in pieces */
                const int piece = std::min( w - at, END - CELL - 20 );
                bar.draw( b.cut( x + at, 0, piece, STRIP_H ), x + at - CELL - ( at > 3 ? 10 : 0 ), 0 );
            }
            bar.draw( b.cut( x + w - 7, 0, 7, STRIP_H ), x + w - bar.w, 0 );
            bar.draw( b.cut( x, 0, 3, STRIP_H ), x - LINE, 0 );
            const int name = textWidth( f[i].name ), gap = f[i].name[0] ? 5 : 0;
            const int left = x + 3 + ( w - 3 - name - gap - textWidth( f[i].value ) ) / 2;
            textDraw( b, left, y, f[i].name, inkYellow );
            textDraw( b, left + name + gap, y, f[i].value, PAL_WHITE );
            x += w;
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
