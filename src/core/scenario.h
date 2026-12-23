/*
 * pico-heroes3 - the game's own screen where a scenario is chosen: the list on the left, what is known of
 * the chosen one on the right. Drawn by present(), as a town is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    /* heads stay the caller's and in their place; chosen: a number among them; difficulty 0..4. The swap is open.
     * false: lastError. A screen of its own: screenDrop() before, scenarioClose() after */
    bool scenarioOpen( const Archives & a, const char * dir, const MapHead * heads, int count, int chosen, int difficulty );
    void scenarioClose();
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
        SCENARIO_BACK
    };
    ScenarioDo scenarioNext(); /* once */
}
