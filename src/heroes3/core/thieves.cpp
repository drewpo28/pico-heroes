/*
 * pico-heroes3 - see thieves.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "thieves.h"

#include "cues.h"
#include "panel.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int COLUMN = 66, OUT_X = 748, OUT_Y = 556, OUT_BW = 48, OUT_BH = 40, LINES = RANK_KINDS + 3;
        /* how many taverns it takes */
        constexpr uint8_t KNOWN[RANK_KINDS] = { 1, 1, 2, 2, 3, 3, 4, 4, 5 };
        constexpr int FACE_FROM = 1, SKILLS_FROM = 2, MANNER_FROM = 3, BEAST_FROM = 4;
        const char * const BOX[8] = { "prred.pcx", "prblue.pcx", "prtan.pcx", "prgreen.pcx", "prorange.pcx", "prpurple.pcx", "prteal.pcx", "prrose.pcx" };

        struct State
        {
            bool open, done, armed, inside;
            void * palette;
            int mark, taverns;
            uint32_t cache;
            Under before;
            Image back, status, bar, box[8], face[8];
            Sprite *strips, *flags, *army, *out;
            Ranks ranks;
            char head[8][8], line[LINES][28], manner[5][16], skill[4][16];
        };
        State t H3_COLD;

        void drawThieves( const Band & b )
        {
            t.back.draw( b, 0, 0 );
            t.status.draw( b, 3, 555 );
            t.bar.draw( b, 3, 575 );
            resourcesDraw( b, 32, 76, 550, 190 );
            for ( int i = 1; i < t.ranks.players && i <= t.strips->frames; ++i )
                draw( b, *t.strips, i - 1, 250 + COLUMN * i, 7 );
            const auto middle = [&]( const int x, const int y, const char * s, const uint8_t ink, const Letters l ) { textMiddle( b, x, y - textHeight( l ) / 2, s, ink, l ); };
            for ( int i = 0; i < t.ranks.players; ++i )
                middle( 283 + COLUMN * i, 21, t.head[i], inkYellow, BIG );
            for ( int i = 0; i < LINES; ++i )
                middle( 135, i < RANK_KINDS ? 52 + 32 * i : i == RANK_KINDS ? 400 : i == RANK_KINDS + 1 ? 460 : 510, t.line[i], inkYellow, MEDIUM );
            for ( int k = 0; k < RANK_KINDS; ++k ) {
                if ( t.taverns < KNOWN[k] )
                    continue;
                for ( int place = 0; place < t.ranks.players; ++place ) {
                    int of[8], n = 0;
                    for ( int i = 0; i < t.ranks.players; ++i )
                        if ( t.ranks.place[k][i] == place )
                            of[n++] = t.ranks.who[i];
                    const int above = std::min( n, 4 ), x = 259 + COLUMN * place, y = 41 + 32 * k;
                    for ( int i = 0; i < n; ++i ) {
                        const bool low = i >= 4;
                        const int left = low ? x + 6 + ( n - above < 3 ? 12 : 0 ) : x + 24 - 6 * above;
                        draw( b, *t.flags, of[i], left + 12 * ( i & 3 ), y + ( low ? 4 : 0 ) );
                    }
                }
            }
            for ( int i = 0; i < t.ranks.players; ++i ) {
                const Best & o = t.ranks.best[i];
                const int x = COLUMN * i;
                if ( t.taverns >= FACE_FROM )
                    t.box[i].draw( b, 253 + x, 334 );
                if ( t.taverns >= FACE_FROM && o.hero >= 0 ) {
                    t.face[i].draw( b, 260 + x, 360 );
                    for ( int k = 0; k < 4 && t.taverns >= SKILLS_FROM; ++k ) {
                        char s[8];
                        const int y = 407 + 11 * k - textHeight( TINY );
                        textDraw( b, 260 + x, y, t.skill[k], PAL_WHITE, TINY );
                        snprintf( s, sizeof s, "%d", o.skill[k] );
                        textDraw( b, 310 + x - textWidth( s, TINY ), y, s, PAL_WHITE, TINY );
                    }
                }
                if ( t.taverns >= MANNER_FROM )
                    middle( 283 + x, 459, t.manner[o.manner], PAL_WHITE, SMALL );
                if ( t.taverns >= BEAST_FROM && o.who >= 0 )
                    draw( b, *t.army, o.who + 2, 255 + x, 479 );
            }
            draw( b, *t.out, t.armed && t.inside, OUT_X, OUT_Y );
        }
    }

    bool thievesOpen( const Archives & a, const int taverns )
    {
        t = State();
        t.cache = cacheLend( 1536 * 1024 );
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the thieves' guild";
            return false;
        }
        t.taverns = taverns;
        t.mark = spritesMark();
        t.open = true;
        lastError = nullptr;
        worldRanks( t.ranks );
        bool ok = paletteBegin() && t.back.load( a.pictures, "tprank.pcx" ) && t.bar.load( a.pictures, "tresbar.pcx" );
        t.status.load( a.pictures, "tstatbar.pcx" );
        for ( int i = 0; i < t.ranks.players && ok; ++i ) {
            t.box[i].load( a.pictures, BOX[t.ranks.who[i]] );
            if ( t.ranks.best[i].hero >= 0 ) {
                char name[16];
                portraitName( t.ranks.best[i].hero, name, sizeof name, false );
                t.face[i].load( a.pictures, name );
            }
        }
        ok = ok && ( t.strips = spriteLoad( a.sprites, "prstrips.def" ) ) && ( t.flags = spriteLoad( a.sprites, "itgflags.def" ) ) && ( t.army = spriteLoad( a.sprites, "twcrport.def" ) )
             && ( t.out = spriteLoad( a.sprites, "tpmage1.def" ) ) && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        if ( ok )
            inksCount();
        if ( paletteCounting() )
            paletteEnd( true );
        if ( !ok ) {
            const char * const why = lastError;
            thievesClose();
            lastError = why ? why : "a picture of the thieves' guild is missing";
            return false;
        }
        inksFind();
        spritesRemap();
        for ( Image * i : { &t.back, &t.bar, &t.status } )
            i->remap();
        for ( int i = 0; i < 8; ++i ) {
            t.box[i].remap();
            t.face[i].remap();
        }
        cacheGive( 512 * 1024 );
        for ( int i = 0; i < 8; ++i )
            worldCell( a.pictures, "jktext.txt", 16 + i, 0, t.head[i], sizeof t.head[i] );
        for ( int i = 0; i < LINES; ++i )
            worldCell( a.pictures, "jktext.txt", 24 + i, 0, t.line[i], sizeof t.line[i] );
        for ( int i = 1; i < 5; ++i )
            worldCell( a.pictures, "arraytxt.txt", 168 + i, 0, t.manner[i], sizeof t.manner[i] );
        static const char * const skills[4] = { "Attack", "Defense", "Power", "Knowl." };
        for ( int i = 0; i < 4; ++i )
            snprintf( t.skill[i], sizeof t.skill[i], "%s", skills[i] );
        t.before = sceneOver( drawThieves, 0, 0, 0, 0 );
        touchAll();
        return true;
    }

    void thievesClose()
    {
        if ( !t.open )
            return;
        if ( t.before.there )
            sceneBack( t.before );
        for ( Image * i : { &t.back, &t.bar, &t.status } )
            i->drop();
        for ( int i = 0; i < 8; ++i ) {
            t.box[i].drop();
            t.face[i].drop();
        }
        spritesRelease( t.mark );
        paletteBack( t.palette );
        inksFind();
        const uint32_t bytes = t.cache;
        t = State();
        cacheGive( bytes );
        touchAll();
    }

    void thievesMouse( const int x, const int y, const bool click, const bool held )
    {
        const bool in = x >= OUT_X && y >= OUT_Y && x < OUT_X + OUT_BW && y < OUT_Y + OUT_BH, was = t.armed && t.inside;
        if ( click && in ) {
            t.armed = true;
            buttonSound();
        }
        t.inside = in;
        if ( t.armed && !click && !held ) {
            t.armed = false;
            t.done |= in;
        }
        if ( was != ( t.armed && t.inside ) )
            touch( OUT_X, OUT_Y, OUT_BW, OUT_BH );
    }

    void thievesEnd()
    {
        t.done = true;
    }

    bool thievesDone()
    {
        return t.done;
    }

    bool thievesTip( const int x, const int y, Tip & to )
    {
        const int i = x < 250 ? -1 : ( x - 250 ) / COLUMN;
        if ( i < 0 || i >= t.ranks.players )
            return false;
        const Best & o = t.ranks.best[i];
        if ( y >= 334 && y < 392 && t.taverns >= FACE_FROM && o.hero >= 0 ) {
            tipText( to, "", o.name );
            return true;
        }
        if ( y >= 479 && y < 543 && t.taverns >= BEAST_FROM && o.who >= 0 ) {
            tipBeast( to, o.who, 0, nullptr, nullptr );
            return true;
        }
        return false;
    }
}
