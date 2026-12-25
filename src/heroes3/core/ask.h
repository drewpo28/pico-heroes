/*
 * pico-heroes3 - the game's own window of a place on the map: what it says, pictures to choose
 * from, the tick and the refusal; over the map, in its palette. 800x600 coordinates.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool askOpen( const Archives & a, const Ask & q ); /* false: lastError */
    void askClose();
    void askMouse( int x, int y, bool click, bool held, int wheel = 0 );
    void askKey( char k ); /* u d: a long text */       /* l r: the picture to the left, to the right; \r the tick, 27 the refusal */
    bool askDone( int & option ); /* what worldAnswer() takes */
    bool askTip( int x, int y, Tip & to, const Archives & a ); /* the right button's; false: nothing */
}
