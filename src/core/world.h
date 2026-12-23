/*
 * pico-heroes3 - the game on the adventure map: the heroes, where one can walk, what lies there.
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

    struct Step
    {
        uint8_t x, y, dir;
        uint8_t turn; /* 0: today */
    };

    constexpr uint8_t NOWHERE = 255;
    struct Hero
    {
        uint8_t x, y, z;     /* NOWHERE: in a garrison */
        uint8_t town;        /* whose garrison, NOWHERE: on the map */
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
        Step path[256];
        int steps, at; /* the path from the tile after the hero's: path[at] is next */
    };
    constexpr int WANDERING = 8, MOST_HEROES = 16; /* a player's: on the map, with those in garrisons */
    constexpr int HERO_COST = 2500, OFFERS = 2;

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

    struct World
    {
        int day; /* from 0 */
        int have[RESOURCES];
        uint8_t player; /* the person's colour */
        Hero list[MOST_HEROES + 1]; /* the player's; the last place is for none: nowhere, without movement */
        int heroes, now;            /* now: the chosen one, MOST_HEROES: none is on the map */
        Hero offer[OFFERS];         /* in the taverns this week */
        bool offered[OFFERS];
        const Hero & hero() const
        {
            return list[now];
        }
        char message[96];
        uint32_t messageMs; /* for how long yet */
    };

    /* before the sprites are loaded: random things become real ones, the first player gets the map's heroes, or one.
     * false: nobody to play for (the map can still be looked at) */
    bool worldStart( Map & map, const Lod & texts, uint32_t seed );
    void worldDifficulty( int level ); /* 0 easy .. 4 impossible: what the next worldStart() gives */
    void worldDrop();
    const World & world();
    bool worldPlays();
    void worldStep( uint32_t ms );
    void worldClick( int x, int y, int z ); /* a tile of the hero's level: a path there; the same again: go */
    /* what a click there would do, for the pointer */
    enum Aim
    {
        AIM_NOTHING,
        AIM_LATER, /* not known yet: ask again, a frame's share of the search is done each time */
        AIM_HERO,
        AIM_TOWN,
        AIM_MOVE,
        AIM_ATTACK,
        AIM_VISIT,
        AIM_MEET /* another hero of the player's */
    };
    Aim worldLook( int x, int y, int z, int & turn ); /* turn: 0 today, 1 tomorrow... */
    /* ---- the heroes: numbers in world().list ---- */
    int worldWanderers( int * to = nullptr ); /* those on the map; to: room for WANDERING */
    void worldSelect( int hero );
    int worldNext();                          /* the next one that can still go today, -1 */
    int worldMet();                           /* the chosen one came to this one, once; -1 */
    /* stacks between two heroes: cell 0..6 of the first, 7..13 of the second */
    bool worldTrade( int a, int b, int from, int to, bool half );
    void worldGo();
    void worldStop();
    void worldEndTurn();
    void worldName( int x, int y, int z, char * to, uint32_t size ); /* what stands there */

    /* ---- towns ---- */
    int worldTowns();
    const Town & worldTown( int i );
    int worldEntered(); /* the town the player goes into now, once; -1: none */
    void worldEnter( int i );
    int worldVisitor( const Town & t ); /* the hero at its gate, -1 */
    int worldKeeper( const Town & t );  /* the hero in its garrison, -1 */
    const Force * worldGuard( const Town & t ); /* what stands in the garrison: the hero's army, if one is there */
    /* the hero at the gate into the garrison, the one there out of it, or both */
    enum SwapState
    {
        SWAPPED,
        SWAP_NOBODY,
        SWAP_ROOM, /* the armies do not go together */
        SWAP_MANY  /* there are eight on the map */
    };
    SwapState worldSwap( int town );
    enum HireState
    {
        HIRE_CAN,
        HIRE_POOR,
        HIRE_MANY,
        HIRE_GATE, /* another hero stands there */
        HIRE_NOBODY
    };
    HireState worldHireState( const Town & t, int offer );
    bool worldHire( int town, int offer );
    void worldRumor( const Lod & texts, char * to, uint32_t size ); /* this week's */
    /* the market: so many of one resource for so many of another. The more markets, the better; false: the same resource */
    bool marketRate( int markets, int give, int want, int & gives, int & gets );
    int worldMarkets(); /* in the player's towns */
    bool worldDeal( int give, int want, int times );
    void worldResource( int r, char * name, uint32_t size );
    void worldLine( const Lod & texts, const int * lines, int count, char * to, uint32_t each ); /* of the game's general texts */
    BuildState worldBuildState( const Town & t, int id );
    const uint16_t * worldCost( const Town & t, int id ); /* by Resource */
    uint64_t worldMissing( const Town & t, int id );      /* what is to be built before */
    void worldBuilding( const Town & t, int id, char * name, uint32_t size, char * about = nullptr, uint32_t aboutSize = 0 );
    bool worldBuild( int town, int id );
    const Creature & worldCreature( int who );
    int worldGrowth( const Town & t, int level ); /* a week */
    bool worldRecruit( int town, int level, int who, int many ); /* into the garrison, or to the hero at the gate */
    /* stacks: cell 0..6 the garrison's, 7..13 the hero's at the gate. half: only half of it, to an empty cell */
    bool worldMove( int town, int from, int to, bool half );
    void worldIncome( int sum[RESOURCES] ); /* a day, all of it */
    int worldTownIncome( const Town & t );  /* gold */
    void worldSleep( bool yes );
    const char * worldAbout(); /* the map's description */
    const char * worldMapName();

    /* the scene's part: a thing looks different now, or is not there (its z is NOWHERE) */
    void sceneThing( int number );
    void sceneTile( int x, int y ); /* of the hero's level: an arrow comes or goes */
}
