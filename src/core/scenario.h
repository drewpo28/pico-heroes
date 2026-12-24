/*
 * pico-heroes3 - the game's own screen where a scenario is chosen: the list on the left, what is known of
 * the chosen one on the right; the same with saved games, to load one or to save. Drawn by present(), as a town is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "save.h"
#include "tip.h"

namespace h3
{
    /* heads stay the caller's and in their place; chosen: a number among them; difficulty 0..4. The swap is open.
     * false: lastError. A screen of its own: screenDrop() before, scenarioClose() after */
    bool scenarioOpen( const Archives & a, const char * dir, const MapHead * heads, int count, int chosen, int difficulty );
    /* games: the caller's; chosen: -1, none. over: the adventure screen stays under it */
    bool savesOpen( const Archives & a, const char * dir, const SavedGame * games, int count, int chosen, bool over );
    /* the same to save the game now being played, over it; name: the first to be offered */
    bool saveOpen( const Archives & a, const char * dir, const SavedGame * games, int count, const SavedGame & now );
    void scenarioClose();
    void scenarioCount( int count );      /* the caller's list is another */
    void scenarioType( char c );          /* the name of a game to save: a letter, or 8: the last one goes */
    const char * scenarioName();
    void scenarioMouse( int x, int y, bool click, bool held, int wheel ); /* of 800x600 */
    void scenarioStep( uint32_t ms );
    void scenarioMove( int rows );     /* the choice goes up or down the list */
    void scenarioLetter( char c );     /* the next one that begins with it */
    void scenarioHarder( int by );
    int scenarioChosen();              /* its number among the heads; -1: the list is empty */
    int scenarioDifficulty();
    enum ScenarioDo
    {
        SCENARIO_STAY,
        SCENARIO_BEGIN,
        SCENARIO_BACK,
        SCENARIO_DELETE /* a key of the app's */
    };
    ScenarioDo scenarioNext(); /* once */
    bool scenarioTip( int x, int y, Tip & to, const Archives & a ); /* the right button's; false: nothing */
}
