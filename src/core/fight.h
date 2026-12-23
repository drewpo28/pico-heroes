/*
 * pico-heroes3 - the rules of a battle, without a picture: who stands where, whose turn it is, what a blow does.
 * The rules follow VCMI's (GPL-2.0-or-later) where the original's texts do not say them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "world.h"

namespace h3
{
    constexpr int HEX_COLS = 17, HEX_ROWS = 11, HEXES = HEX_COLS * HEX_ROWS; /* the first and the last column are not stood on */
    constexpr int FIGHTERS = 2 * ARMY, NO_HEX = 255, HERE_ALL = 255;

    /* what a creature does beside its numbers: bits */
    enum Does : uint32_t
    {
        WIDE = 1 << 0,
        FLIES = 1 << 1,
        SHOOTS = 1 << 2,
        TWICE = 1 << 3,
        GOOD_HANDS = 1 << 4, /* a shooter as good in a melee */
        FAR_SHOT = 1 << 5,   /* no loss for the distance */
        NO_ANSWER = 1 << 6,  /* its blow is not answered */
        ANSWERS_TWICE = 1 << 7,
        ANSWERS_ALL = 1 << 8,
        JOUSTS = 1 << 9, /* the longer the way, the stronger the blow */
        STANDS_CHARGE = 1 << 10,
        ALL_AROUND = 1 << 11,
        BREATH = 1 << 12, /* the hex behind too */
        THREE_HEADS = 1 << 13,
        RETURNS = 1 << 14,
        REGENERATES = 1 << 15,
        DEATH_BLOW = 1 << 16,
        UNDEAD = 1 << 17,
        LIFELESS = 1 << 18,
        CLOUD = 1 << 19, /* its shot hurts those beside too */
        DRAINS = 1 << 20,
        STARES = 1 << 21
    };
    struct Nature
    {
        uint32_t does;
        int8_t morale, luck;
        uint8_t cut;     /* %: of the enemy's defense */
        uint8_t missile; /* in MISSILES, 255: none, or a ray */
    };
    extern const Nature NATURES[CREATURES];
    extern const char MISSILES[][9];

    struct Obstacle
    {
        char name[9];
        uint16_t where; /* a bit for each ground; 256: the shore, 512: a ship */
        bool whole;     /* a picture with a place of its own: w, h */
        bool front;     /* stands among the creatures, else lies on the ground */
        int16_t w, h;
        uint16_t first;
        uint8_t tiles;
    };
    extern const Obstacle OBSTACLES[];
    extern const int OBSTACLE_KINDS;
    extern const int16_t OBSTACLE_TILES[];

    struct Fighter
    {
        uint16_t who, many, was; /* was: at the start; many 0: dead */
        int16_t hp;              /* of the first one */
        uint8_t side, slot, at;  /* at: its head's hex; the tail of a wide one is behind */
        uint8_t shots, answers;  /* left */
        bool waited, acted, defends, cheered;
    };

    enum Told : uint8_t
    {
        TOLD_WALK,   /* one hex: from, to */
        TOLD_FLY,
        TOLD_STRIKE, /* who, whom, to: the hex it is at */
        TOLD_SHOOT,
        TOLD_HURT,   /* whom, sum, killed: after a blow, all of them at once */
        TOLD_STARE,  /* killed by a look */
        TOLD_DRAIN,  /* who: sum life, killed: how many rose */
        TOLD_HEAL,
        TOLD_WAIT,
        TOLD_DEFEND,
        TOLD_MORALE,
        TOLD_FREEZE,
        TOLD_LUCK,
        TOLD_DEATH_BLOW,
        TOLD_ROUND,
        TOLD_OVER
    };
    struct Tell
    {
        Told what;
        uint8_t who, whom, from, to;
        uint16_t many; /* of the one it is about, after it */
        int sum, killed;
    };

    enum Do : uint8_t
    {
        DO_MOVE,
        DO_STRIKE, /* from the hex to: may be where it stands */
        DO_SHOOT,
        DO_WAIT,
        DO_DEFEND
    };
    struct Order
    {
        Do what;
        uint8_t to;     /* the head's hex */
        uint8_t target; /* a hex of the enemy */
    };

    struct FightSide
    {
        Force army[ARMY];
        bool hero;
        int attack, defense;
    };

    struct Fight
    {
        Fighter f[FIGHTERS];
        int count;
        FightSide side[2]; /* 0 attacks, from the left */
        uint8_t ground;    /* the map's */
        bool shore;
        bool blocked[HEXES];
        struct
        {
            uint8_t kind, at;
        } stone[12];
        int stones;
        int round, now; /* now: whose turn, -1: it is over */
        int winner;     /* -1: not yet */
        bool fled;
        int8_t morale[2]; /* of the armies, without the creatures' own */
        uint8_t last;     /* the side that went last */
        uint32_t seed;
        uint8_t far[HEXES], by[HEXES]; /* for the one whose turn it is: hexes to go, the hex before */

        Tell tell[128]; /* what happened since tells was put to 0 */
        int tells;

        void begin( const FightSide & left, const FightSide & right, uint8_t ground, bool shore, uint32_t seed );
        bool act( const Order & o ); /* false: it cannot be done, nothing happened */
        Order think() const;         /* what the computer would do */
        void flee();                 /* the attacker leaves the field */

        const Nature & nature( int i ) const
        {
            return NATURES[f[i].who];
        }
        int speed( int i ) const;
        int tail( int i, int at ) const; /* -1: it has none */
        int tail( int i ) const
        {
            return tail( i, f[i].at );
        }
        int at( int hex ) const; /* the living one that stands there, -1 */
        bool stands( int i, int hex ) const; /* could it stand there with its head */
        bool canGo( int hex ) const { return now >= 0 && far[hex] <= speed( now ); }
        bool canShoot( int i ) const; /* has shots, and nobody is beside */
        bool canStrike( int from, int target ) const; /* the one whose turn it is, its head on from */
        bool farAway( int i, int j ) const; /* half the damage for the distance */
        int order( uint8_t * to, int most ) const; /* those who go next */
        /* the damage of i to j: the least and the most */
        void guess( int i, int j, bool shot, int walked, int & low, int & high ) const;
        int spirits( int i ) const; /* its morale */
        int left( int side ) const; /* stacks alive */

    private:
        uint32_t dice();
        int roll( int n );
        void add( Told what, int who, int whom, int from, int to, int sum = 0, int killed = 0 );
        void reach();
        int next( const bool * acted, const bool * waited, uint8_t lastSide ) const;
        void newRound();
        void advance();
        bool over();
        int percent( int i, int j, bool shot, int walked, bool more ) const;
        int hurt( int j, int damage );
        void strike( int i, int j, bool shot, int hex, int walked );
        void go( int i, int to );
    };

    int hexNear( int hex, int dir ); /* 0 up and left, then clockwise; -1: none */
    int hexFar( int a, int b );
    inline bool hexField( const int hex )
    {
        return hex >= 0 && hex < HEXES && hex % HEX_COLS > 0 && hex % HEX_COLS < HEX_COLS - 1;
    }
    /* the places of the stacks that wild creatures make, by how strong the hero is against them */
    void fightSplit( int who, int many, double ratio, Force * to );
    double armyStrength( const Force * army );
}
