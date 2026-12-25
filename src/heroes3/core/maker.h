/*
 * pico-heroes3 - random maps: the game's own templates (rmg.txt) and objects (objects.txt), laid out by code of our own and
 * written as a map like any other. What things are worth and how guards are counted follows VCMI (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "save.h"
#include "map.h"

namespace h3
{
    constexpr const char * RANDOM_MAPS = "random/"; /* they lie there among the maps, and so their files are called */
    struct Wish /* what the person asks for; -1: as it comes */
    {
        int8_t size;          /* 0..3 */
        bool under;
        int8_t players;       /* 1..8, of persons or the computer */
        int8_t teams;         /* 0..7 */
        int8_t computers;     /* 0..7 more, of the computer only */
        int8_t computerTeams; /* 0..6 */
        int8_t water;         /* none, normal, islands */
        int8_t strength;      /* of the monsters: weak, normal, strong */
        uint32_t seed;        /* the same one, the same map */
        int8_t town[8];       /* of each player */
        uint8_t hero[8];      /* who is chosen already: he is in no prison; 255 */
        void settle();            /* nothing is left to chance; seed is given */
    };
    constexpr Wish WISH_USUAL = { 1, true, -1, -1, -1, -1, -1, -1, 0, { -1, -1, -1, -1, -1, -1, -1, -1 }, { 255, 255, 255, 255, 255, 255, 255, 255 } };
    struct Made
    {
        char pattern[32]; /* the template's name */
        int zones, things, kinds, guards, bytes, tries;
        int open; /* pairs of players that no guard stands between: some templates want it so */
        const char * wrong; /* nullptr, or what is not as it should be */
    };
    void mapSeatsOf( const Wish & w, Seats & to ); /* who plays there, before it is made; w is settled */
    bool mapMake( const Lod & pictures, const Wish & w, SavePut put, Made & made ); /* false: lastError. w is settled */
}
