/*
 * pico-heroes - inside a town, see town.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "town.h"

#include "cues.h"
#include "panel.h"
#include "prefs.h"
#include "split.h"
#include "words.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace h3
{
    namespace
    {
        constexpr int PANEL_Y = 374, MOST_PLACES = 56, FRAME_MS = 180;
        constexpr int CELLS_X = 305, CELLS_STEP = 62, CELL_W = 58, CELL_H = 64, CELLS_Y[2] = { 387, 483 };
        constexpr int BUILD_X = 202, BUILD_Y = 39, HIRE_X = 157, HIRE_Y = 102, INN_X = 202, INN_Y = 34, FACES_X = 241;
        constexpr int SHOP_X = 100, SHOP_Y = 3; /* the market */
        constexpr int SMITH_X = 235, SMITH_Y = 90, SMITH_W = 329, SMITH_H = 388;
        constexpr int THUMB = 16;
        constexpr int CARD_W = 100, CARD_H = 130, YARD_CARD_H = 120;

        enum View : uint8_t
        {
            STREET,
            HALL,
            YARD /* of the fort */
        };
        enum Window : uint8_t
        {
            NONE,
            BUILD,
            HIRE,
            INN,
            SHOP,
            SMITH,
            HARBOUR /* boats are built */
        };
        enum Act : uint8_t
        {
            NO_ACT,
            LEAVE,
            SPLIT,
            LIST_UP,
            LIST_DOWN,
            BACK,
            BUY,
            CANCEL,
            MOST,
            LESS,
            MORE,
            GUILD,
            GIVE
        };
        enum ShopText
        {
            SHOP_OFFER,
            SHOP_TITLE,
            SHOP_UNITS,
            SHOP_UNIT,
            SHOP_DONE,
            SHOP_HELLO,
            SHOP_SAME,
            SHOP_GOODS,
            SHOP_OWN,
            SHOP_TEXTS
        };
        struct Button
        {
            Act act;
            Sprite * s;
            int16_t x, y, w, h;
            uint8_t first; /* its frames: as it is, pressed, grey */
            bool works;
        };

        struct State
        {
            void * palette;
            int mark;
            uint32_t cache;
            bool open;

            int number;
            const TownFacts * facts;
            Image back, panel, bar, barHigh, hall, yard, build, hire, card, stats, inn, shop, smith, forge, edge;
            /* portraits: in the garrison, at the gate, the two in the tavern; whose they are, + 1 */
            Image face[2 + OFFERS];
            int faceOf[2 + OFFERS];
            const Archives * a;
            Sprite *place[MOST_PLACES], *creature[LEVELS][2];
            Sprite *icons, *plates, *marks, *halls, *forts, *towns, *town, *large, *small, *crest, *corner, *up, *down;
            Sprite * engine; /* the war machine in the smith's window */
            Sprite *okay, *buy30, *no30, *buy32, *no32, *most, *slider, *goods, *hireHero, *guild, *deal, *okay32, *give32;
            bool seen[MOST_PLACES];
            int grows;        /* the place of the building that was built just now, -1 */
            uint32_t growMs;
            int lit;          /* the place the pointer is on: the same line is around it, -1 */
            int growStep;     /* what of it is seen: 0..SOLID it appears, then how the line around it glows */
            uint8_t line[256]; /* the line's colours now */

            View view;
            Window window;
            const Image * coming; /* is loaded for a window that is not there yet: it is not to be given back */
            uint32_t ms;
            int x, y;
            Act armed;
            bool inside, dragging;
            int machine;
            int building, level, which, many; /* what the windows are about */
            int from;                         /* the chosen cell, -1 */
            int row;                          /* the chosen hero: 0 the garrison's, 1 the one at the gate, -1 */
            int guest;                        /* of the two in the tavern */
            char rumor[400];
            int give, want; /* the chosen resources in the market, -1 */
            bool dealt;
            char shopText[SHOP_TEXTS][160];
            bool half;
            int first; /* in the list of towns */
            int next;
            char status[128], says[640];
            char hint[96];
            Ask asked;
            bool told;
        };
        State t H3_COLD;

        void clear()
        {
            new ( &t ) State(); /* in place: it is large for the stack */
        }

        const Town & here()
        {
            return worldTown( t.number );
        }
        bool has( const int id )
        {
            if ( id == SHIP ) /* the picture of the shipyard with one in it */
                return here().has >> SHIPYARD & 1 && worldDockState( t.number, -1 ) == DOCK_TAKEN;
            return here().has >> id & 1;
        }
        const TownPlace & placeAt( const int i )
        {
            return PLACES[t.facts->first + i];
        }
        int places()
        {
            return std::min<int>( t.facts->places, MOST_PLACES );
        }

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, x, y );
        }

        /* building: its picture is shown with it, and its name, -1 */
        void tell( const char * text, const int building = -1 )
        {
            memset( &t.asked, 0, sizeof t.asked );
            if ( building >= 0 ) {
                char name[64];
                worldBuilding( here(), building, name, sizeof name );
                askShow( t.asked, static_cast<AskSet>( ASK_HALL + here().type ), building, name );
            }
            snprintf( t.asked.text, sizeof t.asked.text, "%s", text );
            t.told = true;
        }
        void tell( const int line, const std::initializer_list<Word> with = {} )
        {
            said( t.says, sizeof t.says, line, with );
            tell( t.says );
        }

        void status( const char * s )
        {
            if ( !strcmp( s, t.status ) )
                return;
            snprintf( t.status, sizeof t.status, "%s", s );
            touch( 0, 553, 744, 22 );
        }

        /* of the buildings that replace each other only the last one is seen */
        void findSeen()
        {
            int root[BUILDINGS], depth[BUILDINGS], best[BUILDINGS];
            for ( int i = 0; i < BUILDINGS; ++i )
                best[i] = -1;
            for ( int i = 0; i < BUILDINGS; ++i ) {
                root[i] = i;
                depth[i] = 0;
                while ( t.facts->after[root[i]] != NOTHING && depth[i] < 8 ) {
                    root[i] = t.facts->after[root[i]];
                    ++depth[i];
                }
                if ( has( i ) && ( best[root[i]] < 0 || depth[i] > depth[best[root[i]]] ) )
                    best[root[i]] = i;
            }
            for ( int i = 0; i < places(); ++i ) {
                const int id = placeAt( i ).id;
                t.seen[i] = id == NOTHING || best[root[id]] == id;
            }
        }

        /* the group of a level's dwelling, a horde's too; -1: no dwelling */
        int levelOf( const int id )
        {
            if ( id >= DWELLING && id < DWELLING + LEVELS )
                return id - DWELLING;
            if ( id >= DWELLING_UP && id < DWELLING_UP + LEVELS )
                return id - DWELLING_UP;
            const int horde = id == HORDE_1 || id == HORDE_1_UP ? t.facts->horde[0] : id == HORDE_2 || id == HORDE_2_UP ? t.facts->horde[1] : 255;
            return horde < LEVELS ? horde : -1;
        }
        bool upgraded( const int level )
        {
            return has( DWELLING_UP + level );
        }

        /* ---- the hall ---- */
        /* what a box offers: the first that is not built, else the last one */
        int offered( const uint8_t * chain )
        {
            int last = NOTHING;
            for ( int i = 0; i < 5 && chain[i] != NOTHING; ++i ) {
                const int id = chain[i];
                if ( ( id == HORDE_1_UP || id == HORDE_2_UP ) && !has( id ) )
                    break; /* they come by themselves */
                last = id;
                if ( !has( id ) )
                    break;
            }
            return last;
        }
        struct Box
        {
            int x, y, id;
        };
        int boxes( Box * to )
        {
            int n = 0;
            for ( int row = 0; row < 5; ++row ) {
                int cols = 0;
                while ( cols < 4 && t.facts->slots[row][cols][0] != NOTHING )
                    ++cols;
                for ( int c = 0; c < cols; ++c )
                    to[n++] = { 400 - cols * 77 - ( cols - 1 ) * 20 + 194 * c, 35 + 104 * row, offered( t.facts->slots[row][c] ) };
            }
            return n;
        }

        void nameOf( const int id, char * to, const uint32_t size )
        {
            worldBuilding( here(), id, to, size );
        }

        const char * creatureName( const Force & f )
        {
            const Creature & c = worldCreature( f.who );
            return f.many == 1 ? c.name : c.plural;
        }

        /* ---- hiring ---- */
        int hired()
        {
            return t.facts->creature[t.level][t.which];
        }
        int affordable()
        {
            const Creature & c = worldCreature( hired() );
            int n = here().pool[t.level];
            for ( int r = 0; r < RESOURCES; ++r )
                if ( c.cost[r] )
                    n = std::min( n, world().have[r] / c.cost[r] );
            return n;
        }

        /* the most the window's slider may say */
        int most()
        {
            int gives, gets;
            if ( t.window == HIRE )
                return affordable();
            return t.window == SHOP && marketRate( worldMarkets(), t.give, t.want, gives, gets ) ? world().have[t.give] / gives : 0;
        }
        struct Track
        {
            int x, y, w;
            int run() const
            {
                return w - 32 - THUMB;
            }
        };
        Track track()
        {
            return t.window == SHOP ? Track{ SHOP_X + 230, SHOP_Y + 489, 137 } : Track{ HIRE_X + 173, HIRE_Y + 279, 140 };
        }

        void touchWindow()
        {
            if ( t.window == BUILD )
                touch( BUILD_X, BUILD_Y, 395 + 8, 521 + 8 );
            else if ( t.window == HIRE )
                touch( HIRE_X, HIRE_Y, 485 + 8, 395 + 8 );
            else if ( t.window == INN )
                touch( INN_X, INN_Y, 395 + 8, 504 + 8 );
            else if ( t.window == SHOP )
                touch( SHOP_X, SHOP_Y, 601 + 8, GAME_H - SHOP_Y );
            else if ( t.window == SMITH || t.window == HARBOUR )
                touch( SMITH_X, SMITH_Y, SMITH_W + 8, SMITH_H + 8 );
        }
        void light( int i );

        /* the pictures that are not on the street: they are counted for the palette when the town is loaded, and may be
         * given back till they are looked at, when the memory is short */
        void need( Image & to, const char * name )
        {
            if ( to.px )
                return;
            const Image * const was = t.coming;
            t.coming = &to;
            const uint32_t cache = cacheSize();
            char s[24];
            snprintf( s, sizeof s, "%s.pcx", name );
            if ( !to.load( t.a->pictures, s ) && cacheSize( 0 ) )
                to.load( t.a->pictures, s );
            to.remap();
            if ( !cacheSize() )
                cacheGive( cache );
            t.coming = was;
        }
        void needView( const View v )
        {
            if ( v == HALL )
                need( t.hall, t.facts->hall );
            else if ( v == YARD ) {
                need( t.yard, "tpcastl7" );
                need( t.stats, "tpcainfo" );
                need( t.card, t.facts->creatures );
            }
        }
        void needWindow( const Window w )
        {
            if ( w == BUILD )
                need( t.build, "tpubuild" );
            else if ( w == HIRE ) {
                need( t.hire, "tprcrt" );
                need( t.card, t.facts->creatures );
            }
        }
        void spareSome()
        {
            if ( !t.open || paletteCounting() )
                return;
            const struct
            {
                Image & i;
                bool seen;
            } all[] = { { t.hall, t.view == HALL },     { t.yard, t.view == YARD }, { t.stats, t.view == YARD }, { t.card, t.view == YARD || t.window == HIRE },
                        { t.build, t.window == BUILD }, { t.hire, t.window == HIRE }, { t.inn, t.window != NONE }, { t.shop, t.window != NONE },
                        { t.smith, t.window != NONE } };
            for ( const auto & a : all )
                if ( !a.seen && &a.i != t.coming )
                    a.i.drop();
        }

        void openWindow( const Window w )
        {
            light( -1 );
            touchWindow();
            t.window = w;
            needWindow( w );
            t.armed = NO_ACT;
            t.dragging = false;
            touchWindow();
        }
        void go( const View v )
        {
            light( -1 );
            t.window = NONE;
            t.view = v;
            needView( v );
            t.armed = NO_ACT;
            t.from = t.row = -1;
            t.half = false;
            t.status[0] = 0;
            touchAll();
        }
        void openHire( const int level )
        {
            if ( !has( DWELLING + level ) ) {
                return;
            }
            t.level = level;
            t.which = upgraded( level );
            t.many = 0;
            openWindow( HIRE );
        }
        void openBuild( const int id )
        {
            t.building = id;
            openWindow( BUILD );
        }

        /* ---- the heroes ---- */
        int heroIn( const int row )
        {
            return row ? worldVisitor( here() ) : worldKeeper( here() );
        }

        /* the portraits of those who are here now */
        void loadFaces()
        {
            const World & w = world();
            for ( int i = 0; i < 2 + OFFERS; ++i ) {
                const int number = i < 2 ? heroIn( i ) : w.offered[i - 2] ? i - 2 : -1;
                const int is = number < 0 ? 0 : ( i < 2 ? w.list[number] : w.offer[number] ).portrait() + 1;
                if ( is == t.faceOf[i] )
                    continue;
                t.faceOf[i] = is;
                t.face[i].drop();
                char name[16];
                if ( !is )
                    continue;
                portraitName( is - 1, name, sizeof name, true );
                t.face[i].load( t.a->pictures, name );
                if ( !paletteCounting() )
                    t.face[i].remap();
            }
        }

        void touchArmies()
        {
            touch( FACES_X - 4, CELLS_Y[0] - 4, CELLS_X + ARMY * CELLS_STEP + 8 - FACES_X, CELLS_Y[1] + CELL_H - CELLS_Y[0] + 8 );
        }

        void swapHeroes()
        {
            const SwapState is = worldSwap( t.number );
            t.row = t.from = -1;
            loadFaces();
            touchArmies();
            if ( is >= 2 )
                is == 2 ? tell( 276 ) : tell( 19, { 8 } );
        }

        /* a window's picture, loaded for the first look: most towns are left without it */
        bool loadWindow( Image & to, const char * name, const bool holes = false )
        {
            if ( to.px )
                return true;
            for ( Image * other : { &t.inn, &t.shop, &t.smith } ) /* one at a time */
                other->drop();
            const uint32_t cache = cacheSize();
            t.coming = &to;
            if ( !to.load( t.a->pictures, name, holes ) && cacheSize( 0 ) )
                to.load( t.a->pictures, name, holes );
            to.remap();
            if ( !cacheSize() )
                cacheGive( cache );
            t.coming = nullptr;
            return to.px;
        }

        /* the market's cells: three in a row, gold in the middle of the last one; side 1: what one gets */
        void shopCell( const int side, const int r, int & x, int & y )
        {
            const int at = r == GOLD ? 7 : r;
            x = SHOP_X + ( side ? 327 : 39 ) + at % 3 * 83;
            y = SHOP_Y + 181 + at / 3 * 79;
        }
        int shopAt( int & side )
        {
            for ( side = 0; side < 2; ++side )
                for ( int r = 0; r < RESOURCES; ++r ) {
                    int x, y;
                    shopCell( side, r, x, y );
                    if ( t.x >= x && t.x < x + 69 && t.y >= y && t.y < y + 66 )
                        return r;
                }
            return -1;
        }

        void openShop()
        {
            if ( !loadWindow( t.shop, "tpmrkres.pcx" ) ) {
                tell( 223 );
                return;
            }
            t.give = t.want = -1;
            t.many = 0;
            t.dealt = false;
            status( "" );
            openWindow( SHOP );
        }

        void openInn()
        {
            if ( !t.inn.px )
                worldRumor( t.a->pictures, t.rumor, sizeof t.rumor );
            if ( !loadWindow( t.inn, "tptavern.pcx" ) ) {
                tell( 223 );
                return;
            }
            loadFaces();
            t.guest = world().offered[0] ? 0 : 1;
            openWindow( INN );
        }

        /* the visitor buys a war machine */
        void openSmith( const int id )
        {
            const int who = worldSmith( here(), id );
            if ( worldVisitor( here() ) < 0 ) {
                char name[64];
                nameOf( id, name, sizeof name );
                tell( 274, { name } );
                return;
            }
            if ( !loadWindow( t.smith, "tpsmith.pcx" ) ) {
                tell( 223 );
                return;
            }
            t.forge.drop(); /* a harbour's */
            if ( t.forge.load( t.a->pictures, "tpsmitbk.pcx" ) )
                t.forge.remap();
            char name[16];
            snprintf( name, sizeof name, "%s.def", CREATURE_DEF[who] );
            t.engine = spriteLoad( t.a->sprites, name );
            swapSync();
            t.machine = who;
            openWindow( SMITH );
        }
        void openHarbour()
        {
            const DockState is = worldDockState( t.number, -1 );
            char name[20];
            if ( is == DOCK_TAKEN || is == DOCK_NONE ) {
                tell( is == DOCK_TAKEN ? 52 : 335 );
                return;
            }
            if ( !loadWindow( t.smith, "tpship.pcx" ) ) {
                tell( 223 );
                return;
            }
            t.forge.drop();
            if ( t.forge.load( t.a->pictures, "tpshipbk.pcx" ) )
                t.forge.remap();
            snprintf( name, sizeof name, "ab0%d_.def", 1 + worldDockBoat( t.number ) );
            t.engine = spriteLoad( t.a->sprites, name );
            swapSync();
            openWindow( HARBOUR );
        }
        /* why he cannot buy it; "": he can */
        const char * smithTrouble()
        {
            const int hero = worldVisitor( here() );
            return hero < 0 ? "" : world().list[hero].machines & machineBit( t.machine ) || world().have[GOLD] < worldCreature( t.machine ).cost[GOLD] ? " " : "";
        }

        /* why nobody can be hired; "": one can */
        const char * innTrouble()
        {
            static char why[96];
            const int is = worldHireState( here(), t.guest );
            why[0] = 0;
            if ( is >= HIRE_POOR && is <= HIRE_GATE )
                said( why, sizeof why, "tvrninfo.txt", is - HIRE_POOR, 0, { 8 } );
            return why;
        }

        /* ---- buttons ---- */
        int mine( int * to, const int most )
        {
            int n = 0;
            for ( int i = 0; i < worldTowns() && n < most; ++i )
                if ( worldTown( i ).owner == world().player )
                    to[n++] = i;
            return n;
        }

        int buttons( Button * to )
        {
            int n = 0;
            const auto add = [&]( const Act act, Sprite * s, const int x, const int y, const bool works = true, const int first = 0 ) {
                if ( s )
                    to[n++] = { act, s, static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( s->fullW ), static_cast<int16_t>( s->fullH ),
                                static_cast<uint8_t>( first ), works };
            };
            if ( t.window == BUILD ) {
                add( BUY, t.buy30, BUILD_X + 45, BUILD_Y + 446, worldBuildState( here(), t.building ) == CAN );
                add( CANCEL, t.no30, BUILD_X + 290, BUILD_Y + 445 );
            }
            else if ( t.window == HIRE ) {
                const Track k = track();
                add( MOST, t.most, HIRE_X + 134, HIRE_Y + 313, most() > 0 );
                add( BUY, t.buy32, HIRE_X + 212, HIRE_Y + 313, t.many > 0 );
                add( CANCEL, t.no32, HIRE_X + 290, HIRE_Y + 313 );
                add( LESS, t.slider, k.x, k.y );
                add( MORE, t.slider, k.x + k.w - 16, k.y, true, 2 );
            }
            else if ( t.window == SHOP ) {
                const Track k = track();
                const bool can = most() > 0;
                add( MOST, t.most, SHOP_X + 228, SHOP_Y + 520, can );
                add( BUY, t.deal, SHOP_X + 306, SHOP_Y + 520, t.many > 0 );
                add( CANCEL, t.okay32, SHOP_X + 516, SHOP_Y + 520 );
                if ( uint8_t others[8]; worldOthers( others ) )
                    add( GIVE, t.give32, SHOP_X + 18, SHOP_Y + 520 );
                add( LESS, t.slider, k.x, k.y, can );
                add( MORE, t.slider, k.x + k.w - 16, k.y, can, 2 );
            }
            else if ( t.window == INN ) {
                add( GUILD, t.guild, INN_X + 22, INN_Y + 428 );
                add( BUY, t.hireHero, INN_X + 272, INN_Y + 355, worldHireState( here(), t.guest ) == HIRE_CAN );
                add( CANCEL, t.no30, INN_X + 310, INN_Y + 428 );
            }
            else if ( t.window == SMITH ) {
                add( BUY, t.buy30, SMITH_X + 42, SMITH_Y + 312, !smithTrouble()[0] );
                add( CANCEL, t.no30, SMITH_X + 224, SMITH_Y + 312 );
            }
            else if ( t.window == HARBOUR ) {
                add( BUY, t.buy30, SMITH_X + 42, SMITH_Y + 312, worldDockState( t.number, -1 ) == DOCK_CAN );
                add( CANCEL, t.no30, SMITH_X + 224, SMITH_Y + 312 );
            }
            else if ( t.view == STREET ) {
                int own[48];
                add( LEAVE, t.corner, 744, 544, true, 4 );
                add( SPLIT, t.corner, 744, 382 );
                add( LIST_UP, t.up, 744, 414, t.first > 0 );
                add( LIST_DOWN, t.down, 744, 526, t.first + 3 < mine( own, 48 ) );
            }
            else
                add( BACK, t.okay, 748, 556 );
            return n;
        }

        int buttonFrame( const Button & b )
        {
            if ( b.act == LESS || b.act == MORE )
                return b.first + ( t.armed == b.act && t.inside );
            if ( !b.works )
                return std::min( b.first + 2, b.s->frames - 1 );
            return b.first + ( ( t.armed == b.act && t.inside ) || ( b.act == SPLIT && t.half ) );
        }

        void drawButtons( const Band & b )
        {
            Button list[8];
            for ( int i = 0, n = buttons( list ); i < n; ++i )
                put( b, list[i].s, buttonFrame( list[i] ), list[i].x, list[i].y );
        }

        bool over( const Button & b )
        {
            return t.x >= b.x && t.x < b.x + b.w && t.y >= b.y && t.y < b.y + b.h;
        }

        void setMany( const int n )
        {
            const int now = std::max( 0, std::min( n, most() ) );
            if ( now != t.many && t.window == SHOP )
                touch( SHOP_X + 115, SHOP_Y + 440, 370, 115 );
            else if ( now != t.many )
                touch( HIRE_X + 60, HIRE_Y + 240, 365, 110 );
            t.many = now;
        }

        /* ---- a new building, as VCMI has it from the original: it appears in half a second (480 ms: whole steps), then the line around it goes from
         * white to dark, back to its own colour, and stays for a second ---- */
        constexpr uint32_t APPEARS = 480, WHITE = 880, YELLOW = 1080, STANDS = 2080, GROW_MS = 40;
        constexpr int SOLID = 16;

        void touchLine( const int i )
        {
            const TownPlace & p = placeAt( i );
            const Sprite & s = *t.place[i];
            touch( p.x, p.y, std::max<int>( s.fullW, t.edge.w ), std::min( std::max<int>( s.fullH, t.edge.h ), PANEL_Y - p.y ) );
        }
        void growLook()
        {
            const uint32_t ms = t.growMs / GROW_MS * GROW_MS; /* the colours change with the step only: then it is drawn */
            t.growStep = static_cast<int>( ms < APPEARS ? ms * SOLID / APPEARS : SOLID + 1 + ( std::min( ms, YELLOW ) - APPEARS ) / GROW_MS );
            if ( ms < APPEARS )
                return;
            /* %: from twice as bright to half, then to what it is */
            const int light = static_cast<int>( ms < WHITE ? 200 - 150 * ( ms - APPEARS ) / ( WHITE - APPEARS ) : ms < YELLOW ? 50 + 50 * ( ms - WHITE ) / ( YELLOW - WHITE ) : 100 );
            for ( int i = 0; i < 256; ++i )
                if ( t.line[i] ) {
                    const auto c = [&]( const int k ) { return std::min( 255, palette[i][k] * light / 100 ); };
                    t.line[i] = std::max<uint8_t>( paletteNearest( c( 0 ), c( 1 ), c( 2 ) ), 1 );
                }
        }
        void growEnd()
        {
            if ( t.grows < 0 )
                return;
            touchLine( t.grows );
            t.grows = -1;
            t.edge.drop();
        }
        /* the line around the building under the pointer, as the original has it; -1: around none */
        void light( const int i )
        {
            if ( i == t.lit || t.grows >= 0 )
                return;
            if ( t.lit >= 0 )
                touchLine( t.lit );
            t.lit = -1;
            t.edge.drop();
            if ( i < 0 || !placeAt( i ).edge[0] )
                return;
            char name[24];
            snprintf( name, sizeof name, "%s.pcx", placeAt( i ).edge );
            if ( loadWindow( t.edge, name, true ) ) {
                t.lit = i;
                touchLine( i );
            }
            lastError = nullptr;
        }
        void grow( const int id )
        {
            growEnd();
            light( -1 );
            for ( int i = 0; i < places(); ++i )
                if ( t.seen[i] && t.place[i] && placeAt( i ).id == id )
                    t.grows = i;
            if ( t.grows < 0 )
                return; /* it is not seen in the street */
            char name[24];
            snprintf( name, sizeof name, "%s.pcx", placeAt( t.grows ).edge );
            if ( placeAt( t.grows ).edge[0] )
                loadWindow( t.edge, name, true );
            lastError = nullptr; /* it does without the line */
            memset( t.line, 0, sizeof t.line );
            for ( int i = 0; t.edge.px && i < t.edge.w * t.edge.h; ++i )
                t.line[t.edge.px[i]] = 1;
            const int was = t.facts->after[id];
            t.growMs = was != NOTHING && has( was ) ? APPEARS : 0; /* what stood there is another only: the line at once */
            growLook();
        }
        void growStep( const uint32_t ms )
        {
            if ( t.grows < 0 )
                return;
            t.growMs += ms;
            if ( t.growMs >= STANDS ) {
                growEnd();
                return;
            }
            const int was = t.growStep;
            growLook();
            if ( t.growStep != was && t.view == STREET )
                touchLine( t.grows );
        }

        void buy()
        {
            char name[64], s[96];
            if ( t.window == BUILD ) {
                if ( worldBuildState( here(), t.building ) != CAN || !worldBuild( t.number, t.building ) )
                    return;
                nameOf( t.building, name, sizeof name );
                said( s, sizeof s, 587, { here().name, name } );
                findSeen();
                go( STREET );
                grow( t.building );
                status( s );
            }
            else if ( t.window == INN ) {
                if ( !worldHire( t.number, t.guest ) )
                    return;
                openWindow( NONE );
                loadFaces();
                touch( 0, PANEL_Y, GAME_W, GAME_H - PANEL_Y );
                status( "" );
            }
            else if ( t.window == SHOP ) {
                if ( !t.many || !worldDeal( t.give, t.want, t.many ) )
                    return;
                t.give = t.want = -1;
                t.many = 0;
                t.dealt = true;
                touchAll(); /* the bar with the resources too */
            }
            else if ( t.window == SMITH ) {
                const int hero = worldVisitor( here() );
                if ( !worldBuyMachine( hero, t.machine ) )
                    return;
                openWindow( NONE );
                touch( 0, PANEL_Y, GAME_W, GAME_H - PANEL_Y );
                said( s, sizeof s, "tcommand.txt", 31, 0, { worldCreature( t.machine ).name } );
                status( s );
            }
            else if ( t.window == HARBOUR ) {
                if ( !worldDockBuild( t.number, -1 ) )
                    return;
                openWindow( NONE );
                findSeen();
                touchAll();
                status( "" );
            }
            else if ( t.window == HIRE && t.many ) {
                if ( !worldRecruit( t.number, t.level, hired(), t.many ) ) {
                    tell( 18 );
                    return;
                }
                openWindow( NONE );
                touch( 0, PANEL_Y, GAME_W, GAME_H - PANEL_Y );
                if ( t.view != STREET )
                    touchAll();
                status( "" );
            }
        }

        void act( const Act a )
        {
            switch ( a ) {
            case LEAVE:
                t.next = -2;
                break;
            case SPLIT:
                t.half = !t.half;
                said( t.hint, sizeof t.hint, "tcommand.txt", 3, 0 );
                status( t.half ? t.hint : "" );
                break;
            case LIST_UP:
            case LIST_DOWN:
                t.first += a == LIST_UP ? -1 : 1;
                touch( 744, 410, 56, 134 );
                break;
            case BACK:
                go( STREET );
                break;
            case BUY:
                buy();
                break;
            case CANCEL:
                openWindow( NONE );
                break;
            case GIVE: /* worldStall() has it then */
                openWindow( NONE );
                worldYardOpen( t.number, MARKETPLACE );
                break;
            case GUILD:
                t.next = -5;
                break;
            case MOST:
                setMany( most() );
                break;
            case LESS:
            case MORE:
                setMany( t.many + ( a == LESS ? -1 : 1 ) );
                break;
            default:
                break;
            }
        }

        /* ---- the street ---- */
        /* A building's first frame is all of it; the others may hold only what moves (a flag, smoke) and
         * go over the first. The one over it now; 0: it has no other */
        int frameNow( const int i, const uint32_t ms )
        {
            const Sprite & s = *t.place[i];
            return s.frames < 2 ? 0 : 1 + static_cast<int>( ( ms + i * 37u ) / FRAME_MS ) % ( s.frames - 1 );
        }

        int placeUnder( const int x, const int y )
        {
            for ( int i = places() - 1; i >= 0; --i ) {
                const TownPlace & p = placeAt( i );
                if ( t.seen[i] && p.id != NOTHING && t.place[i]
                     && ( spriteHit( *t.place[i], 0, x - p.x, y - p.y ) || spriteHit( *t.place[i], frameNow( i, t.ms ), x - p.x, y - p.y ) ) )
                    return i;
            }
            return -1;
        }
        int buildingAt( const int x, const int y )
        {
            const int i = placeUnder( x, y );
            return i < 0 ? -1 : placeAt( i ).id;
        }

        int cellAt( const int x, const int y )
        {
            for ( int row = 0; row < 2; ++row )
                if ( y >= CELLS_Y[row] && y < CELLS_Y[row] + CELL_H && x >= CELLS_X && ( x - CELLS_X ) / CELLS_STEP < ARMY
                     && ( x - CELLS_X ) % CELLS_STEP < CELL_W && ( !row || worldVisitor( here() ) >= 0 ) )
                    return row * ARMY + ( x - CELLS_X ) / CELLS_STEP;
            return -1;
        }
        const Force & cell( const int i )
        {
            return i < ARMY ? worldGuard( here() )[i] : world().list[worldVisitor( here() )].army[i - ARMY];
        }
        int faceAt( const int x, const int y )
        {
            for ( int row = 0; row < 2; ++row )
                if ( x >= FACES_X && x < FACES_X + CELL_W && y >= CELLS_Y[row] && y < CELLS_Y[row] + CELL_H )
                    return row;
            return -1;
        }
        int growthAt( const int x, const int y )
        {
            for ( int i = 0; i < LEVELS; ++i ) {
                const int l = 14 + 55 * ( i % 4 ), u = i < 4 ? 459 : 507;
                if ( x >= l && x < l + 48 && y >= u && y < u + 46 )
                    return i;
            }
            return -1;
        }
        int listAt( const int x, const int y )
        {
            int own[48];
            const int n = mine( own, 48 ), i = t.first + ( y - 430 ) / 32;
            return x >= 744 && x < 792 && y >= 430 && y < 526 && i < n ? own[i] : -1;
        }

        void clickCell( const int c )
        {
            touchArmies();
            t.row = -1;
            if ( t.from < 0 ) {
                if ( cell( c ).who != NOBODY )
                    t.from = c;
                return;
            }
            const int from = t.from;
            t.from = -1;
            if ( from == c )
                return troopAsk( cell( c ), c < ARMY ? worldKeeper( here() ) : worldVisitor( here() ), t.number );
            const bool half = t.half;
            t.half = false;
            if ( half )
                touch( 744, 382, 48, 28 );
            const int guest = worldVisitor( here() );
            const auto divides = [&] {
                return splitCells( worldGuard( here() ), worldKeeper( here() ) >= 0, guest < 0 ? nullptr : world().list[guest].army, true, from, c );
            };
            if ( half ? !divides() : !worldMove( t.number, from, c ) && !divides() )
            {
                said( t.hint, sizeof t.hint, "tcommand.txt", 5, 0 );
                status( half ? "" : t.hint );
            }
        }

        void clickFace( const int row )
        {
            touchArmies();
            t.from = -1;
            if ( t.half ) {
                t.half = false;
                touch( 744, 382, 48, 28 );
            }
            const int his = heroIn( row );
            if ( t.row >= 0 && t.row != row )
                swapHeroes();
            else {
                if ( t.row == row && his >= 0 )
                    t.next = TOWN_HERO - his;
                t.row = t.row < 0 && his >= 0 ? row : -1;
                status( "" );
            }
        }

        void fill( char * to, uint32_t size, const char * text, const char * const * with, int count );
        /* what the buildings give to those who are here */
        void gifts()
        {
            int lines[4];
            const int n = worldTownGives( t.number, lines );
            if ( !n )
                return;
            static char text[4][300] H3_COLD;
            worldLine( t.a->pictures, lines, n, text[0], sizeof text[0] );
            t.says[0] = 0;
            for ( int i = 0; i < n; ++i ) {
                const size_t k = strlen( t.says );
                snprintf( t.says + k, sizeof t.says - k, "%s%s", i ? "\n\n" : "", text[i] );
            }
            tell( t.says );
        }

        void portalEmpty()
        {
            said( t.says, sizeof t.says, "tcommand.txt", 30, 0 );
            tell( t.says );
        }
        /* the special ones with a window of their own; false: it has none */
        bool yard( const int id, const char * name )
        {
            YardIs is;
            int many;
            const bool gate = here().type == 3 && id == SPECIAL_3;
            if ( !gate && !worldYard( here(), id, is ) )
                return false;
            const int guest = worldVisitor( here() );
            if ( guest < 0 && ( gate || is.guest ) ) {
                tell( gate ? 127 : 274, { name } );
            }
            else if ( gate ) {
                int one;
                if ( worldGates( t.number, &one, 1 ) )
                    t.next = -4;
                else
                    tell( "There is no other town with a Castle Gate where a hero can go." );
            }
            else if ( is.kind == STALL_DWELLING && ( worldDwelling( here().thing, 0, many ) == NOBODY || !many ) )
                portalEmpty();
            else
                worldYardOpen( t.number, id );
            return true;
        }

        void clickBuilding( const int id )
        {
            if ( id == TAVERN ) {
                openInn();
                return;
            }
            if ( id == MARKETPLACE ) {
                openShop();
                return;
            }
            if ( id < TAVERN ) {
                t.next = -3;
                return;
            }
            if ( id >= VILLAGE_HALL && id <= CAPITOL ) {
                go( HALL );
                return;
            }
            if ( id >= FORT && id <= CASTLE ) {
                go( YARD );
                return;
            }
            if ( worldSmith( here(), id ) ) {
                openSmith( id );
                return;
            }
            if ( id == SHIPYARD || id == SHIP ) {
                openHarbour();
                return;
            }
            const int level = levelOf( id );
            if ( level >= 0 ) {
                openHire( level );
                return;
            }
            char name[64], about[480];
            worldBuilding( here(), id, name, sizeof name, about, sizeof about );
            if ( yard( id, name ) )
                return;
            snprintf( t.says, sizeof t.says, "%s", about );
            if ( int what, many; here().type == 1 && ( id == SPECIAL_1 || id == SPECIAL_2 ) ) { /* the mystic pond, under the fountain too */
                worldPond( here(), what, many );
                char s[96], n[8], kind[24];
                const int line = many ? 679 : 678;
                worldLine( t.a->pictures, &line, 1, s, sizeof s );
                snprintf( n, sizeof n, "%d", many );
                worldResource( what, kind, sizeof kind );
                const char * const with[] = { n, kind };
                const size_t k = strlen( t.says );
                snprintf( t.says + k, sizeof t.says - k, "\n\n" );
                fill( t.says + k + 2, static_cast<uint32_t>( sizeof t.says - k - 2 ), s, with, 2 );
            }
            tell( t.says, id );
        }

        const Hero * leads( const int c ) /* whose the cell is */
        {
            const int h = c >= ARMY ? worldVisitor( here() ) : worldKeeper( here() );
            return h < 0 ? nullptr : &world().list[h];
        }
        int boxAt() /* of the hall: a building, -1 */
        {
            Box list[20];
            for ( int i = 0, n = boxes( list ); i < n; ++i )
                if ( t.x >= list[i].x && t.x < list[i].x + 154 && t.y >= list[i].y && t.y < list[i].y + 92 && list[i].id != NOTHING )
                    return list[i].id;
            return -1;
        }

        void hover()
        {
            char s[96] = "";
            light( t.window == NONE && t.view == STREET && t.y < PANEL_Y ? placeUnder( t.x, t.y ) : -1 );
            if ( t.window == SHOP ) {
                int side;
                const int r = shopAt( side );
                if ( r >= 0 )
                    worldResource( r, s, sizeof s );
                if ( strcmp( s, t.status ) )
                    touch( SHOP_X + 8, SHOP_Y + 566, 585, 22 );
                status( s );
            }
            if ( t.window != NONE )
                return;
            if ( t.view == HALL ) {
                if ( const int id = boxAt(); id >= 0 ) {
                    char name[64];
                    nameOf( id, name, sizeof name );
                    static const uint8_t lines[] = { 4, 7, 5, 6, 5, 2 };
                    said( s, sizeof s, "hallinfo.txt", lines[worldBuildState( here(), id )], 0, { name } );
                }
            }
            else if ( t.view == STREET && t.y < PANEL_Y ) {
                const int id = buildingAt( t.x, t.y );
                if ( id >= 0 )
                    nameOf( id, s, sizeof s );
            }
            else if ( t.view == STREET ) {
                const int c = cellAt( t.x, t.y ), g = growthAt( t.x, t.y ), other = listAt( t.x, t.y ), face = faceAt( t.x, t.y );
                const auto tells = [&s]( const int line, const std::initializer_list<Word> with ) { said( s, sizeof s, "tcommand.txt", line, 0, with ); };
                if ( const int his = face >= 0 ? heroIn( face ) : -1, its = face >= 0 && t.row == !face ? heroIn( t.row ) : -1; his >= 0 )
                    tells( its >= 0 ? 7 : t.row == face ? 4 : face ? 32 : 12, { world().list[his].name, its >= 0 ? world().list[its].name : "" } );
                else if ( face >= 0 && t.row >= 0 && t.row != face && heroIn( t.row ) >= 0 )
                    tells( 6, { world().list[heroIn( t.row )].name } );
                else if ( c >= 0 && t.from >= 0 && t.from != c && cell( t.from ).who != NOBODY ) {
                    const Force &his = cell( t.from ), &its = cell( c );
                    const char * const name = worldCreature( his.who ).plural;
                    tells( t.half ? 0 : its.who == NOBODY ? 6 : its.who == his.who ? 2 : 7, { name, its.who == NOBODY ? "" : worldCreature( its.who ).plural } );
                }
                else if ( c >= 0 && cell( c ).who != NOBODY )
                    tells( t.from == c ? 4 : c < ARMY ? 12 : 32, { creatureName( cell( c ) ) } );
                else if ( c >= 0 )
                    tells( 11, {} );
                else if ( g >= 0 && has( DWELLING + g ) )
                    tells( 21, { worldCreature( t.facts->creature[g][upgraded( g )] ).plural } );
                else if ( other >= 0 )
                    snprintf( s, sizeof s, "%s", worldTown( other ).name );
            }
            status( s );
        }

        int yardAt() /* a level of the fort's list, -1 */
        {
            for ( int i = 0; i < LEVELS; ++i ) {
                const int x = i == 6 ? 206 : i & 1 ? 404 : 10, y = i == 6 ? 421 : 22 + i / 2 * 133;
                if ( t.x >= x && t.x < x + 386 && t.y >= y && t.y < y + 126 )
                    return i;
            }
            return -1;
        }

        void aboutLevel( int level, bool better, Tip & to );
        /* the right button: a building; who lives there, if it is a dwelling */
        void aboutBuilding( const int id, Tip & to )
        {
            const int level = levelOf( id );
            if ( level >= 0 ) {
                aboutLevel( level, id >= DWELLING + LEVELS || upgraded( level ), to );
                return;
            }
            to.kind = Tip::TEXT;
            worldBuilding( here(), id, to.title, sizeof to.title, to.text, sizeof to.text );
        }
        void aboutLevel( const int level, const bool better, Tip & to )
        {
            tipBeast( to, t.facts->creature[level][better], 0, nullptr, nullptr );
            if ( has( DWELLING + level ) )
                snprintf( to.text, sizeof to.text, "%s%u, %s: %d", phrase( 218 ), here().pool[level], phrase( 195 ), worldGrowth( here(), level ) );
        }

        bool onTrack()
        {
            const Track k = track();
            return t.x >= k.x + 16 && t.x < k.x + k.w - 16 && t.y >= k.y && t.y < k.y + 17;
        }

        void click()
        {
            if ( t.window == HIRE ) {
                if ( upgraded( t.level ) )
                    for ( int i = 0; i < 2; ++i ) {
                        const int x = HIRE_X + 243 - 111 + 120 * i;
                        if ( t.x >= x && t.x < x + 102 && t.y >= HIRE_Y + 64 && t.y < HIRE_Y + 64 + 132 && t.which != i ) {
                            t.which = i;
                            t.many = 0;
                            touchWindow();
                        }
                    }
                t.dragging = onTrack();
                return;
            }
            if ( t.window == SHOP ) {
                int side;
                const int r = shopAt( side );
                if ( r >= 0 && r != ( side ? t.want : t.give ) ) {
                    ( side ? t.want : t.give ) = r;
                    t.many = 0;
                    touchWindow();
                }
                t.dragging = most() > 0 && onTrack();
                return;
            }
            if ( t.window == INN ) {
                for ( int i = 0; i < OFFERS; ++i ) {
                    const int x = INN_X + 72 + 90 * i;
                    if ( t.x >= x && t.x < x + CELL_W && t.y >= INN_Y + 299 && t.y < INN_Y + 299 + CELL_H && world().offered[i] && t.guest != i ) {
                        t.guest = i;
                        touchWindow();
                    }
                }
                return;
            }
            if ( t.window != NONE )
                return;
            if ( t.view == HALL ) {
                const int id = boxAt();
                char name[64];
                if ( id >= 0 && worldBuildState( here(), id ) != BUILT )
                    openBuild( id );
                else if ( id >= 0 ) {
                    worldBuilding( here(), id, name, sizeof name, t.says, sizeof t.says );
                    tell( t.says, id );
                }
                return;
            }
            if ( t.view == YARD ) {
                if ( const int i = yardAt(); i >= 0 )
                    openHire( i );
                return;
            }
            if ( t.y < PANEL_Y ) {
                const int id = buildingAt( t.x, t.y );
                if ( id >= 0 )
                    clickBuilding( id );
                return;
            }
            const int c = cellAt( t.x, t.y ), g = growthAt( t.x, t.y ), other = listAt( t.x, t.y ), face = faceAt( t.x, t.y );
            if ( face >= 0 )
                clickFace( face );
            else if ( c >= 0 )
                clickCell( c );
            else if ( g >= 0 )
                openHire( g );
            else if ( other >= 0 && other != t.number )
                t.next = other;
            else if ( t.y >= 413 && t.y < 451 && t.x >= 80 && t.x < 118 )
                go( HALL );
            else if ( t.y >= 413 && t.y < 451 && t.x >= 122 && t.x < 160 && has( FORT ) )
                go( YARD );
        }

        /* ---- drawing ---- */
        void statusDraw( const Band & b, const int x )
        {
            textMiddle( b, x, 556, typeLine()[0] ? typeLine() : t.status, PAL_WHITE );
        }

        /* the buildings, the picture's corner at x, y; moves: with what moves in them */
        void drawBuildings( const Band & top, const int x, const int y, const bool moves )
        {
            if ( !top.w || !top.h )
                return;
            t.back.draw( top, x, y );
            for ( int i = 0; i < places(); ++i )
                if ( t.seen[i] && t.place[i] ) {
                    const int over = moves ? frameNow( i, t.ms ) : 0;
                    const bool grows = moves && i == t.grows;
                    /* it appears by more and more of its pixels, evenly spread: the colours are a palette's */
                    static uint8_t under[GAME_W * BAND_H] H3_COLD;
                    const Band c = grows && t.growStep < SOLID ? top.cut( x + placeAt( i ).x, y + placeAt( i ).y, t.place[i]->fullW, t.place[i]->fullH ) : Band{};
                    for ( int k = 0; c.w && k < c.h; ++k )
                        memcpy( under + k * c.w, c.px + k * c.stride, c.w );
                    put( top, t.place[i], 0, x + placeAt( i ).x, y + placeAt( i ).y );
                    if ( over )
                        put( top, t.place[i], over, x + placeAt( i ).x, y + placeAt( i ).y );
                    static const uint8_t when[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
                    for ( int k = 0; c.w && k < c.h; ++k )
                        for ( int n = 0; n < c.w; ++n )
                            if ( when[( c.y + k ) & 3][( c.x + n ) & 3] >= t.growStep )
                                c.px[k * c.stride + n] = under[k * c.w + n];
                }
            if ( const int lined = t.grows >= 0 ? t.grows : t.lit; moves && lined >= 0 && ( t.grows >= 0 || prefs.outlines ) && ( t.grows < 0 || t.growStep > SOLID ) && t.edge.px ) { /* over all of them */
                const int ex = x + placeAt( lined ).x, ey = y + placeAt( lined ).y;
                const Band c = top.cut( ex, ey, t.edge.w, t.edge.h );
                for ( int k = 0; c.w && k < c.h; ++k )
                    for ( int n = 0; n < c.w; ++n )
                        if ( const uint8_t v = t.edge.px[( c.y + k - ey ) * t.edge.w + c.x + n - ex]; v != PAL_BLACK )
                            c.px[k * c.stride + n] = t.grows < 0 ? v : t.line[v];
            }
        }

        void drawStreet( const Band & b )
        {
            drawBuildings( b.cut( 0, 0, GAME_W, PANEL_Y ), 0, 0, true );
            if ( b.y + b.h <= PANEL_Y )
                return;
            const Town & town = here();
            const World & w = world();
            t.panel.draw( b, 0, PANEL_Y );
            t.bar.draw( b, 3, 575 );
            char s[32];
            put( b, t.town, ( has( FORT ) ? 0 : 18 ) + town.type * 2 + town.built, 15, 387 );
            textMiddle( b, 153, 387, town.name, inkYellow );
            put( b, t.halls, has( CAPITOL ) ? 3 : has( CITY_HALL ) ? 2 : has( TOWN_HALL ) ? 1 : 0, 80, 413 );
            put( b, t.forts, has( CASTLE ) ? 2 : has( CITADEL ) ? 1 : has( FORT ) ? 0 : 3, 122, 413 );
            snprintf( s, sizeof s, "%d", worldTownIncome( town ) );
            textMiddle( b, 195, 437, s, PAL_WHITE );
            for ( int i = 0; i < LEVELS; ++i ) {
                const int x = 14 + 55 * ( i % 4 ), y = i < 4 ? 459 : 507;
                if ( !has( DWELLING + i ) )
                    continue;
                put( b, t.small, t.facts->creature[i][upgraded( i )] + 2, x + 8, y );
                snprintf( s, sizeof s, "%u", town.pool[i] );
                textMiddle( b, x + 24, y + 31, s, PAL_WHITE );
            }
            if ( worldKeeper( town ) >= 0 )
                t.face[0].draw( b, FACES_X, CELLS_Y[0] );
            else
                put( b, t.crest, w.player, FACES_X, CELLS_Y[0] );
            const bool visits = worldVisitor( town ) >= 0;
            if ( visits )
                t.face[1].draw( b, FACES_X, CELLS_Y[1] );
            if ( t.row >= 0 )
                put( b, t.large, 1, FACES_X, CELLS_Y[t.row] );
            for ( int i = 0; i < ( visits ? 2 * ARMY : ARMY ); ++i ) {
                const int x = CELLS_X + CELLS_STEP * ( i % ARMY ), y = CELLS_Y[i / ARMY];
                const Force & f = cell( i );
                if ( f.who == NOBODY )
                    continue;
                put( b, t.large, f.who + 2, x, y );
                if ( t.from == i )
                    put( b, t.large, 1, x, y );
                snprintf( s, sizeof s, "%u", f.many );
                textDraw( b, x + CELL_W - 2 - textWidth( s, MEDIUM ), y + CELL_H - 19, s, PAL_WHITE, MEDIUM );
            }
            int own[48];
            const int n = mine( own, 48 );
            for ( int i = 0; i < 3; ++i ) {
                const int at = t.first + i;
                const Town * o = at < n ? &worldTown( own[at] ) : nullptr;
                put( b, t.towns, o ? 2 + ( o->has >> FORT & 1 ? 0 : 18 ) + o->type * 2 + o->built : 0, 744, 430 + 32 * i );
                if ( o && own[at] == t.number )
                    put( b, t.towns, 1, 744, 430 + 32 * i );
            }
            statusDraw( b, 370 );
            resourcesDraw( b, 36, 85, 610, 180 );
        }

        void drawHall( const Band & b )
        {
            t.hall.draw( b, 0, 0 );
            char s[64];
            nameOf( has( CAPITOL ) ? CAPITOL : has( CITY_HALL ) ? CITY_HALL : has( TOWN_HALL ) ? TOWN_HALL : VILLAGE_HALL, s, sizeof s );
            textMiddle( b, 400, 4, s, inkYellow, MEDIUM );
            Box list[20];
            for ( int i = 0, n = boxes( list ); i < n; ++i ) {
                const Box & x = list[i];
                if ( x.id == NOTHING || x.y >= b.y + b.h || x.y + 94 <= b.y )
                    continue;
                put( b, t.icons, x.id, x.x + 2, x.y + 2 );
                const BuildState st = worldBuildState( here(), x.id );
                put( b, t.plates, st == BUILT ? 0 : st == CAN ? 1 : st == POOR ? 2 : st == NEVER ? 3 : 2, x.x + 1, x.y + 73 );
                if ( st != CAN )
                    put( b, t.marks, st == BUILT ? 0 : st == POOR ? 2 : 1, x.x + 136, x.y + 56 );
                nameOf( x.id, s, sizeof s );
                textMiddle( b, x.x + 77, x.y + 74, s, PAL_WHITE );
            }
            statusDraw( b, 370 );
            t.barHigh.draw( b, 3, 575 );
            resourcesDraw( b, 32, 76, 554, 180 );
        }

        /* a creature on its town's ground; as it stands in a battle, its middle in the card's middle */
        void drawCard( const Band & b, const int level, const int which, const int x, const int y, const int h )
        {
            const Band c = b.cut( x, y, CARD_W, h );
            if ( !c.w || !c.h )
                return;
            t.card.draw( c, x, y );
            Sprite * s = t.creature[level][which];
            const Group * g = s ? s->find( 2 ) : nullptr;
            if ( !g || !g->count )
                g = s ? s->find( 0 ) : nullptr;
            if ( !g || !g->count )
                return;
            const Frame & f = s->frame[g->first];
            draw( c, *s, g->first + static_cast<int>( t.ms / 120 ) % g->count, x + CARD_W / 2 - f.x - f.w / 2, y - 155 );
        }

        void drawYard( const Band & b )
        {
            t.yard.draw( b, 0, 0 );
            char s[64];
            nameOf( has( CASTLE ) ? CASTLE : has( CITADEL ) ? CITADEL : FORT, s, sizeof s );
            textMiddle( b, 400, 1, s, inkYellow, MEDIUM );
            for ( int i = 0; i < LEVELS; ++i ) {
                const int x = i == 6 ? 206 : i & 1 ? 404 : 10, y = i == 6 ? 421 : 22 + i / 2 * 133;
                if ( y >= b.y + b.h || y + 130 <= b.y )
                    continue;
                const bool up = upgraded( i );
                const Creature & c = worldCreature( t.facts->creature[i][up] );
                t.stats.draw( b, x + 261, y + 3 );
                drawCard( b, i, up, x + 159, y + 4, YARD_CARD_H );
                const int id = up ? DWELLING_UP + i : DWELLING + i;
                put( b, t.icons, id, x + 4, y + 21 );
                textMiddle( b, x + 78, y + 3, c.plural, PAL_WHITE );
                nameOf( id, s, sizeof s );
                textMiddle( b, x + 78, y + 93, s, PAL_WHITE );
                if ( has( DWELLING + i ) )
                    snprintf( s, sizeof s, "%s%u", phrase( 218 ), here().pool[i] );
                else
                    s[0] = 0;
                textMiddle( b, x + 78, y + 110, s, has( DWELLING + i ) ? PAL_WHITE : inkYellow );
                static const uint16_t names[6] = { 191, 192, 200, 389, 194, 195 };
                static const uint8_t rows[6] = { 4, 24, 45, 65, 86, 106 };
                const int value[6] = { c.attack, c.defense, c.low, c.hp, c.speed, has( DWELLING + i ) ? worldGrowth( here(), i ) : c.growth };
                for ( int k = 0; k < 6; ++k ) {
                    if ( k == 2 && c.low != c.high )
                        snprintf( s, sizeof s, "%u-%u", c.low, c.high );
                    else
                        snprintf( s, sizeof s, "%d", value[k] );
                    const char * const what = phrase( names[k] ); /* a long one of a translation: "Dmg" */
                    textDraw( b, x + 289, y + rows[k], k == 2 && textWidth( what ) + textWidth( s ) > 90 ? phrase( 387 ) : what, PAL_WHITE );
                    textDraw( b, x + 381 - textWidth( s ), y + rows[k], s, PAL_WHITE );
                }
            }
            statusDraw( b, 370 );
            t.barHigh.draw( b, 3, 575 );
            resourcesDraw( b, 32, 76, 554, 180 );
        }

        /* resources with figures below, in rows of four around a middle */
        void drawCost( const Band & b, const uint16_t * cost, const int times, const int x, const int y, const int step, const int under )
        {
            int list[RESOURCES], n = 0;
            for ( int r = 0; r < RESOURCES; ++r )
                if ( cost[r] )
                    list[n++] = r;
            for ( int i = 0; i < n; ++i ) {
                const int row = i / 4, in = std::min( 4, n - row * 4 );
                const int cx = x + ( i % 4 ) * step - ( in - 1 ) * step / 2, cy = y + row * 60;
                put( b, t.goods, list[i], cx - 16, cy );
                char s[16];
                snprintf( s, sizeof s, "%d", cost[list[i]] * times );
                textMiddle( b, cx, cy + under, s, PAL_WHITE );
            }
        }

        void shadow( const Band & b, const int x, const int y, const int w, const int h )
        {
            for ( const Band & c : { b.cut( x + w, y + 8, 8, h ), b.cut( x + 8, y + h, w - 8, 8 ) } )
                for ( int i = 0; c.w && i < c.h; ++i )
                    for ( int k = 0; k < c.w; ++k )
                        c.px[i * c.stride + k] = shade[1][c.px[i * c.stride + k]];
        }

        void drawBuild( const Band & b )
        {
            constexpr int X = BUILD_X, Y = BUILD_Y;
            textCover( X, Y, t.build.w + 8, t.build.h + 8 );
            t.build.draw( b, X, Y );
            shadow( b, X, Y, t.build.w, t.build.h );
            char name[64], about[480], s[400];
            worldBuilding( here(), t.building, name, sizeof name, about, sizeof about );
            const BuildState st = worldBuildState( here(), t.building );
            said( s, sizeof s, 596, { name } );
            textMiddle( b, X + 197, Y + 20, s, inkYellow, MEDIUM );
            put( b, t.icons, t.building, X + 125, Y + 50 );
            textBox( b, X + 36, Y + 136, 323, 66, about, PAL_WHITE );
            if ( st == NEEDS ) {
                const uint64_t need = worldMissing( here(), t.building );
                int n = snprintf( s, sizeof s, "%s ", phrase( 53 ) );
                for ( int i = 0, first = 1; i < BUILDINGS; ++i )
                    if ( need >> i & 1 && n < static_cast<int>( sizeof s ) - 70 ) {
                        nameOf( i, name, sizeof name );
                        n += snprintf( s + n, sizeof s - n, "%s%s", first ? "" : ", ", name );
                        first = 0;
                    }
            }
            else if ( st == CAN || st == TODAY )
                said( s, sizeof s, st == CAN ? 220 : 224 );
            else {
                nameOf( t.building, name, sizeof name );
                said( s, sizeof s, "hallinfo.txt", st == POOR ? 6 : st == NEVER ? 2 : 4, 0, { name } );
            }
            textBox( b, X + 36, Y + 217, 323, 66, s, PAL_WHITE );
            drawCost( b, worldCost( here(), t.building ), 1, X + 197, Y + 305, 76, 35 );
        }

        void drawThumb( const Band & b )
        {
            const Track k = track();
            const int all = most();
            put( b, t.slider, 4, k.x + 16 + ( all ? static_cast<int>( static_cast<int64_t>( k.run() ) * t.many / all ) : 0 ), k.y );
        }

        void drawHire( const Band & b )
        {
            constexpr int X = HIRE_X, Y = HIRE_Y;
            textCover( X, Y, t.hire.w + 8, t.hire.h + 8 );
            t.hire.draw( b, X, Y );
            shadow( b, X, Y, t.hire.w, t.hire.h );
            const Creature & c = worldCreature( hired() );
            char s[64];
            snprintf( s, sizeof s, "Recruit %s", c.plural );
            textMiddle( b, X + 243, Y + 20, s, inkYellow, BIG );
            const bool two = upgraded( t.level );
            for ( int i = 0; i < 1 + two; ++i ) {
                const int x = two ? X + 243 - 111 + 120 * i : X + 243 - 51;
                drawCard( b, t.level, i, x + 1, Y + 65, CARD_H );
                frameDraw( b, x, Y + 64, 102, 132, i == t.which ? inkYellow : inkGold );
                if ( i == t.which )
                    frameDraw( b, x - 1, Y + 63, 104, 134, inkYellow );
            }
            const int cost[2] = { X + 113, X + 371 };
            textMiddle( b, cost[0], Y + 224, phrase( 347 ), PAL_WHITE );
            textMiddle( b, cost[1], Y + 224, phrase( 467 ), PAL_WHITE );
            drawCost( b, c.cost, 1, cost[0], Y + 244, 44, 35 );
            if ( t.many )
                drawCost( b, c.cost, t.many, cost[1], Y + 244, 44, 35 );
            textMiddle( b, X + 205, Y + 227, phrase( 466 ), PAL_WHITE );
            textMiddle( b, X + 280, Y + 227, phrase( 17 ), PAL_WHITE );
            snprintf( s, sizeof s, "%d", here().pool[t.level] - t.many );
            textMiddle( b, X + 205, Y + 246, s, PAL_WHITE );
            snprintf( s, sizeof s, "%d", t.many );
            textMiddle( b, X + 280, Y + 246, s, PAL_WHITE );
            drawThumb( b );
        }

        /* the game's text with %d and %s in it: what they stand for is put in by turns. It comes from a file, so
         * it is no format for printf */
        void fill( char * to, const uint32_t size, const char * text, const char * const * with, int count )
        {
            uint32_t k = 0;
            for ( ; *text && k + 1 < size; ++text )
                if ( text[0] == '%' && ( text[1] == 'd' || text[1] == 's' ) ) {
                    for ( const char * p = count-- > 0 ? *with++ : ""; *p && k + 1 < size; )
                        to[k++] = *p++;
                    ++text;
                }
                else
                    to[k++] = *text;
            to[k] = 0;
        }

        void drawShop( const Band & b )
        {
            constexpr int X = SHOP_X, Y = SHOP_Y;
            textCover( X, Y, t.shop.w + 8, t.shop.h + 8 );
            t.shop.draw( b, X, Y );
            shadow( b, X, Y, t.shop.w, t.shop.h );
            int gives, gets;
            const int markets = worldMarkets();
            const bool offer = marketRate( markets, t.give, t.want, gives, gets );
            char s[256], n[2][16];
            textMiddle( b, X + 300, Y + 15, t.shopText[SHOP_TITLE], inkYellow, BIG );
            if ( offer ) {
                char what[2][32];
                worldResource( t.want, what[0], sizeof what[0] );
                worldResource( t.give, what[1], sizeof what[1] );
                snprintf( n[0], sizeof n[0], "%d", gets );
                snprintf( n[1], sizeof n[1], "%d", gives );
                const auto units = []( const int i ) { return t.shopText[i == 1 ? SHOP_UNIT : SHOP_UNITS]; };
                const char * const with[6] = { n[0], units( gets ), what[0], n[1], units( gives ), what[1] };
                fill( s, sizeof s, t.shopText[SHOP_OFFER], with, 6 );
            }
            else
                snprintf( s, sizeof s, "%s", t.shopText[t.dealt ? SHOP_DONE : SHOP_HELLO] );
            textBox( b, X + 316, Y + 48, 256, 75, s, PAL_WHITE );
            textMiddle( b, X + 158, Y + 141, t.shopText[SHOP_OWN], PAL_WHITE );
            textMiddle( b, X + 445, Y + 141, t.shopText[SHOP_GOODS], PAL_WHITE );
            for ( int side = 0; side < 2; ++side ) {
                int x, y;
                for ( int r = 0; r < RESOURCES; ++r ) {
                    shopCell( side, r, x, y );
                    put( b, t.goods, r, x + 19, y + 9 );
                    int from, to;
                    if ( !side )
                        snprintf( s, sizeof s, "%d", world().have[r] );
                    else if ( t.give < 0 )
                        s[0] = 0;
                    else if ( !marketRate( markets, t.give, r, from, to ) )
                        snprintf( s, sizeof s, "%s", t.shopText[SHOP_SAME] );
                    else if ( from == 1 )
                        snprintf( s, sizeof s, "%d", to );
                    else
                        snprintf( s, sizeof s, "%d/%d", to, from );
                    textMiddle( b, x + 35, y + 49, s, PAL_WHITE );
                    if ( r == ( side ? t.want : t.give ) )
                        for ( int i = 1; i < 3; ++i )
                            frameDraw( b, x - i, y - i, 69 + 2 * i, 66 + 2 * i, inkYellow );
                }
                if ( !offer )
                    continue;
                x = X + ( side ? 410 : 122 );
                put( b, t.goods, side ? t.want : t.give, x + 19, Y + 457 );
                snprintf( s, sizeof s, "%d", t.many * ( side ? gets : gives ) );
                textMiddle( b, x + 35, Y + 497, s, PAL_WHITE );
            }
            drawThumb( b );
            textMiddle( b, X + 300, Y + 570, t.status, PAL_WHITE );
        }

        void drawInn( const Band & b )
        {
            constexpr int X = INN_X, Y = INN_Y;
            textCover( X, Y, t.inn.w + 8, t.inn.h + 8 );
            t.inn.draw( b, X, Y );
            shadow( b, X, Y, t.inn.w, t.inn.h );
            /* the original plays a film here: the house itself, as it stands in the town */
            for ( int i = 0; i < places(); ++i )
                if ( placeAt( i ).id == TAVERN && t.place[i] ) {
                    const Frame & f = t.place[i]->frame[0];
                    const int left = std::max( 0, std::min( placeAt( i ).x + f.x + f.w / 2 - 128, GAME_W - 256 ) );
                    const int top = std::max( 0, std::min( placeAt( i ).y + f.y + f.h / 2 - 60, PANEL_Y - 120 ) );
                    drawBuildings( b.cut( X + 70, Y + 56, 256, 120 ), X + 70 - left, Y + 56 - top, false );
                    break;
                }
            const World & w = world();
            textMiddle( b, X + 197, Y + 20, phrase( "jktext.txt", 37 ), inkYellow, BIG );
            textBox( b, X + 32, Y + 192, 330, 66, t.rumor, PAL_WHITE );
            textMiddle( b, X + 145, Y + 275, phrase( "jktext.txt", 38 ), inkYellow, MEDIUM );
            char s[128];
            snprintf( s, sizeof s, "%d", HERO_COST );
            textMiddle( b, X + 320, Y + 321, s, PAL_WHITE );
            for ( int i = 0; i < OFFERS; ++i ) {
                const int x = X + 72 + 90 * i;
                if ( !w.offered[i] )
                    continue;
                t.face[2 + i].draw( b, x, Y + 299 );
                if ( i != t.guest )
                    continue;
                frameDraw( b, x - 1, Y + 298, CELL_W + 2, CELL_H + 2, inkYellow );
                const Hero & h = w.offer[i];
                said( s, sizeof s, 216, { h.name, h.level, h.rank, worldArtsOf( h ) } );
                textBox( b, X + 30, Y + 374, 233, 32, s, PAL_WHITE );
            }
            textMiddle( b, X + 197, Y + 482, innTrouble(), PAL_WHITE );
        }

        void drawSmith( const Band & b )
        {
            constexpr int X = SMITH_X, Y = SMITH_Y;
            textCover( X, Y, SMITH_W + 8, SMITH_H + 8 );
            t.smith.draw( b, X, Y );
            shadow( b, X, Y, t.smith.w, t.smith.h );
            const Creature & c = worldCreature( t.machine );
            const Band yard = b.cut( X + 64, Y + 50, 200, 150 );
            if ( yard.w && yard.h ) {
                t.forge.draw( yard, X + 64, Y + 50 );
                const Group * const g = t.engine ? t.engine->find( 2 ) : nullptr;
                if ( g && g->count )
                    draw( yard, *t.engine, g->first + static_cast<int>( t.ms / 120 ) % g->count, X + 64 - 113, Y + 50 - 125 );
            }
            char s[64];
            said( s, sizeof s, 275, { c.name } );
            textMiddle( b, X + 165, Y + 20, s, inkYellow, textWidth( s, BIG ) < SMITH_W - 40 ? BIG : MEDIUM );
            textMiddle( b, X + 165, Y + 210, phrase( "jktext.txt", 14 ), PAL_WHITE, MEDIUM );
            put( b, t.goods, GOLD, X + 148, Y + 244 );
            snprintf( s, sizeof s, "%u", c.cost[GOLD] );
            textMiddle( b, X + 165, Y + 284, s, PAL_WHITE, MEDIUM );
            textMiddle( b, X + 165, Y + SMITH_H - 25, smithTrouble(), PAL_WHITE );
        }

        void drawHarbour( const Band & b )
        {
            constexpr int X = SMITH_X, Y = SMITH_Y;
            textCover( X, Y, SMITH_W + 8, SMITH_H + 8 );
            t.smith.draw( b, X, Y );
            shadow( b, X, Y, t.smith.w, t.smith.h );
            const Band sea = b.cut( X + 100, Y + 69, t.forge.w, t.forge.h );
            if ( sea.w && sea.h ) {
                t.forge.draw( sea, X + 100, Y + 69 );
                const Group * const g = t.engine ? t.engine->find( 7 ) : nullptr;
                Look look;
                look.flag = static_cast<uint8_t>( PAL_PLAYER + world().player );
                if ( g && g->count )
                    draw( sea, *t.engine, g->first + static_cast<int>( t.ms / 120 ) % g->count, X + 100 + ( t.forge.w - t.engine->fullW ) / 2, Y + 69 + ( t.forge.h - t.engine->fullH ) / 2, look );
            }
            textMiddle( b, X + 164, Y + 27 - textHeight( BIG ) / 2, phrase( "jktext.txt", 13 ), inkYellow, BIG );
            textMiddle( b, X + 164, Y + 212, phrase( "jktext.txt", 14 ), PAL_WHITE, MEDIUM );
            put( b, t.goods, GOLD, X + 100, Y + 244 );
            put( b, t.goods, WOOD, X + 196, Y + 244 );
            char s[16];
            snprintf( s, sizeof s, "%d", BOAT_GOLD );
            textMiddle( b, X + 118, Y + 287, s, PAL_WHITE );
            snprintf( s, sizeof s, "%d", BOAT_WOOD );
            textMiddle( b, X + 212, Y + 287, s, PAL_WHITE );
            textMiddle( b, X + 164, Y + t.smith.h - 25, worldDockState( t.number, -1 ) == DOCK_POOR ? phrase( 330 ) : "", PAL_WHITE );
        }

        void drawTown( const Band & b )
        {
            /* without what a window hides */
            if ( t.view == HALL )
                drawHall( b );
            else if ( t.view == YARD )
                drawYard( b );
            else
                drawStreet( b );
            if ( t.window != NONE ) { /* the screen's own buttons stay as they are */
                const Window w = t.window;
                t.window = NONE;
                drawButtons( b );
                t.window = w;
                if ( w == BUILD )
                    drawBuild( b );
                else if ( w == INN )
                    drawInn( b );
                else if ( w == SHOP )
                    drawShop( b );
                else if ( w == SMITH )
                    drawSmith( b );
                else if ( w == HARBOUR )
                    drawHarbour( b );
                else
                    drawHire( b );
            }
            drawButtons( b );
        }

        bool loadAll( const Archives & a, const int number )
        {
            const Town & town = worldTown( number );
            t.facts = &TOWNS[town.type];
            const Lod &pic = a.pictures, &spr = a.sprites;
            char name[24];
            const auto image = [&]( Image & to, const char * file ) {
                snprintf( name, sizeof name, "%s.pcx", file );
                return to.load( pic, name );
            };
            static const int lines[SHOP_TEXTS] = { 158, 159, 161, 162, 163, 164, 165, 169, 271 };
            worldLine( pic, lines, SHOP_TEXTS, t.shopText[0], sizeof t.shopText[0] );
            /* the sprites first: one that is new to the swap file takes two megabytes for a moment */
            for ( int i = 0; i < places(); ++i ) {
                snprintf( name, sizeof name, "%s.def", placeAt( i ).def );
                t.place[i] = spriteLoad( spr, name );
            }
            snprintf( name, sizeof name, "%s.def", t.facts->icons );
            t.icons = spriteLoad( spr, name );
            for ( int i = 0; i < LEVELS * 2; ++i ) {
                snprintf( name, sizeof name, "%s.def", CREATURE_DEF[t.facts->creature[i / 2][i & 1]] );
                t.creature[i / 2][i & 1] = spriteLoad( spr, name );
            }
            const struct
            {
                Sprite ** to;
                const char * name;
            } list[] = { { &t.plates, "tpthbar" },  { &t.marks, "tpthchk" },    { &t.halls, "itmtl" },     { &t.forts, "itmcl" },    { &t.towns, "itpa" },
                         { &t.town, "itpt" },       { &t.large, "twcrport" },   { &t.small, "cprsmall" },  { &t.crest, "crest58" },  { &t.corner, "tsbtns" },
                         { &t.up, "iam014" },       { &t.down, "iam015" },      { &t.okay, "tpmage1" },    { &t.buy30, "ibuy30" },   { &t.no30, "icancel" },
                         { &t.buy32, "iby6432" },   { &t.no32, "icn6432" },     { &t.most, "ircbtns" },    { &t.slider, "igpcrdiv" }, { &t.goods, "resource" },
                         { &t.hireHero, "tptav01" }, { &t.guild, "tptav02" }, { &t.deal, "tpmrkb" }, { &t.okay32, "iok6432" }, { &t.give32, "tpmrkbu1" } };
            for ( const auto & l : list ) {
                snprintf( name, sizeof name, "%s.def", l.name );
                if ( !( *l.to = spriteLoad( spr, name ) ) )
                    return false;
            }
            if ( !t.icons || !spriteLoad( spr, "cradvntr.def" ) )
                return false;
            if ( !image( t.back, t.facts->back ) || !image( t.panel, "townscrn" ) || !image( t.hall, t.facts->hall ) || !image( t.yard, "tpcastl7" )
                 || !image( t.build, "tpubuild" ) || !image( t.hire, "tprcrt" ) )
                return false;
            image( t.bar, "aresbar" );
            image( t.barHigh, "kresbar" );
            image( t.card, t.facts->creatures );
            image( t.stats, "tpcainfo" );
            loadFaces();
            return true;
        }

        Image * const images[] = { &t.back, &t.panel, &t.bar, &t.barHigh, &t.hall, &t.yard, &t.build, &t.hire, &t.card, &t.stats, &t.inn, &t.shop, &t.smith, &t.forge, &t.edge,
                                   &t.face[0], &t.face[1], &t.face[2], &t.face[3] };
    }

    bool townOpen( const Archives & a, const int number )
    {
        clear();
        t.cache = cacheSize();
        cacheSize( 0 ); /* its memory is lent to the loading */
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the town";
            return false;
        }
        t.mark = spritesMark();
        t.open = true;
        t.number = number;
        t.a = &a;
        t.from = t.row = -1;
        t.next = -1;
        t.grows = t.lit = -1;
        t.x = t.y = -1;
        lastError = nullptr;
        if ( !paletteBegin() || !loadAll( a, number ) || !swapSync() ) {
            const char * why = lastError;
            if ( paletteCounting() )
                paletteEnd( false );
            townClose();
            lastError = why ? why : "a picture of the town is missing";
            return false;
        }
        inksCount();
        paletteEnd( true );
        inksFind();
        spritesRemap();
        for ( Image * i : images )
            i->remap();
        cacheGive( 3072 * 1024 );
        if ( cacheSize() < 1024 * 1024 ) { /* a very large map: the pages of its street are worth more than what is behind it */
            spareSome();
            cacheGive( 3072 * 1024 );
        }
        sceneSpare( spareSome );
        findSeen();
        int own[48];
        const int n = mine( own, 48 );
        for ( int i = 0; i < n; ++i )
            if ( own[i] == number )
                t.first = std::max( 0, std::min( i - 1, n - 3 ) );
        sceneCover( drawTown );
        return true;
    }

    void townClose()
    {
        if ( !t.open )
            return;
        sceneCover( nullptr );
        sceneSpare( nullptr );
        for ( Image * i : images )
            i->drop();
        cacheSize( 0 ); /* the town's is another size */
        spritesRelease( t.mark );
        paletteBack( t.palette );
        inksFind();
        const uint32_t bytes = t.cache;
        clear();
        cacheGive( bytes );
    }

    void townStep( const uint32_t ms )
    {
        const uint32_t was = t.ms;
        t.ms += ms;
        growStep( ms );
        if ( t.view == STREET ) {
            for ( int i = 0; i < places(); ++i ) {
                if ( !t.seen[i] || !t.place[i] )
                    continue;
                const int a = frameNow( i, was ), b = frameNow( i, t.ms );
                const Frame &f = t.place[i]->frame[a], &g = t.place[i]->frame[b];
                if ( a == b || f.swapAt == g.swapAt )
                    continue;
                const int x = std::min( f.x, g.x ), y = std::min( f.y, g.y );
                touch( placeAt( i ).x + x, placeAt( i ).y + y, std::max( f.x + f.w, g.x + g.w ) - x,
                       std::min( std::max( f.y + f.h, g.y + g.h ) - y, PANEL_Y - placeAt( i ).y - y ) );
            }
        }
        if ( was / 120 == t.ms / 120 )
            return;
        if ( !t.told && t.grows < 0 && t.view == STREET && t.window == NONE )
            gifts(); /* on coming in, after building, hiring and changing places */
        if ( t.window == HIRE )
            touch( HIRE_X + 132, HIRE_Y + 64, 222, 132 );
        if ( t.window == SMITH || t.window == HARBOUR )
            touch( SMITH_X + 64, SMITH_Y + 50, 200, 150 );
        if ( t.view == YARD )
            for ( int i = 0; i < LEVELS; ++i )
                touch( ( i == 6 ? 206 : i & 1 ? 404 : 10 ) + 159, ( i == 6 ? 421 : 22 + i / 2 * 133 ) + 4, CARD_W, YARD_CARD_H );
    }

    void townMouse( const int x, const int y, const bool down, const bool held, const int wheel )
    {
        const bool moved = x != t.x || y != t.y;
        t.x = x;
        t.y = y;
        Button list[8];
        const int n = buttons( list );
        const Button * at = nullptr;
        for ( int i = 0; i < n; ++i ) {
            if ( over( list[i] ) )
                at = &list[i];
            if ( list[i].act == t.armed && t.armed != NO_ACT ) {
                const bool inside = over( list[i] );
                if ( inside != t.inside || !held )
                    touch( list[i].x, list[i].y, list[i].w, list[i].h );
                t.inside = inside;
            }
        }
        if ( down ) {
            if ( at ) {
                if ( at->works ) {
                    t.armed = at->act;
                    buttonSound();
                    t.inside = true;
                    touch( at->x, at->y, at->w, at->h );
                }
            }
            else
                click();
        }
        else if ( !held && t.armed != NO_ACT ) {
            const Act a = t.armed;
            t.armed = NO_ACT;
            if ( t.inside )
                act( a );
        }
        const bool slides = t.window == HIRE || t.window == SHOP;
        if ( t.dragging && slides ) {
            const int run = track().run();
            const int64_t at = std::max( 0, std::min( run, x - track().x - 16 - THUMB / 2 ) );
            setMany( static_cast<int>( ( at * most() + run / 2 ) / run ) );
        }
        if ( !held )
            t.dragging = false;
        if ( wheel && slides )
            setMany( t.many + wheel );
        if ( moved && !held )
            hover();
    }

    void townBack()
    {
        if ( t.window != NONE )
            openWindow( NONE );
        else if ( t.view != STREET )
            go( STREET );
        else
            t.next = -2;
    }

    void townEnter()
    {
        if ( ( t.window == HIRE || t.window == SHOP ) && !t.many )
            setMany( most() );
        else if ( t.window != NONE )
            buy();
        else if ( t.view == STREET )
            go( HALL );
    }

    void townTavern()
    {
        if ( has( TAVERN ) && t.window == NONE ) {
            if ( t.view != STREET )
                go( STREET );
            openInn();
        }
    }

    void townMarket()
    {
        if ( has( MARKETPLACE ) && t.window == NONE ) {
            if ( t.view != STREET )
                go( STREET );
            openShop();
        }
    }

    void townHarbour()
    {
        if ( has( SHIPYARD ) && t.window == NONE ) {
            if ( t.view != STREET )
                go( STREET );
            openHarbour();
        }
    }

    void townSmith()
    {
        if ( has( BLACKSMITH ) && t.window == NONE ) {
            if ( t.view != STREET )
                go( STREET );
            openSmith( BLACKSMITH );
        }
    }

    void townGuild()
    {
        if ( worldGuild( here() ) && t.window == NONE )
            t.next = -3;
    }

    int townNext()
    {
        const int n = t.next;
        t.next = -1;
        return n;
    }

    void townAnew()
    {
        t.row = t.from = -1;
        loadFaces();
        touchAll();
    }

    bool townSays( Ask & to )
    {
        const bool told = t.told;
        t.told = false;
        if ( told )
            to = t.asked;
        return told;
    }

    const Image & townBar()
    {
        return t.bar;
    }

    bool townTip( const int x, const int y, Tip & to )
    {
        t.x = x;
        t.y = y;
        const auto in = [x, y]( const int l, const int u, const int w, const int h ) { return x >= l && x < l + w && y >= u && y < u + h; };
        int side;
        switch ( t.window ) {
        case HIRE: {
            const bool two = upgraded( t.level );
            for ( int i = 0; i <= two; ++i )
                if ( in( HIRE_X + 243 - ( two ? 111 : 51 ) + 120 * i, HIRE_Y + 64, 102, 132 ) ) {
                    aboutLevel( t.level, i, to );
                    return true;
                }
            return false;
        }
        case SHOP:
            if ( const int r = shopAt( side ); r >= 0 ) {
                worldResource( r, to.title, sizeof to.title );
                return true;
            }
            return false;
        case INN:
            for ( int i = 0; i < OFFERS; ++i )
                if ( in( INN_X + 72 + 90 * i, INN_Y + 299, CELL_W, CELL_H ) && world().offered[i] ) {
                    tipHero( to, world().offer[i] );
                    return true;
                }
            return false;
        case SMITH:
            if ( !in( SMITH_X + 40, SMITH_Y + 60, SMITH_W - 80, 180 ) )
                return false;
            tipBeast( to, t.machine, 0, nullptr, nullptr );
            return true;
        case NONE:
            break;
        default:
            return false;
        }
        if ( t.view == HALL ) {
            const int id = boxAt();
            if ( id >= 0 ) {
                worldBuilding( here(), id, to.title, sizeof to.title, to.text, sizeof to.text );
                return true;
            }
            return tipBar( to, *t.a, x, y, 32, 76, 554 );
        }
        if ( t.view == YARD ) {
            const int level = yardAt();
            if ( level >= 0 ) {
                aboutLevel( level, upgraded( level ), to );
                return true;
            }
            return tipBar( to, *t.a, x, y, 32, 76, 554 );
        }
        if ( y < PANEL_Y ) {
            const int id = buildingAt( x, y );
            if ( id >= 0 )
                aboutBuilding( id, to );
            return id >= 0;
        }
        const int c = cellAt( x, y ), g = growthAt( x, y ), other = listAt( x, y ), face = faceAt( x, y );
        if ( face >= 0 ) {
            if ( heroIn( face ) < 0 )
                return false;
            tipHero( to, world().list[heroIn( face )] );
        }
        else if ( c >= 0 ) {
            if ( cell( c ).who == NOBODY )
                return false;
            tipBeast( to, cell( c ).who, cell( c ).many, leads( c ), c < ARMY ? worldGuard( here() ) : nullptr );
        }
        else if ( g >= 0 )
            aboutLevel( g, upgraded( g ), to );
        else if ( other >= 0 )
            tipTown( to, other );
        else if ( in( 15, 387, 58, 64 ) )
            tipTown( to, t.number );
        else if ( in( 80, 413, 38, 38 ) )
            aboutBuilding( has( CAPITOL ) ? CAPITOL : has( CITY_HALL ) ? CITY_HALL : has( TOWN_HALL ) ? TOWN_HALL : VILLAGE_HALL, to );
        else if ( in( 122, 413, 38, 38 ) )
            aboutBuilding( has( CASTLE ) ? CASTLE : has( CITADEL ) ? CITADEL : FORT, to );
        else
            return tipBar( to, *t.a, x, y, 36, 85, 610 );
        return true;
    }
}
