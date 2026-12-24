/*
 * pico-heroes3 - the chosen hero's book of spells, a window over the map in the map's palette. The spells
 * can be read about; those for a battle are cast in one.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    /* fight: over a battle, to choose a spell for it. false: lastError, and what was there is back */
    bool bookOpen( const Archives & a, const Fight * fight = nullptr );
    int bookChosen(); /* the spell, -1 */
    void bookClose();
    void bookMouse( int x, int y, bool click, int wheel ); /* 800x600 */
    void bookTurn( int pages );
    void bookSchool( int by );  /* the next bookmark, or the one before */
    void bookBattle( bool yes ); /* the spells for battles, or for the map */
    bool bookDone();
    bool bookSays( const char *& title, const char *& text ); /* something to tell, once */
    bool bookTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
