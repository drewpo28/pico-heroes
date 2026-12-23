/*
 * pico-heroes2 - the board's own settings (board.cpp) in the game's style: the BOARD sign in the
 * main menu and an item in Game Settings open the same window. Kept in fheroes2.cfg.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <string>

#include "math_base.h"

/* the window; true: something to be saved */
bool h2boardDialog();
void h2boardDrawOption( const fheroes2::Rect & roi, int32_t textWidth ); /* the item in Game Settings */

void h2boardAfterStart(); /* the main menu is on the screen: the bar made, new clocks to be confirmed? */
void h2boardDrawSign(); /* in the main menu's picture */
bool h2boardSign();     /* in the main menu's loop; true: the window was open, the menu is to be drawn anew */

/* fheroes2.cfg */
extern const char * const h2boardKeys[4];
void h2boardSet( const std::string & key, int value );
std::string h2boardOptions(); /* the lines for the file */
