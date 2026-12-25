/*
 * pico-heroes3 - see scenario.h. The places are the original's, as VCMI has them (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "scenario.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "campaign.h"
#include "cues.h"
#include "paint.h"
#include "panel.h"

namespace h3
{
    namespace
    {
        constexpr int MOST = 400, ROWS = 18, ROW_H = 25, ROWS_Y = 122, LIST_X = 25, LIST_W = 350, CARD = 393, TOP = 6;
        constexpr int LONG = 4000, SAVE_ROWS = 16; /* LONG: of a description */

        enum Act : uint8_t
        {
            NO_ACT,
            SIZE,        /* + 0..4 */
            SORT = 8,    /* + 0..5 */
            LEVEL = 16,  /* + 0..4 */
            BEGIN = 24,
            BACK,
            SETTINGS, /* to them, and */
            LISTING,  /* to the list */
            MAKER,    /* to the random maps */
            NAMES_DONE,
            NAMES_BACK,
            LESS, /* minutes */
            MORE,
            MADE, /* the random maps that there are */
            PLAYER = 64, /* + 8 * player + 2 * SetupPart, + 1: the next one; + 6: his flag */
            WISH = 128 /* + 12 * its row + its place in it */
        };
        constexpr int ROW_X = 57, ROW_Y = 128, PANEL_H = 50, NAMES_X = 218, NAMES_Y = 96; /* the settings' rows; the window with the names */
        struct Button
        {
            const char * def;
            int16_t x, y;
            uint8_t act;
        };
        constexpr Button BUTTONS[] = {
            { "scsmbut.def", 161, 52, SIZE },      { "scmdbut.def", 208, 52, SIZE + 1 },  { "sclgbut.def", 255, 52, SIZE + 2 },
            { "scxlbut.def", 302, 52, SIZE + 3 },  { "scalbut.def", 349, 52, SIZE + 4 },  { "scbutt1.def", 26, 92, SORT },
            { "scbutt2.def", 58, 92, SORT + 1 },   { "scbutcp.def", 91, 92, SORT + 2 },   { "scbutt3.def", 124, 92, SORT + 3 },
            { "scbutt4.def", 309, 92, SORT + 4 },  { "scbutt5.def", 342, 92, SORT + 5 },  { "gspbut3.def", CARD + 110, 456, LEVEL },
            { "gspbut4.def", CARD + 142, 456, LEVEL + 1 }, { "gspbut5.def", CARD + 174, 456, LEVEL + 2 }, { "gspbut6.def", CARD + 206, 456, LEVEL + 3 },
            { "gspbut7.def", CARD + 238, 456, LEVEL + 4 }, { "scnrbeg.def", CARD + 21, 541, BEGIN }, { "scnrback.def", CARD + 191, 541, BACK },
            { "gspbutt.def", CARD + 21, 516, SETTINGS }, { "gspbutt.def", CARD + 21, 86, LISTING },
            { "gspbutt.def", CARD + 21, 111, MAKER },
            { "mubchck.def", NAMES_X + 95, NAMES_Y + 338, NAMES_DONE }, { "mubcanc.def", NAMES_X + 205, NAMES_Y + 338, NAMES_BACK },
        };
        constexpr int BUTTON_COUNT = sizeof BUTTONS / sizeof BUTTONS[0];
        const char * const LEVELS_[5] = { "Easy", "Normal", "Hard", "Expert", "Impossible" };
        const char * const RATING[5] = { "80%", "100%", "130%", "160%", "200%" };

        /* what a random map is to be like, as the original's window has it */
        constexpr int WISHES = 8, WISH_X = 3;
        struct Choice
        {
            const char * def;
            int16_t x;
            int8_t value;
        };
        struct WishRow
        {
            int16_t y;
            uint8_t many, help; /* help: the first one's line, the others' come after it */
            Choice of[9];
        };
        constexpr WishRow WISH_ROWS[WISHES] = {
            { 81, 4, 198, { { "ransizs.def", 158, 0 }, { "ransizm.def", 205, 1 }, { "ransizl.def", 252, 2 }, { "ransizx.def", 299, 3 } } },
            { 81, 1, 202, { { "ranundr.def", 346, 1 } } },
            { 153, 9, 204, { { "rannum1.def", 67, 1 }, { "rannum2.def", 99, 2 }, { "rannum3.def", 131, 3 }, { "rannum4.def", 163, 4 }, { "rannum5.def", 195, 5 }, { "rannum6.def", 227, 6 }, { "rannum7.def", 259, 7 }, { "rannum8.def", 291, 8 }, { "ranrand.def", 323, -1 } } },
            { 219, 9, 214, { { "rannum0.def", 67, 0 }, { "rannum1.def", 99, 1 }, { "rannum2.def", 131, 2 }, { "rannum3.def", 163, 3 }, { "rannum4.def", 195, 4 }, { "rannum5.def", 227, 5 }, { "rannum6.def", 259, 6 }, { "rannum7.def", 291, 7 }, { "ranrand.def", 323, -1 } } },
            { 285, 9, 224, { { "rannum0.def", 67, 0 }, { "rannum1.def", 99, 1 }, { "rannum2.def", 131, 2 }, { "rannum3.def", 163, 3 }, { "rannum4.def", 195, 4 }, { "rannum5.def", 227, 5 }, { "rannum6.def", 259, 6 }, { "rannum7.def", 291, 7 }, { "ranrand.def", 323, -1 } } },
            { 351, 8, 234, { { "rannum0.def", 67, 0 }, { "rannum1.def", 99, 1 }, { "rannum2.def", 131, 2 }, { "rannum3.def", 163, 3 }, { "rannum4.def", 195, 4 }, { "rannum5.def", 227, 5 }, { "rannum6.def", 259, 6 }, { "ranrand.def", 323, -1 } } },
            { 419, 4, 243, { { "rannone.def", 67, 0 }, { "rannorm.def", 152, 1 }, { "ranisld.def", 237, 2 }, { "ranrand.def", 323, -1 } } },
            { 485, 4, 248, { { "ranweak.def", 67, 0 }, { "rannorm.def", 152, 1 }, { "ranstrg.def", 237, 2 }, { "ranrand.def", 323, -1 } } },
        };
        constexpr int SHOW_X = 54, SHOW_Y = 535; /* the button to those there are */

        struct Bar /* a slider: arrows at its ends */
        {
            int16_t x, y, h;
            int at, most; /* the first line shown, the last it can be */
        };

        struct State
        {
            bool open;
            const MapHead * heads;
            const SavedGame * games; /* instead of heads */
            const SavedGame * saves; /* the one being played: to save it */
            bool over;               /* the map is under it */
            void * palette;
            int mark;
            uint32_t cache;
            char name[SAVE_NAME];
            const char * dir;
            int count;
            uint16_t order[MOST];
            int shown; /* how many are in order[] */
            int size;  /* 0..3, 4: all */
            int sort;
            bool down;
            int chosen, level; /* chosen: a place in order[] */
            Bar list, text;
            Sprite * button[BUTTON_COUNT];
            Sprite *up, *dn, *thumb, *flags, *sizes, *versions, *wins, *losses;
            uint8_t armed;
            bool inside;
            Bar * held;     /* its thumb is dragged */
            int arrow;      /* or an arrow is down: -1, 1 */
            uint32_t arrowMs, clock, clickedAt;
            int clicked;    /* the row of the last click */
            ScenarioDo next;
            char about[LONG];
            char winText[14][40], lossText[4][40];
            char caption[8][40];
            const Archives * a;
            /* ---- the settings ---- */
            Setup * setup; /* the caller's; nullptr: there are none */
            Setup own;     /* what it is when it is only to be read: */
            const char * info; /* the map's file */
            Seats seats;
            bool known;  /* those of the chosen map */
            bool shows;  /* they are shown, not the list */
            /* ---- random maps ---- */
            Wish * wish; /* the caller's; nullptr: there are none */
            Wish exact;  /* nothing left to chance */
            MapHead made;
            bool random; /* one is chosen, not a map of the list */
            bool maker;  /* and its window is on the left */
            bool ofMade; /* the list has the random maps, not the others */
            Sprite * choice[WISHES][9];
            Sprite * show;
            bool names;  /* the persons' names are asked for */
            int at;      /* the one being typed */
            int persons; /* of them */
            bool slides; /* the thumb of the minutes is held */
            Sprite *less, *more, *towns, *gifts, *flag[8];
            uint8_t faceOf[8];
            char heroName[8][20], townName[TOWN_TYPES][20], gift[4][16], says[32][120], minutes[11][16], who[3][24];
        };
        State s H3_COLD;
        Image back, list, card, strip, table, paper, frame;
        Image panel[8], face[8], anyFace, noFace;
        enum Says
        {
            TITLE,
            TITLE_2,
            HEAD,
            HEAD_4 = HEAD + 3,
            TIME,
            RANDOM,
            NONE,
            TO_LIST,
            TO_SETTINGS,
            ASK_NAMES,
            FREE, /* no handicap */
            CPU,
            TO_MAKER,
            MAKER_TITLE,
            MAKER_TITLE_2,
            WISH_SIZE, /* and six more */
            WISH_LAST = WISH_SIZE + 6
        };
        constexpr uint8_t MINUTES[11] = { 1, 2, 4, 6, 8, 10, 15, 20, 25, 30, 0 };
        enum Caption
        {
            NAME,
            ABOUT,
            WIN,
            LOSE,
            FRIENDS,
            FOES,
            MAP_LEVEL,
            MY_LEVEL
        };

        const MapHead & headAt( const int i )
        {
            return s.games ? s.games[i].head.map : s.heads[i];
        }
        const SavedGame * game()
        {
            return s.games && s.chosen >= 0 && s.chosen < s.shown ? &s.games[s.order[s.chosen]] : s.saves;
        }
        const MapHead * now()
        {
            if ( s.random )
                return &s.made;
            if ( s.info )
                return &s.saves->head.map;
            return s.games ? ( game() ? &game()->head.map : nullptr ) : s.chosen >= 0 && s.chosen < s.shown ? &s.heads[s.order[s.chosen]] : nullptr;
        }
        const char * nameAt( const int i )
        {
            return s.games ? s.games[i].name : s.heads[i].name;
        }
        bool listed() /* the list is on the left */
        {
            return !s.shows && !s.maker;
        }
        bool isMade( const MapHead & h )
        {
            return !strncmp( h.file, RANDOM_MAPS, strlen( RANDOM_MAPS ) );
        }
        int rows()
        {
            return s.saves ? SAVE_ROWS : ROWS;
        }
        bool ready()
        {
            if ( s.names )
                return false;
            return s.saves ? s.name[0] != 0 : now() != nullptr;
        }
        int level()
        {
            return s.games || s.info ? ( game() ? game()->head.difficulty : 1 ) : s.level;
        }
        inline int bits( const int v )
        {
            return __builtin_popcount( static_cast<unsigned>( v ) );
        }
        inline int sizeOf( const MapHead & h )
        {
            return h.size <= 36 ? 0 : h.size <= 72 ? 1 : h.size <= 108 ? 2 : 3;
        }

        /* ---- the list ---- */
        int compare( const int i, const int k )
        {
            const MapHead &a = headAt( i ), &b = headAt( k );
            int d = 0;
            switch ( s.sort ) {
            case 0:
                d = bits( a.players ) - bits( b.players );
                d = d ? d : bits( a.humans ) - bits( b.humans );
                break;
            case 1:
                d = a.size - b.size;
                break;
            case 2:
                d = a.version - b.version;
                break;
            case 4:
                d = static_cast<uint8_t>( a.win + 1 ) - static_cast<uint8_t>( b.win + 1 );
                break;
            case 6: /* the newest first */
                d = s.games[i].head.when > s.games[k].head.when ? -1 : s.games[i].head.when < s.games[k].head.when;
                break;
            case 5:
                d = static_cast<uint8_t>( a.loss + 1 ) - static_cast<uint8_t>( b.loss + 1 );
                break;
            default:
                break;
            }
            if ( !d )
                d = strcasecmp( nameAt( i ), nameAt( k ) );
            if ( !d )
                d = strcasecmp( a.file, b.file );
            return s.down ? -d : d;
        }

        void see() /* the chosen one is among the rows shown */
        {
            s.list.most = std::max( 0, s.shown - rows() );
            s.list.at = std::max( s.chosen - rows() + 1, std::min( s.list.at, s.chosen ) );
            s.list.at = std::max( 0, std::min( s.list.at, s.list.most ) );
        }

        void touchList()
        {
            touch( LIST_X - 2, ROWS_Y - 2, 372, rows() * ROW_H + 6 );
            if ( s.saves )
                touch( 0, 520, 410, 60 );
            touch( s.list.x, s.list.y, 16, s.list.h );
        }

        int typed() /* how many names there are */
        {
            int n = 0;
            for ( const auto & i : s.setup->name )
                n += i[0] != 0;
            return n;
        }
        void look( const int p ) /* his hero's face and name are others */
        {
            const uint8_t id = s.setup->hero[p];
            if ( s.faceOf[p] == id )
                return;
            s.faceOf[p] = id;
            face[p].drop();
            s.heroName[p][0] = 0;
            if ( id >= 156 )
                return;
            char file[16];
            portraitName( id, file, sizeof file, false );
            if ( face[p].load( s.a->pictures, file ) )
                face[p].remap();
            if ( s.seats.of[p].hero == id && s.seats.of[p].name[0] )
                snprintf( s.heroName[p], sizeof s.heroName[p], "%.19s", s.seats.of[p].name );
            else
                worldCell( s.a->pictures, "hotraits.txt", 2 + id, 0, s.heroName[p], sizeof s.heroName[p] );
        }
        /* the settings of the chosen map, as it has them at first */
        void seat()
        {
            const MapHead * const h = now();
            if ( s.known || !s.setup || !h )
                return;
            char path[160];
            snprintf( path, sizeof path, s.info ? "%s" : "%s/%s", s.info ? s.info : s.dir, h->file );
            const uint8_t limit = s.setup->limit;
            if ( s.random )
                mapSeatsOf( s.exact, s.seats );
            else if ( !mapSeats( path, s.seats ) )
                memset( &s.seats, 0, sizeof s.seats );
            if ( !s.info || !setupPersons( *s.setup ) )
                *s.setup = setupUsual( s.seats, static_cast<uint8_t>( s.persons ), s.setup );
            s.setup->limit = limit;
            s.known = true;
            memset( s.faceOf, NO_ONE, sizeof s.faceOf );
            touch( 0, 0, CARD, GAME_H );
        }
        void tells( const MapHead & h, char * const to, const uint32_t size ) /* what the map says of itself */
        {
            char path[160];
            snprintf( path, sizeof path, "%s/%s", s.dir, h.file );
            MapHead same;
            if ( h.file[0] == '@' )
                campaignAbout( *s.a, h.file, to, size );
            else if ( !mapHead( path, same, to, size ) )
                to[0] = 0;
            char * end = to; /* the lines end with CR LF */
            for ( const char * p = to; *p; ++p )
                if ( *p != '\r' )
                    *end++ = *p;
            *end = 0;
        }
        void choose( const int row )
        {
            const int was = s.chosen;
            s.chosen = s.shown ? std::max( s.saves ? -1 : 0, std::min( row, s.shown - 1 ) ) : -1;
            see();
            touchList();
            if ( was == s.chosen && s.about[0] )
                return;
            s.known = false;
            if ( s.shows )
                seat();
            s.about[0] = 0;
            s.text.at = s.text.most = 0;
            if ( const MapHead * h = now() ) {
                tells( *h, s.about, sizeof s.about );
            }
            s.text.most = -1; /* counted when it is drawn first */
            touch( CARD, TOP, 375, 585 );
        }

        /* a random map is chosen, or another one */
        void renew()
        {
            s.exact = *s.wish;
            if ( s.exact.players >= 0 )
                s.exact.players = std::max<int8_t>( s.exact.players, static_cast<int8_t>( s.persons ) );
            s.exact.settle();
            if ( s.exact.players < s.persons ) {
                s.exact.players = static_cast<int8_t>( s.persons );
                s.exact.settle();
            }
            const int all = s.exact.players + s.exact.computers;
            MapHead & h = s.made;
            memset( &h, 0, sizeof h );
            snprintf( h.name, sizeof h.name, "%.47s", s.says[TO_MAKER] );
            h.version = 0x1C;
            h.size = static_cast<uint8_t>( 36 * ( s.exact.size + 1 ) );
            h.levels = s.exact.under ? 2 : 1;
            h.difficulty = 1;
            h.humans = static_cast<uint8_t>( ( 1 << s.exact.players ) - 1 );
            h.players = static_cast<uint8_t>( ( 1 << all ) - 1 );
            h.win = h.loss = 255;
            memset( h.team, 255, sizeof h.team );
            s.about[0] = 0;
            s.text.at = s.text.most = 0;
            s.known = false;
            touchAll();
        }

        void makeOrder( const int keep ) /* keep: a number among the heads */
        {
            s.shown = 0;
            for ( int i = 0; i < s.count && s.shown < MOST; ++i )
                if ( ( s.size == 4 || sizeOf( headAt( i ) ) == s.size ) && ( s.persons < 2 || bits( headAt( i ).humans ) >= s.persons ) && ( s.games || isMade( headAt( i ) ) == s.ofMade ) )
                    s.order[s.shown++] = static_cast<uint16_t>( i );
            std::sort( s.order, s.order + s.shown, []( const uint16_t a, const uint16_t b ) { return a != b && compare( a, b ) < 0; } );
            const uint16_t * const at = keep < 0 ? s.order + s.shown : std::find( s.order, s.order + s.shown, keep );
            s.about[0] = 0;
            s.list.at = 0;
            choose( at < s.order + s.shown ? static_cast<int>( at - s.order ) : s.saves ? -1 : 0 );
        }

        /* ---- drawing ---- */
        void put( const Band & b, Sprite * p, const int frame, const int x, const int y )
        {
            if ( p && frame >= 0 && frame < p->frames )
                draw( b, *p, frame, x, y );
        }

        void left( const Band & b, const int x, const int y, const char * t, const uint8_t c, const Letters l = SMALL )
        {
            if ( y < b.y + b.h && y + textHeight( l ) > b.y )
                textDraw( b, x, y, t, c, l );
        }

        int thumbAt( const Bar & r )
        {
            return r.y + 16 + ( r.most > 0 ? ( r.h - 48 ) * r.at / r.most : 0 );
        }

        void drawBar( const Band & b, const Bar & r )
        {
            const Band c = b.cut( r.x, r.y, 16, r.h );
            for ( int i = 0; c.w && i < c.h; ++i )
                memset( c.px + i * c.stride, PAL_BLACK, c.w );
            put( b, s.up, s.held == &r && s.arrow < 0, r.x, r.y );
            put( b, s.dn, s.held == &r && s.arrow > 0, r.x, r.y + r.h - 16 );
            put( b, s.thumb, s.held == &r && !s.arrow, r.x, thumbAt( r ) );
        }

        void cutTo( char * t, const int w )
        {
            for ( size_t n = strlen( t ); n > 3 && textWidth( t ) > w; --n )
                strcpy( t + n - 3, ".." );
        }

        void drawRows( const Band & b )
        {
            for ( int i = 0; i < rows() && s.list.at + i < s.shown; ++i ) {
                const int y = ROWS_Y + i * ROW_H, at = s.list.at + i;
                if ( y >= b.y + b.h || y + ROW_H <= b.y )
                    continue;
                const MapHead & h = headAt( s.order[at] );
                const uint8_t ink = at == s.chosen ? inkYellow : PAL_WHITE;
                char t[64];
                snprintf( t, sizeof t, "%d/%d", bits( h.players ), bits( h.humans ) );
                textMiddle( b, 41, y + 5, t, ink );
                static const char * const names[4] = { "S", "M", "L", "XL" };
                textMiddle( b, 74, y + 5, names[sizeOf( h )], ink );
                put( b, s.versions, h.version == 0x0E ? 0 : h.version == 0x15 ? 1 : 2, 91, y + 1 );
                snprintf( t, sizeof t, "%s", nameAt( s.order[at] ) );
                cutTo( t, 178 );
                textMiddle( b, 217, y + 5, t, ink );
                put( b, s.wins, h.win < 11 ? h.win : 11, 310, y + 1 );
                put( b, s.losses, h.loss < 3 ? h.loss : 3, 343, y + 1 );
            }
        }

        void drawCard( const Band & b )
        {
            const MapHead * const h = now();
            card.draw( b, CARD + 3, TOP );
            left( b, CARD + 26, 28, s.caption[NAME], inkYellow );
            left( b, CARD + 26, 138, s.caption[ABOUT], inkYellow );
            left( b, CARD + 26, 289, s.caption[WIN], inkYellow );
            left( b, CARD + 26, 345, s.caption[LOSE], inkYellow );
            textMiddle( b, CARD + 65, 436, s.caption[MAP_LEVEL], inkYellow );
            textMiddle( b, CARD + 189, 436, s.caption[MY_LEVEL], inkYellow );
            textMiddle( b, CARD + 311, 436, "Rating", inkYellow );
            textMiddle( b, CARD + 311, 471, RATING[level()], PAL_WHITE );
            if ( !h )
                return;
            char t[96];
            Letters big = BIG;
            snprintf( t, sizeof t, "%s", h->name );
            if ( textWidth( t, big ) > 285 )
                big = MEDIUM;
            if ( textWidth( t, big ) > 285 )
                big = SMALL;
            left( b, CARD + 26, big == BIG ? 45 : 48, t, inkYellow, big );
            if ( const SavedGame * const g = game() ) {
                const uint32_t d = g->head.when;
                snprintf( t, sizeof t, "Month %d, Week %d, Day %d", static_cast<int>( g->head.day / 28 + 1 ), static_cast<int>( g->head.day / 7 % 4 + 1 ), static_cast<int>( g->head.day % 7 + 1 ) );
                left( b, CARD + 26, 82, t, PAL_WHITE );
                if ( d >> 16 ) {
                    snprintf( t, sizeof t, "Saved %02u.%02u.%u, %02u:%02u", static_cast<unsigned>( d >> 16 & 31 ), static_cast<unsigned>( d >> 21 & 15 ), static_cast<unsigned>( ( d >> 25 ) + 1980 ),
                              static_cast<unsigned>( d >> 11 & 31 ), static_cast<unsigned>( d >> 5 & 63 ) );
                    left( b, CARD + 26, 102, t, PAL_WHITE );
                }
            }
            put( b, s.sizes, sizeOf( *h ), CARD + 318, 28 );
            if ( b.y < 270 && b.y + b.h > 155 ) {
                const int lines = textLines( b, CARD + 26, 155, 306, 112, s.about, PAL_WHITE, SMALL, s.text.at );
                if ( s.text.most < 0 )
                    s.text.most = std::max( 0, lines - 112 / textHeight( SMALL ) );
                if ( s.text.most )
                    drawBar( b, s.text );
            }
            put( b, s.wins, h->win < 11 ? h->win : 11, CARD + 24, 308 );
            snprintf( t, sizeof t, "%s%s", s.winText[h->win < 11 ? h->win + 1 : 0], h->win < 11 && h->alsoUsual ? " or defeat all enemies" : "" );
            left( b, CARD + 60, 313, t, PAL_WHITE );
            put( b, s.losses, h->loss < 3 ? h->loss : 3, CARD + 24, 365 );
            left( b, CARD + 60, 369, s.lossText[h->loss < 3 ? h->loss + 1 : 0], PAL_WHITE );
            /* the player is the first one a person may be, as in worldStart() */
            int me = game() ? game()->head.player : h->humans ? __builtin_ctz( h->humans ) : 0;
            for ( int i = 0; i < 8 && s.known; ++i )
                if ( s.setup->who[i] == 1 )
                    me = i;
            int x[2] = { CARD + 24, CARD + 184 };
            for ( int k = 0; k < 2; ++k ) {
                left( b, x[k], 408, s.caption[FRIENDS + k], PAL_WHITE );
                x[k] += textWidth( s.caption[FRIENDS + k] ) + 6;
            }
            for ( int i = 0; i < 8; ++i ) {
                if ( !( h->players >> i & 1 ) )
                    continue;
                const bool foe = i != me && ( h->team[i] == 255 || h->team[i] != h->team[me] );
                put( b, s.flags, i, x[foe], 406 );
                x[foe] += 15;
            }
            textMiddle( b, CARD + 65, 471, LEVELS_[std::min<int>( h->difficulty, 4 )], PAL_WHITE );
        }

        int limitAt()
        {
            int i = 0;
            while ( i < 10 && MINUTES[i] != s.setup->limit )
                ++i;
            return i;
        }
        void drawSettings( const Band & b )
        {
            table.draw( b.cut( 0, 0, 413, GAME_H ), 3, TOP );
            textMiddle( b, 225, 26, s.says[TITLE], inkYellow, BIG );
            textBox( b, 63, 48, 320, 34, s.says[TITLE_2], PAL_WHITE, SMALL );
            static const int16_t x[4] = { 61, 166, 242, 318 };
            for ( int i = 0; i < 4; ++i )
                textBox( b, x[i], 92, i ? 70 : 100, 32, s.says[HEAD + i], inkYellow, SMALL );
            int y = ROW_Y;
            const MapHead * const h = now();
            for ( int p = 0; p < 8 && h; ++p ) {
                const Seat & a = s.seats.of[p];
                if ( !a.human && !a.computer )
                    continue;
                if ( y < b.y + b.h && y + PANEL_H > b.y ) {
                    look( p );
                    const Setup & n = *s.setup;
                    panel[p].draw( b, ROW_X, y );
                    if ( a.human && ( !s.info || n.who[p] ) )
                        put( b, s.flag[p], s.armed == PLAYER + 8 * p + 6 && s.inside ? 1 : n.who[p] ? 3 : 0, ROW_X - 43, y );
                    char t[24];
                    snprintf( t, sizeof t, "%.23s", n.who[p] ? n.name[n.who[p] - 1] : s.says[CPU] );
                    cutTo( t, 95 );
                    textMiddle( b, ROW_X + 55, y + 3, t, PAL_WHITE );
                    textBox( b, ROW_X + 4, y + 22, 46, 26, s.who[a.human && a.computer ? 0 : a.human ? 1 : 2], PAL_WHITE, TINY );
                    textBox( b, ROW_X + 54, y + 23, 48, 24, s.says[FREE], PAL_WHITE, TINY );
                    put( b, s.towns, n.town[p] == ANYONE ? 38 : 2 + 2 * n.town[p], ROW_X + 119, y + 2 );
                    ( n.hero[p] == ANYONE ? anyFace : n.hero[p] == NO_ONE ? noFace : face[p] ).draw( b, ROW_X + 195, y + 2 );
                    static const uint8_t gifts[RESOURCES + 1] = { 0, 3, 0, 5, 1, 2, 8, 0 };
                    put( b, s.gifts, n.bonus[p] == BONUS_ANY ? 10 : n.bonus[p] == BONUS_ART ? 9 : n.bonus[p] == BONUS_GOLD ? 8 : gifts[worldRare( n.town[p] )], ROW_X + 271, y + 2 );
                    const char * const under[3] = { n.town[p] == ANYONE ? s.says[RANDOM] : s.townName[n.town[p] % TOWN_TYPES],
                                                    n.hero[p] == ANYONE ? s.says[RANDOM] : n.hero[p] == NO_ONE ? s.says[NONE] : s.heroName[p], s.gift[n.bonus[p] & 3] };
                    for ( int i = 0; i < 3; ++i ) {
                        textMiddle( b, ROW_X + 143 + 76 * i, y + 36, under[i], PAL_WHITE, TINY );
                        if ( !s.info && setupMay( n, s.seats, p, static_cast<SetupPart>( i ) ) )
                            for ( int k = 0; k < 2; ++k )
                                put( b, k ? s.more : s.less, s.armed == PLAYER + 8 * p + 2 * i + k && s.inside, ROW_X + 107 + 76 * i + 61 * k, y + 5 );
                    }
                }
                y += PANEL_H;
            }
            textMiddle( b, 225, 536, s.says[TIME], inkYellow );
            const int at = limitAt();
            textMiddle( b, 323, 559, s.minutes[at], PAL_WHITE );
            put( b, s.thumb, s.slides, 75 + at * 146 / 10, 557 );
        }
        int8_t & wishOf( const int row )
        {
            Wish & a = *s.wish;
            int8_t * const all[WISHES] = { &a.size, nullptr, &a.players, &a.teams, &a.computers, &a.computerTeams, &a.water, &a.strength };
            return *all[row];
        }
        bool wishOn( const int row, const int i )
        {
            return row == 1 ? s.wish->under : wishOf( row ) == WISH_ROWS[row].of[i].value;
        }
        bool wishMay( const int row, const int i )
        {
            const Wish & a = *s.wish;
            const int v = WISH_ROWS[row].of[i].value;
            switch ( v < 0 ? 0 : row ) {
            case 2:
                return v >= s.persons;
            case 3:
                return a.players < 0 || v < a.players;
            case 4:
                return a.players < 0 ? v + s.persons <= 8 : v + a.players <= 8 && v + a.players > 1;
            case 5:
                return a.computers < 0 ? a.players < 0 || v < std::max( 1, 8 - a.players ) : v < std::max<int>( 1, a.computers );
            default:
                return true;
            }
        }
        /* what cannot be together any more is left to chance */
        void wishChoose( const int row, const int i )
        {
            if ( !wishMay( row, i ) )
                return;
            if ( row == 1 )
                s.wish->under = !s.wish->under;
            else
                wishOf( row ) = WISH_ROWS[row].of[i].value;
            for ( const int other : { 4, 3, 5 } )
                for ( int k = 0; k < WISH_ROWS[other].many; ++k )
                    if ( wishOn( other, k ) && !wishMay( other, k ) )
                        wishOf( other ) = -1;
            renew();
        }
        void drawMaker( const Band & b )
        {
            frame.draw( b.cut( 40, 0, CARD - 40, GAME_H ), 3, TOP ); /* what is left of it is no picture */
            textMiddle( b, WISH_X + 222, 26, s.says[MAKER_TITLE], inkYellow, BIG );
            textMiddle( b, WISH_X + 222, 50, s.says[MAKER_TITLE_2], PAL_WHITE );
            textMiddle( b, WISH_X + 104, 91, s.says[WISH_SIZE], PAL_WHITE );
            static const int16_t y[6] = { 133, 199, 265, 331, 398, 465 };
            for ( int i = 0; i < 6; ++i )
                left( b, WISH_X + 68, y[i], s.says[WISH_SIZE + 1 + i], PAL_WHITE );
            for ( int r = 0; r < WISHES; ++r )
                for ( int i = 0; i < WISH_ROWS[r].many; ++i ) {
                    Sprite * const p = s.choice[r][i];
                    const int look = s.armed == WISH + 12 * r + i && s.inside ? 1 : wishOn( r, i ) ? 3 : 0; /* some have three pictures: the last is that of the chosen one. None is for what cannot be */
                    if ( wishMay( r, i ) )
                        put( b, p, p ? std::min<int>( look, p->frames - 1 ) : 0, WISH_X + WISH_ROWS[r].of[i].x, WISH_ROWS[r].y );
                }
            put( b, s.show, s.armed == MADE && s.inside, WISH_X + SHOW_X, SHOW_Y );
        }
        int wishAt( const int x, const int y ) /* WISH + ..., MADE */
        {
            const auto on = [x, y]( const Sprite * const p, const int l, const int t ) { return p && x >= l && y >= t && x < l + p->fullW && y < t + p->fullH; };
            for ( int r = 0; r < WISHES; ++r )
                for ( int i = 0; i < WISH_ROWS[r].many; ++i )
                    if ( on( s.choice[r][i], WISH_X + WISH_ROWS[r].of[i].x, WISH_ROWS[r].y ) )
                        return WISH + 12 * r + i;
            return on( s.show, WISH_X + SHOW_X, SHOW_Y ) ? +MADE : +NO_ACT;
        }
        void drawNames( const Band & b )
        {
            paper.draw( b, NAMES_X, NAMES_Y );
            textBox( b, NAMES_X + 25, NAMES_Y + 12, 315, 60, s.says[ASK_NAMES], inkYellow, BIG );
            for ( int i = 0; i < 8; ++i ) {
                char t[20];
                snprintf( t, sizeof t, "%.15s%s", s.setup->name[i], i == s.at ? "_" : "" );
                left( b, NAMES_X + 62, NAMES_Y + 85 + 30 * i, t, i == s.at ? inkYellow : PAL_WHITE );
            }
        }
        inline bool ofNames( const Button & k )
        {
            return k.act == NAMES_DONE || k.act == NAMES_BACK;
        }
        bool there( const Button & k ) /* it is on the screen, maybe under the names */
        {
            if ( s.info )
                return k.act == BACK;
            return ofNames( k ) ? s.names : k.act == MAKER ? s.wish != nullptr : k.act == SETTINGS || k.act == LISTING ? s.setup != nullptr : listed() || k.act >= LEVEL;
        }
        void drawButtons( const Band & b, const bool names )
        {
            for ( int i = 0; i < BUTTON_COUNT; ++i ) {
                const Button & k = BUTTONS[i];
                if ( ofNames( k ) != names || !( there( k ) || ( s.info && k.act == LEVEL + level() ) ) ) /* what it is played at is seen, too */
                    continue;
                const bool on = k.act == SIZE + s.size || k.act == LEVEL + level();
                const bool dead = ( k.act == BEGIN && !ready() ) || ( k.act == NAMES_DONE && typed() < 2 );
                put( b, s.button[i], s.armed == k.act && s.inside ? 1 : dead ? 2 : on ? 3 : 0, k.x, k.y );
                if ( k.act >= SETTINGS && k.act <= MAKER )
                    textMiddle( b, k.x + 100, k.y + 4, s.says[k.act == SETTINGS ? TO_SETTINGS : k.act == LISTING ? TO_LIST : TO_MAKER], PAL_WHITE );
            }
        }

        void drawLists( const Band & b );
        void drawAll( const Band & b )
        {
            back.draw( b, 0, 0 );
            if ( s.names ) { /* the letters lie over all pictures: none are under the window */
                list.draw( b, 3, TOP );
                card.draw( b, CARD + 3, TOP );
                drawNames( b );
                drawButtons( b, true );
                return;
            }
            if ( s.shows )
                drawSettings( b );
            else if ( s.maker )
                drawMaker( b );
            else
                drawLists( b );
            drawCard( b );
            drawButtons( b, false );
        }
        void drawLists( const Band & b )
        {
            list.draw( b, 3, TOP );
            textMiddle( b, 208, 25, s.saves ? "Save Game" : s.games ? "Load Game" : "Select a Scenario to Play", inkYellow, MEDIUM );
            textMiddle( b, 90, 60, "Map Sizes", inkYellow );
            drawRows( b );
            drawBar( b, s.list );
            if ( s.saves ) {
                strip.draw( b, 3, 520 );
                char t[SAVE_NAME + 1];
                snprintf( t, sizeof t, "%s_", s.name );
                left( b, 36, 545, t, inkYellow );
            }
        }

        void act( const int a )
        {
            if ( a >= SIZE && a < SIZE + 5 ) {
                const int keep = scenarioChosen();
                s.size = a - SIZE;
                touch( 0, 50, 400, 40 );
                makeOrder( keep );
            }
            else if ( a >= SORT && a < SORT + 6 ) {
                s.down = s.sort == a - SORT && !s.down;
                s.sort = a - SORT;
                makeOrder( scenarioChosen() );
            }
            else if ( a >= LEVEL && a < LEVEL + 5 )
                scenarioHarder( a - LEVEL - s.level );
            else if ( a == BEGIN && ready() )
                s.next = SCENARIO_BEGIN;
            else if ( a == SETTINGS ) {
                s.shows = true;
                s.maker = false;
                seat();
                touchAll();
            }
            else if ( a == LISTING || a == MADE ) {
                const int keep = s.order[std::max( 0, s.chosen )];
                s.shows = s.maker = s.random = false;
                s.ofMade = a == MADE;
                s.known = false;
                makeOrder( keep );
                touchAll();
            }
            else if ( a == MAKER ) {
                s.shows = false;
                s.maker = s.random = true;
                renew();
            }
            else if ( a >= WISH )
                wishChoose( ( a - WISH ) / 12, ( a - WISH ) % 12 );
            else if ( a == NAMES_DONE )
                scenarioAccept();
            else if ( a == NAMES_BACK )
                s.next = SCENARIO_BACK;
            else if ( a == LESS || a == MORE ) {
                s.setup->limit = MINUTES[std::max( 0, std::min( limitAt() + ( a == MORE ? 1 : -1 ), 10 ) )];
                touch( 50, 550, 350, 28 );
            }
            else if ( a >= PLAYER && s.known ) {
                const int p = ( a - PLAYER ) / 8, what = ( a - PLAYER ) % 8;
                if ( what == 6 )
                    setupTake( *s.setup, s.seats, p );
                else
                    setupNext( *s.setup, s.seats, p, static_cast<SetupPart>( what / 2 ), what & 1 ? 1 : -1 );
                touch( 0, ROW_Y, CARD + 380, 460 );
            }
            else if ( a == BACK )
                s.next = SCENARIO_BACK;
        }

        /* what of a player's row is under the pointer: PLAYER + ..., NO_ACT; box: 0..2 one of the three pictures, 3 his handicap, 4 who may play him, -1 */
        int rowAt( const int x, const int y, int & player, int & box, int & top )
        {
            const MapHead * const h = now();
            player = box = -1;
            if ( s.maker )
                return wishAt( x, y );
            top = ROW_Y;
            for ( int p = 0; p < 8 && h && s.shows && s.known; ++p ) {
                const Seat & a = s.seats.of[p];
                if ( !a.human && !a.computer )
                    continue;
                if ( y >= top && y < top + PANEL_H && x >= ROW_X - 43 && x < ROW_X + 336 ) {
                    player = p;
                    if ( x < ROW_X )
                        return a.human && !s.info ? PLAYER + 8 * p + 6 : +NO_ACT;
                    if ( x < ROW_X + 106 )
                        box = y < top + 21 ? -1 : x < ROW_X + 52 ? 4 : 3;
                    for ( int i = 0; i < 3; ++i ) {
                        const int at = x - ( ROW_X + 107 + 76 * i );
                        if ( at >= 12 && at < 60 && y < top + 34 )
                            box = i;
                        else if ( !s.info && ( ( at >= 0 && at < 12 ) || ( at >= 60 && at < 73 ) ) && y >= top + 5 && y < top + 29 && setupMay( *s.setup, s.seats, p, static_cast<SetupPart>( i ) ) )
                            return PLAYER + 8 * p + 2 * i + ( at >= 60 );
                    }
                    return NO_ACT;
                }
                top += PANEL_H;
            }
            if ( s.shows && !s.info && y >= 556 && y < 576 )
                return x >= 58 && x < 75 ? +LESS : x >= 236 && x < 254 ? +MORE : +NO_ACT;
            return NO_ACT;
        }

        void scroll( Bar & r, const int to )
        {
            const int at = std::max( 0, std::min( to, r.most ) );
            if ( at == r.at )
                return;
            r.at = at;
            if ( &r == &s.list )
                touchList();
            else
                touch( CARD + 20, 150, 345, 125 );
        }
        void touchBar( const Bar & r )
        {
            touch( r.x, r.y, 16, r.h );
        }

        /* cell of a line of the game's texts: up to the tab or the line's end */
        void line( const uint8_t * p, const uint32_t n, int number, char * to, const uint32_t size, const char * otherwise )
        {
            uint32_t i = 0, k = 0;
            bool quoted = false; /* a text in quotes may be of several lines */
            for ( ; p && i < n && number; ++i ) {
                quoted ^= p[i] == '"';
                number -= p[i] == '\n' && !quoted;
            }
            for ( ; p && i < n && k + 1 < size && p[i] != '\r' && p[i] != '\n' && p[i] != '\t'; ++i )
                if ( p[i] != '"' )
                    to[k++] = static_cast<char>( p[i] );
            to[k] = 0;
            if ( !k )
                snprintf( to, size, "%s", otherwise );
        }

        void loadTexts( const Lod & lod )
        {
            uint32_t n = 0;
            uint8_t * p = lod.load( "vcdesc.txt", n );
            for ( int i = 0; i < 14; ++i )
                line( p, n, i, s.winText[i], sizeof s.winText[i], i ? "Special victory" : "Defeat All Enemies" );
            bigFree( p );
            p = lod.load( "lcdesc.txt", n );
            for ( int i = 0; i < 4; ++i )
                line( p, n, i, s.lossText[i], sizeof s.lossText[i], "Lose All Your Towns and Heroes" );
            bigFree( p );
            static const struct
            {
                uint16_t line;
                const char * text;
            } from[8] = { { 496, "Scenario Name:" }, { 497, "Scenario Description:" }, { 498, "Victory Condition:" }, { 499, "Loss Condition:" },
                          { 391, "Allies" }, { 392, "Enemies" }, { 495, "Map Diff:" }, { 493, "Player Difficulty" } };
            p = lod.load( "genrltxt.txt", n );
            for ( int i = 0; i < 8; ++i )
                line( p, n, from[i].line, s.caption[i], sizeof s.caption[i], from[i].text );
            bigFree( p );
            for ( const int i : { FRIENDS, FOES } )
                strncat( s.caption[i], ":", sizeof s.caption[i] - strlen( s.caption[i] ) - 1 );
            const struct
            {
                uint8_t to;
                uint16_t line;
            } more[] = { { TITLE, 516 }, { TITLE_2, 517 }, { HEAD, 518 }, { HEAD + 1, 519 }, { HEAD + 2, 520 }, { HEAD + 3, 521 }, { TIME, 522 }, { RANDOM, 523 }, { NONE, 524 },
                         { TO_LIST, 501 }, { TO_SETTINGS, 502 }, { ASK_NAMES, 447 }, { CPU, 469 }, { TO_MAKER, 741 },
                         { MAKER_TITLE, 739 }, { MAKER_TITLE_2, 740 }, { WISH_SIZE, 753 }, { WISH_SIZE + 1, 754 }, { WISH_SIZE + 2, 755 }, { WISH_SIZE + 3, 756 },
                         { WISH_SIZE + 4, 757 }, { WISH_SIZE + 5, 758 }, { WISH_LAST, 759 } };
            if ( !s.setup )
                return;
            for ( const auto & i : more )
                worldCell( lod, "genrltxt.txt", i.line, 0, s.says[i.to], sizeof s.says[0] );
            for ( int i = 0; i < 3; ++i )
                worldCell( lod, "arraytxt.txt", 206 + i, 0, s.who[i], sizeof s.who[i] );
            worldCell( lod, "arraytxt.txt", 210, 0, s.says[FREE], sizeof s.says[0] );
            snprintf( s.gift[BONUS_ANY], sizeof s.gift[0], "%.15s", s.says[RANDOM] );
            for ( int i = 0; i < 3; ++i )
                worldCell( lod, "arraytxt.txt", 214 + i, 0, s.gift[BONUS_ART + i], sizeof s.gift[0] );
            for ( int i = 0; i < TOWN_TYPES; ++i )
                worldCell( lod, "arraytxt.txt", 219 + i, 0, s.townName[i], sizeof s.townName[i] );
            for ( int i = 0; i < 11; ++i )
                worldCell( lod, "turndur.txt", i, 0, s.minutes[i], sizeof s.minutes[i] );
        }
    }

    static bool openList( const Archives & a, const char * dir, const MapHead * heads, const SavedGame * games, const SavedGame * saves, const int count, const int chosen,
                          const int difficulty, const bool over, Setup * persons = nullptr, const bool several = false, Wish * const random = nullptr, const char * const info = nullptr )
    {
        if ( !over )
            screenDrop();
        scenarioClose();
        s.cache = cacheSize();
        cacheSize( 0 );
        lastError = nullptr;
        s.over = over;
        if ( over && !( s.palette = paletteKeep() ) ) {
            cacheGive( s.cache );
            lastError = "no memory for the list";
            return false;
        }
        s.mark = spritesMark();
        s.open = true;
        if ( !paletteBegin() ) {
            scenarioClose();
            return false;
        }
        s.a = &a;
        if ( info ) {
            s.own = *persons;
            persons = &s.own;
        }
        s.info = info;
        s.setup = persons;
        s.names = several;
        s.wish = persons ? random : nullptr;
        s.ofMade = heads && chosen >= 0 && chosen < count && isMade( heads[chosen] );
        s.persons = 1;
        s.heads = heads;
        s.games = games;
        s.saves = saves;
        s.dir = dir;
        if ( saves )
            snprintf( s.name, sizeof s.name, "%s", saves->name );
        s.count = std::min( count, MOST );
        s.level = std::max( 0, std::min( difficulty, 4 ) );
        s.size = 4;
        s.sort = games ? 6 : 3;
        s.list = { 375, 92, 480, 0, 0 };
        s.text = { CARD + 338, 155, 112, 0, 0 };
        s.clicked = -1;
        bool ok = back.load( a.pictures, "gamselb1.pcx" );
        ok = ok && list.load( a.pictures, "scselbck.pcx" ) && card.load( a.pictures, "gselpop1.pcx" );
        if ( saves )
            ok = ok && strip.load( a.pictures, "gsstrip.pcx" );
        static const char colours[] = "rbygopts";
        for ( int p = 0; p < 8 && persons; ++p ) {
            char name[16];
            snprintf( name, sizeof name, "adop%cpnl.pcx", colours[p] );
            ok = ok && panel[p].load( a.pictures, name );
            snprintf( name, sizeof name, "aoflgb%c.def", colours[p] );
            ok = ok && ( s.flag[p] = spriteLoad( a.sprites, name ) );
        }
        if ( persons )
            ok = ok && table.load( a.pictures, "advoptbk.pcx" ) && anyFace.load( a.pictures, "hpsrand.pcx" ) && noFace.load( a.pictures, "hpsyyy.pcx" )
                 && ( s.less = spriteLoad( a.sprites, "adoplfa.def" ) ) && ( s.more = spriteLoad( a.sprites, "adoprta.def" ) ) && ( s.towns = spriteLoad( a.sprites, "itpa.def" ) )
                 && ( s.gifts = spriteLoad( a.sprites, "scnrstar.def" ) );
        if ( s.wish ) {
            ok = ok && frame.load( a.pictures, "ranmapbk.pcx" ) && ( s.show = spriteLoad( a.sprites, "ranshow.def" ) );
            for ( int k = 0; k < WISHES; ++k )
                for ( int i = 0; i < WISH_ROWS[k].many; ++i )
                    ok = ok && ( s.choice[k][i] = spriteLoad( a.sprites, WISH_ROWS[k].of[i].def ) );
        }
        if ( several )
            ok = ok && paper.load( a.pictures, "muhotsea.pcx" );
        for ( int i = 0; i < BUTTON_COUNT; ++i )
            if ( BUTTONS[i].act < SETTINGS || ( BUTTONS[i].act < NAMES_DONE ? persons && ( BUTTONS[i].act != MAKER || s.wish ) : several ) )
                ok = ok && ( s.button[i] = spriteLoad( a.sprites, BUTTONS[i].act != BEGIN || !games ? BUTTONS[i].def : saves ? "scnrsav.def" : "scnrlod.def" ) );
        const struct
        {
            Sprite ** to;
            const char * def;
        } rest[8] = { { &s.up, "scnrbup.def" }, { &s.dn, "scnrbdn.def" }, { &s.thumb, "scnrbsl.def" }, { &s.flags, "itgflags.def" },
                      { &s.sizes, "scnrmpsz.def" }, { &s.versions, "scselc.def" }, { &s.wins, "scnrvict.def" }, { &s.losses, "scnrloss.def" } };
        for ( const auto & i : rest )
            ok = ok && ( *i.to = spriteLoad( a.sprites, i.def ) );
        ok = ok && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        paint::countSkin();
        inksCount();
        paletteEnd( true );
        if ( !ok ) {
            const char * const why = lastError;
            scenarioClose();
            lastError = why ? why : "a picture of the list of scenarios is missing";
            return false;
        }
        inksFind();
        spritesRemap();
        back.remap();
        list.remap();
        card.remap();
        strip.remap();
        for ( Image & i : panel )
            i.remap();
        for ( Image * const i : { &table, &paper, &anyFace, &noFace, &frame } )
            i->remap();
        loadTexts( a.pictures );
        cacheSize( 256 * 1024 );
        if ( info ) {
            s.shows = true;
            s.chosen = -1;
            seat();
            tells( saves->head.map, s.about, sizeof s.about );
            s.text.most = -1;
        }
        else
            makeOrder( chosen );
        sceneCover( drawAll );
        return true;
    }

    bool scenarioOpen( const Archives & a, const char * dir, const MapHead * heads, const int count, const int chosen, const int difficulty, Setup * const persons, const bool several, Wish * const random )
    {
        return openList( a, dir, heads, nullptr, nullptr, count, chosen, difficulty, false, persons, several, random );
    }
    bool savesOpen( const Archives & a, const char * dir, const SavedGame * games, const int count, const int chosen, const bool over )
    {
        return openList( a, dir, nullptr, games, nullptr, count, chosen, 1, over );
    }
    bool saveOpen( const Archives & a, const char * dir, const SavedGame * games, const int count, const SavedGame & now )
    {
        int same = -1;
        for ( int i = 0; i < count; ++i )
            if ( !strcasecmp( games[i].name, now.name ) )
                same = i;
        return openList( a, dir, nullptr, games, &now, count, same, 1, true );
    }

    bool scenarioInfo( const Archives & a, const char * dir, const char * const map, const SavedGame & now, const Setup & with )
    {
        return openList( a, dir, nullptr, nullptr, &now, 0, -1, 1, true, const_cast<Setup *>( &with ), false, nullptr, map );
    }

    void scenarioClose()
    {
        if ( !s.open )
            return;
        sceneCover( nullptr );
        back.drop();
        list.drop();
        card.drop();
        strip.drop();
        for ( Image * const i : { &table, &paper, &anyFace, &noFace, &frame } )
            i->drop();
        for ( int i = 0; i < 8; ++i ) {
            panel[i].drop();
            face[i].drop();
        }
        const bool over = s.over;
        const uint32_t bytes = s.cache;
        void * const kept = s.palette;
        if ( over ) {
            cacheSize( 0 );
            spritesRelease( s.mark );
            paletteBack( kept );
            inksFind();
        }
        else
            spritesDrop();
        memset( static_cast<void *>( &s ), 0, sizeof s );
        if ( over )
            cacheGive( bytes );
    }

    void scenarioCount( const int count )
    {
        s.count = std::min( count, MOST );
        makeOrder( -1 );
    }

    bool scenarioNames()
    {
        return s.names;
    }
    bool scenarioMade( Wish & to )
    {
        if ( !s.random )
            return false;
        seat();
        to = s.exact;
        for ( int i = 0; i < 8; ++i ) {
            to.town[i] = static_cast<int8_t>( s.setup->town[i] < TOWN_TYPES ? s.setup->town[i] : -1 );
            to.hero[i] = s.setup->hero[i] < 156 ? s.setup->hero[i] : 255;
        }
        return true;
    }
    void scenarioSeat()
    {
        seat();
    }
    void scenarioAccept()
    {
        if ( !s.names || typed() < 2 )
            return;
        int n = 0;
        for ( int i = 0; i < 8; ++i ) /* without gaps */
            if ( s.setup->name[i][0] ) {
                if ( n != i ) {
                    memcpy( s.setup->name[n], s.setup->name[i], sizeof s.setup->name[n] );
                    memset( s.setup->name[i], 0, sizeof s.setup->name[i] );
                }
                ++n;
            }
        s.persons = n;
        s.names = false;
        s.armed = NO_ACT;
        touchAll();
        makeOrder( scenarioChosen() );
    }

    void scenarioType( const char c )
    {
        if ( s.info )
            return;
        if ( s.names ) {
            char * const to = s.setup->name[s.at];
            const size_t n = strlen( to );
            if ( c == 8 && n )
                to[n - 1] = 0;
            else if ( c >= ' ' && n + 1 < sizeof s.setup->name[0] && ( c != ' ' || n ) ) {
                to[n] = c;
                to[n + 1] = 0;
            }
            touch( NAMES_X, NAMES_Y + 80, 363, 300 );
            return;
        }
        size_t n = strlen( s.name );
        if ( !s.saves )
            return;
        if ( c == 8 && n )
            s.name[n - 1] = 0;
        else if ( c >= ' ' && n + 1 < sizeof s.name && ( c != ' ' || n ) ) {
            s.name[n] = c;
            s.name[n + 1] = 0;
        }
        int same = -1;
        for ( int i = 0; i < s.shown; ++i )
            if ( !strcasecmp( nameAt( s.order[i] ), s.name ) )
                same = i;
        choose( same );
        touchList();
        touch( CARD + 21, 541, 170, 48 );
    }

    const char * scenarioName()
    {
        return s.names ? s.setup->name[s.at] : s.name;
    }

    /* the person's choice: its name is the one to save under */
    static void take( const int row )
    {
        choose( row );
        if ( s.saves && s.chosen >= 0 )
            snprintf( s.name, sizeof s.name, "%.*s", SAVE_NAME - 1, nameAt( s.order[s.chosen] ) );
    }

    void scenarioMove( const int rows )
    {
        if ( s.info )
            return;
        if ( s.names ) {
            s.at = ( s.at + ( rows < 0 ? 7 : 1 ) ) % 8;
            touch( NAMES_X, NAMES_Y + 80, 363, 250 );
            return;
        }
        if ( s.random )
            return;
        take( s.saves ? std::max( s.chosen + rows, 0 ) : s.chosen + rows );
    }

    void scenarioLetter( const char c )
    {
        if ( s.info )
            return;
        for ( int i = 1; i <= s.shown && !s.random; ++i ) {
            const int at = ( s.chosen + i ) % s.shown;
            if ( ( nameAt( s.order[at] )[0] | 32 ) == ( c | 32 ) ) {
                choose( at );
                return;
            }
        }
    }

    void scenarioHarder( const int by )
    {
        if ( s.info )
            return;
        if ( s.games ) /* it is what it was */
            return;
        s.level = std::max( 0, std::min( s.level + by, 4 ) );
        touch( CARD + 20, 430, 345, 80 );
    }

    bool scenarioReady()
    {
        return !s.info && ready();
    }

    int scenarioChosen()
    {
        return !s.random && s.chosen >= 0 && s.chosen < s.shown ? s.order[s.chosen] : -1;
    }

    int scenarioDifficulty()
    {
        return s.level;
    }

    ScenarioDo scenarioNext()
    {
        const ScenarioDo n = s.next;
        s.next = SCENARIO_STAY;
        return n;
    }

    void scenarioStep( const uint32_t ms )
    {
        s.clock += ms;
        if ( s.held && s.arrow && static_cast<int32_t>( s.clock - s.arrowMs ) > 80 ) {
            s.arrowMs = s.clock;
            scroll( *s.held, s.held->at + s.arrow );
        }
    }

    void scenarioMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        const auto in = [x, y]( const int l, const int t, const int w, const int h ) { return x >= l && y >= t && x < l + w && y < t + h; };
        const Button * under = nullptr;
        for ( int i = 0; i < BUTTON_COUNT; ++i ) {
            const Button & k = BUTTONS[i];
            const Sprite * p = s.button[i];
            const bool here = p && there( k ) && ofNames( k ) == s.names && in( k.x, k.y, p->fullW, p->fullH );
            if ( here )
                under = &k;
            if ( k.act == s.armed && s.armed && p && ( here != s.inside || !held ) ) {
                s.inside = here;
                touch( k.x, k.y, p->fullW, p->fullH );
            }
        }
        int player, box, top;
        const int row = s.names ? +NO_ACT : rowAt( x, y, player, box, top );
        if ( s.armed >= LESS && ( ( row == s.armed ) != s.inside || !held ) ) {
            s.inside = row == s.armed;
            touch( 0, 70, CARD, 520 );
        }
        if ( click && row ) {
            s.armed = static_cast<uint8_t>( row );
            s.inside = true;
            buttonSound();
            touch( 0, 70, CARD, 520 );
        }
        if ( s.slides || ( click && !s.names && s.shows && !s.info && in( 75, 556, 161, 20 ) ) ) {
            s.slides = held;
            s.setup->limit = MINUTES[std::max( 0, std::min( ( ( x - 83 ) * 10 + 73 ) / 146, 10 ) )];
            touch( 50, 550, 350, 28 );
        }
        if ( s.names ) {
            if ( click && in( NAMES_X + 55, NAMES_Y + 80, 292, 240 ) ) {
                s.at = std::min( ( y - NAMES_Y - 80 ) / 30, 7 );
                touch( NAMES_X, NAMES_Y + 80, 363, 250 );
            }
        }
        const bool onText = in( CARD + 20, 150, 340, 120 );
        if ( wheel && !s.names && ( onText || listed() ) )
            scroll( onText ? s.text : s.list, ( onText ? s.text : s.list ).at - wheel * ( onText ? 1 : 3 ) );
        if ( click ) {
            if ( under ) {
                s.armed = under->act;
                buttonSound();
                s.inside = true;
                touch( under->x, under->y, 200, 48 );
            }
            else if ( listed() && !s.names && in( LIST_X, ROWS_Y, LIST_W, rows() * ROW_H ) ) {
                const int row = s.list.at + ( y - ROWS_Y ) / ROW_H;
                if ( row < s.shown ) {
                    const bool twice = row == s.clicked && s.clock - s.clickedAt < 500;
                    s.clicked = row;
                    s.clickedAt = s.clock;
                    take( row );
                    if ( twice )
                        s.next = SCENARIO_BEGIN;
                }
            }
            for ( Bar * r : { &s.list, &s.text } ) {
                if ( !in( r->x, r->y, 16, r->h ) || r->most <= 0 || s.names || ( r == &s.list && !listed() ) )
                    continue;
                s.held = r;
                s.arrow = y < r->y + 16 ? -1 : y >= r->y + r->h - 16 ? 1 : 0;
                s.arrowMs = s.clock + 300; /* then it repeats */
                if ( s.arrow )
                    scroll( *r, r->at + s.arrow );
                touchBar( *r );
            }
        }
        if ( s.held ) {
            if ( held && !s.arrow && s.held->most > 0 ) {
                const int run = s.held->h - 48;
                scroll( *s.held, ( ( y - s.held->y - 24 ) * s.held->most + run / 2 ) / run );
            }
            if ( !held ) {
                touchBar( *s.held );
                s.held = nullptr;
                s.arrow = 0;
            }
        }
        if ( s.armed && !held ) {
            const bool same = s.inside && ( s.armed >= LESS ? row == s.armed : under && under->act == s.armed );
            const int a = same ? static_cast<int>( s.armed ) : static_cast<int>( NO_ACT );
            s.armed = NO_ACT;
            act( a );
        }
    }

    bool scenarioTip( const int x, const int y, Tip & to, const Archives & a )
    {
        const auto in = [x, y]( const int l, const int t, const int w, const int h ) { return x >= l && y >= t && x < l + w && y < t + h; };
        for ( int i = 0; i < BUTTON_COUNT; ++i ) {
            const Button & k = BUTTONS[i];
            if ( !s.button[i] || !there( k ) || ofNames( k ) != s.names || !in( k.x, k.y, s.button[i]->fullW, s.button[i]->fullH ) )
                continue;
            static const uint8_t sorts[6] = { 107, 108, 109, 110, 111, 112 };
            if ( k.act >= LEVEL && k.act < BEGIN )
                return tipHelp( to, a, 24 + k.act - LEVEL );
            if ( k.act >= SORT && k.act < LEVEL )
                return tipHelp( to, a, sorts[k.act - SORT] );
            if ( k.act >= SETTINGS && k.act <= MAKER )
                return tipHelp( to, a, k.act == SETTINGS ? 46 : k.act == LISTING ? 45 : 47 );
            if ( ofNames( k ) )
                return false;
            if ( k.act < SORT )
                return tipHelp( to, a, 54 + k.act - SIZE );
            return !( k.act == BEGIN && s.games && !s.saves ) && tipHelp( to, a, k.act == BACK ? 105 : s.saves ? 102 : 103 );
        }
        if ( s.names )
            return false;
        if ( s.maker ) {
            const int act = wishAt( x, y );
            return act && tipHelp( to, a, act == MADE ? 252 : WISH_ROWS[( act - WISH ) / 12].help + ( act - WISH ) % 12 );
        }
        if ( s.shows ) {
            int p, box, top;
            const int act = rowAt( x, y, p, box, top );
            if ( act >= PLAYER )
                return tipHelp( to, a, act % 8 == 6 ? 180 : 132 + 16 * ( act % 8 / 2 ) + act % 2 );
            if ( act || y >= 526 )
                return false;
            if ( box < 0 )
                return false;
            if ( box > 2 )
                return tipHelp( to, a, box == 3 ? 124 : 116 );
            /* what is chosen, as the original's window has it: its title, its name, what comes of it */
            const Setup & n = *s.setup;
            int title, line;
            const char * name = "";
            if ( box == SETUP_TOWN ) {
                title = n.town[p] == ANYONE ? 104 : 81;
                line = n.town[p] == ANYONE ? 105 : 0;
                name = n.town[p] == ANYONE ? "" : s.townName[n.town[p] % TOWN_TYPES];
            }
            else if ( box == SETUP_HERO ) {
                title = n.hero[p] == ANYONE ? 102 : 78;
                line = n.hero[p] == ANYONE ? 103 : 0;
                name = n.hero[p] == ANYONE ? "" : n.hero[p] == NO_ONE ? s.says[NONE] : s.heroName[p];
            }
            else {
                static const uint16_t rare[RESOURCES + 1] = { 94, 691, 94, 692, 689, 690, 93, 94 };
                title = n.bonus[p] == BONUS_ANY ? 87 : 83 + n.bonus[p];
                line = n.bonus[p] == BONUS_ANY ? 95 : n.bonus[p] == BONUS_ART ? 91 : n.bonus[p] == BONUS_GOLD ? 93 : rare[worldRare( n.town[p] )];
            }
            char t[160], more[200] = "";
            worldCell( a.pictures, "genrltxt.txt", title, 0, t, sizeof t );
            if ( line )
                worldCell( a.pictures, "genrltxt.txt", line, 0, more, sizeof more );
            const size_t len = strlen( t );
            snprintf( to.title, sizeof to.title, "%.*s", static_cast<int>( len > 2 && t[0] == '{' ? len - 2 : len ), t + ( t[0] == '{' ) );
            snprintf( to.text, sizeof to.text, "%s%s", name, more );
            return true;
        }
        if ( !listed() || !in( LIST_X, ROWS_Y, LIST_W, rows() * ROW_H ) )
            return false;
        const int row = s.list.at + ( y - ROWS_Y ) / ROW_H;
        if ( row >= s.shown )
            return false;
        /* a name may be too long for its row; and what the map says of itself, as the card has it for the chosen one */
        const MapHead & h = headAt( s.order[row] );
        snprintf( to.title, sizeof to.title, "%s", nameAt( s.order[row] ) );
        tells( h, to.text, 700 );
        return true;
    }
}
