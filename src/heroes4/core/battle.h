/*
 * pico-heroes - see h4.h: a battle. Battle knows the rules only (battle.cpp): what is done by whom is asked for and done at once, and what
 * came of it is a list of Acts, which are played one after another by who shows it.
 *
 * The rules were learned from the reconstructed source of homm4-decomp and the game's tables; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* what a creature can do: a bit for each */
    enum Can : uint8_t
    {
        SHOOTS, HAND_TO_HAND /* no worse than from far */, FAR_SHOT, SHORT_SHOT, ENDLESS, TWO_SHOTS, SHOT_FIRST, OVER_ALL /* no harm by what stands in the way */, AREA, GREAT_AREA,
        FLIES, JUMPS, RETURNS, CHARGES, STRIKES_FIRST, NEVER_SECOND, TWO_BLOWS, NO_ANSWER, ALWAYS_ANSWERS, LONG_WEAPON, THREE_HEADS, ALL_AROUND, BREATH, WIDE_BREATH,
        GHOSTLY, BONES, UNDEAD, MACHINE, ELEMENTAL, STONE_SKIN, STRONG, TOUGH, BLOCKS, MENDS, DRINKS, AT_SEA,
        AGES, CURSES, WEAKENS, POISONS, FREEZES, STUNS, BLINDS, STONES, BINDS, FRIGHTENS, DEVOURS, LIGHTNING, FIRE_SHIELD, SLAYS_GIANTS, HYPNOTIZES, RAGES,
        FIRE, COLD, NO_FIRE, NO_COLD, LIFE_WARD, DEATH_WARD, CHAOS_WARD, NO_MAGIC, HALF_MAGIC, MOST_MAGIC, SEES_NOT, REBORN
    };
    uint64_t abilities( const char * word ); /* of a creature by its word in the tables */

    enum Ill : uint8_t { AGED, CURSED, WEAK, POISONED, FROZEN, STUNNED, BLIND, BOUND, SCARED, CHARMED, ILLS };

    struct Fighter
    {
        uint16_t what;     /* as a Stack's */
        uint8_t side, slot; /* 0 attacks; its place in the army */
        int16_t row, column; /* the far corner of its square of cells */
        uint8_t foot, facing;
        uint8_t level, alignment; /* TOWNS: none */
        int32_t many, first, hurt; /* first: at the beginning; hurt: the wounds of the one who has some */
        int16_t health, least, most;
        float offence[2], defence[2]; /* hand to hand, from far */
        int16_t speed, move, shots;
        int16_t luck, morale;
        uint32_t worth; /* experience for one */
        uint64_t can;
        uint8_t ill[ILLS]; /* turns; 255: to the end */
        int32_t poison;
        int8_t bound; /* by whom, -1 */
        int8_t roll;  /* of this turn, against the morale */
        bool moved, waits, defends, answered, mended, sick, rose;
        bool is( const Can c ) const
        {
            return can >> c & 1;
        }
        bool alive() const
        {
            return many > 0;
        }
        bool awake() const
        {
            return many > 0 && !ill[FROZEN] && !ill[STUNNED] && !ill[BLIND];
        }
        bool living() const
        {
            return !is( UNDEAD ) && !is( MACHINE ) && !is( ELEMENTAL );
        }
        bool hero() const
        {
            return what & HERO;
        }
        int32_t hits() const
        {
            return many * health - hurt;
        }
        int range() const
        {
            return is( LONG_WEAPON ) ? 6 : 2;
        }
    };

    struct Act /* something that is seen */
    {
        enum Kind : uint8_t { WALK, STRIKE, ANSWER, SHOT, HURT, FALLS, MENDED, TELLS, TURNS, WAITS, DEFENDS, BLOCKED } kind;
        uint8_t who, whom; /* 255: nobody */
        uint8_t with;      /* it begins together with the one before it */
        uint8_t facing;
        int16_t row, column; /* WALK: where it comes to; SHOT: where it falls */
        int16_t from, steps; /* WALK: of Battle::step() */
        int32_t n, dead, left; /* HURT, MENDED: the harm, who fell by it, who is left */
        const char * word;   /* of the game's words: what is told */
    };

    struct Bush /* what stands in the field */
    {
        uint16_t model; /* of who placed it */
        int16_t row, column;
        uint8_t rows, columns;
        bool blocks, slows, hides;
    };

    class Battle
    {
    public:
        static constexpr int SIZE = 102, FIGHTERS = 14, ACTS = 160, STEPS = 700, BUSHES = 90;
        static constexpr uint8_t NOT_THERE = 1, BLOCKED = 2, SLOW = 4, HIDES = 8;
        struct Side
        {
            Stack stack[STACKS];
            int8_t luck = 0, morale = 0; /* of the whole army */
        };
        enum Over : uint8_t { GOES_ON, FIRST_WON, SECOND_WON, NOBODY_LEFT };

        bool open( const World & w, const Side & first, const Side & second, Ground ground, bool sea, uint32_t seed );
        void close();
        static bool there( int row, int column ); /* a cell of the field */
        void feet( int i, int cells ); /* how large it is, before begin() */
        bool put( const Bush & b ); /* before begin(); false: there is no room for it */
        void begin();

        int fighters() const
        {
            return _n;
        }
        const Fighter & fighter( const int i ) const
        {
            return _f[i];
        }
        int acting() const /* -1: it is over */
        {
            return _acting;
        }
        int commander( const int i ) const /* whose side it is on now */
        {
            return _f[i].side ^ ( _f[i].ill[CHARMED] != 0 );
        }
        bool rages( const int i ) const
        {
            return _f[i].is( RAGES );
        }
        Over over() const
        {
            return _over;
        }
        int turn() const
        {
            return _turn;
        }
        Ground ground() const
        {
            return _ground;
        }

        /* what who is acting can do */
        bool lands( int row, int column ) const; /* it can stop there in this turn */
        int costTo( int row, int column ) const; /* 65535: never */
        bool landing( int row, int column, int & toRow, int & toColumn ) const; /* the best place from which it covers the cell */
        bool canShoot( int who ) const;
        int harms( int who, int whom ) const; /* a shot is divided by it: 1, 2, 4..; 0: there is no shot */
        bool angle( int whom, int degrees, int & row, int & column, int & is ) const; /* from where to strike, the nearest to the side asked for; it reaches the place in this turn */
        void range( int who, int whom, bool shot, int32_t & least, int32_t & most ) const; /* of the damage */

        bool walk( int row, int column );
        bool strike( int whom, int row, int column ); /* after a walk there */
        bool shoot( int whom );
        bool shootAt( int row, int column ); /* who hits all in an area */
        void wait();
        void defend();
        void think(); /* the computer does it */
        bool flee( int side ); /* everything that is left is lost, but for heroes; false: it is over */
        World::Outcome outcome() const;
        int fled() const
        {
            return _fled;
        }

        int acts() const
        {
            return _acts;
        }
        const Act & act( const int i ) const
        {
            return _act[i];
        }
        void forget() /* they were played */
        {
            _acts = _steps = 0;
        }
        struct Cell2
        {
            int16_t row, column;
        };
        const Cell2 & step( const int i ) const
        {
            return _step[i];
        }
        uint8_t cell( const int row, const int column ) const
        {
            return _cell[row * SIZE + column];
        }
        int at( int row, int column ) const; /* who stands there, -1 */
        static bool covers( int foot, int row, int column );
        static float away( const Fighter & a, const Fighter & b ); /* between their sides, in cells */
        uint32_t looked = 0;
        const char * wrong() const; /* for tests: nullptr, or what is not as it must be */

    private:
        struct Node
        {
            uint16_t cost, from;
        };
        bool add( const World & w, const Side & s, int side );
        void mark( int who, bool is );
        bool fits( int foot, int row, int column, int but ) const;
        void rows(); /* what bars the way of who acts, summed up along the rows */
        int inTheWay( int foot, int row, int column, const uint8_t * sums ) const;
        void ways();
        uint8_t kept( const Fighter & f, int row, int column ) const; /* the directions that cost more: beside an enemy */
        bool threatens( const Fighter & by, float row, float column, float half, float more ) const;
        bool near( int who ) const; /* an enemy keeps it from shooting */
        void next();
        bool prepared(); /* the acting one: regeneration, poison and who cannot act; false: it has had its turn */
        void newTurn();
        void spirits(); /* the morale after losses */
        int speedOf( const Fighter & f ) const;
        int moveOf( const Fighter & f ) const;
        bool aimed( int who, float row, float column, int whom, int & hidden ) const; /* nobody else catches the shot */
        int farther( const Fighter & f, float far, int hidden ) const;
        bool before( const Fighter & a, const Fighter & b ) const;
        void done();
        Act & tell( Act::Kind k, int who, int whom = 255 );
        void go( int row, int column );
        void face( int who, int whom );
        int facingTo( const Fighter & a, const Fighter & b ) const;
        float offenceOf( const Fighter & f, bool shot ) const;
        float defenceOf( const Fighter & f, bool shot ) const;
        int32_t harm( int32_t damage, const Fighter & by, const Fighter & to, bool shot, int far ) const;
        int32_t roll( const Fighter & by, const Fighter & to, bool shot, int far );
        int32_t hurt( int who, int whom, int32_t damage, bool lucky, bool with, const char * word = nullptr );
        void falls( int who );
        struct Blow
        {
            uint8_t who, whom;
            int32_t damage;
            int32_t many;
        };
        void blow( int who, int whom, bool answer, bool with );
        void after( bool shot );
        void fire( int who, int whom, bool answer );
        bool answers( int who, int by, bool shot ) const;
        bool resists( const Fighter & f );
        void infect( int by, int whom, Ill ill, int turns, const char * word );
        int32_t chance( int32_t below );
        double value( int whom, int32_t damage ) const;
        Fighter _f[FIGHTERS] = {};
        int _n = 0, _acting = -1, _turn = 0, _acts = 0, _steps = 0, _last = 1, _far = 0, _blows = 0, _fled = -1;
        Over _over = GOES_ON;
        Ground _ground = GRASS;
        bool _sea = false;
        uint32_t _chance = 1;
        int64_t _hits[2] = {};
        int _change[2] = {};
        uint8_t *_cell = nullptr, *_who = nullptr, *_sum = nullptr, *_slow = nullptr;
        Node * _node = nullptr;
        uint32_t * _heap = nullptr;
        Act * _act = nullptr;
        Cell2 * _step = nullptr;
        Blow _blow[40] = {};
    };
}
