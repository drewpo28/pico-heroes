/*
 * pico-heroes - see h4.h: the windows of a town's caravans, of who governs it and of its prison (yard.cpp)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    class Yard
    {
    public:
        enum Kind : uint8_t { LORD, MENU, CREATE, VIEW, ARRIVED, CELLS, POST };
        enum Did : uint8_t { STAYS, CLOSES };
        /* town: -1: VIEW of all the player's. Without anything to show it tells so, and is closed after that. The panel was open once. false: lastError */
        bool open( Pack & p, World & w, Panel & panel, Kind k, int town, uint8_t * screen, uint16_t * canvas );
        /* may that window open for the town? false: why not, in the game's words */
        /* CELLS: World::releases() first. POST: World::inn for the town, once it is set */
        static bool may( const World & w, Kind k, int town, char * why, size_t size );
        void close();
        ~Yard()
        {
            close();
        }
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        Did click( int x, int y, bool half = false ); /* half: a group is divided */
        Did ask();                /* the right button */
        Did key( uint8_t k );     /* '\n'; 27; '<', '>' the next place; 'c', 'v', 'm' of the menu; 'b' hires, 'l' loads, 's' sends */
        Did drag( int x, int y ); /* the button is held */
        Did wheel( int by );      /* rows, down */
        Kind kind() const
        {
            return _kind;
        }
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        int spots() const;
        Box spot( int i ) const; /* what may be clicked */

    private:
        static constexpr int ROWS = 6 /* the garrison, the army at the gate, the new caravan; three that are there */, PARTS = 150, PLACES = 100, LINES = 4, LINES_MOST = 7 /* of CELLS */, NEAR_W = 48, NEAR_H = 52, BUTTONS = 24;
        enum Is : uint8_t
        {
            B_OK = 1, B_CANCEL, B_CREATE, B_VIEW, B_ARRIVED, B_FROM, B_TO, B_SEND, B_BACK, B_LOAD, B_LOAD2, B_HALF, B_BUY, B_UP, B_DOWN, B_TO_GATE, B_TO_TOWN, B_IN /* 3 of them */, B_OUT = B_IN + 3 /* the same */,
            B_LINE = B_OUT + 3 /* LINES_MOST */
        };
        struct Button
        {
            Box at;
            const Part *up, *off;
            uint8_t id;
            bool dead;
        };
        struct Line /* a place, a hero, a caravan */
        {
            Box at, map; /* of its picture, of the map about it */
            const Part *back, *what, *flag;
            uint16_t near[NEAR_W * NEAR_H];
            char name[64], state[64], more[64];
            uint8_t bar[3]; /* of 100: what is built */
        };
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Button button[BUTTONS];
            Line line[LINES_MOST]; /* the last one: the town itself */
            const Part *back, *layer[26], *ring[3][3], *lit[3][3], *inset, *seat[2], *thumb, *face[ROWS][STACKS], *large;
            uint32_t place[2][PLACES];
            int16_t days[2][PLACES]; /* 0: not known yet; HELD, NEVER */
            uint16_t who[PLACES];    /* heroes, or caravans */
            Box title, text, track, rowAt[ROWS], labelAt[4], faceAt, days_[3] /* of one line: the number, the word under it, the way */;
            char head[80], words[600], label[4][32];
            Notice notice;
            Say say;
            Deal deal;
        };
        static constexpr int16_t HELD = -1, NEVER = -2;
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( const Stack & s, int size );
        Button * button( Head * h, const char * layer, uint8_t id, const Part * up, const Part * off = nullptr );
        Box box( Head * h, const char * layer );
        bool lay();     /* all of it, for _kind */
        bool lords( Head * h );
        bool menu( Head * h );
        bool creates( Head * h );
        bool views( Head * h );
        bool arrivals( Head * h );
        bool cells( Head * h );
        bool posts( Head * h );
        void purge(); /* the pictures that go with what is chosen */
        void lines(); /* what is in the list there */
        void choose( int i );
        void pictures( Line & l, uint32_t thing );
        int daysTo( int i );
        void tells( const char * text, uint8_t then = 0 );
        void asks( const char * key, uint8_t then );
        Did does( uint8_t id );
        Did after( int choice );
        Did dealt( uint8_t kind, uint8_t answer, const Box & b );
        const Part * bars( int k ) const;
        void sends();
        Did back() /* from a window that MENU opened */
        {
            if ( _from != MENU || _kind == MENU || !turns( MENU ) )
                return CLOSES;
            all();
            return STAYS;
        }
        bool turns( Kind k ); /* it is that window now */
        void scroll( int to );
        Stack stack( int row, int i ) const;
        Box seat( int row, int i ) const;
        bool has( int row ) const; /* its rings are there */
        void row( const Canvas & c, int row ) const;
        void dress(); /* the faces of those in the rings */
        bool dwelling() const; /* what is chosen is none of the towns */
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        Panel * _panel = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small, _tiny, _huge;
        int _town = 0, _origin = -1, _many = 0, _count[2] = {}, _first = 0, _on = 0, _was[2] = {}, _pick = -1, _fixed = 0, _then = 0, _next = 0, _seen = 3, _dx = 0, _dy = 0, _lineX[LINES_MOST] = {}, _lineY[LINES_MOST] = {};
        Kind _kind = MENU, _from = MENU; /* the first one: closing another leads back to MENU, if that was it */
        uint8_t _side = 0; /* of CREATE: 0 the caravan comes from there, 1 it goes there */
        bool _ok = false, _half = false, _two = false, _guest = false; /* _guest: in an ally's town, only the army before the gate, row 1 */
    };
}
