/*
 * pico-heroes3 - HoMM3's own main menu: its picture and its five buttons, 800x600 made 640x480.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    enum MenuItem
    {
        MENU_NEW,
        MENU_LOAD,
        MENU_SCORES,
        MENU_CREDITS,
        MENU_QUIT,
        MENU_ITEMS
    };

    /* after skinLoad(); makes the palette. Till menuDrop() 1.3 MB of PSRAM, 2.8 while loading. false: lastError */
    bool menuLoad( const Lod & sprites, const Lod & pictures );
    void menuDrop();
    void menuDraw( uint8_t * out, int chosen, bool pressed ); /* 640x480; draws what changed since; chosen -1: none */
    void menuTouch();                                         /* all of it is to be drawn */
    int menuAt( int x, int y );                               /* a button under a point of 640x480; -1: none */
}
