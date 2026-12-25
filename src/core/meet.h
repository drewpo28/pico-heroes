/*
 * pico-heroes3 - two heroes of the player meet: what they have, and stacks from one to the other. Shown over
 * the adventure map, as a town is, or over a town.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool meetOpen( const Archives & a, int left, int right ); /* numbers in world().list. false: lastError, and the map is back */
    void meetClose();
    void meetMouse( int x, int y, bool click, bool held ); /* 800x600 */
    bool meetDone(); /* Okay was pressed */
    bool meetTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
