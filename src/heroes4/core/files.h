/*
 * pico-heroes - see h4.h: the game's windows for saved games, and the menu that rolls out of the panel's first button (files.cpp).
 * What is on the card is found and written by who opens them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    struct SaveCard /* a saved game in the list */
    {
        static constexpr int NAME = 40;
        char name[NAME]; /* of the file, without its ending */
        uint32_t when;
        int32_t day;
    };

    /* the whole screen is its own, as with a Book */
    class Files
    {
    public:
        /* cards: they stay where they are, the newest first; name: what is proposed for a new one */
        bool open( Pack & p, const World & w, const SaveCard * cards, int many, bool saving, const char * name, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        bool saves() const
        {
            return _saving;
        }
        void all();
        void point( int x, int y );
        void drag( int x, int y ); /* the button is held */
        enum Did : uint8_t { STAYS, LEAVES, TAKES };
        Did click( int x, int y, uint32_t ms );
        enum Key : uint8_t { UP = 1, DOWN, EARLIER, LATER, BACK = 8, ENTER = 10, ESC = 27 };
        Did key( uint8_t k ); /* those, and letters from the space on */
        void wheel( int by );
        const char * name() const; /* TAKES */
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        static bool allowed( char c );
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */

    private:
        static constexpr int LINES = 11;
        struct Room
        {
            Part back, button[3], bar[4]; /* the bar's: background, up, down, thumb */
            Box title, name, time, line[LINES], edit, yes, no, words, track, thumb;
            char head[40], yes_[24], no_[24], over[60], date[60], typed[SaveCard::NAME];
            Say say;
        };
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Box rowBox( int i ) const;
        Box thumbBox() const;
        bool ready() const;
        void choose( int i );
        void scroll( int to );
        void type( const char * s );
        Did finish();
        Did asked( int choice );
        void dateOf( int day, char * to, size_t room ) const;
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const SaveCard * _card = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small;
        Notice _ask;
        bool _saving = false, _dragging = false;
        int _many = 0, _first = 0, _chosen = -1;
        uint32_t _clicked = 0; /* when the chosen one was */
    };

    /* the menu: it stands over the map's picture, Show::menu() */
    class Scroll
    {
    public:
        enum Item : int8_t { NOTHING = -1, NEW_SCENARIO, NEW_CAMPAIGN, LOAD, SAVE, RESTART, SETTINGS, MAIN_MENU, QUIT, INFORMATION, OVERVIEW, QUESTS, MARKET, THIEVES, TRADE, WORLD, PUZZLE, DIG, CARAVANS, REPLAY, SCENARIOS, CAMPAIGNS, STORM, WINDS, TUTORIAL, GAME_SETTINGS, HIGH_SCORES, FILM, CREDITS, ITEMS }; /* three menus: of the panel, of the game, and two of Front */
        bool open( Pack & p, const World & w, int right, int top, Item first = NEW_SCENARIO, Item last = QUIT, uint32_t off = 0 ); /* its upper right corner on the screen, higher if there is no room; off: bits of those that are grey */
        void close();
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        Box box() const; /* when it is all there */
        void draw( const Canvas & c ) const;
        bool step( uint32_t ms, Box & changed ); /* it rolls out */
        bool point( int x, int y, Box & changed );
        Item at( int x, int y ) const;
        static bool prepare( Pack & p );
        static void count( Pack & p, uint16_t * canvas );

    private:
        static constexpr int FRAMES = 10, STEP = 32;
        struct Room
        {
            Part top, back, left, right, parchment, border, frame[FRAMES];
            char word[ITEMS][32];
            int8_t first, rows, lines[ITEMS];
        };
        Box row( int i ) const;
        int high() const;
        Room * _r = nullptr;
        Font _font;
        Box _text = {};
        int _x = 0, _y = 0, _end = 0, _open = 0, _over = NOTHING;
        uint32_t _since = 0, _off = 0;
    };
}
