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
    constexpr int WALL = 4, WHOLE_WALL = 2; /* in a siege the wall stands in this column, each part of it holds two hits; who defends is on the right */
    int beside( int cell, int dir ); /* 0 up right, 1 right, 2 down right, 3 down left, 4 left, 5 up left; -1: beyond the field */

    constexpr int MOST_UNITS = 2 * STACKS;

    constexpr bool harms( const int spell ) /* what cure takes away */
    {
        return spell == SLOW || spell == CURSE || spell == BLIND || spell == PARALYZE || spell == BERSERK;
    }

    /* ---- what happens, one after another ---- */
    struct Beat
    {
        /* MAGIC: a spell comes over all of hit[], and after it each has the effect that .many says; AREA: it goes down on cell `at`, or
           everywhere; JUMP: who is in cell `at` now; CALM: an effect of his is over; STONE: the catapult hits the wall in row `at`, of
           which .many is left; BOLT: the tower shoots at him */
        enum What : uint8_t { SAY, MORALE, LUCK, WALK, FLY, SWING, SHOT, HURT, GROW, MAGIC, AREA, JUMP, CALM, STONE, BOLT, REST, PAUSE };
        struct Hit
        {
            int8_t who;
            bool fell; /* some of them, so there is blood */
            int16_t many; /* how many are left; MAGIC: his Spell */
        };
        uint8_t what;
        int8_t who, at; /* at: the other one */
        uint8_t n; /* of path or hit; SWING: 1 if he reaches the one behind too */
        bool good; /* MORALE, LUCK; MAGIC: a blow has done it; SAY: a spell was resisted */
        int16_t many; /* GROW: how many there are now; PAUSE: ms; HURT: a Fire; MAGIC, AREA: the Spell */
        union
        {
            int8_t path[FIELD]; /* the cells, the first one not */
            Hit hit[MOST_UNITS];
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
        enum What : uint8_t { PASS, MOVE, STRIKE, SHOOT, FLEE, YIELD } what = PASS;
        int8_t to = -1; /* the cell he goes to first; -1: he stays */
        int8_t at = -1; /* whom */
    };
    struct Cast
    {
        uint8_t spell = NO_SPELL;
        int8_t at = -1; /* on whom */
        int8_t to = -1; /* the cell: of an area, or where he appears */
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
        uint8_t rounds;
        int8_t roll; /* -1: the least damage, 1: the most */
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
        bool asleep() const
        {
            return spell == BLIND || spell == PARALYZE;
        }
        bool able() const
        {
            return many > 0 && !asleep() && !spent && !acted;
        }
        int speed() const /* now */
        {
            return spell == HASTE ? 4 : spell == SLOW ? 1 : breed().speed;
        }
        bool flies() const
        {
            return breed().can & FLIES && spell != SLOW;
        }
        bool closed() const /* to all magic */
        {
            return breed().can & IMMUNE || spell == ANTI_MAGIC;
        }
    };

    class Battle
    {
    public:
        struct Army
        {
            Hero * hero = nullptr; /* nullptr: monsters. What he casts is gone from his book */
            bool computer = false;
            bool flees = false; /* the computer's hero may: there is a town he can be hired in again */
            uint8_t kind = 0;
            int many = 0; /* of the monsters */
            const Stack * guards = nullptr; /* instead of them: those of a town, STACKS of them */
            Keep keep; /* of who is attacked */
            int32_t purse = 0; /* the gold his player has to buy himself off with */
        };
        void open( const Army & attacker, const Army & defender, uint32_t seed );
        void block( int cell )
        {
            _blocked |= uint64_t( 1 ) << cell;
        }
        static constexpr int OVER = -1, FROZEN = -2, FIRED = -3;
        int next( Script & s ); /* who acts now; OVER; FROZEN: one had no courage, FIRED: the catapult or the tower was first: ask again */
        bool siege() const
        {
            return _army[1].keep.walls;
        }
        int wall( const int row ) const /* how many hits it holds still */
        {
            return _wall[row];
        }
        Action choose( int who ) const; /* what the computer does with him */
        bool can( int who, const Action & a ) const;
        void act( int who, const Action & a, Script & s );

        /* magic: one spell a round for each side, in the turn of one of its creatures, which goes on after it */
        enum Aim : uint8_t { NO_AIM, ON_MINE, ON_ENEMY, ON_CELL, ON_JUMP }; /* ON_JUMP: one of mine, and then a cell */
        static Aim aimOf( int spell );
        bool castDone( const int side ) const
        {
            return _cast[side];
        }
        bool canCast( int side, const Cast & c ) const;
        bool canAim( int side, const Cast & c ) const; /* and somebody who plays may choose that: he does not waste it */
        int jumpTo( int who, int cell ) const; /* where his feet are when he appears there; -1: no place */
        bool cast( int side, const Cast & c, Script & s );
        Cast wish( int side ) const; /* what the computer would cast */
        /* one who is berserk does as he likes. commanded: somebody plays him, who may have him back if he cannot move */
        bool rages( int who, bool commanded, Action & a );
        void play( int who, Script & s ); /* all that the computer does in his turn */
        int wayOf( int who, int to, int8_t path[FIELD] ) const; /* the cells he goes over; how many */
        int dirOf( int who, int at ) const; /* in which he strikes him; 6, 7: a wide one straight up or down */
        static constexpr int NOBODY_WINS = 2; /* a spell has killed them all */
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
            return _army[side].computer || !( _army[side].hero || _army[side].guards );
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
        bool sold() const /* he fled, but paid for it and keeps his army */
        {
            return _sold;
        }
        int32_t ransom( int side ) const; /* what that costs: half of what those who are left are worth */
        int rounds() const
        {
            return _round;
        }

    private:
        bool despairs( int side ) const;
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
        int32_t effectWorth( const Unit & u, int spell ) const; /* to its owner */
        int32_t damageWorth( int side, int spell, const uint8_t * hit, int hits, int damage ) const;
        int inOrder( int side, uint8_t to[MOST_UNITS] ) const; /* the living ones, row by row */
        int powerOf( int side ) const;
        bool resists( const Unit & u, int spell );
        void enchant( Unit & u, int spell, int rounds );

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
        void hurl( Script & s ); /* the catapult */
        void shootDown( Script & s ); /* the tower */
        int cover( int who, int at ) const; /* what the wall adds to his defence against a shot */
        Action toWall( int who, const Search & s ) const;

        Army _army[2];
        Unit _unit[MOST_UNITS];
        int _units = 0, _now = -1, _last = 1, _speed = 4, _round = 0, _fled = -1;
        bool _sold = false;
        int _mixed[2] = {}; /* the morale of who is in an army */
        bool _first = true, _more = false; /* more: high morale, and he goes on */
        bool _cast[2] = {};
        bool _chosen = false, _tower = false; /* whose turn it is is known already; the tower has not shot in this round */
        int8_t _wall[ROWS] = {}, _stones = 0; /* stones: the catapult's in this round */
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
        int ended() const /* the last window is there: 1, who sits here has won; -1: not yet */
        {
            return _pane == RESULT ? _battle->winner() == _mine : -1;
        }
        bool over() const /* the last window too */
        {
            return _over;
        }
        static constexpr int CHARM = 50;
        int pointer( int x, int y ); /* a picture of cmbtmous.icn, its middle there; from CHARM on one of spells.icn; -1: the arrow. The bar says what a click does */
        void click( int x, int y, bool right = false );
        void let( int x, int y ); /* the button is up */
        void hold( int x, int y ); /* it is down, and the mouse is there now */
        void asks( bool down ); /* the right button is, or is not */
        void key( uint8_t k ); /* Enter, Esc, space, a letter as a capital, Papers::EARLIER, LATER */
        static constexpr int DRAINS = 32;
        int drained() const /* all that is green and blue is so many times 4 darker, at most DRAINS */
        {
            return _drain;
        }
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
        struct Works /* a siege as it is seen now */
        {
            int8_t wall[ROWS]; /* as Battle::wall */
            int8_t arm;        /* the picture of the catapult */
            int8_t at, cloud;  /* where a stone has come down, and which picture; -1: none */
            int8_t broken;     /* the wall falls there */
        };
        enum { STAND, WALK, SHOOT, BANKS };
        enum { NO_PANE, INFO, OPTIONS, ASK, RESULT, NOTE, BOOK, OFFER };
        static constexpr int SPIRITS = 11, MISSILE_SLOT = MOST_UNITS;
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
        void cast( int spell ); /* is heard */
        bool play( const Beat & b, int t ); /* true: it is done */
        bool move( const Beat & b, int t );
        void effect( int slot, int who, const Icn & icn, int frame );
        void effectAt( int slot, int cell, const Icn & icn, int frame, bool mirror = false );
        const Icn & spirit( int spell ); /* what is seen of it; read when it is cast first */
        bool area( const Beat & b, int t );
        void decide();
        void conjure( const Cast & c );
        void begun(); /* the script is there */
        void castAsk(); /* the book, or why not */
        void aimEnd();
        bool target( int x, int y, Cast & c ) const; /* a click there would cast it, or choose who is to jump */
        void turn( uint32_t ms );
        void perform( const Action & a );
        void outlines();
        Box boxOf( int who, const Look & l ) const;
        static Box boxOf( const Thing & t );
        void unit( const Canvas & c, int who ) const;
        void tent( const Canvas & c, int side ) const;
        bool siegeOpen();
        void yard(); /* the ground behind the wall */
        void wall( const Canvas & c, int row ) const;
        void cloud( const Canvas & c ) const;
        bool stone( const Beat & b, int t );
        bool bolt( const Beat & b, int t );
        void centred( const Icn & icn, int frame, int x, int y );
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
        int general() const; /* whose tent gives orders now */
        bool may( int button ) const; /* of the general's four */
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
        Icn _bar, _tent, _things, _spells, _hits[5], _magic[SPIRITS], _birds[2], _lucks[2], _pane1, _pane2, _pane3, _castle, _keep, _catapult, _boulder;
        Works _works = {}, _worksWas = {};
        Font _font, _little;
        Message _message;
        Script _script;
        int16_t _paces = 0; /* of this beat, heard already */
        int _beat = 0, _acting = -1, _glow = -1;
        bool _playing = false, _over = false, _waiting = false, _begun = false;
        uint32_t _ms = 0, _since = 0, _hold = 0;
        Look _look[MOST_UNITS], _was[MOST_UNITS];
        Thing _thing[MISSILE_SLOT + 1], _thingWas[MISSILE_SLOT + 1];
        int _rain = -1, _rainWas = -1, _drain = 0;
        bool _bare = false; /* no numbers are seen */
        bool _again = false; /* a spell was cast, and his turn goes on */
        Cast _aim; /* what is to be cast, and with a jump who */
        Book _book;
        const char * _note = "";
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
        int _infoX = 0, _infoY = 0;
        bool _held = false; /* INFO: till the right button is up */
        int _pane = NO_PANE, _paneWho = 0, _pressed = -1, _barPressed = -1, _tick = 0;
        Box _paneBox, _dirt[24];
        int _dirts = 0;
    };
}
