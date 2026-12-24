/*
 * pico-heroes3 - the guild of magic of a town: the spells it teaches. Shown over the town, with a palette of its own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool guildOpen( const Archives & a, int town ); /* false: lastError, and the town is back */
    void guildClose();
    void guildMouse( int x, int y, bool click, bool held ); /* 800x600 */
    bool guildDone(); /* Okay was pressed */
    bool guildSays( const char *& title, const char *& text ); /* something to tell, once */
    bool guildTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
