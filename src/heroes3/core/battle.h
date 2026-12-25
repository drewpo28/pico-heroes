/*
 * pico-heroes - the battlefield: the rules are fight.h's, here they are seen and played. Shown over the map, with a palette
 * of its own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool battleOpen( const Archives & a, const Battle & what ); /* false: lastError, and the map is back */
    void battleClose();
    bool battleQuick(); /* by prefs.quick it was fought already: only its result is to be read, over the map */
    void battleStep( uint32_t ms );
    void battleMouse( int x, int y, bool click, bool held ); /* 800x600 */
    void battleKey( char k ); /* w wait, d defend, a the computer plays for him, r retreat, s surrender, c the book, 27 no spell, \r the result is read;
                                before the battle n the next stack, \r begins */
    constexpr int SPELL_POINTER = 100;
    int battlePointer( int & x, int & y ); /* the frame of crcombat.def, from SPELL_POINTER on of crspell.def, and its point */
    bool battleBook();         /* once: he wants the book; bookOpen() with battleFight() */
    void battleCast( int id ); /* a spell was chosen in it */
    int battleLearnt( const uint8_t *& spells ); /* of the enemy's, by the eagle eye */
    int battleMana( bool theirs = false ); /* what is left of it */
    int battleSide(); /* whose the result is: for worldSide() */
    int battleMachines();      /* those of the hero that still stand: machineBit() */
    bool battleAsks( const char *& text ); /* once: shall he retreat, or surrender? */
    void battleAnswer( bool yes );
    bool battleSays( const char *& text ); /* something to tell, once */
    bool battleAfter( Ask & to ); /* after battleClose(): what the winner gets besides, one after another */
    bool battleAbout( Tip & to ); /* a stack was clicked at, once: the window about it, with its button */
    /* it is over and was looked at: what came out of it */
    bool battleDone( Outcome & how, Outcome & theirHow, Force * mine, Force * theirs, int & experience );
    const Fight & battleFight();
    const Hero * battleHeroOf( int side ); /* nullptr: none */
    const Hero * battleHero(); /* the person's; nullptr: a town fights without one, or there is no battle */
    int battleSeen( int who ); /* the hex a stack is shown on now; the rules have it at the end of what is told already */
    bool battleWaits(); /* for the player's order */
    bool battleCheat(); /* he wins it at once; false: not now */
    bool battleTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
