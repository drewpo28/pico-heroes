/*
 * pico-heroes - see h4.h: the game's main menu (front.cpp), and the pointers that show what a click on the map does (pointer.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "files.h"
#include "h4.h"

namespace h4
{
    /* ---- the pointers: read once, for they are wanted at once ---- */
    class Pointers
    {
    public:
        static constexpr int WIDE = 40, HIGH = 33;
        enum Which : uint8_t { ARROW, MOVES, ACTS, FIGHTS, MEETS, SAILS, SAILS_IN, LANDS, SCROLLS, WAITS, SPLITS, CASTS, WHICH }; /* the first; then four of each, by the days it takes; SCROLLS: eight, as World's directions; then one each */
        bool open( Pack & p );
        /* into 8 bits of the palette there is now, 255: nothing; to: HIGH rows of WIDE; x, y: what points */
        bool made( Which which, int n, uint16_t * canvas, uint8_t * to, int & w, int & h, int & x, int & y ) const;
        static bool prepare( Pack & p );

    private:
        static constexpr int ALL = 1 + 7 * 4 + 8 + 3;
        static int at( Which which, int n )
        {
            return which == ARROW ? 0 : which == SCROLLS ? 29 + n : which > SCROLLS ? 37 + which - WAITS : 1 + ( which - MOVES ) * 4 + n;
        }
        Part _part[ALL];
        int16_t _spot[ALL][2];
    };
    /* a layer as a pointer: rows of room, so many of them at most */
    void pointerMade( const Part & p, uint16_t * canvas, uint8_t * to, int room, int rows, int & w, int & h );

    /* ---- the main menu: the whole screen is its own ---- */
    class Front
    {
    public:
        bool open( Pack & p, const World & w, uint8_t * screen, uint16_t * canvas );
        void close();
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void count();
        void point( int x, int y );
        void step( uint32_t ms );
        enum Did : uint8_t { STAYS, SCENARIOS, CAMPAIGNS, STORM, WINDS, TUTORIAL, LOADS, SETTINGS, SCORES, FILM, QUITS };
        Did click( int x, int y );
        enum Key : uint8_t { ENTER = 10, ESC = 27 };
        Did key( uint8_t k ); /* those; 'n', 'l', 'o', 'q' */
        static bool prepare( Pack & p );
        /* for tests */
        const char * wrong() const;
        bool rolls() const
        {
            return _menu.is();
        }
        void plays() /* the menu of a new game is rolled out: what a game's "New Campaign" leads to */
        {
            if ( _r )
                rolled( NEW );
        }
        bool asks() const
        {
            return _ask.is();
        }
        bool tells() const
        {
            return _credits;
        }

    private:
        enum Item : int8_t { NOTHING = -1, NEW, LOAD, NETWORK, OPTIONS, QUIT, ITEMS };
        struct Room
        {
            Part released[ITEMS], lit[ITEMS], back;
            Box text[ITEMS], rights, credits;
            char word[ITEMS][32];
            char right[700];
            Say say;
        };
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Item at( int x, int y ) const;
        Did takes( Item i );
        Did chosen( Scroll::Item i );
        void rolled( Item i );
        void unroll();
        Box menuBox() const;
        Room * _r = nullptr;
        const uint16_t * _picture = nullptr; /* the newest addition's, as large as the screen (loading.h) */
        char * _names = nullptr;       /* the credits, row after row */
        int _rows = 0, _up = 0;
        uint32_t _since = 0;
        Pack * _pack = nullptr;
        const World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small;
        Notice _ask;
        Scroll _menu;
        int8_t _over = NOTHING;
        bool _credits = false;
    };
}
