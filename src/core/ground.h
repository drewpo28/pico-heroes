/*
 * pico-heroes3 - which pictures the ground and the roads of a map get, by what is around each tile. The rules are VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "map.h"

namespace h3
{
    enum Soil : uint8_t /* the format's grounds */
    {
        DIRT,
        SAND,
        GRASS,
        SNOW,
        SWAMP,
        ROUGH,
        CAVE,
        LAVA,
        WATERS,
        ROCK
    };
    /* one level of a map */
    bool groundHolds( const Tile * level, int size, int x, int y ); /* false: there is no picture for this tile among its neighbours */
    void groundDraw( Tile * level, int size, uint32_t & seed );     /* the pictures of the ground and of the roads and rivers that are there */
}
