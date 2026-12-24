/*
 * pico-heroes3 - the overview of the kingdom: his heroes with their artifacts, his towns with those who stand in them, what
 * else he owns, the income. A screen of its own over the map, with its own palette. 800x600 coordinates.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool kingdomOpen( const Archives & a ); /* as it was left the last time; false: lastError, and the map is back */
    void kingdomClose();
    void kingdomForget(); /* another game: from the beginning */
    void kingdomMouse( int x, int y, bool click, bool held, int wheel );
    void kingdomMove( int by ); /* rows */
    void kingdomTab( int towns ); /* -1: the other one */
    void kingdomEnd();
    enum KingdomTo : uint8_t
    {
        KINGDOM_MAP,
        KINGDOM_HERO, /* his screen is wanted, */
        KINGDOM_TOWN  /* or a town: their number in the world */
    };
    bool kingdomDone( KingdomTo & to, int & number );
    bool kingdomSays( const char *& title, const char *& text ); /* once */
    bool kingdomTip( int x, int y, Tip & to );
}
