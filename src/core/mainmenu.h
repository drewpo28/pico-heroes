/*
 * pico-heroes3 - HoMM3's own main menu: its picture and its five buttons, 800x600 made 640x480; and the second one
 * that New Game and Load Game lead to, with five of its own under its title.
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
    enum MenuPage
    {
        PAGE_MAIN,
        PAGE_NEW,
        PAGE_LOAD,
        PAGE_SETS, /* of campaigns */
        MENU_PAGES
    };
    enum MenuKind /* the buttons of the other two pages, as many */
    {
        KIND_SINGLE,
        KIND_MULTI,
        KIND_CAMPAIGN,
        KIND_TUTORIAL,
        KIND_BACK
    };

    enum MenuSet /* the buttons of the last one */
    {
        SET_THIRD, /* The Shadow of Death's */
        SET_FIRST,
        SET_SECOND,
        SET_OTHERS,
        SET_BACK
    };

    /* after skinLoad(); makes the palette. Till menuDrop() 2.3 MB of PSRAM, 3.8 while loading. false: lastError */
    bool menuLoad( const Lod & sprites, const Lod & pictures );
    void menuDrop();
    void menuShow( MenuPage page ); /* menuLoad() begins with the first; the next menuDraw() draws all */
    MenuPage menuPage();
    int menuHelp( int item ); /* the row of help.txt about a button seen; below 0: the line of genrltxt.txt, negative */
    void menuDraw( uint8_t * out, int chosen, bool pressed ); /* 640x480; draws what changed since; chosen -1: none */
    void menuTouch();                                         /* all of it is to be drawn */
    bool menuUnder( uint8_t * to, int x, int w ); /* the picture without the buttons, in the palette's colours: from x, w wide, all the 480 rows */
    int menuAt( int x, int y );                               /* a button under a point of 640x480; -1: none */
}
