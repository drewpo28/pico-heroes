/*
 * pico-heroes3 - the game's own window in which a stack is divided into two cells: over the hero's screen, a town, the
 * heroes' meeting, in their palette. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    /* a screen asks for it: these are of an army of the world; the least that is to stay in each */
    void splitAsk( const Force & from, const Force & to, int least, int leastThere );
    /* the same of two armies, cells 0..6 and 7..13 of them; hero: it is a hero's, who is never without one. false: it cannot be divided there */
    bool splitCells( const Force * first, bool hero, const Force * second, bool heroThere, int from, int to );
    bool splitWanted(); /* once */

    /* a chosen stack is clicked again: a window about it, with buttons to dismiss it and to make it better */
    struct Troop
    {
        const Force * force;
        int hero, town; /* as worldBetterHere() has it */
    };
    void troopAsk( const Force & f, int hero, int town );
    bool troopWanted( Troop & to, Tip & tip ); /* once */
    void troopQuestion( const Troop & of, bool better, Ask & to ); /* before it is done; without a refusal: it cannot be paid */
    void troopDo( const Troop & of, bool better );

    bool splitOpen( const Archives & a ); /* false: lastError, and nothing changed */
    void splitClose();
    void splitMouse( int x, int y, bool click, bool held, int wheel = 0 );
    void splitKey( char k ); /* l r: one goes there; 0..9, \b: how many go to the right; \r the tick, 27 the refusal */
    bool splitDone(); /* the stacks are as he wants them: the window is to be closed */
}
