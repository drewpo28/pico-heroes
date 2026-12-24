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

#include "cues.h"
#include "paint.h"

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
            BACK
        };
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
        };
        constexpr int BUTTON_COUNT = sizeof BUTTONS / sizeof BUTTONS[0];
        const char * const LEVELS_[5] = { "Easy", "Normal", "Hard", "Expert", "Impossible" };
        const char * const RATING[5] = { "80%", "100%", "130%", "160%", "200%" };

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
        };
        State s H3_COLD;
        Image back, list, card, strip;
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
            return s.games ? ( game() ? &game()->head.map : nullptr ) : s.chosen >= 0 && s.chosen < s.shown ? &s.heads[s.order[s.chosen]] : nullptr;
        }
        const char * nameAt( const int i )
        {
            return s.games ? s.games[i].name : s.heads[i].name;
        }
        int rows()
        {
            return s.saves ? SAVE_ROWS : ROWS;
        }
        bool ready()
        {
            return s.saves ? s.name[0] != 0 : now() != nullptr;
        }
        int level()
        {
            return s.games ? ( game() ? game()->head.difficulty : 1 ) : s.level;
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

        void choose( const int row )
        {
            const int was = s.chosen;
            s.chosen = s.shown ? std::max( s.saves ? -1 : 0, std::min( row, s.shown - 1 ) ) : -1;
            see();
            touchList();
            if ( was == s.chosen && s.about[0] )
                return;
            s.about[0] = 0;
            s.text.at = s.text.most = 0;
            if ( const MapHead * h = now() ) {
                char path[160];
                snprintf( path, sizeof path, "%s/%s", s.dir, h->file );
                MapHead same;
                if ( !mapHead( path, same, s.about, sizeof s.about ) )
                    s.about[0] = 0;
                char * to = s.about; /* the lines end with CR LF */
                for ( const char * p = s.about; *p; ++p )
                    if ( *p != '\r' )
                        *to++ = *p;
                *to = 0;
            }
            s.text.most = -1; /* counted when it is drawn first */
            touch( CARD, TOP, 375, 585 );
        }

        void makeOrder( const int keep ) /* keep: a number among the heads */
        {
            s.shown = 0;
            for ( int i = 0; i < s.count && s.shown < MOST; ++i )
                if ( s.size == 4 || sizeOf( headAt( i ) ) == s.size )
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
            const int me = game() ? game()->head.player : h->humans ? __builtin_ctz( h->humans ) : 0;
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

        void drawAll( const Band & b )
        {
            back.draw( b, 0, 0 );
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
            drawCard( b );
            for ( int i = 0; i < BUTTON_COUNT; ++i ) {
                const Button & k = BUTTONS[i];
                const bool on = k.act == SIZE + s.size || k.act == LEVEL + level();
                put( b, s.button[i], s.armed == k.act && s.inside ? 1 : k.act == BEGIN && !ready() ? 2 : on ? 3 : 0, k.x, k.y );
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
            else if ( a == BACK )
                s.next = SCENARIO_BACK;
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
        }
    }

    static bool openList( const Archives & a, const char * dir, const MapHead * heads, const SavedGame * games, const SavedGame * saves, const int count, const int chosen,
                          const int difficulty, const bool over )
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
        for ( int i = 0; i < BUTTON_COUNT; ++i )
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
        loadTexts( a.pictures );
        cacheSize( 256 * 1024 );
        makeOrder( chosen );
        sceneCover( drawAll );
        return true;
    }

    bool scenarioOpen( const Archives & a, const char * dir, const MapHead * heads, const int count, const int chosen, const int difficulty )
    {
        return openList( a, dir, heads, nullptr, nullptr, count, chosen, difficulty, false );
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

    void scenarioClose()
    {
        if ( !s.open )
            return;
        sceneCover( nullptr );
        back.drop();
        list.drop();
        card.drop();
        strip.drop();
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
        memset( &s, 0, sizeof s );
        if ( over )
            cacheGive( bytes );
    }

    void scenarioCount( const int count )
    {
        s.count = std::min( count, MOST );
        makeOrder( -1 );
    }

    void scenarioType( const char c )
    {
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
        touch( BUTTONS[BUTTON_COUNT - 2].x, BUTTONS[BUTTON_COUNT - 2].y, 170, 48 );
    }

    const char * scenarioName()
    {
        return s.name;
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
        take( s.saves ? std::max( s.chosen + rows, 0 ) : s.chosen + rows );
    }

    void scenarioLetter( const char c )
    {
        for ( int i = 1; i <= s.shown; ++i ) {
            const int at = ( s.chosen + i ) % s.shown;
            if ( ( nameAt( s.order[at] )[0] | 32 ) == ( c | 32 ) ) {
                choose( at );
                return;
            }
        }
    }

    void scenarioHarder( const int by )
    {
        if ( s.games ) /* it is what it was */
            return;
        s.level = std::max( 0, std::min( s.level + by, 4 ) );
        touch( CARD + 20, 430, 345, 80 );
    }

    int scenarioChosen()
    {
        return s.chosen >= 0 && s.chosen < s.shown ? s.order[s.chosen] : -1;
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
            const bool here = p && in( k.x, k.y, p->fullW, p->fullH );
            if ( here )
                under = &k;
            if ( k.act == s.armed && s.armed && p && ( here != s.inside || !held ) ) {
                s.inside = here;
                touch( k.x, k.y, p->fullW, p->fullH );
            }
        }
        const bool onText = in( CARD + 20, 150, 340, 120 );
        if ( wheel )
            scroll( onText ? s.text : s.list, ( onText ? s.text : s.list ).at - wheel * ( onText ? 1 : 3 ) );
        if ( click ) {
            if ( under ) {
                s.armed = under->act;
                buttonSound();
                s.inside = true;
                touch( under->x, under->y, 200, 48 );
            }
            else if ( in( LIST_X, ROWS_Y, LIST_W, rows() * ROW_H ) ) {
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
                if ( !in( r->x, r->y, 16, r->h ) || r->most <= 0 )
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
            const bool same = s.inside && under && under->act == s.armed;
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
            if ( !s.button[i] || !in( k.x, k.y, s.button[i]->fullW, s.button[i]->fullH ) )
                continue;
            static const uint8_t sorts[6] = { 107, 108, 109, 110, 111, 112 };
            if ( k.act >= LEVEL && k.act < BEGIN )
                return tipHelp( to, a, 24 + k.act - LEVEL );
            if ( k.act >= SORT && k.act < LEVEL )
                return tipHelp( to, a, sorts[k.act - SORT] );
            if ( k.act < SORT )
                return tipHelp( to, a, 54 + k.act - SIZE );
            return !( k.act == BEGIN && s.games && !s.saves ) && tipHelp( to, a, k.act == BACK ? 105 : s.saves ? 102 : 103 );
        }
        if ( !in( LIST_X, ROWS_Y, LIST_W, rows() * ROW_H ) )
            return false;
        const int row = s.list.at + ( y - ROWS_Y ) / ROW_H;
        if ( row >= s.shown )
            return false;
        /* a name may be too long for its row; and what the map says of itself, as the card has it for the chosen one */
        const MapHead & h = headAt( s.order[row] );
        snprintf( to.title, sizeof to.title, "%s", nameAt( s.order[row] ) );
        char path[160];
        MapHead same;
        snprintf( path, sizeof path, "%s/%s", s.dir, h.file );
        if ( !mapHead( path, same, to.text, 700 ) )
            to.text[0] = 0;
        char * end = to.text;
        for ( const char * p = to.text; *p; ++p )
            if ( *p != '\r' )
                *end++ = *p;
        *end = 0;
        return true;
    }
}
