/*
 * pico-heroes3 - two of HoMM3's pictures without anything to choose: the one seen while a map is loaded, with its bar, and the
 * credits that go up over the main menu. 640x480.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    /* draws it into out and makes the palette; 3.5 MB of PSRAM while it works, 0.4 MB when it is in the swap file already, a few KB till loadingDrop(). false: lastError */
    bool loadingShow( const Lod & sprites, const Lod & pictures, uint8_t * out );
    void loadingStep( int part, int of ); /* so much is done; nothing if it is not shown */
    bool loadingOn();
    void loadingDrop();

    /* over the main menu, whose picture and palette it has: ours: a text before the game's own, {yellow} */
    bool creditsOpen( const Lod & pictures, const char * ours );
    bool creditsDraw( uint8_t * out, uint32_t ms ); /* ms: since the beginning; false: that was all of it */
    void creditsClose();                            /* the menu is to be drawn anew */
}
