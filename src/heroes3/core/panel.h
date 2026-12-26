/*
 * pico-heroes - the right side of the adventure screen: the buttons, the hero, the towns, the box below.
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
    void panelStep( int level, uint32_t clock ); /* touches what changed */
    void panelDraw( const Band & b );

    int panelAt( int x, int y ); /* a PanelItem; -1: nothing */
    bool panelWorks( int item ); /* false: a grey button */
    void panelPress( int item ); /* a button is held down; -1: none */
    void panelHint( int item, char * to, uint32_t size );
    void panelChoose( int town ); /* what the box tells of; -1: the chosen hero */
    int panelChosen();
    struct Ask;
    bool panelNews( const Archives & a, const Ask & q ); /* it is told in the box for some seconds, after what is told there already; false: no room for it */
    bool panelNewsEnd();                                 /* he has read it; false: there was none */
    void panelScroll( int by, bool heroes ); /* the list of towns, or the other one */

    /* what a town looks like in itpt.def, itmtls.def and itmcls.def; an army in cprsmall.def as the box below has it,
     * the box's corner at x, y; exact: else only about how many they are */
    int townFrame( const Town & t );
    int hallLevel( const Town & t );
    int fortLevel( const Town & t );
    void armyDraw( const Band & b, Sprite * s, int x, int y, const Force * army, bool exact );

    /* a hero's portrait, by the hero's id: a name of a picture */
    void portraitName( int id, char * to, uint32_t size, bool large );

    struct Tip;
    bool panelTip( const Archives & a, int item, Tip & to ); /* the right button's; false: nothing */
}
