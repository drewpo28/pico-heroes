/*
 * pico-heroes3 - places on the map with a window of their own: a trading post, the black market, the freelancers' guild, an
 * altar of sacrifice, a university, a fort on a hill, a dwelling, a tavern, a shipyard. Over the map, in its palette. 800x600 coordinates.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool stallOpen( const Archives & a, const Stall & s ); /* false: lastError, and the map is back */
    void stallClose(); /* what lies on an altar is the hero's again */
    void stallMouse( int x, int y, bool click, bool held, int wheel );
    void stallKey( char k ); /* \r and 27; l r: the slider */
    bool stallDone();
    bool stallSays( const char *& title, const char *& text ); /* once */
    bool stallThieves(); /* a tavern's button: the thieves' guild is wanted; once */
    bool stallTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
