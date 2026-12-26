/*
 * pico-heroes - what the player chooses in the system options. The platform keeps it between the games.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

namespace h3
{
    struct Preferences
    {
        int music = 6, sounds = 7;            /* 0 to SOUND_LEVELS */
        int hero = 1, enemy = 1, scroll = 1;  /* 0 walk, canter, gallop, 3 jump; 0 canter, gallop, jump, 3 not seen; 0 slow .. 2 fast */
        int reminder = 1, outlines = 1;       /* heroes may still move; the buildings in a town */
        int quick = 0;                        /* the computer fights the battles, their result is told */
        int corner = 1;                       /* what places say goes into the box below the panel, if it has room there */
        int hdmi = 0;                         /* the sound goes over the HDMI cable, */
        bool hdmiThere = false;               /* if it can: the platform says so */

        uint32_t heroMs() const /* a tile */
        {
            static constexpr uint16_t MS[4] = { 300, 200, 100, 1 };
            return MS[hero & 3];
        }
        uint32_t enemyMs() const
        {
            static constexpr uint16_t MS[4] = { 200, 100, 1, 1 };
            return MS[enemy & 3];
        }
        int scrolled( const int ms ) const /* pixels */
        {
            return scroll == 0 ? ( ms + 1 ) / 2 : scroll == 1 ? ms : ms * 2;
        }
    };
    inline Preferences prefs;
}
