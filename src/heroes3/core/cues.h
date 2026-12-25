/*
 * pico-heroes3 - which of the game's sounds and tunes belong to what happens. All of it is silent before soundOpen().
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "sound.h"

namespace h3
{
    /* creatures and war machines, by their numbers */
    enum CreatureSound : uint8_t
    {
        SOUND_ATTACK,
        SOUND_DEFEND,
        SOUND_KILLED,
        SOUND_MOVE,
        SOUND_SHOOT,
        SOUND_WINCE,
        SOUND_START, /* few have these two: they vanish, and appear elsewhere */
        SOUND_END,
        CREATURE_CUES
    };
    bool creatureSoundName( int who, CreatureSound what, char ( &to )[17] ); /* false: it has none */
    uint32_t creatureSound( int who, CreatureSound what, bool loop = false );
    const char * spellSoundName( int spell ); /* and what the creatures do after them; "" */
    void spellSound( int spell );

    /* places on the map, by their class and subclass */
    const char * placeAround( int id, int sub ); /* "" */
    const char * placeVisit( int id, int sub );
    void placeVisited( int id, int sub );
    void placeGone( int id, int sub );

    void buttonSound(); /* the mouse went down on one */
    void daySound( int day );

    /* what is on the screen now, every frame: the music, the steps, what is heard around the hero */
    enum CueAt : uint8_t
    {
        CUE_NOTHING, /* the caller's own music */
        CUE_MAP,
        CUE_TOWN,
        CUE_BATTLE,
        CUE_QUICK /* a battle that only its result is seen of */
    };
    void cuesStep( CueAt at, int town = -1 );
    void cuesFought( const char * tune ); /* a battle is over: once, till the screen goes */
}
