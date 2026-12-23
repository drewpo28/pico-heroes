/*
 * pico-heroes3 - the right side of the adventure screen: the buttons, the hero, the towns, the box below.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    enum PanelItem
    {
        PANEL_KINGDOM,
        PANEL_LEVEL,
        PANEL_QUESTS,
        PANEL_SLEEP,
        PANEL_MOVE,
        PANEL_SPELLS,
        PANEL_SCENARIO,
        PANEL_SYSTEM,
        PANEL_NEXT,
        PANEL_END,
        PANEL_HERO_UP,
        PANEL_HERO_DOWN,
        PANEL_TOWN_UP,
        PANEL_TOWN_DOWN,
        PANEL_BUTTONS,
        PANEL_BOX = PANEL_BUTTONS, /* the picture below */
        PANEL_HERO = 16, /* + its number in world().list */
        PANEL_TOWN = 32 /* + its number in the world */
    };

    /* the scene's: they go along with the adventure screen */
    bool panelLoad( const Archives & a );
    void panelRemap();
    void panelDrop();
    void panelStep( int level ); /* touches what changed */
    void panelDraw( const Band & b );

    int panelAt( int x, int y ); /* a PanelItem; -1: nothing */
    bool panelWorks( int item ); /* false: a grey button */
    void panelPress( int item ); /* a button is held down; -1: none */
    void panelHint( int item, char * to, uint32_t size );
    void panelChoose( int town ); /* what the box tells of; -1: the chosen hero */
    int panelChosen();
    void panelScroll( int by, bool heroes ); /* the list of towns, or the other one */

    /* a hero's portrait, by the hero's id: a name of a picture */
    void portraitName( int id, char * to, uint32_t size, bool large );
}
