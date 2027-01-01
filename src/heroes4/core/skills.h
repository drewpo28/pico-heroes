/*
 * pico-heroes - see h4.h: what heroes learn (skills.cpp) and the window where one of up to three skills is chosen (choice.cpp).
 * Skills are counted as in the maps: four of might and of the ways, the five schools of magic, then three that belong to each of them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    namespace skill
    {
        enum : uint8_t
        {
            TACTICS, TOUGHNESS /* the game calls it Combat */, SCOUTING, NOBILITY, LIFE, ORDER, DEATH, CHAOS, NATURE, FAMILIES,
            OFFENSE = FAMILIES, DEFENSE, LEADERSHIP, FIGHTING /* and this Melee */, ARCHERY, RESISTANCE, PATHFINDING, SEAMANSHIP, STEALTH, ESTATES, MINING, DIPLOMACY,
            HEALING, SPIRIT, RESURRECTION, ENCHANTMENT, MIND, CHARM, BLACK, DEMONOLOGY, NECROMANCY, CONJURATION, PYROMANCY, SORCERY, HERBALISM, MEDITATION, SUMMONING,
            SKILLS
        };
        constexpr int MOST = 5 /* of each; and so many families */, CLASSES = 48, OFFERS = 3, LAST_LEVEL = 70;
        extern const char * const WORD[SKILLS];   /* as the tables call them */
        extern const char * const MASTERY[MOST + 1]; /* the first is that of nothing */
        extern const char * const CLASS[CLASSES];
        constexpr int familyOf( const int k )
        {
            return k < FAMILIES ? k : ( k - FAMILIES ) / 3;
        }
        /* k may be one better than it is: what else it needs is there */
        bool ripe( const uint8_t ( &has )[SKILLS], int k );
        /* what it still lacks to know k so well: the first of them */
        bool lacks( const uint8_t ( &has )[SKILLS], int k, int to, uint8_t & need, uint8_t & well );
        int families( const uint8_t ( &has )[SKILLS] );
        uint16_t familiesOf( int trade ); /* a bit for each that makes the class what it is */
        int tradeOf( const uint8_t ( &has )[SKILLS], int now ); /* the class it is of by what it knows */
        void begins( int basic, uint8_t ( &has )[SKILLS] );     /* what a new hero of the class knows */
    }

    /* the game's window: up to three skills, one is chosen. The whole screen is its own, as with a Book */
    class Choice
    {
    public:
        bool open( Pack & p, World & w, int hero, uint8_t * screen, uint16_t * canvas ); /* false: lastError */
        void close();
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void point( int x, int y );
        bool click( int x, int y ); /* true: it is decided, and chosen() is to be learned */
        bool key( uint8_t k );      /* '1', '2', '3'; '<', '>'; '\n'; 27 closes what ask() told */
        void ask( int x, int y );   /* what the skill there does */
        Tip tip( int x, int y ) const; /* tips.cpp */
        int chosen() const /* -1: there was nothing to choose from */
        {
            return _many ? _offer[_on] : -1;
        }
        int many() const
        {
            return _many;
        }
        int offer( const int i ) const
        {
            return _offer[i];
        }
        Box at( const int i ) const /* the button of an offer */
        {
            return _r->offer[i];
        }
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */

    private:
        static constexpr int COLUMNS = 4;
        struct Room
        {
            Part back[5], rim, face, frame, harm, health, mark, scroll, ok, button[2] /* and pressed */, big[skill::OFFERS][2] /* and what says how well */;
            Part small[skill::SKILLS], well[skill::FAMILIES][skill::MOST - 1];
            Box name, head, level, harmText, healthText, column[COLUMNS], row[skill::MOST], offer[skill::OFFERS], scrollBy, wordsBy;
            char title[40], called[24], skill[skill::OFFERS][48], text[160];
            Say say;
        };
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        void pick( int i );
        void compose();
        void shut();
        template <typename D> void rows( const D & does ) const; /* each skill it would have: does( skill, how well, its place ) */
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small, _tiny;
        Notice _tells;
        int _hero = -1, _many = 0, _on = 0;
        uint8_t _offer[skill::OFFERS] = {};
    };
}
