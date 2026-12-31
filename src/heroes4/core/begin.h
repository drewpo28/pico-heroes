/*
 * pico-heroes - see h4.h: what one chooses before a game (begin.cpp): the list of the maps, then who plays what, and how hard it is. The game's own windows.
 * What is on the card is found by who opens them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    struct MapCard /* a map in the list, or a folder with others */
    {
        char file[112]; /* its name, with the ending */
        char name[56];
        uint16_t size;
        uint8_t level, players, humans, teams, needs /* the addition, 0..2 */;
        bool folder, many;
    };

    /* the whole screen is its own */
    class Begin
    {
    public:
        static constexpr int MOST = 250;
        using List = int ( * )( const char * folder, MapCard * to, int most ); /* file and folder of each; how many */
        /* folder: where the maps are; file: which is proposed, with the folder in it, and how it was played */
        bool open( Pack & p, const World & w, const char * folder, List list, const char * file, const Setup & how, void ( *done )( uint32_t, uint32_t ), uint8_t * screen, uint16_t * canvas );
        void close();
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void count(); /* the colours of both pages */
        void point( int x, int y );
        void drag( int x, int y ); /* the button is held */
        enum Did : uint8_t { STAYS, LEAVES, LOADS /* a saved game is wanted */, BEGINS };
        Did click( int x, int y, uint32_t ms );
        void ask( int x, int y );
        void tells( const char * key, const char * otherwise = "" ); /* a window with those words of the game, or these */
        enum Key : uint8_t { UP = 1, DOWN, EARLIER, LATER, LEFT, RIGHT, BACK = 8, ENTER = 10, ESC = 27 };
        Did key( uint8_t k ); /* those; 'l': a saved game, 'g': the guards; letters where a name is typed */
        bool types() const /* a person's name: the keys are its letters */
        {
            return _typing >= 0;
        }
        void wheel( int by );
        const char * file() const /* with the folder in it */
        {
            return _r->path;
        }
        const Setup & setup() const
        {
            return _how;
        }
        static bool prepare( Pack & p );
        /* for tests */
        const char * wrong() const;
        int maps() const
        {
            return _many;
        }
        const MapHead & head() const
        {
            return _r->head;
        }
        bool second() const
        {
            return _options;
        }

    private:
        static constexpr int LINES = 10;
        enum Column : uint8_t { TITLE, SIZE, LEVEL, PLAYERS_, HUMANS, ALLIES, TYPE, COLUMNS };
        enum Word : uint8_t { W_TITLE, W_LOAD, W_CANCEL, W_NEXT, W_BACK, W_BEGIN, W_NAME, W_COLOR, W_ALIGNMENT, W_HUMAN, W_TEAM, W_PLAYER, W_COMPUTER, W_WINS, W_LOSES, W_USUAL_WIN, W_USUAL_LOSS, W_MOVE, W_REMAIN, W_EASY, W_LAST = W_EASY + 4, WORDS };
        enum Button : uint8_t { NONE_, B_FIRST, B_SECOND, B_THIRD, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_GUARDS, B_COLUMN, B_KIND = B_COLUMN + COLUMNS /* two for each player */, B_MAN = B_KIND + 2 * PLAYERS, B_NAME = B_MAN + PLAYERS /* of a person: it is typed there */, B_LINE = B_NAME + PLAYERS };
        struct Room
        {
            MapCard card[MOST];
            Part back, grid, rule, story, head_[COLUMNS][2], button, bar[4], level[5], type[6];                                        /* of the first page */
            Part field, name_, guards[2], left, right, square, hard[5], flag[PLAYERS], kind[TOWNS + 1], team[PLAYERS], arrows[2], check[2]; /* of the second */
            Box line[LINES], place[2][3], words, track, about;
            Box title[4], name, flagAt, kindAt, teamAt, manAt, row[PLAYERS], wins, tale, mark, hardAt, moves;
            char word[WORDS][64];
            MapHead head;
            MapWords told;
            Say say;
            char folder[200], path[340];
        };
        void list(); /* what is in the folder */
        void sort();
        void draw( const Canvas & c ) const;
        void drawList( const Canvas & c ) const;
        void drawOptions( const Canvas & c ) const;
        void paint( const Box & b );
        Box boxOf( int button ) const;
        Box guardsBox() const; /* where the words under the guards' button may stand: two rows */
        Box thumbBox() const;
        int at( int x, int y ) const;
        void choose( int i );
        void scroll( int to );
        Did takes(); /* what is chosen: the next page, or a folder */
        void harder( int by );
        void turnKind( int player, int by );
        void turnMan( int player );
        void first(); /* of the persons: he begins */
        bool open_( int player ) const; /* there is something to choose of its towns */
        int seat( int row ) const; /* the player in that row, -1 */
        Box nameBox( int row ) const; /* where its name is written */
        void typed( int player ); /* whose name is typed now, -1 */
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const World * _world = nullptr;
        List _list = nullptr;
        void ( *_done )( uint32_t, uint32_t ) = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small, _tiny;
        Notice _ask;
        Setup _how;
        bool _options = false, _dragging = false, _back = false;
        uint8_t _by = TITLE;
        int8_t _typing = -1; /* the player whose name is typed */
        int _many = 0, _first = 0, _chosen = -1, _root = 0;
        uint32_t _clicked = 0;
    };
}
