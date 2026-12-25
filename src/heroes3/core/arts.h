/*
 * pico-heroes3 - the artifacts: what they give, the places they are worn at, the combined ones. The rules follow VCMI's
 * (GPL-2.0-or-later). SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "map.h"

namespace h3
{
    struct Hero;
    constexpr int ARTS = 141, PACK_PLACE = 32; /* a place: 0..18 on the hero, by the game's numbers, or PACK_PLACE + n in his pack */
    enum Gift : uint8_t
    {
        SKILL, /* of: attack, defense, power, knowledge */
        MORALE,
        GOOD_LUCK,
        SIGHT,
        RAISING,       /* % of the dead */
        RESISTING,     /* % */
        SHOOTING,      /* % of damage, for one who knows archery */
        EAVESDROPPING, /* % */
        SURRENDERING,  /* % */
        SPEED,         /* of the creatures */
        LAND,          /* movement */
        SEA,
        MANA, /* a day */
        ALL_MANA,
        LASTING, /* rounds of the spells */
        HARM,    /* of: a School, % */
        CEILING, /* spells above this level are nobody's */
        NO_MORALE,
        NO_LUCK,
        SCHOOL_OF, /* of: a School; all its spells */
        LEVEL_OF,  /* of: a level */
        SPELL,     /* of: a spell; the sum: how well */
        IMMUNE,    /* of: a spell */
        BARE,      /* nobody has a creature's own wards */
        LIFE,      /* of each creature */
        LIFE_PART, /* % of it, for the living */
        HEALING,   /* a turn, the living */
        INCOME,    /* of: a Resource */
        GROWTH,    /* of: a level, 0.. */
        GROWTH_PART,
        FAR_SHOTS,
        WALL_SHOTS,
        ENDLESS_SHOTS,
        DRAGONS, /* to their attack and defense */
        NO_RETREAT,
        NO_MAGIC,
        GOOD_COMPANY, /* the towns that are not evil get on */
        OPENING,      /* of: a spell cast by itself, as strong as this */
        BETTER_DEAD,
        WARD, /* spells up to this level do nothing */
        FLYING,
        WATER_WALKING,
        SAFE_WHIRLS,
        QUICK_BOARDING
    };
    struct ArtGift
    {
        uint8_t what, of;
        int16_t much;
    };
    struct ArtSet
    {
        uint8_t whole, parts, part[9];
    };

    inline int artNumber( const uint16_t art ) /* 0: none; its frame in artifact.def too */
    {
        return art & ART_LOCK ? 0 : art >= ART_SCROLL ? 1 : art;
    }
    const ArtSet * artSet( int number ); /* what a combined one is made of; nullptr: it is none */
    int artGives( int number, Gift what, int of = -1 );
    bool artOnWater( int number ); /* only for maps with a sea */

    /* ---- on a hero ---- */
    uint32_t artPlaces( int number ); /* bits of the places it may be worn at */
    char artClass( int number );      /* S special, T treasure, N minor, J major, R relic */
    void artRead( const uint8_t * artraits, uint32_t n );
    uint16_t artAt( const Hero & h, int place ); /* 0: none */
    bool artFits( const Hero & h, uint16_t art, int place ); /* the place is free, and so is what else it takes */
    bool artWear( Hero & h, uint16_t art, int place );
    uint16_t artTake( Hero & h, int place ); /* away from him */
    bool artGive( Hero & h, uint16_t art );  /* on him if there is a free place, else into the pack; false: it is full */
    /* from one place to another, of the same hero or not; what was there goes back if it fits, else into the pack */
    bool artMove( Hero & a, int from, Hero & b, int to );
    int artWhole( const Hero & h, int place ); /* the combined one that this and others on him make, 0 */
    bool artJoin( Hero & h, int whole );
    bool artSplit( Hero & h, int place ); /* false: no room */
}
