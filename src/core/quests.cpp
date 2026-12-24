/* pico-heroes3 - see quests.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "quests.h"

#include "cues.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        /* in the window's picture */
        constexpr int X = 34, Y = 114, W = 296, H = 338, BAR = 335, BAR_Y = 112, BAR_H = 344, END = 16, REST = 335; /* where the picture has the bar's thumb */
        constexpr int TICK_X = 324, TICK_Y = 468, TICK_W = 34, TICK_H = 34, LINE_X = 36, LINE_Y = 474, LINE_W = 276, GAP = 10, MOST = 48;

        struct State
        {
            bool open, done, slides, measured;
            int x, y, z, count, first, last, under; /* last: the most that first may be */
            int left, top;
            uint32_t cache;
            Image back;
            uint8_t thumb[END * END];
            Quest quest[MOST];
            int16_t high[MOST];
        };
        State t H3_COLD;

        int thumb()
        {
            return BAR_Y + END + ( t.last ? ( BAR_H - 3 * END ) * t.first / t.last : 0 );
        }

        template <class F>
        void each( F f ) /* those in sight: number, its first row in the window's picture */
        {
            for ( int i = t.first, y = Y; i < t.count && y + t.high[i] <= Y + H + 4; y += t.high[i] + GAP, ++i )
                f( i, y );
        }

        /* how high the texts are is known for sure only while they are drawn: the letters are others then */
        void measure()
        {
            const Band nowhere = {};
            for ( int i = 0; i < t.count; ++i )
                t.high[i] = static_cast<int16_t>( std::max( 1, textLines( nowhere, 0, 0, W - 8, 0, t.quest[i].text, 0, MEDIUM, 0 ) ) * textHeight( MEDIUM ) );
            t.last = 0;
            for ( int high = 0, i = t.count - 1; i >= 0; --i ) {
                high += t.high[i] + GAP;
                if ( high > H + GAP ) {
                    t.last = i + 1;
                    break;
                }
            }
        }

        void drawQuests( const Band & b )
        {
            if ( !t.measured ) {
                t.measured = true;
                measure();
            }
            sceneUnder( b );
            textCover( t.left, t.top, t.back.w, t.back.h );
            t.back.draw( b, t.left, t.top );
            if ( !t.count )
                textBox( b, t.left + X, t.top + Y, W, 60, "Nobody has asked anything of you yet.", PAL_WHITE, MEDIUM );
            each( [&]( const int i, const int y ) { textLines( b, t.left + X + 4, t.top + y, W - 8, t.high[i] + 4, t.quest[i].text, i == t.under ? inkYellow : PAL_WHITE, MEDIUM, 0 ); } );
            if ( t.last ) {
                const Band p = b.cut( t.left + BAR, t.top + thumb(), END, END );
                for ( int i = 0; i < p.h; ++i )
                    memcpy( p.px + i * p.stride, t.thumb + ( p.y + i - t.top - thumb() ) * END + p.x - t.left - BAR, p.w );
            }
            if ( t.under >= 0 )
                textMiddle( b, t.left + LINE_X + LINE_W / 2, t.top + LINE_Y, t.quest[t.under].days ? t.quest[t.under].limit : "Show where it is", PAL_WHITE );
        }

        void touchList()
        {
            touch( t.left + X, t.top + BAR_Y, BAR + END - X, BAR_H );
            touch( t.left + LINE_X, t.top + LINE_Y - 2, LINE_W, 24 );
        }
        void roll( const int to )
        {
            const int now = std::max( 0, std::min( to, t.last ) );
            if ( now == t.first )
                return;
            t.first = now;
            touchList();
        }
    }

    bool questsOpen( const Archives & a )
    {
        t = State();
        t.cache = cacheLend( 512 * 1024 );
        t.open = true;
        t.under = t.z = -1;
        lastError = nullptr;
        if ( t.back.load( a.pictures, "questlog.pcx", true ) )
            t.back.remap();
        if ( !t.back.px ) {
            const char * const why = lastError;
            questsClose();
            lastError = why ? why : "the picture of the quest log is missing";
            return false;
        }
        cacheGive( t.cache );
        /* the thumb is in the picture: it is taken out of there, and moves by itself */
        for ( int i = 0; i < END; ++i ) {
            uint8_t * const row = t.back.px + ( REST + i ) * t.back.w + BAR;
            memcpy( t.thumb + i * END, row, END );
            memcpy( row, row - 2 * END * t.back.w, END );
        }
        uint16_t thing[MOST];
        t.count = worldQuests( thing, MOST );
        for ( int i = 0; i < t.count; ++i )
            worldQuest( thing[i], t.quest[i] );
        measure();
        t.left = ( GAME_W - t.back.w ) / 2;
        t.top = ( GAME_H - t.back.h ) / 2;
        sceneWindow( drawQuests, t.left, t.top, 0, 0 ); /* its edges are ragged: the map is seen between them */
        touchAll();
        return true;
    }

    void questsClose()
    {
        if ( !t.open )
            return;
        sceneCover( nullptr );
        t.back.drop();
        const uint32_t bytes = t.cache;
        t = State();
        cacheGive( bytes );
    }

    void questsMove( const int by )
    {
        roll( t.first + by );
    }

    void questsEnd()
    {
        t.done = true;
    }

    void questsMouse( const int px, const int py, const bool click, const bool held, const int wheel )
    {
        const int x = px - t.left, y = py - t.top;
        int under = -1;
        if ( x >= X && x < X + W )
            each( [&]( const int i, const int at ) {
                if ( y >= at - GAP / 2 && y < at + t.high[i] + GAP / 2 )
                    under = i;
            } );
        if ( under != t.under ) {
            t.under = under;
            touchList();
        }
        if ( wheel )
            roll( t.first - wheel );
        const bool bar = x >= BAR && x < BAR + END && y >= BAR_Y && y < BAR_Y + BAR_H;
        if ( click && under >= 0 ) {
            t.x = t.quest[under].x;
            t.y = t.quest[under].y;
            t.z = t.quest[under].z;
            t.done = true;
        }
        else if ( click && x >= TICK_X && y >= TICK_Y && x < TICK_X + TICK_W && y < TICK_Y + TICK_H ) {
            buttonSound();
            t.done = true;
        }
        else if ( click && bar && y < BAR_Y + END )
            roll( t.first - 1 );
        else if ( click && bar && y >= BAR_Y + BAR_H - END )
            roll( t.first + 1 );
        else if ( click )
            t.slides = bar;
        t.slides = t.slides && ( held || click );
        if ( t.slides && t.last )
            roll( ( ( y - BAR_Y - END - END / 2 ) * t.last + ( BAR_H - 3 * END ) / 2 ) / ( BAR_H - 3 * END ) );
    }

    bool questsDone( int & x, int & y, int & z )
    {
        x = t.x;
        y = t.y;
        z = t.z;
        return t.done;
    }
}
