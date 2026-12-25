/*
 * pico-heroes3 - what the right button shows for as long as it is held: a text, a hero, a town or a creature, in the
 * game's own windows for it, over whatever is on the screen and in its palette. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "fight.h"
#include "scene.h"

namespace h3
{
    struct Tip
    {
        enum Kind : uint8_t
        {
            TEXT,
            HERO,
            TOWN,
            BEAST
        } kind = TEXT;
        char title[80] = "", text[1100] = ""; /* of a creature: what it can do is found by itself, text goes to the lowest line */
        const Hero * hero = nullptr;
        const Town * town = nullptr;
        const Force * army = nullptr; /* the town's */
        bool close = true;            /* all of it is known; false: only about how many they are */
        /* a creature: its own numbers are in the game's table; these are with all that helps it now */
        uint16_t who = 0;
        int many = 0, attack = 0, defense = 0, low = 0, high = 0, shots = 0, health = 0, left = 0, speed = 0; /* many 0: it is no stack; left: of the first one, 0: not in a battle */
        int morale = 0, luck = 0;
        struct
        {
            uint8_t id, turns; /* turns 255: till the end of the battle */
        } spell[3] = {};
        int spells = 0;
        bool stays = false; /* no tip but a window with buttons: Okay, and these two; 0: not there, 1: it works, 2: not now */
        uint8_t dismiss = 0, better = 0;
    };

    void tipText( Tip & t, const char * title, const char * text );
    void tipRead( Tip & t, char * s );                         /* the game's way: {title}, then the text */
    bool tipHelp( Tip & t, const Archives & a, int line );     /* of its help.txt, from 0; false: it says nothing */
    void tipBeast( Tip & t, int who, int many, const Hero * h, const Force * army ); /* many 0: such a creature; h: who leads it, nullptr */
    void tipHero( Tip & t, const Hero & h, bool close = true );
    void tipTown( Tip & t, int town, bool close = true ); /* its number in the world */
    void tipSpell( Tip & t, const Archives & a, int spell );
    void tipAble( Tip & t, int what, int level );
    void tipArt( Tip & t, uint16_t art );

    void cardDraw( const Band & b, const Image & card, Sprite * creature, int x, int y ); /* a creature before its town's country, 100x130 */

    bool tipBar( Tip & t, const Archives & a, int x, int y, int first, int step, int date ); /* the lowest line of a screen, as resourcesDraw() has it */
    bool mapTip( Tip & t, const Archives & a, int x, int y ); /* the adventure screen: a hero, a town, the names of the rest, the panel */

    bool tipOpen( const Archives & a, const Tip & t, int x, int y ); /* near this point; false: lastError, and nothing changed */
    void tipClose();
    enum TipDo
    {
        TIP_NOTHING = -1,
        TIP_OKAY,
        TIP_DISMISS,
        TIP_BETTER
    };
    TipDo tipMouse( int x, int y, bool click, bool held ); /* of one that stays */
    bool tipMay( TipDo what );
}
