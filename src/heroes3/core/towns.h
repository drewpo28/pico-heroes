/*
 * pico-heroes3 - the nine towns: what can be built, and where it stands in the picture (tools/towns.py).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

#include "map.h"

namespace h3
{
    /* buildings; the number is also the frame in the hall's icons */
    enum Building : uint8_t
    {
        MAGE_GUILD = 0, /* ..4 */
        TAVERN = 5,
        SHIPYARD,
        FORT,
        CITADEL,
        CASTLE,
        VILLAGE_HALL,
        TOWN_HALL,
        CITY_HALL,
        CAPITOL,
        MARKETPLACE,
        SILO,
        BLACKSMITH,
        SPECIAL_1,
        HORDE_1,
        HORDE_1_UP,
        SHIP,
        SPECIAL_2,
        SPECIAL_3,
        SPECIAL_4,
        HORDE_2,
        HORDE_2_UP,
        GRAIL,
        HALL_EXTRA, /* ..29: they come with the next halls */
        DWELLING = 30, /* ..36 */
        DWELLING_UP = 37, /* ..43 */
        BUILDINGS = 44,
        NOTHING = 255
    };
    constexpr int TOWN_TYPES = 9, LEVELS = 7;

    struct TownPlace /* in the order they are drawn; id NOTHING: always there */
    {
        char def[9];
        int16_t x, y;
        uint8_t id;
        char edge[9]; /* .pcx: the line around it */
    };
    struct TownFacts
    {
        const char *back, *hall, *icons, *creatures; /* .pcx, .pcx, .def, .pcx */
        uint16_t first, places;                      /* in PLACES */
        uint8_t special[4];                          /* the maps' bits of SPECIAL_1..4, 0: none */
        uint8_t horde[2];                            /* the level a horde building adds to, 255 */
        uint8_t mage, primary; /* the guild's most; the silo's resource, 0: wood and ore */
        uint64_t there;
        uint8_t after[BUILDINGS]; /* what it replaces */
        uint64_t needs[BUILDINGS];
        uint8_t slots[5][4][5]; /* the hall's boxes */
        uint16_t creature[LEVELS][2];
    };
    extern const TownPlace PLACES[];
    extern const TownFacts TOWNS[];
    extern const char CREATURE_DEF[][9]; /* by the creature's number, "": none */
    const char * creatureGround( int who ); /* the picture behind it in the windows, .pcx */

    enum Craft : uint8_t
    {
        CRAFT_NONE,
        CRAFT_SKILL,   /* 5% of what it gives for each level */
        CRAFT_BEAST,   /* 5% of its attack and defense for as many levels as its own */
        CRAFT_FIXED,   /* the same creatures, whatever the level */
        CRAFT_DRAGONS,
        CRAFT_SPELL,
        CRAFT_WEALTH,  /* each day */
        CRAFT_SPEED,   /* of everybody */
        CRAFT_BETTER   /* he makes others into these */
    };
    struct HeroFacts
    {
        uint8_t spell; /* he has a book with it at the start; 255: no book */
        Able able[2]; /* his secondary skills then */
        Craft craft;  /* what he is a master of, and more so with each level */
        uint8_t of[2]; /* a skill, a spell, a resource, or a creature and what it becomes */
        uint8_t attack, defense, harm, quick; /* CRAFT_FIXED, CRAFT_DRAGONS, CRAFT_SPEED */
    };
    extern const HeroFacts HEROES[156];
}
