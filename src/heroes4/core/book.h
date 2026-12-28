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
    struct SpellPage /* what the books tell of one spell on a page of its own: with its picture as a shade behind the words */
    {
        Part icon, shade;
        uint8_t frame;
        char name[64], words[1100]; /* rows one after another: the help, then the tale in the other letters */
        int16_t rows, tales, from;
        bool read( Pack & p, const World & w, int spell, uint32_t artifact /* its picture's name, 0 */, const char * group, const char * title, const char * help, const char * tale, int wide, const Font & f, const Font & script );
        void drop();
        void draw( const Canvas & c, const Box & at, const Font & f, const Font & script ) const;
        int over( const Box & at, const Font & f, const Font & script ) const; /* so many rows can be scrolled */
    };

    class Book
    {
    public:
        /* in a battle: b, and what the acting one can do; on the map: b is nullptr, a hero. False: lastError */
        bool open( Pack & p, const World & w, const Battle * b, int hero, uint8_t * screen, uint16_t * canvas, const Stack & of = { NONE, 0 } ); /* of: so many of a creature, no hero */
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void point( int x, int y );
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */
        enum Click : uint8_t { STAYS, LEAVES, CASTS };
        Click click( int x, int y );
        Click key( uint8_t letter ); /* '<', '>', '\n', 27; '\n' and 27 close it */
        int chosen() const           /* CASTS: World::spell() */
        {
            return _chosen;
        }
        int how() const /* with what: Battle::Pays */
        {
            return _how;
        }
        bool tells() const /* two spells are told of */
        {
            return _detail >= 0;
        }
        void wheel( int by );
        const char * wrong() const; /* for tests */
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
            uint8_t cost, how, many; /* Battle::Pays; so many potions */
            bool can, poor;          /* poor: there are no points for it */
            int16_t gift, has;       /* the artifact; the points of a wand */
        };
        struct Room
        {
            Part back, edge[4], tab[TABS][3], badge, plate, purse, title, titleBack;
            Part frame[TOWNS], icon[OPEN], info[2], charges, arrow[2], cast[3], index[2], under[2] /* the names of two spells that are told of */;
            Box castAt, indexAt, arrowAt[2], title_[2], text, shadeAt, spellAt;
            int far, down; /* the second page from the first */
            SpellPage page[2];
            char line[OPEN][140], cost_[24], potion[20], potions[20];
            Box name, cost, header, ribbon, row[OPEN];
            static constexpr int ALL = SPELL_ROOM + 40;
            Entry entry[ALL];
            uint8_t shown[ALL]; /* of the chapter */
            char words[CHAPTERS][32];
        };
        bool belongs( const Spell & s, int tab ) const;
        bool turn( int tab, int page ); /* the pictures of what is there now */
        int at( int x, int y ) const;   /* a Tab; TABS and on: a spell on the page; -1 */
        void draw( const Canvas & c );
        void paint( const Box b );
        Box boxOf( int what ) const;
        void drop();
        bool detail( int i );
        Click casts( int i );
        void words_( char * s, uint32_t room, int spell ) const;
        void price( char * s, size_t room, int entry ) const;
        bool back() const
        {
            return _detail >= 0 ? _detail > 0 : _page > 0;
        }
        bool forward() const
        {
            return _detail >= 0 ? _detail + 2 < _many : ( _page + 1 ) * OPEN < _many;
        }
        enum { INFO = 60, CAST_ = 80, UP_ = 82, DOWN_ = 84, INDEX_ = 86 }; /* at(): beside the spells */
        Room * _r = nullptr;
        const World * _world = nullptr;
        const Battle * _acts = nullptr;
        Pack * _pack = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _fine, _large, _script;
        int _all = 0, _many = 0, _tab = EVERYTHING, _page = 0, _under = -1, _chosen = -1, _points = 0, _how = 0, _detail = -1, _hero = -1;
        Stack _of = { NONE, 0 };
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
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */
        bool click( int x, int y );  /* false: it is to close */
        bool key( uint8_t letter ); /* as Book::key() */
        int spells() const /* for tests */
        {
            return _all;
        }
        const char * wrong() const;
        bool tells() const /* a spell is told of */
        {
            return _detail >= 0;
        }
        static bool prepare( Pack & p );

    private:
        static constexpr int MOST = 27, LEVELS = 5, SEATS_ = 5;
        enum { CLOSE, NEXT, LAST, BEFORE, AFTER, INDEX, HEROES_UP, HEROES_DOWN, BUTTONS, SPELLS_ = 20 };
        struct Room
        {
            Part pages, title[LEVELS], plate, frame[TOWNS], button[BUTTONS][2], icon[MOST];
            Box level[LEVELS], name, at[MOST];
            Part nameBack, listBack, seat, face[SEATS_];
            Box title_, text, shadeAt, spellAt, list, seatAt[SEATS_], faceBy, wordBy;
            SpellPage page;
            uint16_t hero[2 * STACKS];
            int heroes, first;
            char knows[SEATS_][160], cost[24], nobody[80], heads[40];
            uint8_t spell[MOST];
            char words[40];
        };
        bool turn( int leaf );
        bool detail( int i ); /* -1: the leaves again */
        void seats();
        bool has( int button ) const;
        int under( int x, int y ) const;
        void draw( const Canvas & c );
        void paint( const Box b );
        Room * _r = nullptr;
        const World * _world = nullptr;
        Pack * _pack = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _large, _script;
        int _all = 0, _leaf = 0, _under = -1, _detail = -1, _town = 0;
    };
}
