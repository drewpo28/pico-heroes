/*
 * pico-heroes3 - what the thieves know of the players: who has the most of what. A screen of its own over the map or a town,
 * with its own palette. 800x600 coordinates. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    constexpr int DEN_KNOWS = 20; /* a den on the map tells of everything */
    bool thievesOpen( const Archives & a, int taverns ); /* the more of them, the more is known; false: lastError, and what was there is back */
    void thievesClose();
    void thievesMouse( int x, int y, bool click, bool held );
    void thievesEnd();
    bool thievesDone();
    bool thievesTip( int x, int y, Tip & to );
}
