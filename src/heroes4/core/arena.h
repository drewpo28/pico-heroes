/*
 * pico-heroes - see h4.h and battle.h: a battle as it is seen and played (arena.cpp, results.cpp). The game's picture of the field is 1180 x 1024
 * and is shown on 692 x 600 of 800 x 600; here all of that is 4/5 as large, so what stands there is 15/32 of its size.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "film.h"
#include "battle.h"
#include "detail.h"

namespace h4
{
    class Arena
    {
    public:
        static constexpr int NUM = 15, DEN = 32, FIELD_W = 554 /* of the screen; then the panel */, LAND_WIDE = 600;
        static constexpr uint32_t RING_ = 1280 * 1024;
        struct Foe
        {
            Battle::Side army;
            uint8_t player = NOBODY; /* its colour */
            bool mine = false;       /* the player leads it, else the computer */
            uint8_t walls = 0, kind = 0; /* of the second one: World::Host */
        };
        /* own: a file for the figures alone. view: awake; it lends all of its memory, but for what is always there, and is at rest then */
        bool open( Pack & own, Pack & p, View & view, const Map & map, World & world, const Foe & first, const Foe & second, const Spot & at, bool sea, uint32_t seed, uint8_t * screen, uint16_t * canvas );
        void close();
        void count() const; /* what comes later, for the palette; and all() counts what is there */
        void all();
        bool step( uint32_t ms ); /* everything that moves; false: the battle is over and was played to its end: then results() */
        void point( int x, int y );
        void hint( int x, int y, bool held, char * to, uint32_t room ); /* World::advice() */
        void click( int x, int y );
        bool key( uint8_t letter ); /* 'w', 'd', 'a', 'm', '\n', 27; false: it means nothing here */
        /* the window at the end: then only all(), point() and click(), until leaves() */
        bool results();
        void film( uint32_t ms ); /* while they are seen: ms goes on whatever the game's pace */
        bool leaves() const
        {
            return _leaves;
        }
        const Battle & battle() const
        {
            return _battle;
        }
        bool opens() /* once: the player wants the book of who acts; then choose() */
        {
            const bool is = _opens;
            _opens = false;
            return is;
        }
        bool sets() /* once: the player wants the settings */
        {
            const bool is = _sets;
            _sets = false;
            return is;
        }
        bool ask( int x, int y ); /* the right button: the window about who stands there; true: it did something */
        void wheel( int by );
        bool asks() const /* a window is open over the field */
        {
            return _r && ( _r->notice.is() || _r->detail.is() );
        }
        void rush(); /* the computer leads both sides, and nothing is shown: once more until it is over */
        void choose( int spell, int how = -1 /* Battle::Pays */ ); /* it is cast, or its target is asked for */
        int won() const /* the side, -1 */
        {
            return _battle.over() == Battle::FIRST_WON ? 0 : _battle.over() == Battle::SECOND_WON ? 1 : -1;
        }
        /* the game's pointer: its number, and its picture in the palette, 255: nothing there; x, y: what points */
        int pointer() const
        {
            return _pointer;
        }
        bool pointerRead( int which, uint8_t * to, int room, int & w, int & h, int & x, int & y );
        static bool prepare( Pack & p );
        void runs( const bool is ) /* the computer leads both sides, for tests */
        {
            _auto = is ? 3 : 0;
        }
        bool plays() const /* something is shown that was done */
        {
            return _battle.acts() > 0;
        }
        uint32_t missing = 0, offered = 0, slowest = 0; /* pictures; how often the player was told to give up; ms of the computer's thoughts */
        uint32_t cramped = 0; /* there was no memory for so many movements of a figure: it stands still */
        const char * wrong() const;        /* for tests */

    private:
        enum Doing : uint8_t { STAND, IDLE, FIDGET, SETS_OFF, WALKS, STOPS, MELEE, RANGED, FLINCH, DIES, GUARDS, CONJURES, DOINGS };
        enum { MODELS = Battle::FIGHTERS, THINGS = 320, FLOATS = 24, MARKS = 24, PARTS = 144, MISSILES = 3, SHOT_KINDS = 10, GLOWS = 20, LIGHTS = 48, FIELD = Battle::FIGHTERS /* where the things begin in order */ };
        enum Button : uint8_t { CAST, DEFEND, WAIT, HAND, AUTO, OPTIONS, RETREAT, SURRENDER, BUTTONS };
        struct Model /* of a figure */
        {
            uint32_t name;
            uint8_t foot, fps[DOINGS], key[DOINGS];
            int16_t high, x, y;
            uint16_t length[3];
            int16_t from[DIRECTIONS][3]; /* where a missile leaves it: cells by 16, pixels up */
            uint32_t sequence[DOINGS][DIRECTIONS];
            Head * head[DOINGS][DIRECTIONS];
        };
        struct Seen /* as it is drawn */
        {
            Head * head = nullptr;
            int16_t x = 0, y = 0, frame = 0;
            bool operator==( const Seen & o ) const
            {
                return head == o.head && x == o.x && y == o.y && frame == o.frame;
            }
        };
        struct Look /* of a Fighter */
        {
            int8_t model;
            uint8_t doing, facing, lit; /* lit: the frame of its label, 0: it does not act */
            bool dead, there; /* there: it can be seen at all */
            uint32_t since, till; /* what it does; till: 0, it goes on */
            float row, column;
            int16_t up; /* on a tower */
            int32_t many, hits; /* as they are told: the acts that are not played yet are not in them */
            /* a walk */
            int16_t from, steps;
            float length, part[3];
            uint16_t time[3];
            Seen seen;
            int16_t labelX, labelY;
        };
        struct Float /* words that go up */
        {
            uint32_t since;
            int16_t x, y, up;
            const Part * icon;
            uint16_t colour;
            bool on;
            char s[16];
        };
        struct Missile
        {
            bool on, arcs;
            int8_t model;
            uint8_t facing;
            uint32_t since, till;
            float from[3], to[3]; /* row, column, up */
            Seen seen;
        };
        struct Glow /* a spell on somebody, or where it bursts */
        {
            bool on;
            uint32_t since, till;
            float row, column;
            int16_t up;
            int8_t model; /* -1: an animation of the game's, else one of the figures */
            uint8_t doing, facing, fps;
            Head * head;
            Seen seen;
        };
        struct Thing_ /* an obstacle */
        {
            Head * head;
            int16_t x, y, depth;
            int16_t x0, x1; /* what of it is shown: a wall goes in strips, each as deep as it stands */
            bool same;      /* the head is another one's */
            uint8_t part;   /* Fort::Kind + 1; 0: not of the walls */
            int8_t tower;
        };
        struct Door /* the gate as it is seen */
        {
            Head * head[4]; /* broken, badly, a little, whole */
            int16_t thing, left;
            uint8_t fps, moves; /* 1 it opens, 2 it shuts */
            bool open;
            uint32_t since;
        };
        struct Room
        {
            Reel reel; /* in the window after the battle */
            Box screenOfFilm;
            Model model[MODELS + SHOT_KINDS];
            Look look[Battle::FIGHTERS];
            Float rise[FLOATS];
            Missile missile[MISSILES];
            Glow glow[GLOWS];
            Head * light[LIGHTS];
            uint32_t lightOf[LIGHTS];
            Thing_ thing[THINGS];
            Door door;
            Fort fort;
            uint16_t behind[CANVAS];
            int16_t order[MODELS + THINGS];
            Head *mark[2][8], *label[2];
            Part part[PARTS];
            uint32_t id[PARTS];
            uint8_t reach[Battle::SIZE * Battle::SIZE / 8 + 1];
            Say say;
            Notice notice;
            Detail detail; /* about one who fights */
            char words[1000], title[40], won[24], lost[24], losses[2][24];
            char deed[64]; /* what is done now stands beside the buttons */
            uint32_t deedTill;
            uint8_t deedOf, deedRank, doer; /* whose it is; the greater goes before; who is on the move */
        };
        int model( const char * name );
        bool ringOpen(); /* as large as there is room for */
        Head * figure( uint32_t hash, uint32_t before = 0 ); /* of the game's file: also when there is little memory left */
        Head * head( Model & m, int doing, int facing );
        bool figures();
        bool scatter( const Map & map, const Spot & at );
        bool land( View & view, const Spot & at );
        bool walls();
        int upAt( int foot, float row, float column ) const; /* pixels, on a tower */
        Seen doorAt( uint32_t ms ) const;
        uint32_t doorLasts() const;
        bool lies() const /* the gate: one walks over it */
        {
            return _r->door.left <= 0 || ( _r->door.open && !_r->door.moves );
        }
        void rises( int x, int y, const char * icon, const char * s, uint32_t ms, uint16_t colour = 0xFFFF );
        bool hit( const Seen & s, int x, int y );
        int wallAt( int x, int y ); /* a thing: a tower or the gate, -1 */
        const Part * part( const char * group, const char * name );
        const Part * part( const char * group, uint32_t name );
        void show( const Canvas & c, const Box & clip, const Seen & s, What what );
        void draw( const Canvas & c );
        void ground( const Canvas & c ) const;
        void panel( const Canvas & c );
        void window( const Canvas & c );
        void paint( Box b );
        void mark( const Box & b );
        void paintMarks();
        void put( const Canvas & c, const Part * p, int x, int y, const Box * clip = nullptr ) const;
        void middle( const Canvas & c, const Font & f, const Box & in, const char * s, uint16_t colour = 0xFFFF ) const;
        Seen seenAt( const Model & m, Head * h, float row, float column, float up, int frame ) const;
        void place( float row, float column, float up, int & x, int & y ) const;
        void start( int who, Doing d, uint32_t ms, bool once );
        uint32_t lasts( Model & m, int doing, int facing );
        void ready( Model & m, int doing, int facing, uint32_t & room ); /* its pictures are read before it is seen */
        void readies(); /* while the player thinks: one movement more is unpacked */
        int16_t _readied = 0;
        uint32_t _rests = 0; /* since when the mouse does */
        bool busy( int who ) const;
        void voice( int who, const char * does );
        void doorSounds( const char * does ) const;
        uint32_t _walker = 0; /* the sound of who walks */
        void play( uint32_t ms );
        void begin( const Act & a, uint32_t ms );
        void launch( const Act & a, uint32_t from, const char * what = nullptr );
        int nameOf( char * to, size_t room, uint16_t what ) const; /* of its figure */
        int comes( uint16_t what );                               /* the feet of a creature that a spell calls */
        Glow * glows( float row, float column, uint32_t from );
        void glow( int who, const char * word, uint32_t from );
        void bursts( const char * figure, int doing, int facing, float row, float column, uint32_t from );
        void casts( const Act & a, uint32_t ms );
        void mind( int spell ); /* the player is to say where, -1: no more */
        int corpse( int x, int y ) const;
        void move( Look & l, uint32_t ms );
        void rise( int who, const char * icon, const char * s, uint32_t ms );
        void tells( int who, const char * key, uint32_t ms, int spell = -1 );
        void deed( int who, const char * s, uint32_t ms, int rank = 2 );
        void turns();
        void aim();
        void reach( bool is );
        int under( int x, int y );
        bool ours() const;
        void does();
        void retreats( bool pays );
        bool yields();                                /* the computer gives up, or asks for it, or tells the player to when it leads on for them */
        bool offers( int side, bool pays, const char * text );
        void says( const char * text, Say::Kind kind, int pays = -1 /* the side that pays _cost to leave: the game's window of a surrender */ ); /* over the field */
        void left( int side, Stack ( &to )[STACKS] ) const; /* who is still there of an army */
        const char * barred( int side, bool pays, int & town, int32_t & cost ); /* why it cannot leave: the text's name, nullptr */
        void answer( int choice );
        void tellsNoMore(); /* the window about a fighter goes */
        static Box boxOf( const Seen & s )
        {
            return s.head ? Box{ s.head->x0, s.head->y0, s.head->x1, s.head->y1 }.moved( s.x, s.y ) : Box{};
        }
        Box floatAt( const Float & f ) const;
        Box labelAt( const Look & l ) const;
        Box buttonAt( int i ) const;
        bool dead( int button ) const;
        void redraw() /* the panel */
        {
            mark( { FIELD_W - 24, 0, SHOW_W, SHOW_H } );
        }
        Battle _battle;
        Pack *_own = nullptr, *_pack = nullptr;
        World * _world = nullptr;
        Room * _r = nullptr;
        Ring _ring;
        Foe _foe[2];
        uint16_t * _land = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _large;
        uint32_t _late = 0; /* so long windows about the fighters stood there: nobody moved */
        uint32_t _chance = 1, _now = 0, _hold = 0, _fidget = 0;
        int _models = 0, _things = 0, _next = 0, _marks = 0, _acts = -1, _state = -1, _x = 0, _y = 0;
        int _pointer = 0, _button = -1, _target = -1, _row = 0, _column = 0, _do = 0;
        int _spell = -1, _first = -1; /* what the player casts, and on whom, when there is more to choose */
        enum Asked : uint8_t { NOTHING, LEAVES, PAYS, BEGS, FORCES, OFFERS } _asks = NOTHING; /* BEGS: the computer wants to surrender; FORCES: nobody asks; OFFERS: the player is told to surrender */
        int32_t _cost = 0;
        uint8_t _gave = 0; /* a bit for each side that has been thought about */
        Box _mark[MARKS] = {};
        uint8_t _auto = 0; /* bits of the sides the computer leads on for */
        int leads() const; /* the side whose person has the buttons */
        bool _hand = false, _shade = false, _leaves = false, _ends = false, _opens = false, _sets = false, _lent = false;
    };
}
