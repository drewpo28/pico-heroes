/*
 * pico-heroes3 - inside a town: its picture, the hall where one builds, the fort, hiring. It is shown over
 * the adventure map, which stays in the memory; the palette and the cache are the town's meanwhile.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    /* false: lastError, and the map is back */
    bool townOpen( const Archives & a, int town );
    void townClose();
    void townStep( uint32_t ms );
    /* 800x600; click: the button went down now, held: it is down. */
    void townMouse( int x, int y, bool click, bool held, int wheel );
    void townBack();  /* Esc: out of the window, out of the hall, out of the town */
    void townEnter(); /* Enter: the window's Okay */
    void townTavern(); /* into the tavern, if there is one */
    void townMarket();
    void townSmith();
    void townHarbour();
    void townGuild();
    int townNext();   /* -1: stay, -2: out to the map, -3: into the guild of magic, -4: the castle gate, -5: to the thieves,
                         TOWN_HERO and less: hero TOWN_HERO - it is wanted, else another town is chosen; once */
    constexpr int TOWN_HERO = -6;
    void townAnew();  /* a window over it was closed where the heroes here could change or go */
    bool townSays( Ask & to ); /* something to tell, once */
    const Image & townBar();
    bool townTip( int x, int y, Tip & to ); /* the right button's; false: nothing */
}
