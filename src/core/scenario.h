/*
 * pico-heroes3 - the game's own screen where a scenario is chosen: the list on the left, what is known of
 * the chosen one on the right; the same with saved games, to load one or to save. Drawn by present(), as a town is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "maker.h"
#include "save.h"
#include "tip.h"

namespace h3
{
    /* heads stay the caller's and in their place; chosen: a number among them; difficulty 0..4. The swap is open.
     * false: lastError. A screen of its own: screenDrop() before, scenarioClose() after */
    /* persons: their names are in it, and a map's settings come into it as soon as they are looked at or it begins; several: the
     * names are asked for first, and only maps for as many are in the list. random: a map may be made too, as this says; the choice
     * is written there, its seed says which one it is to be */
    bool scenarioOpen( const Archives & a, const char * dir, const MapHead * heads, int count, int chosen, int difficulty, Setup * persons = nullptr, bool several = false,
                       Wish * random = nullptr );
    /* games: the caller's; chosen: -1, none. over: the adventure screen stays under it */
    bool savesOpen( const Archives & a, const char * dir, const SavedGame * games, int count, int chosen, bool over );
    /* the same to save the game now being played, over it; name: the first to be offered */
    bool saveOpen( const Archives & a, const char * dir, const SavedGame * games, int count, const SavedGame & now );
    /* what is being played, over it, only to be read: map: its file, for the players; with: how it was begun */
    bool scenarioInfo( const Archives & a, const char * dir, const char * map, const SavedGame & now, const Setup & with );
    void scenarioClose();
    void scenarioCount( int count );      /* the caller's list is another */
    void scenarioType( char c );          /* the name of a game to save: a letter, or 8: the last one goes */
    const char * scenarioName();
    bool scenarioNames();                 /* the names of the persons are typed now: scenarioType(), scenarioMove(); scenarioAccept() */
    void scenarioAccept();
    bool scenarioMade( Wish & to );       /* the chosen one is a random map that is still to be made: so, nothing of it is left to chance */
    void scenarioSeat();                  /* the settings of the chosen map are in persons */
    void scenarioMouse( int x, int y, bool click, bool held, int wheel ); /* of 800x600 */
    void scenarioStep( uint32_t ms );
    void scenarioMove( int rows );     /* the choice goes up or down the list */
    void scenarioLetter( char c );     /* the next one that begins with it */
    void scenarioHarder( int by );
    bool scenarioReady();              /* something is chosen */
    int scenarioChosen();              /* its number among the heads; -1: the list is empty, or it is a random map to be made */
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
