/*
 * pico-heroes - see h4.h: the campaigns (campaign.cpp): what their files in the archives say, and what goes on from one map to the next.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    struct Ark;

    constexpr int TOURS = 18, TUTORIAL = 18; /* six of the game, six of each addition, in the order of their windows; and a map that is no campaign */
    struct Tour /* a campaign, before the first of its maps */
    {
        static constexpr int NEEDS = 5, NAME = 64;
        char name[NAME], about[800], needs[NEEDS][NAME], question[200];
        uint8_t maps, needed;
        bool goesOn; /* another campaign takes its heroes */
        bool chooses; /* whom one plays is chosen */
        struct Man
        {
            bool is;
            uint32_t face; /* the number of its portrait */
            char name[40], life[700];
        } man[PLAYERS];
        bool open( int which ); /* false: lastError. campaignsAt() first */
    };
    const char * tourPath( int which ); /* its name in the archives */
    bool tourOf( const char * map, int & which, int & number ); /* "maps/ *03.2": 3 and 2; false: another map */
    void tourMap( int which, int number, char * to, size_t room ); /* "*03.2" */

    struct Carried
    {
        Hero hero;
        Deeds deeds;
        uint8_t owner;
        bool mans; /* the person's */
        uint8_t none[2];
    };
    struct Pool /* those who wait for a map that asks for them */
    {
        Carried * hero = nullptr;
        Gift * gift = nullptr; /* of: OF_HERO | which of them, or whose colour | MANS: nobody has it */
        uint32_t heroes = 0, gifts = 0;
        static constexpr uint16_t MANS = 0x100;
        void clear();
        bool add( const Pool & p );
        bool settles(); /* into the beginning of the memory, once the map is gone: where it was made it would lie in the middle */
        void leaves( uint32_t i ); /* that hero, and what it still has */
        bool pass( Ark & a );
    };
    struct Journey
    {
        static constexpr int MAPS = 10, NONE_ = 255;
        struct Told
        {
            uint8_t tour = NONE_, map = 0, none[2] = {};
            int32_t score[MAPS] = {};
            uint16_t days[MAPS] = {};
        } told;
        Pool came, rest; /* with which the map began; who did not find a place there */
        bool is() const
        {
            return told.tour < TOURS;
        }
        void clear();
        bool pass( Ark & a );
        ~Journey()
        {
            clear();
        }
    };
    /* what a campaign leaves for others: that it was won, and its heroes. The file is the head and the pool */
    uint32_t legacySave( bool ( *to )( uint32_t at, const void * from, uint32_t n ), Pool & p ); /* 0: lastError */
    bool legacyLoad( const char * file, Pool & to ); /* it is added */
}
