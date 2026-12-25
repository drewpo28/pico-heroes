/*
 * pico-heroes3 - see meet.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "meet.h"

#include "cues.h"
#include "doll.h"
#include "panel.h"
#include "split.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int CELLS_X[2] = { 69, 487 }, CELLS_Y = 131, STEP = 36, CELL = 32;
        constexpr int FACES_X[2] = { 257, 485 }, FACES_Y = 13, NAMES_X[2] = { 147, 653 };
        enum Act : int8_t
        {
            NO_ACT = -1,
            HALF_LEFT, /* either does the same: it is on both sides, as in the game */
            HALF_RIGHT,
            OKAY,
            ACTS
        };
        constexpr int16_t BUTTON[ACTS][4] = { { 10, 132, 48, 28 }, { 744, 132, 48, 28 }, { 732, 567, 64, 30 } };

        struct State
        {
            bool open, done, half, inside;
            int who[2];
            void * palette;
            int mark;
            uint32_t cache;
            Cover cover; /* what is under it: the map, a town */
            Image back, face[2];
            Sprite *army, *split, *okay, *skills, *ables;
            Doll doll[2];
            int from; /* the chosen cell, -1 */
            Act armed;
            char status[96];
        };
        State t H3_COLD;

        const Hero & hero( const int side )
        {
            return world().list[t.who[side]];
        }
        const Force & cell( const int i )
        {
            return hero( i / ARMY ).army[i % ARMY];
        }

        void status( const char * s )
        {
            if ( !strcmp( s, t.status ) )
                return;
            snprintf( t.status, sizeof t.status, "%s", s );
            touch( 0, 574, 728, 26 );
        }

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame < s->frames )
                draw( b, *s, frame, x, y );
        }

        void drawMeet( const Band & b )
        {
            t.back.draw( b, 0, 0 );
            char s[64];
            for ( int k = 0; k < 2; ++k ) {
                const Hero & h = hero( k );
                snprintf( s, sizeof s, "%s, %s", h.name, h.rank );
                textMiddle( b, NAMES_X[k], 17, s, PAL_WHITE );
                t.face[k].draw( b, FACES_X[k], FACES_Y );
                for ( int i = 0; i < 4; ++i ) {
                    snprintf( s, sizeof s, "%d", h.value( i ) );
                    textMiddle( b, k ? 446 : 352, 28 + 36 * i, s, PAL_WHITE );
                }
                for ( int i = 0; i < ABLE; ++i )
                    if ( const Able & a = h.able[i]; a.level )
                        put( b, t.ables, a.what * 3 + a.level + 2, 32 + 36 * i + 454 * k, 88 );
                for ( int i = 0; i < ARMY; ++i ) {
                    const Force & f = h.army[i];
                    const int x = CELLS_X[k] + STEP * i;
                    if ( f.who == NOBODY )
                        continue;
                    put( b, t.army, f.who + 2, x, CELLS_Y );
                    if ( t.from == k * ARMY + i )
                        put( b, t.army, 1, x, CELLS_Y );
                    snprintf( s, sizeof s, "%u", f.many );
                    textDraw( b, x + CELL - textWidth( s ), CELLS_Y + CELL - 12, s, PAL_WHITE );
                }
            }
            for ( int k = 0; k < 2; ++k )
                dollDraw( b, t.doll[k] );
            for ( int i = 0; i < 4; ++i )
                put( b, t.skills, i, 385, 19 + 36 * i );
            for ( int i = 0; i < ACTS; ++i )
                put( b, i == OKAY ? t.okay : t.split, ( t.armed == i && t.inside ) || ( i != OKAY && t.half ), BUTTON[i][0], BUTTON[i][1] );
            textMiddle( b, 365, 580, t.status, PAL_WHITE );
        }

        int cellAt( const int x, const int y )
        {
            for ( int k = 0; k < 2; ++k )
                if ( y >= CELLS_Y && y < CELLS_Y + CELL && x >= CELLS_X[k] && x < CELLS_X[k] + ARMY * STEP )
                    return k * ARMY + ( x - CELLS_X[k] ) / STEP;
            return -1;
        }

        void touchHalf()
        {
            for ( int i = 0; i < OKAY; ++i )
                touch( BUTTON[i][0], BUTTON[i][1], BUTTON[i][2], BUTTON[i][3] );
        }

        void clickCell( const int c )
        {
            for ( const int x : CELLS_X )
                touch( x - 2, CELLS_Y - 2, ARMY * STEP + 4, CELL + 4 );
            if ( t.from < 0 ) {
                if ( cell( c ).who != NOBODY )
                    t.from = c;
                return;
            }
            const int from = t.from;
            t.from = -1;
            if ( from == c )
                return troopAsk( cell( c ), t.who[c / ARMY], worldTownOf( t.who[c / ARMY] ) );
            const bool half = t.half;
            t.half = false;
            if ( half )
                touchHalf();
            if ( half ? !splitCells( hero( 0 ).army, true, hero( 1 ).army, true, from, c )
                      : !worldTrade( t.who[0], t.who[1], from, c ) && !splitCells( hero( 0 ).army, true, hero( 1 ).army, true, from, c ) )
            {
                char s[96] = "";
                if ( !half )
                    said( s, sizeof s, "tcommand.txt", 1, 0 );
                status( s );
            }
        }
    }

    bool meetOpen( const Archives & a, const int left, const int right )
    {
        t = {};
        t.cache = cacheLend( 1280 * 1024 );
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the heroes' meeting";
            return false;
        }
        t.mark = spritesMark();
        t.cover = sceneCover( nullptr );
        t.open = true;
        t.who[0] = left;
        t.who[1] = right;
        t.doll[0] = { left, -334, 151, 0 };
        t.doll[1] = { right, 98, 151, 0 };
        t.from = -1;
        t.armed = NO_ACT;
        lastError = nullptr;
        bool ok = paletteBegin() && t.back.load( a.pictures, "trade2.pcx" );
        for ( int k = 0; k < 2 && ok; ++k ) {
            char name[16];
            portraitName( hero( k ).portrait(), name, sizeof name, true );
            t.face[k].load( a.pictures, name );
        }
        ok = ok && ( t.army = spriteLoad( a.sprites, "cprsmall.def" ) ) && ( t.split = spriteLoad( a.sprites, "tsbtns.def" ) )
             && ( t.okay = spriteLoad( a.sprites, "iokay.def" ) ) && ( t.skills = spriteLoad( a.sprites, "pskil32.def" ) )
             && ( t.ables = spriteLoad( a.sprites, "secsk32.def" ) ) && dollLoad( a )
             && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        if ( ok )
            inksCount();
        if ( paletteCounting() )
            paletteEnd( true );
        if ( !ok ) {
            const char * const why = lastError;
            meetClose();
            lastError = why ? why : "a picture of the heroes' meeting is missing";
            return false;
        }
        inksFind();
        spritesRemap();
        for ( Image * i : { &t.back, &t.face[0], &t.face[1] } )
            i->remap();
        cacheGive( 512 * 1024 );
        sceneCover( drawMeet );
        return true;
    }

    void meetClose()
    {
        if ( !t.open )
            return;
        dollStop();
        sceneCover( t.cover );
        for ( Image * i : { &t.back, &t.face[0], &t.face[1] } )
            i->drop();
        spritesRelease( t.mark );
        paletteBack( t.palette );
        inksFind();
        const uint32_t bytes = t.cache;
        t = {};
        cacheGive( bytes );
    }

    void meetMouse( const int x, const int y, const bool click, const bool held )
    {
        int under = NO_ACT;
        for ( int i = 0; i < ACTS; ++i )
            if ( x >= BUTTON[i][0] && x < BUTTON[i][0] + BUTTON[i][2] && y >= BUTTON[i][1] && y < BUTTON[i][1] + BUTTON[i][3] )
                under = i;
        const auto look = [] { touch( BUTTON[t.armed][0], BUTTON[t.armed][1], BUTTON[t.armed][2], BUTTON[t.armed][3] ); };
        if ( click && under >= 0 ) {
            t.armed = static_cast<Act>( under );
            buttonSound();
            t.inside = true;
            look();
        }
        else if ( click ) {
            const int c = cellAt( x, y );
            if ( c >= 0 )
                clickCell( c );
            for ( int k = 0; k < 2 && c < 0; ++k )
                if ( const int at = dollAt( t.doll[k], x, y ); at >= 0 ) {
                    dollClick( t.doll, 2, k, at );
                    status( "" );
                    touch( 324, 0, 152, 160 ); /* the skills */
                }
        }
        else if ( t.armed != NO_ACT ) {
            const bool in = under == t.armed;
            if ( in != t.inside || !held )
                look();
            t.inside = in;
            if ( !held ) {
                if ( in && t.armed == OKAY )
                    t.done = true;
                else if ( in ) {
                    t.half = !t.half;
                    touchHalf();
                    char s[96] = "";
                    if ( t.half )
                        said( s, sizeof s, "tcommand.txt", 3, 0 );
                    status( s );
                }
                t.armed = NO_ACT;
            }
        }
        if ( click || held )
            return;
        static int wasX, wasY;
        if ( x == wasX && y == wasY )
            return;
        wasX = x;
        wasY = y;
        const int c = cellAt( x, y );
        char s[64] = "";
        if ( c >= 0 && cell( c ).who != NOBODY ) {
            const Creature & k = worldCreature( cell( c ).who );
            snprintf( s, sizeof s, "%u %s", cell( c ).many, cell( c ).many == 1 ? k.name : k.plural );
        }
        for ( int k = 0; k < 2 && c < 0; ++k )
            if ( const int at = dollAt( t.doll[k], x, y ); at >= 0 )
                dollName( t.doll[k], at, s, sizeof s );
        status( s );
    }

    bool meetDone()
    {
        return t.done;
    }

    bool meetTip( const int x, const int y, Tip & to )
    {
        if ( const int c = cellAt( x, y ); c >= 0 ) {
            const Force & f = cell( c );
            if ( f.who == NOBODY )
                return false;
            tipBeast( to, f.who, f.many, &hero( c / ARMY ), hero( c / ARMY ).army );
            return true;
        }
        for ( int k = 0; k < 2; ++k ) {
            const Hero & h = hero( k );
            if ( x >= FACES_X[k] && x < FACES_X[k] + 58 && y >= FACES_Y && y < FACES_Y + 64 ) {
                tipHero( to, h );
                return true;
            }
            const int i = x < 32 + 454 * k ? -1 : ( x - 32 - 454 * k ) / 36;
            if ( y >= 88 && y < 120 && i >= 0 && i < ABLE && h.able[i].level ) {
                tipAble( to, h.able[i].what, h.able[i].level );
                return true;
            }
            if ( const int at = dollAt( t.doll[k], x, y ); at >= 0 )
                return dollTip( t.doll[k], at, to );
        }
        return false;
    }
}
