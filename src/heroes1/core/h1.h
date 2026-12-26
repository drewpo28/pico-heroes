/*
 * pico-heroes - Heroes of Might and Magic I: the first game's files, its map and the picture of it. The same code runs on the board
 * and on the PC (host/h1map.cpp), over the platform of HoMM3's core (h3.h). The screen is the game's own: 640 x 480, 256 colours, one
 * palette for everything, so nothing is scaled and nothing is remapped.
 *
 * What the bytes of the files and some numbers of the rules mean was learnt from OpenHeroes1 (github.com/sonchau-dev/openheroes1),
 * Copyright (c) 2026 OpenHeroes1 contributors, MIT licence. The code here is our own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "../../heroes3/core/h3.h"

namespace h1
{
    using h3::alive;
    using h3::bigAlloc;
    using h3::bigFree;
    using h3::lastError;

    inline uint32_t le2( const uint8_t * p )
    {
        return p[0] | p[1] << 8;
    }
    inline uint32_t le4( const uint8_t * p )
    {
        return le2( p ) | le2( p + 2 ) << 16;
    }

    struct Box
    {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        bool empty() const
        {
            return x0 >= x1 || y0 >= y1;
        }
        Box cut( const Box & b ) const
        {
            return { x0 > b.x0 ? x0 : b.x0, y0 > b.y0 ? y0 : b.y0, x1 < b.x1 ? x1 : b.x1, y1 < b.y1 ? y1 : b.y1 };
        }
    };
    struct Canvas /* px is the corner of the box */
    {
        uint8_t * px;
        int stride;
        Box box;
    };

    /* ---- HEROES.AGG: the files lie one after another, the list has only their sizes ---- */
    class Agg
    {
    public:
        bool open( const char * name );
        void close();
        ~Agg()
        {
            close();
        }
        bool has( const char * name ) const
        {
            return find( name ) >= 0;
        }
        uint8_t * load( const char * name, uint32_t & size ) const; /* bigFree() it; nullptr: lastError */
        int count() const
        {
            return _count;
        }
        const char * nameOf( int i ) const
        {
            return _entry[i].name;
        }

    private:
        struct Entry
        {
            char name[16];
            uint32_t at, size;
        };
        int find( const char * name ) const;
        h3::File * _file = nullptr;
        Entry * _entry = nullptr;
        int _count = 0;
    };
    bool paletteRead( const Agg & a, uint8_t to[256][3] );
    constexpr int WATER = 240, WATERS = 5; /* these colours go round: that is how the water moves */

    /* ---- sprites: ICN and its kin ---- */
    struct Frame
    {
        int x, y, w, h;
        const uint8_t * code;
    };
    class Icn
    {
    public:
        bool load( const Agg & a, const char * name );
        void drop();
        ~Icn()
        {
            drop();
        }
        int count() const
        {
            return _count;
        }
        Frame frame( int i ) const;
        bool sound( int i, bool plain ) const; /* its lines fit into it and it ends where the next one begins */
        uint32_t bytes() const
        {
            return _size;
        }

    private:
        uint8_t * _raw = nullptr;
        uint32_t _size = 0;
        int _count = 0;
    };
    void draw( const Canvas & c, const Frame & f, int x, int y ); /* its corner is x + f.x, y + f.y */
    void drawPlain( const Canvas & c, const Frame & f, int x, int y, uint8_t colour ); /* what has only a shape: letters, shadows */

    class Font /* font.icn, smalfont.icn: from the space on */
    {
    public:
        bool load( const Agg & a, const char * name )
        {
            return _icn.load( a, name );
        }
        void drop()
        {
            _icn.drop();
        }
        int width( const char * s ) const;
        void text( const Canvas & c, int x, int base, const char * s, uint8_t colour = WHITE ) const;
        void middle( const Canvas & c, int x, int base, const char * s, uint8_t colour = WHITE ) const /* x: its middle */
        {
            text( c, x - width( s ) / 2, base, s, colour );
        }
        static constexpr uint8_t WHITE = 1;

    private:
        Icn _icn;
    };

    /* ---- a map: always 72 x 72 ---- */
    constexpr int SIZE = 72, TILE = 32, WHOLE = SIZE * TILE;
    struct Cell /* as in the file */
    {
        uint8_t ground;
        uint8_t group1, sprite1; /* the lower picture */
        uint8_t group2, sprite2; /* the upper one */
        uint8_t load_;           /* a mine's cart, over the lower one */
        uint8_t flags;
        uint8_t second;  /* BLOCKED and what is there when the thing is taken away */
        uint8_t kind;    /* from 128 on something to come to */
        uint8_t amount;
    };
    constexpr uint8_t NO_SPRITE = 255, BLOCKED = 0x80;
    enum Flags : uint8_t { FLIP_Y = 1, FLIP_X = 2, MOVES1 = 4, MOVES2 = 8, LOADED = 16, FLAT = 128 };
    enum Group : uint8_t { OBJECTS = 0, MOUNTAINS = 8, TREES, TOWNS_, THINGS, MONSTERS, ARTIFACTS, FLAGS_, GROUPS };
    enum Kind : uint8_t { A_MINE = 129, A_SAWMILL = 160, A_CAVE = 153, A_MONSTER = 154, A_RESOURCE = 157, A_TOWN_GATE = 168, AN_ARTIFACT = 176, ANY_ARTIFACT = 189, ANY_RESOURCE = 190, ANY_MONSTER = 191,
                          A_TOWN = 192, A_CASTLE = 193, MONSTER_1 = 195, MONSTER_4 = 198, A_HERO = 199 };
    enum Side : uint8_t { KNIGHT, SORCERESS, BARBARIAN, WARLOCK, ANY_SIDE }; /* as the pictures go */
    constexpr int CREATURES = 28, TOWNS = 36, MINES = 46, PILE = 61;
    constexpr uint8_t JOINS = 0x80; /* with a monster's amount */

    struct Town
    {
        uint8_t x, y; /* the gate */
        uint8_t side; /* a Side */
        bool castle, start;
    };
    struct Mine
    {
        uint8_t x, y, kind; /* a resource: wood, mercury, ore, sulfur, crystal, gems, gold; 22 and 23 the dragons' city and the lighthouse */
    };

    class Map
    {
    public:
        bool open( const char * name );
        void close();
        ~Map()
        {
            close();
        }
        void begin( uint32_t seed ); /* what is left to chance in the file gets its shape: once */
        Cell & at( const int x, const int y )
        {
            return _cell[x * SIZE + y]; /* the file goes down first */
        }
        const Cell & at( const int x, const int y ) const
        {
            return _cell[x * SIZE + y];
        }
        static bool in( const int x, const int y )
        {
            return x >= 0 && y >= 0 && x < SIZE && y < SIZE;
        }
        const uint8_t * note( int i, uint32_t & size ) const; /* what the author said of a town or a hero; nullptr: nothing */
        int notes() const
        {
            return _notes;
        }
        char name[16], about[124]; /* a campaign's map has none */
        uint8_t difficulty, size;
        bool campaign;
        Town town[TOWNS];
        Mine mine[MINES];
        int towns = 0, mines = 0;

    private:
        void settle(); /* the pass over the cells the game makes before the first day */
        uint32_t chance( uint32_t n );
        uint8_t * _raw = nullptr;
        Cell * _cell = nullptr;
        const uint8_t * _tail = nullptr;
        uint32_t _tailSize = 0, _seed = 1;
        int _notes = 0;
    };

    /* ---- the picture of it, WHOLE x WHOLE ---- */
    class View
    {
    public:
        bool open( const Agg & a, const Map & m );
        void close();
        ~View()
        {
            close();
        }
        void draw( const Canvas & c, uint32_t tick ) const;
        /* what moves in this cell has another picture at this tick than at the one before */
        bool moves( int x, int y, uint32_t tick, Box & b ) const;
        static constexpr int TICK = 128; /* ms */
        mutable uint32_t missing = 0;

    private:
        void layer( const Canvas & c, int x, int y, int which, uint32_t tick ) const;
        void sprite( const Canvas & c, const Icn & i, int n, int x, int y ) const;
        const Map * _map = nullptr;
        Icn _icn[GROUPS], _monster;
        uint8_t * _ground = nullptr;
        int _grounds = 0;
    };

    /* ---- the game's screen, 640 x 480: its frame, a window on the map, the small map, the buttons and what day it is ---- */
    class Show
    {
    public:
        static constexpr int W = 640, H = 480;
        static constexpr Box WINDOW = { 16, 16, 464, 464 }, SMALL = { 480, 16, 624, 160 }, STATUS = { 480, 392, 624, 464 }; /* on the screen */
        static constexpr int VIEW = 448, BAND = 48; /* VIEW * BAND bytes are what is drawn in, fast memory */
        enum Button { NEXT_HERO, MOVE, KINGDOM, END_TURN, OPTIONS, SYSTEM, BUTTONS, NONE = -1 };

        bool open( const Agg & a, const View & v, const Map & m, uint8_t * screen, uint8_t * band );
        void close();
        ~Show()
        {
            close();
        }
        void all(); /* everything anew */
        void go( int x, int y ); /* the corner of the window in the map's picture; what is still on the screen is moved */
        void step( uint32_t tick ); /* what moves by itself */
        void press( int button ); /* it looks pressed, the others do not */
        void day( int n ); /* from 1 on */
        int x() const
        {
            return _x;
        }
        int y() const
        {
            return _y;
        }
        static int buttonAt( int x, int y );
        static bool inWindow( const int x, const int y )
        {
            return x >= WINDOW.x0 && y >= WINDOW.y0 && x < WINDOW.x1 && y < WINDOW.y1;
        }
        static bool smallAt( int x, int y, int & toX, int & toY ); /* where go() leads from a point of the small map */
        uint32_t redrawn = 0; /* cells, by step() */

    private:
        void part( const Box & b ); /* of the window, 0 to VIEW */
        void small();
        void smallMake(); /* the ground, the towns and the mines */
        void button( int i );
        void status();
        const Agg * _agg = nullptr;
        const View * _view = nullptr;
        const Map * _map = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr;
        uint8_t * _small = nullptr; /* a colour for each cell */
        Icn _buttons, _radar, _stone, _sun;
        Font _font, _little;
        int _x = 0, _y = 0, _pressed = NONE, _day = 1;
        uint32_t _tick = 0;
    };
}
