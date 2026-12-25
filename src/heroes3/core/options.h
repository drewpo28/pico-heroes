/*
 * pico-heroes3 - the game's menu over the map: its system options. What is chosen there is in prefs.h at once.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    enum Option
    {
        OPTION_LOAD,
        OPTION_SAVE,
        OPTION_RESTART,
        OPTION_MENU,
        OPTION_QUIT,
        OPTION_BACK,
        OPTION_BOARD, /* the board's own settings */
        OPTIONS
    };
    bool optionsOpen( const Archives & a, const char * under ); /* under: a line of text, the day; false: lastError */
    void optionsClose();
    void optionsMouse( int x, int y, bool click, bool held );
    void optionsKey( int byX, int byY, bool enter ); /* the lit one goes, or is pressed */
    int optionsDone(); /* an Option, once; -1 */
    /* the smaller menu of what else there is to do on the map */
    enum More
    {
        MORE_WORLD,
        MORE_PUZZLE,
        MORE_DIG,
        MORE_SCENARIO,
        MORE_REPLAY, /* of the others' turn */
        MORE_BACK,
        MORES
    };
    bool moreOpen( const Archives & a, bool digs, bool replays ); /* digs: a hero is there to do it; replays: there is something to show; false: lastError */
    void moreClose();
    void moreMouse( int x, int y, bool click, bool held );
    void moreEnd(); /* back */
    int moreDone();  /* a More, once; -1 */
    bool moreTip( int x, int y, Tip & to, const Archives & a );

    bool optionsTip( int x, int y, Tip & to, const Archives & a ); /* the right button's; false: nothing */
}
