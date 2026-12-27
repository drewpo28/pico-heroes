/*
 * pico-heroes - see h4.h: the game's book of spells, for who acts in a battle and for a hero on the map (book.cpp). The whole screen is its own;
 * what lies under it is drawn anew when it closes.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"
#include "magic.h"

namespace h4
{
    class Book
    {
    public:
        /* in a battle: b, and what the acting one can do; on the map: b is nullptr, a hero. False: lastError */
        bool open( Pack & p, const World & w, const Battle * b, int hero, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void point( int x, int y );
        enum Click : uint8_t { STAYS, LEAVES, CASTS };
        Click click( int x, int y );
        Click key( uint8_t letter ); /* '<', '>', '\n', 27; '\n' and 27 close it */
        int chosen() const           /* CASTS: World::spell() */
        {
            return _chosen;
        }
        int entries() const /* of all chapters; for tests */
        {
            return _all;
        }
        static bool prepare( Pack & p );

    private:
        /* the chapters in the order of their tabs; then what is no chapter */
        enum Tab : int8_t { DAMAGING, CURSES, BLESSINGS, SUMMONINGS, IN_COMBAT, ON_MAP, LIFE_, ORDER_, DEATH_, CHAOS_, NATURE_, EVERYTHING, ITEMS_, CHAPTERS, BACK = CHAPTERS, FORWARD, DONE, TABS };
        static constexpr int LEAF = 6, OPEN = 2 * LEAF, MIGHT_ = 5;
        struct Entry
        {
            uint8_t spell;
            uint8_t cost;
            bool can;
        };
        struct Room
        {
            Part back, edge[4], tab[TABS][3], badge, plate, purse, title, titleBack;
            Part frame[TOWNS], icon[OPEN];
            Box name, cost, header, ribbon, row[OPEN];
            Entry entry[SPELL_ROOM];
            uint8_t shown[SPELL_ROOM]; /* of the chapter */
            char words[CHAPTERS][32];
        };
        bool belongs( const Spell & s, int tab ) const;
        bool turn( int tab, int page ); /* the pictures of what is there now */
        int at( int x, int y ) const;   /* a Tab; TABS and on: a spell on the page; -1 */
        void draw( const Canvas & c );
        void paint( const Box b );
        Box boxOf( int what ) const;
        void drop();
        Room * _r = nullptr;
        const World * _world = nullptr;
        Pack * _pack = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small;
        int _all = 0, _many = 0, _tab = EVERYTHING, _page = 0, _under = -1, _chosen = -1, _points = 0;
    };

    /* what the guild of a town teaches: the game's other book, of two leaves with the five levels */
    class GuildBook
    {
    public:
        bool open( Pack & p, const World & w, int town, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void point( int x, int y );
        bool click( int x, int y );  /* false: it is to close */
        bool key( uint8_t letter ); /* as Book::key() */
        int spells() const /* for tests */
        {
            return _all;
        }
        const char * wrong() const;
        static bool prepare( Pack & p );

    private:
        static constexpr int MOST = 27, LEVELS = 5;
        enum { CLOSE, NEXT, LAST, BUTTONS };
        struct Room
        {
            Part pages, title[LEVELS], plate, frame[TOWNS], button[BUTTONS][2], icon[MOST];
            Box level[LEVELS], name, at[MOST];
            uint8_t spell[MOST];
            char words[40];
        };
        bool turn( int leaf );
        int under( int x, int y ) const;
        void draw( const Canvas & c );
        void paint( const Box b );
        Room * _r = nullptr;
        const World * _world = nullptr;
        Pack * _pack = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small;
        int _all = 0, _leaf = 0, _under = -1;
    };
}
