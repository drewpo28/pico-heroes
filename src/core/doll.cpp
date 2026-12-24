/* pico-heroes3 - see doll.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later). SPDX-License-Identifier: GPL-2.0-or-later */
#include "doll.h"

#include "tip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int SIDE = 44, SHOWN = 5, LOCK = 145;
        constexpr int16_t AT[WORN][2] = { { 509, 30 },  { 568, 242 }, { 509, 80 },  { 383, 69 }, { 562, 184 }, { 509, 131 }, { 431, 69 }, { 610, 184 }, { 515, 295 }, { 383, 143 },
                                          { 399, 193 }, { 415, 244 }, { 431, 295 }, { 564, 30 }, { 610, 30 },  { 610, 76 },  { 610, 122 }, { 610, 310 }, { 381, 295 } };
        constexpr int PACK_X = 403, PACK_Y = 365, STEP = 46, ARROW_W = 22, ARROW_H = 46;
        constexpr int16_t ARROW[2][2] = { { 379, 364 }, { 632, 364 } };
        constexpr int FIRST_MACHINE = 13, BOOK_PLACE = 17; /* these are the hero's screen's own */

        struct State
        {
            Sprite *things, *arrow[2];
            int hero, from; /* what hangs at the pointer; from -1: nothing */
            bool told, asks;
            int about, whole; /* the place the question is about; whole 0: to be taken apart */
            char title[40], text[760];
        };
        State t H3_COLD;

        const Hero & heroOf( const Doll & d )
        {
            return world().list[d.hero];
        }
        bool artifact( const int place )
        {
            return place >= PACK_PLACE || ( place >= 0 && ( place < FIRST_MACHINE || place > BOOK_PLACE ) );
        }
        bool moves( const Doll & d, const int by )
        {
            return by < 0 ? d.first > 0 : d.first + SHOWN <= heroOf( d ).packed; /* one empty place at the end */
        }
        bool held( const Doll & d, const int place )
        {
            return t.from == place && t.hero == d.hero;
        }

        void tell( const Doll & d, const int place )
        {
            const Hero & h = heroOf( d );
            const uint16_t art = artAt( h, place );
            const int number = artNumber( art );
            worldArt( art, t.title, sizeof t.title, t.text, sizeof t.text - 100 );
            t.told = true;
            t.hero = d.hero;
            t.about = place;
            t.whole = artWhole( h, place );
            t.asks = t.whole || artSet( number );
            char name[40];
            const size_t n = strlen( t.text );
            if ( t.whole ) {
                worldArt( static_cast<uint16_t>( t.whole ), name, sizeof name );
                snprintf( t.text + n, sizeof t.text - n, "\n\nDo you want to assemble the %s?", name );
            }
            else if ( t.asks )
                snprintf( t.text + n, sizeof t.text - n, "\n\nDo you want to take it apart?" );
        }
    }

    bool dollLoad( const Archives & a )
    {
        t = {};
        t.from = -1;
        return ( t.things = spriteLoad( a.sprites, "artifact.def" ) ) && ( t.arrow[0] = spriteLoad( a.sprites, "hsbtns3.def" ) ) && ( t.arrow[1] = spriteLoad( a.sprites, "hsbtns5.def" ) );
    }

    void dollStop()
    {
        t = {};
        t.from = -1;
    }

    void dollDraw( const Band & b, const Doll & d )
    {
        const Hero & h = heroOf( d );
        for ( int i = 0; i < WORN; ++i ) {
            if ( !artifact( i ) || !h.worn[i] || held( d, i ) || ( h.worn[i] & ART_LOCK && held( d, h.worn[i] & 31 ) ) )
                continue;
            draw( b, *t.things, h.worn[i] & ART_LOCK ? LOCK : artNumber( h.worn[i] ), d.x + AT[i][0], d.y + AT[i][1] );
        }
        for ( int i = 0; i < SHOWN; ++i )
            if ( const int n = artNumber( artAt( h, PACK_PLACE + d.first + i ) ); n && !held( d, PACK_PLACE + d.first + i ) )
                draw( b, *t.things, n, d.x + PACK_X + STEP * i, d.y + PACK_Y );
        for ( int i = 0; i < 2; ++i )
            draw( b, *t.arrow[i], moves( d, i ? 1 : -1 ) ? 0 : std::min( 2, t.arrow[i]->frames - 1 ), d.x + ARROW[i][0], d.y + ARROW[i][1] );
        /* where the one in the hand may go */
        const int art = t.from < 0 ? 0 : artAt( world().list[t.hero], t.from );
        for ( int i = 0; i < WORN && art; ++i )
            if ( artifact( i ) && artPlaces( artNumber( static_cast<uint16_t>( art ) ) ) >> i & 1 && !( h.worn[i] & ART_LOCK ) )
                frameDraw( b, d.x + AT[i][0], d.y + AT[i][1], SIDE, SIDE, inkYellow );
    }

    int dollAt( const Doll & d, const int px, const int py )
    {
        const int x = px - d.x, y = py - d.y;
        for ( int i = 0; i < WORN; ++i )
            if ( artifact( i ) && x >= AT[i][0] && y >= AT[i][1] && x < AT[i][0] + SIDE && y < AT[i][1] + SIDE )
                return i;
        for ( int i = 0; i < 2; ++i )
            if ( x >= ARROW[i][0] && y >= ARROW[i][1] && x < ARROW[i][0] + ARROW_W && y < ARROW[i][1] + ARROW_H )
                return DOLL_LEFT + i;
        const int k = x < PACK_X ? -1 : ( x - PACK_X ) / STEP;
        return k >= 0 && k < SHOWN && y >= PACK_Y && y < PACK_Y + SIDE ? PACK_PLACE + d.first + k : -1;
    }

    void dollTouch( const Doll & d )
    {
        touch( d.x + 379, d.y + 28, 278, 384 );
    }

    void dollName( const Doll & d, const int at, char * to, const uint32_t size )
    {
        to[0] = 0;
        if ( !artifact( at ) || at >= DOLL_LEFT )
            return;
        const Hero & h = heroOf( d );
        const uint16_t art = at < WORN && h.worn[at] & ART_LOCK ? h.worn[h.worn[at] & 31] : artAt( h, at );
        if ( art )
            worldArt( art, to, size );
    }

    bool dollTip( const Doll & d, const int at, Tip & to )
    {
        char name[4];
        dollName( d, at, name, sizeof name );
        if ( !name[0] )
            return false;
        const Hero & h = heroOf( d );
        tipArt( to, at < WORN && h.worn[at] & ART_LOCK ? h.worn[h.worn[at] & 31] : artAt( h, at ) );
        return true;
    }

    bool dollClick( Doll * dolls, const int count, const int which, const int at )
    {
        Doll & d = dolls[which];
        for ( int i = 0; i < count; ++i )
            dollTouch( dolls[i] );
        if ( at == DOLL_LEFT || at == DOLL_RIGHT ) {
            const int by = at == DOLL_LEFT ? -1 : 1;
            d.first += moves( d, by ) ? by : 0;
            return true;
        }
        const Hero & h = heroOf( d );
        if ( t.from < 0 ) {
            /* the lock of a combined one stands for it */
            const int place = at < WORN && h.worn[at] & ART_LOCK ? h.worn[at] & 31 : at;
            if ( artAt( h, place ) ) {
                t.hero = d.hero;
                t.from = place;
            }
            return true;
        }
        const int hero = t.hero, from = t.from;
        t.from = -1;
        if ( hero == d.hero && ( from == at || ( at < WORN && h.worn[at] == ( ART_LOCK | from ) ) ) ) {
            tell( d, from );
            return true;
        }
        if ( !worldArtMove( hero, from, d.hero, at ) ) {
            t.from = from; /* it stays at the pointer */
            return false;
        }
        for ( int i = 0; i < count; ++i )
            dolls[i].first = std::max( 0, std::min<int>( dolls[i].first, heroOf( dolls[i] ).packed ) );
        if ( at < WORN && artWhole( heroOf( d ), at ) )
            tell( d, at );
        return true;
    }

    int dollHeld( Sprite *& things )
    {
        things = t.things;
        return t.from < 0 || !t.things ? 0 : artNumber( artAt( world().list[t.hero], t.from ) );
    }

    bool dollHolds( const int hero, const int place )
    {
        const Hero & h = world().list[hero];
        return t.from >= 0 && t.hero == hero && ( t.from == place || ( place < WORN && h.worn[place] & ART_LOCK && ( h.worn[place] & 31 ) == t.from ) );
    }

    int dollFrom()
    {
        return t.from;
    }

    void dollDrop()
    {
        t.from = -1;
    }

    bool dollSays( const char *& title, const char *& text, bool & asks )
    {
        const bool told = t.told;
        t.told = false;
        title = t.title;
        text = t.text;
        asks = t.asks;
        return told;
    }

    void dollAnswer( const bool yes )
    {
        if ( yes && t.asks && t.whole )
            worldArtJoin( t.hero, t.whole );
        else if ( yes && t.asks )
            worldArtSplit( t.hero, t.about );
        t.asks = false;
    }
}
