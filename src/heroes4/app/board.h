/*
 * pico-heroes - the board's own settings in Heroes IV: the lines of the start page and of Heroes III (h2shared.h), in the game's window.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "../core/h4.h"

struct BoardIs
{
    int figures, icon, brightness, mouse, hdmi;
};
extern BoardIs boardIs;

void boardLoad(); /* after the card is there: the settings and the time */
/* over the whole screen till it is closed; settles: what is painted is to be seen. False: h4::lastError */
bool boardShow( h4::Pack & pack, uint16_t * canvas, bool russian, void ( *darkens )(), void ( *settles )() );
