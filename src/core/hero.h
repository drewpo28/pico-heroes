/*
 * pico-heroes3 - the hero's own screen, and the window of a new level. Both are shown over the adventure map, in its palette.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool heroOpen( const Archives & a, int hero ); /* its number in world().list. false: lastError, and the map is back */
    void heroClose();
    void heroMouse( int x, int y, bool click, bool held ); /* 800x600 */
    void heroNext( int by ); /* another one of those on the map */
    int heroShown();
    bool heroDone();
    bool heroDismissed(); /* once: the button was pressed; the player is to be asked */
    bool heroSays( const char *& title, const char *& text ); /* something to tell, once */

    int heroLuck( const Hero & h ); /* -3..3: of his army, before a battle */
    int heroMorale( const Hero & h );

    bool levelOpen( const Archives & a, const Rise & r );
    void levelClose();
    void levelMouse( int x, int y, bool click, bool held );
    void levelKey( char k ); /* l r: the left or the right one, \r Okay */
    bool levelDone( int & choice );
    /* the right button: what it shows of what is there; false: nothing */
    bool heroTip( int x, int y, Tip & to );
    bool levelTip( int x, int y, Tip & to );
}
