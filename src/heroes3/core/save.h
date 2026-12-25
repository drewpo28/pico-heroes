/*
 * pico-heroes3 - saved games: what has changed since the map was read. A head for the list of games, then pieces, each
 * with its name, the size of an element and how many there are; at the end a sum of it all.
 * A newer version may add fields, but only at the ends of Hero, Town, Thing and State: an older game has zeros there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "map.h"

namespace h3
{
    struct SaveHead /* the beginning of the file, as it lies */
    {
        uint32_t magic, version;
        MapHead map; /* the map's file is wanted too */
        int32_t day;
        uint8_t difficulty, player, heroes, towns;
        uint32_t when; /* FAT's date << 16 | time; the app's part */
    };
    constexpr uint32_t SAVE_MAGIC = 0x56533348, SAVE_VERSION = 1; /* H3SV */

    constexpr int SAVE_NAME = 28; /* with its end */
    struct SavedGame /* in the list */
    {
        char name[SAVE_NAME]; /* the file's, without its ending */
        SaveHead head;
    };

    using SavePut = bool ( * )( const void * from, uint32_t n );
    bool worldCalm(); /* it can be saved: nobody walks, fights or is asked */
    /* false: put() did not, or it is not calm */
    bool worldSave( const MapHead & map, uint32_t when, SavePut put );
    bool saveRight( const SaveHead & h ); /* this version can read it */
    /* over a game that worldStart() began on the same map; the sprites are not loaded yet. false: lastError, and nothing is changed */
    bool worldLoad( const uint8_t * save, uint32_t n );
}
