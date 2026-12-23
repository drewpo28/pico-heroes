/*
 * pico-heroes3 - the game on the adventure map: the hero, where one can walk, what lies there.
 * The rules follow VCMI's (GPL-2.0-or-later) where the original's texts do not say them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "map.h"
#include "towns.h"

namespace h3
{
    enum Resource
    {
        WOOD,
        MERCURY,
        ORE,
        SULFUR,
        CRYSTAL,
        GEMS,
        GOLD,
        RESOURCES
    };

    struct Hero
    {
        uint8_t x, y, z;
        uint8_t owner, type; /* type: 0..17, two for a town */
        uint8_t dir;         /* 0 up, then clockwise */
        bool walking;
        uint16_t done; /* pixels of the 32 between x, y and the next tile */
        int points, most; /* of movement: left today, a day's */
        bool sleeps;
        uint8_t id;       /* 0..155: the portrait */
        uint8_t skill[4]; /* attack, defense, power, knowledge */
        int mana;
        char name[24], rank[24];
        Force army[ARMY];
    };

    struct Creature
    {
        char name[26], plural[26];
        uint16_t cost[RESOURCES];
        uint16_t growth, horde, hp, speed, attack, defense, low, high, shots;
    };
    constexpr int CREATURES = 145;

    struct Town
    {
        uint16_t thing;
        uint8_t type, owner; /* 255: nobody's */
        uint8_t x, y, z;     /* its gate */
        bool built;          /* something, today */
        uint64_t has;        /* a bit a Building */
        uint16_t pool[LEVELS]; /* creatures for hire */
        Force guard[ARMY];
        char name[24];
    };

    enum BuildState
    {
        BUILT,
        CAN,
        NEEDS, /* another building first */
        POOR,
        TODAY, /* one a day */
        NEVER
    };

    struct Step
    {
        uint8_t x, y, dir;
        uint8_t turn; /* 0: today */
    };

    struct World
    {
        int day; /* from 0 */
        int have[RESOURCES];
        Hero hero;
        Step path[256];
        int steps, at; /* the path from the tile after the hero's: path[at] is next */
        char message[96];
        uint32_t messageMs; /* for how long yet */
    };

    /* before the sprites are loaded: random things become real ones, the first player gets a hero.
     * false: nobody to play for (the map can still be looked at) */
    bool worldStart( Map & map, const Lod & texts, uint32_t seed );
    void worldDifficulty( int level ); /* 0 easy .. 4 impossible: what the next worldStart() gives */
    void worldDrop();
    const World & world();
    bool worldPlays();
    void worldStep( uint32_t ms );
    void worldClick( int x, int y ); /* a tile of the hero's level: a path there; the same again: go */
    /* what a click there would do, for the pointer */
    enum Aim
    {
        AIM_NOTHING,
        AIM_LATER, /* not known yet: ask again, a frame's share of the search is done each time */
        AIM_HERO,
        AIM_TOWN,
        AIM_MOVE,
        AIM_ATTACK,
        AIM_VISIT
    };
    Aim worldLook( int x, int y, int z, int & turn ); /* turn: 0 today, 1 tomorrow... */
    void worldGo();
    void worldStop();
    void worldEndTurn();
    void worldName( int x, int y, int z, char * to, uint32_t size ); /* what stands there */

    /* ---- towns ---- */
    int worldTowns();
    const Town & worldTown( int i );
    int worldEntered(); /* the town the player goes into now, once; -1: none */
    void worldEnter( int i );
    bool worldVisiting( const Town & t ); /* is the hero at its gate */
    BuildState worldBuildState( const Town & t, int id );
    const uint16_t * worldCost( const Town & t, int id ); /* by Resource */
    uint64_t worldMissing( const Town & t, int id );      /* what is to be built before */
    void worldBuilding( const Town & t, int id, char * name, uint32_t size, char * about = nullptr, uint32_t aboutSize = 0 );
    bool worldBuild( int town, int id );
    const Creature & worldCreature( int who );
    int worldGrowth( const Town & t, int level ); /* a week */
    bool worldRecruit( int town, int level, int who, int many ); /* into the garrison, or to the hero */
    /* stacks: cell 0..6 the garrison's, 7..13 the hero's. half: only half of it, to an empty cell */
    bool worldMove( int town, int from, int to, bool half );
    void worldIncome( int sum[RESOURCES] ); /* a day, all of it */
    int worldTownIncome( const Town & t );  /* gold */
    void worldSleep( bool yes );
    const char * worldAbout(); /* the map's description */
    const char * worldMapName();

    /* the scene's part: a thing looks different now, or is not there (its z is NOWHERE) */
    constexpr uint8_t NOWHERE = 255;
    void sceneThing( int number );
    void sceneTile( int x, int y ); /* of the hero's level: an arrow comes or goes */
}
