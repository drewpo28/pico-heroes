/*
 * pico-heroes3 - see split.h. Places of things in the window follow VCMI's (GPL-2.0-or-later) and the picture.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "split.h"

#include "cues.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int BAR_X = 21, BAR_Y = 194, BAR_W = 257, KNOB = 16, BUTTON_Y = 263, BUTTON_W = 64, BUTTON_H = 32;
        constexpr int BUTTON_X[2] = { 20, 214 }, CARD_X[2] = { 20, 177 }, CARD_Y = 54;
        enum Bit : int8_t
        {
            NO_PART = -1,
            TICK,
            REFUSE,
            LEFT,
            RIGHT,
            THUMB
        };
        struct State
        {
            bool wanted, open, done, inside;
            const Force *from, *to;
            int all, there, low, high; /* how many go to the right */
            Bit armed;
            int mark, x, y, w, h;
            uint32_t cache;
            Under before;
            Image back, card;
            Sprite *creature, *slide, *button[2];
            char title[64];
        };
        State t H3_COLD;
        Troop troop H3_COLD;

        int thumbX()
        {
            const int way = BAR_W - 3 * KNOB;
            return t.x + BAR_X + KNOB + ( t.high > t.low ? way * ( t.there - t.low ) / ( t.high - t.low ) : 0 );
        }
        void set( const int there )
        {
            const int n = std::max( t.low, std::min( there, t.high ) );
            if ( n == t.there )
                return;
            t.there = n;
            touch( t.x + BAR_X, t.y + BAR_Y, BAR_W, 64 );
        }
        void look( const int i )
        {
            if ( i == TICK || i == REFUSE )
                touch( t.x + BUTTON_X[i], t.y + BUTTON_Y, BUTTON_W, BUTTON_H );
            else if ( i >= LEFT )
                touch( t.x + BAR_X, t.y + BAR_Y, BAR_W, KNOB );
        }
        Bit thingAt( const int px, const int py )
        {
            const int x = px - t.x, y = py - t.y;
            for ( const Bit i : { TICK, REFUSE } )
                if ( x >= BUTTON_X[i] && x < BUTTON_X[i] + BUTTON_W && y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H )
                    return i;
            if ( y < BAR_Y || y >= BAR_Y + KNOB || x < BAR_X || x >= BAR_X + BAR_W )
                return NO_PART;
            return x < BAR_X + KNOB ? LEFT : x >= BAR_X + BAR_W - KNOB ? RIGHT : THUMB;
        }

        void drawSplit( const Band & b )
        {
            sceneUnder( b, t.before.draw );
            textCover( t.x, t.y, t.w, t.h );
            t.back.draw( b, t.x, t.y );
            textMiddle( b, t.x + 150, t.y + 24, t.title, inkYellow, textWidth( t.title, BIG ) < t.w - 40 ? BIG : MEDIUM );
            char s[12];
            for ( int k = 0; k < 2; ++k ) {
                cardDraw( b, t.card, t.creature, t.x + CARD_X[k], t.y + CARD_Y );
                snprintf( s, sizeof s, "%d", k ? t.there : t.all - t.there );
                textMiddle( b, t.x + ( k ? 226 : 70 ), t.y + 226, s, PAL_WHITE, BIG );
                draw( b, *t.button[k], t.armed == k && t.inside, t.x + BUTTON_X[k], t.y + BUTTON_Y );
            }
            draw( b, *t.slide, t.armed == LEFT, t.x + BAR_X, t.y + BAR_Y );
            draw( b, *t.slide, 2 + ( t.armed == RIGHT ), t.x + BAR_X + BAR_W - KNOB, t.y + BAR_Y );
            draw( b, *t.slide, 4, thumbX(), t.y + BAR_Y );
        }

        void press( const Bit i )
        {
            if ( i == TICK )
                worldDivide( *t.from, *t.to, t.there );
            t.done = true;
        }
    }

    void splitAsk( const Force & from, const Force & to, const int least, const int leastThere )
    {
        t = {};
        t.from = &from;
        t.to = &to;
        t.there = to.who == from.who ? to.many : 0;
        t.all = from.many + t.there;
        t.low = std::max( leastThere, t.all - 65535 );
        t.high = std::min( t.all - least, 65535 );
        t.wanted = true;
    }

    bool splitCells( const Force * const first, const bool hero, const Force * const second, const bool heroThere, const int from, const int to )
    {
        const auto army = [&]( const int c ) { return c < ARMY ? first : second; };
        const auto last = [&]( const int c ) { /* there is nobody else in this army */
            int n = 0;
            for ( int i = 0; i < ARMY; ++i )
                n += i != c % ARMY && army( c )[i].who != NOBODY;
            return ( c < ARMY ? hero : heroThere ) && !n;
        };
        if ( !army( from ) || !army( to ) )
            return false;
        const Force &a = army( from )[from % ARMY], &b = army( to )[to % ARMY];
        if ( from == to || a.who == NOBODY || ( b.who != NOBODY && b.who != a.who ) || a.many + ( b.who == NOBODY ? 0 : b.many ) < 2 )
            return false;
        const bool across = from / ARMY != to / ARMY;
        splitAsk( a, b, across && last( from ), across && last( to ) && b.who != NOBODY );
        return true;
    }

    bool splitWanted()
    {
        const bool was = t.wanted;
        t.wanted = false;
        return was;
    }

    void troopAsk( const Force & f, const int hero, const int town )
    {
        troop = { &f, hero, town };
    }
    bool troopWanted( Troop & to, Tip & tip )
    {
        if ( !troop.force )
            return false;
        to = troop;
        troop = {};
        const Force & f = *to.force;
        if ( f.who == NOBODY )
            return false;
        const Hero * const h = to.hero < 0 ? nullptr : &world().list[to.hero];
        tipBeast( tip, f.who, f.many, h, h ? h->army : to.town < 0 ? nullptr : worldGuard( worldTown( to.town ) ) );
        int others = 0, sum[RESOURCES];
        for ( int i = 0; i < ARMY && h; ++i )
            others += &h->army[i] != &f && h->army[i].who != NOBODY;
        tip.stays = true;
        tip.dismiss = !h || others ? 1 : 2;
        if ( worldBetterHere( f, to.hero, to.town, sum ) != NOBODY ) {
            tip.better = 1;
            for ( int r = 0; r < RESOURCES; ++r )
                if ( world().have[r] < sum[r] )
                    tip.better = 2;
        }
        return true;
    }
    void troopQuestion( const Troop & of, const bool better, char * const to, const uint32_t size )
    {
        const Force & f = *of.force;
        const char * const name = f.many == 1 ? worldCreature( f.who ).name : worldCreature( f.who ).plural;
        if ( !better ) {
            snprintf( to, size, "Are you sure you want to dismiss %u %s?", f.many, name );
            return;
        }
        int sum[RESOURCES];
        const int next = worldBetterHere( f, of.hero, of.town, sum );
        uint32_t n = static_cast<uint32_t>( snprintf( to, size, "%u %s become %s for", f.many, name, next == NOBODY ? "" : worldCreature( next ).plural ) );
        char what[24];
        bool any = false;
        for ( int r = RESOURCES; r-- && n < size; )
            if ( sum[r] ) {
                worldResource( r, what, sizeof what );
                n += static_cast<uint32_t>( snprintf( to + n, size - n, "%s %d %s", any ? "," : "", sum[r], what ) );
                any = true;
            }
        if ( n < size )
            snprintf( to + n, size - n, "%s. Do you wish them to be upgraded?", any ? "" : " nothing" );
    }
    void troopDo( const Troop & of, const bool better )
    {
        if ( better )
            worldImproveHere( *of.force, of.hero, of.town );
        else
            worldDismissForce( *of.force );
        touchAll();
    }

    bool splitOpen( const Archives & a )
    {
        const int who = t.from->who;
        t.cache = cacheLend( 900 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        t.armed = NO_PART;
        lastError = nullptr;
        snprintf( t.title, sizeof t.title, "Split %s", worldCreature( who ).plural );
        char name[24];
        bool ok = t.back.load( a.pictures, "gpucrdiv.pcx" );
        snprintf( name, sizeof name, "%s.pcx", creatureGround( who ) );
        ok = ok && t.card.load( a.pictures, name );
        snprintf( name, sizeof name, "%s.def", CREATURE_DEF[who] );
        ok = ok && ( t.creature = spriteLoad( a.sprites, name ) ) && ( t.slide = spriteLoad( a.sprites, "igpcrdiv.def" ) )
             && ( t.button[0] = spriteLoad( a.sprites, "iok6432.def" ) ) && ( t.button[1] = spriteLoad( a.sprites, "icn6432.def" ) ) && swapSync();
        if ( !ok ) {
            const char * const why = lastError;
            splitClose();
            lastError = why ? why : "a picture of the window is missing";
            return false;
        }
        t.back.remap();
        t.card.remap();
        cacheGive( t.cache );
        t.w = t.back.w;
        t.h = t.back.h;
        t.x = ( GAME_W - t.w ) / 2;
        t.y = ( GAME_H - t.h ) / 2;
        t.before = sceneOver( drawSplit, t.x, t.y, t.w, t.h );
        return true;
    }

    void splitClose()
    {
        if ( !t.open )
            return;
        t.open = false;
        if ( t.before.there )
            sceneBack( t.before );
        t.back.drop();
        t.card.drop();
        spritesRelease( t.mark );
        cacheGive( t.cache );
        touchAll(); /* the figures around it, too */
    }

    void splitMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        const Bit under = thingAt( x, y );
        if ( wheel )
            set( t.there - wheel );
        if ( click ) {
            look( t.armed );
            t.armed = under;
            if ( under != NO_PART )
                buttonSound();
            t.inside = true;
            look( t.armed );
            if ( under == LEFT || under == RIGHT )
                set( t.there + ( under == LEFT ? -1 : 1 ) );
        }
        if ( t.armed == NO_PART )
            return;
        if ( t.armed == THUMB && ( click || held ) ) {
            const int way = BAR_W - 3 * KNOB, at = std::max( 0, std::min( x - t.x - BAR_X - KNOB - KNOB / 2, way ) );
            set( t.low + ( at * ( t.high - t.low ) + way / 2 ) / way );
        }
        const bool in = under == t.armed;
        if ( in != t.inside || !held )
            look( t.armed );
        t.inside = in;
        if ( !held && !click ) {
            const Bit was = t.armed;
            t.armed = NO_PART;
            if ( in && ( was == TICK || was == REFUSE ) )
                press( was );
        }
    }

    void splitKey( const char k )
    {
        if ( k == '\r' || k == 27 )
            press( k == 27 ? REFUSE : TICK );
        else if ( k == 'l' || k == 'r' )
            set( t.there + ( k == 'l' ? -1 : 1 ) );
        else if ( k == '\b' )
            set( t.there / 10 );
        else if ( k >= '0' && k <= '9' )
            set( std::min( t.there * 10 + k - '0', 1000000 ) );
    }

    bool splitDone()
    {
        return t.done;
    }
}
