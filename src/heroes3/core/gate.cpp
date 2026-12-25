/*
 * pico-heroes3 - see gate.h. Places of things follow VCMI's list of objects (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "gate.h"

#include "cues.h"
#include "towns.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int ROWS = 9, ROW = 25, LIST_X = 14, LIST_Y = 151, BAR_X = 276, BAR_Y = 119, BAR_H = 256, END = 16, MOST = 64;

        struct State
        {
            bool open, done, held;
            int from, mark, x, y, count, chosen, first, town, armed; /* armed: 1 okay, 2 cancel */
            uint32_t cache;
            Image back, lit;
            Sprite *okay, *cancel, *bar, *spells;
            int list[MOST];
            char title[32], text[64];
        };
        State t H3_COLD;

        void touchList()
        {
            touch( t.x + LIST_X - 2, t.y + BAR_Y, BAR_X + END - LIST_X + 4, BAR_H + 8 );
        }
        int thumb() /* from the bar's top */
        {
            return END + ( t.count > ROWS ? ( BAR_H - 3 * END ) * t.first / ( t.count - ROWS ) : 0 );
        }
        void drawGate( const Band & b )
        {
            sceneUnder( b );
            textCover( t.x, t.y, t.back.w, t.back.h );
            t.back.draw( b, t.x, t.y );
            const int middle = t.x + t.back.w / 2;
            textMiddle( b, middle, t.y + 20, t.title, inkYellow, BIG );
            draw( b, *t.spells, t.from < 0 ? int( TOWN_PORTAL ) : int( SPECIAL_3 ), middle - t.spells->fullW / 2, t.y + 78 - t.spells->fullH / 2 );
            textMiddle( b, t.x + 145, t.y + 124, t.text, PAL_WHITE );
            for ( int i = 0; i < ROWS && t.first + i < t.count; ++i ) {
                if ( t.first + i == t.chosen )
                    t.lit.draw( b, t.x + LIST_X, t.y + LIST_Y + i * ROW );
                textMiddle( b, t.x + 145, t.y + LIST_Y + 5 + i * ROW, worldTown( t.list[t.first + i] ).name, PAL_WHITE );
            }
            draw( b, *t.bar, 0, t.x + BAR_X, t.y + BAR_Y );
            draw( b, *t.bar, 2, t.x + BAR_X, t.y + BAR_Y + BAR_H - END );
            if ( t.count > ROWS )
                draw( b, *t.bar, 4, t.x + BAR_X, t.y + BAR_Y + thumb() );
            draw( b, *t.okay, t.armed == 1, t.x + 15, t.y + 402 );
            draw( b, *t.cancel, t.armed == 2, t.x + 228, t.y + 402 );
        }
        void roll( const int to )
        {
            const int now = std::max( 0, std::min( to, t.count - ROWS ) );
            if ( now != t.first )
                touchList();
            t.first = now;
        }
        void arm( const int what )
        {
            if ( what != t.armed )
                touch( t.x + 12, t.y + 398, 285, 40 );
            if ( what && what != t.armed )
                buttonSound();
            t.armed = what;
        }
    }

    bool gateOpen( const Archives & a, const int from )
    {
        t = {};
        t.from = from;
        char icons[16] = "spellscr.def";
        if ( from >= 0 )
            snprintf( icons, sizeof icons, "%s.def", TOWNS[worldTown( from ).type].icons );
        t.town = -1;
        t.cache = cacheLend( 768 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        lastError = nullptr;
        bool ok = t.back.load( a.pictures, "tpgate.pcx" ) && t.lit.load( a.pictures, "tpgates.pcx", true );
        const struct
        {
            Sprite ** to;
            const char * name;
        } list[] = { { &t.okay, "iokay.def" }, { &t.cancel, "icancel.def" }, { &t.bar, "ovbutn2.def" }, { &t.spells, icons } };
        for ( const auto & l : list )
            ok = ok && ( *l.to = spriteLoad( a.sprites, l.name ) );
        if ( !ok || !swapSync() ) {
            const char * const why = lastError;
            gateClose();
            lastError = why ? why : "a picture of the window is missing";
            return false;
        }
        t.back.remap();
        t.lit.remap();
        cacheGive( t.cache );
        snprintf( t.title, sizeof t.title, "%s", worldSpell( TOWN_PORTAL ).name );
        if ( from >= 0 )
            worldBuilding( worldTown( from ), SPECIAL_3, t.title, sizeof t.title, nullptr, 0 );
        snprintf( t.text, sizeof t.text, "Select a town to go to." );
        t.count = from < 0 ? worldPortals( t.list, MOST ) : worldGates( from, t.list, MOST );
        t.x = ( GAME_W - t.back.w ) / 2;
        t.y = ( GAME_H - t.back.h ) / 2;
        sceneWindow( drawGate, t.x, t.y, t.back.w, t.back.h );
        return true;
    }

    void gateClose()
    {
        if ( !t.open )
            return;
        sceneCover( nullptr );
        t.back.drop();
        t.lit.drop();
        const uint32_t bytes = t.cache;
        spritesRelease( t.mark );
        t = {};
        cacheGive( bytes );
    }

    void gateMove( const int by )
    {
        t.chosen = std::max( 0, std::min( t.chosen + by, t.count - 1 ) );
        touchList();
        roll( std::max( t.chosen - ROWS + 1, std::min( t.first, t.chosen ) ) );
    }

    void gateEnd( const bool go )
    {
        t.town = go && t.count ? t.list[t.chosen] : -1;
        t.done = true;
    }

    void gateMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        const auto in = [x, y]( const int l, const int u, const int w, const int h ) { return x >= t.x + l && x < t.x + l + w && y >= t.y + u && y < t.y + u + h; };
        const int button = in( 15, 402, 64, 30 ) ? 1 : in( 228, 402, 64, 30 ) ? 2 : 0;
        if ( wheel )
            roll( t.first - wheel );
        if ( click ) {
            arm( button );
            if ( in( LIST_X, LIST_Y, BAR_X - LIST_X, ROWS * ROW ) ) {
                const int row = t.first + ( y - t.y - LIST_Y ) / ROW;
                if ( row == t.chosen ) /* the second time it is meant */
                    gateEnd( true );
                else if ( row < t.count ) {
                    t.chosen = row;
                    touchList();
                }
            }
            else if ( in( BAR_X, BAR_Y, END, END ) )
                roll( t.first - 1 );
            else if ( in( BAR_X, BAR_Y + BAR_H - END, END, END ) )
                roll( t.first + 1 );
            else
                t.held = in( BAR_X, BAR_Y, END, BAR_H );
        }
        t.held = t.held && held;
        if ( t.held && t.count > ROWS )
            roll( ( ( y - t.y - BAR_Y - END - END / 2 ) * ( t.count - ROWS ) + ( BAR_H - 3 * END ) / 2 ) / ( BAR_H - 3 * END ) );
        if ( t.armed && !held && !click ) {
            if ( button == t.armed )
                gateEnd( button == 1 );
            arm( 0 );
        }
    }

    bool gateDone( int & town )
    {
        town = t.town;
        return t.done;
    }
}
