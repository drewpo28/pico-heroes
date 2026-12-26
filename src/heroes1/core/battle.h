/*
 * pico-heroes - Heroes of Might and Magic I: a battle. Battle knows the rules and nothing of pictures: what happens it writes down as a
 * row of beats (Script), and Arena plays them. So the PC can fight thousands of battles without a screen.
 *
 * The rules, the creatures' numbers, the computer's play and the places of everything on the screen are those of the original as
 * OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence,
 * ../LICENSE.openheroes1. The code here is our own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h1.h"

namespace h1
{
    /* ---- the field: 7 x 5 cells, each second row half a cell to the right ---- */
    constexpr int COLS = 7, ROWS = 5, FIELD = COLS * ROWS;
    constexpr int STEP_X = 78, STEP_Y = 80, FEET_X = 66, FEET_Y = 139;
    inline int feetX( const int cell )
    {
        return FEET_X + cell % COLS * STEP_X + ( cell / COLS & 1 ) * STEP_X / 2;
    }
    inline int feetY( const int cell )
    {
        return FEET_Y + cell / COLS * STEP_Y;
    }
    int beside( int cell, int dir ); /* 0 up right, 1 right, 2 down right, 3 down left, 4 left, 5 up left; -1: beyond the field */

    enum Spell : uint8_t { NO_SPELL, BLIND, PARALYZED };
    constexpr int MOST_UNITS = 2 * STACKS;

    /* ---- what happens, one after another ---- */
    struct Beat
    {
        enum What : uint8_t { SAY, MORALE, LUCK, WALK, FLY, SWING, SHOT, HURT, GROW, SPELL, REST, PAUSE };
        struct Hit
        {
            int8_t who;
            bool fell; /* some of them, so there is blood */
            int16_t many; /* how many are left */
        };
        uint8_t what;
        int8_t who, at; /* at: the other one */
        uint8_t n; /* of path or hit; SWING: 1 if he reaches the one behind too */
        bool good; /* MORALE, LUCK */
        int16_t many; /* GROW: how many there are now; PAUSE: ms; SPELL: a Spell */
        union
        {
            int8_t path[FIELD]; /* the cells, the first one not */
            Hit hit[8];
            char text[104];
        };
    };
    struct Script
    {
        static constexpr int MOST = 40;
        Beat * beat = nullptr; /* nullptr: nobody looks */
        int n = 0;
        Beat * add( Beat::What what, int who = -1, int at = -1 );
        __attribute__( ( format( printf, 2, 3 ) ) ) void say( const char * fmt, ... );
    };

    struct Action
    {
        enum What : uint8_t { PASS, MOVE, STRIKE, SHOOT, FLEE } what = PASS;
        int8_t to = -1; /* the cell he goes to first; -1: he stays */
        int8_t at = -1; /* whom */
    };

    struct Unit
    {
        uint8_t kind, side;
        int8_t slot; /* of the army; -1: a part of a wandering stack */
        int8_t cell; /* of his feet; a wide one takes the next towards the enemy too */
        int16_t many, first, top; /* top: the hit points of the first of them */
        int16_t shots;
        bool answered, spent, acted, again;
        uint8_t spell;
        int8_t rounds, roll; /* roll -1: the least damage */
        const Breed & breed() const
        {
            return BREED[kind];
        }
        bool wide() const
        {
            return breed().can & WIDE;
        }
        int front() const /* the other cell of a wide one, the same of the others */
        {
            return wide() ? cell + ( side ? -1 : 1 ) : cell;
        }
        bool able() const
        {
            return many > 0 && !spell && !spent && !acted;
        }
    };

    class Battle
    {
    public:
        struct Army
        {
            const Hero * hero = nullptr; /* nullptr: monsters */
            bool computer = false;
            uint8_t kind = 0;
            int many = 0; /* of the monsters */
            const Stack * guards = nullptr; /* instead of them: those of a town, STACKS of them */
        };
        void open( const Army & attacker, const Army & defender, uint32_t seed );
        void block( int cell )
        {
            _blocked |= uint64_t( 1 ) << cell;
        }
        static constexpr int OVER = -1, FROZEN = -2;
        int next( Script & s ); /* who acts now; OVER; FROZEN: one had no courage, ask again */
        Action choose( int who ) const; /* what the computer does with him */
        bool can( int who, const Action & a ) const;
        void act( int who, const Action & a, Script & s );
        int wayOf( int who, int to, int8_t path[FIELD] ) const; /* the cells he goes over; how many */
        int dirOf( int who, int at ) const; /* in which he strikes him; 6, 7: a wide one straight up or down */
        int winner() const; /* -1: not yet */
        int32_t experienceFor( int side ) const;
        void survivors( int side, Stack to[STACKS] ) const; /* each in its place; monsters are one stack again, the first */

        int units() const
        {
            return _units;
        }
        const Unit & unit( const int i ) const
        {
            return _unit[i];
        }
        const Army & army( const int side ) const
        {
            return _army[side];
        }
        bool computer( const int side ) const
        {
            return _army[side].computer || !_army[side].hero;
        }
        int unitAt( int cell ) const; /* -1: none */
        bool touch( int a, int b ) const;
        bool pressed( int who ) const; /* an enemy stands beside him */
        bool shoots( int who ) const /* now */
        {
            return _unit[who].shots > 0 && !pressed( who );
        }
        uint64_t reach( int who ) const; /* the cells his feet can go to */
        int moraleOf( int who ) const;
        int luckOf( int who ) const;
        int attackOf( int who ) const;
        int defenseOf( int who ) const;
        bool fled() const
        {
            return _fled >= 0;
        }
        int rounds() const
        {
            return _round;
        }

    private:
        struct Search /* all the ways of one, in the order in which the original finds them */
        {
            int8_t dist[FIELD], from[FIELD], order[FIELD];
            int n;
        };
        struct Few /* some of the units, the best first */
        {
            int8_t who[MOST_UNITS];
            int n = 0;
        };
        void search( int who, Search & s ) const;
        uint64_t taken( int but ) const;
        bool fits( const Unit & u, int cell, uint64_t held ) const;
        bool touches( const Unit & u, int cell, int other ) const; /* u standing in cell, one other cell */
        bool touches( const Unit & u, int cell, const Unit & to ) const;
        int besideAt( int who, int at, const Search & s ) const; /* -1: there is no way to him */
        int landing( int who, int at ) const;
        int along( int who, int goal, const Search & s ) const; /* as far as he comes today */
        int nearest( int who, const Few & f ) const;
        void sort( Few & f, bool lowest ) const;
        bool strikeFirst( int who, const Few & f, const Search & s, Action & a ) const;
        Action engage( int who, const Action & a, const Search & s ) const;
        bool walkTo( int who, int at, const Search & s, Action & a ) const;
        Action walkOn( int who, const Few * const order[3], const Search & s ) const;
        bool guards( int who ) const;
        int32_t worth( int who ) const;

        struct Blow
        {
            int damage, killed;
            bool tried, worked, halved, cast;
        };
        uint32_t chance( uint32_t n );
        void clear( Unit & u );
        int hurt( Unit & u, int damage );
        int rollLuck( int who );
        Blow blow( int who, int at, bool hand, int luck, bool spells );
        int strikeFrom( const Unit & u, int dir ) const;
        int strikeTo( const Unit & u, int dir ) const;
        int strikeDir( const Unit & u, const Unit & at ) const;
        int behind( const Unit & u, int dir ) const;
        bool swing( int who, int at, int second, Script & s ); /* true: something has worked, so there is no answer */
        void shoot( int who, int at, Script & s );
        void exchange( int who, int at, Script & s );
        void round();

        Army _army[2];
        Unit _unit[MOST_UNITS];
        int _units = 0, _now = -1, _last = 1, _speed = 4, _round = 0, _fled = -1;
        int _mixed[2] = {}; /* the morale of who is in an army */
        bool _first = true, _more = false; /* more: high morale, and he goes on */
        uint64_t _blocked = 0;
        uint32_t _seed = 1;
    };
    static_assert( FIELD <= 64, "a bit for each cell" );

    /* ---- the picture of it, and what the mouse does there ---- */
    class Arena
    {
    public:
        static constexpr int W = 640, H = 480, BAR = 460, SKY = 102;
        struct Field /* where it is */
        {
            uint8_t ground = GRASS;
            bool woods = true; /* more trees than mountains around */
        };
        static Field fieldAt( const Map & m, int x, int y );
        bool open( const Agg & a, Battle & b, const Field & f, uint32_t seed, uint8_t * screen, uint8_t * band, int bandSize );
        void close();
        ~Arena()
        {
            close();
        }
        void all();
        void step( uint32_t ms );
        bool over() const /* the last window too */
        {
            return _over;
        }
        int pointer( int x, int y ); /* a picture of cmbtmous.icn, its middle there; -1: the arrow. The bar says what a click does */
        void click( int x, int y, bool right = false );
        void let( int x, int y ); /* the button is up */
        void hold( int x, int y ); /* it is down, and the mouse is there now */
        void key( uint8_t k ); /* Enter, Esc, space, a letter as a capital */
        bool automatic = false; /* the computer plays for me too */
        int pace = 1; /* so many times as fast */
        uint32_t redrawn = 0; /* points */

    private:
        struct Look /* one unit as it is seen now */
        {
            int16_t x, y, many;
            int8_t bank; /* STAND, WALK, SHOOT */
            int8_t body, over, shade; /* -1: none */
            uint8_t mirror, there, high, tag, row, spell, hue; /* tag: how many they are; hue: the colour of its outline */
            uint8_t cell;
        };
        static_assert( sizeof( Look ) == 18, "compared byte by byte" );
        struct Thing /* an effect, or what is shot; its corner */
        {
            int16_t x, y;
            const Icn * icn; /* nullptr: none */
            int16_t frame, mirror;
        };
        enum { STAND, WALK, SHOOT, BANKS };
        enum { NO_PANE, INFO, OPTIONS, ASK, RESULT };
        struct Bank
        {
            int kind = -1;
            Icn icn[BANKS];
        };
        const Icn & pictures( int who, int bank ) const;
        Look stand( int who, bool left ) const;
        void rest( int who );
        void wince( int who );
        void begin( const Beat & b );
        bool play( const Beat & b, int t ); /* true: it is done */
        bool move( const Beat & b, int t );
        void effect( int slot, int who, const Icn & icn, int frame );
        void turn( uint32_t ms );
        void perform( const Action & a );
        void outlines();
        Box boxOf( int who, const Look & l ) const;
        static Box boxOf( const Thing & t );
        void unit( const Canvas & c, int who ) const;
        void tent( const Canvas & c, int side ) const;
        void draw( const Canvas & c ) const;
        void part( Box b );
        void touch( const Box & b );
        void update();
        void bar();
        void say( const char * s );
        __attribute__( ( format( printf, 2, 3 ) ) ) void hint( const char * fmt, ... );
        void hintOf( int who, const Action & a );
        static int cellAt( int x, int y );
        Action aim( int x, int y, int & sword ) const;
        int tentAt( int x, int y ) const;
        void paneOpen( int pane, int who = 0 );
        void paneClose();
        void paneDraw( const Canvas & c ) const;
        int paneButtonAt( int x, int y ) const;
        Box paneButtonBox( int i ) const;
        void paneAct( int button );
        void result( const Canvas & c ) const;

        const Agg * _agg = nullptr;
        Battle * _battle = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr, * _back = nullptr, * _picture = nullptr, * _panorama = nullptr;
        uint8_t _dark[256];
        int _bandSize = 0, _mine = 0;
        Bank _bank[MOST_UNITS];
        int8_t _of[MOST_UNITS];
        Icn _bar, _tent, _things, _spells, _hits[5], _magic[2], _birds[2], _lucks[2], _pane1, _pane2, _pane3;
        Font _font, _little;
        Message _message;
        Script _script;
        int _beat = 0, _acting = -1, _glow = -1;
        bool _playing = false, _over = false, _waiting = false, _begun = false;
        uint32_t _ms = 0, _since = 0, _hold = 0;
        Look _look[MOST_UNITS], _was[MOST_UNITS];
        Thing _thing[9], _thingWas[9];
        bool _left[MOST_UNITS];
        int8_t _cell[MOST_UNITS];
        int16_t _many[MOST_UNITS];
        uint8_t _spell[MOST_UNITS];
        struct
        {
            int cell, frame;
        } _obstacle[3];
        int _obstacles = 0;
        char _text[104];
        int _pane = NO_PANE, _paneWho = 0, _pressed = -1, _barPressed = -1, _tick = 0;
        Box _paneBox, _dirt[24];
        int _dirts = 0;
    };
}
