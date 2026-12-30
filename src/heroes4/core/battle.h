/*
 * pico-heroes - see h4.h: a battle. Battle knows the rules only (battle.cpp): what is done by whom is asked for and done at once, and what
 * came of it is a list of Acts, which are played one after another by who shows it.
 *
 * The rules were learned from the reconstructed source of homm4-decomp and the game's tables; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "magic.h"

namespace h4
{
    /* what a creature can do: a bit for each */
    enum Can : uint8_t
    {
        SHOOTS, HAND_TO_HAND /* no worse than from far */, FAR_SHOT, SHORT_SHOT, ENDLESS, TWO_SHOTS, SHOT_FIRST, OVER_ALL /* no harm by what stands in the way */, AREA, GREAT_AREA,
        FLIES, JUMPS, RETURNS, CHARGES, STRIKES_FIRST, NEVER_SECOND, TWO_BLOWS, NO_ANSWER, ALWAYS_ANSWERS, LONG_WEAPON, THREE_HEADS, ALL_AROUND, BREATH, WIDE_BREATH,
        GHOSTLY, BONES, UNDEAD, MACHINE, ELEMENTAL, STONE_SKIN, BLOCKS, MENDS, DRINKS, AT_SEA,
        AGES, CURSES, WEAKENS, POISONS, FREEZES, STUNS, BLINDS, STONES, BINDS, FRIGHTENS, DEVOURS, LIGHTNING, FIRE_SHIELD, SLAYS_GIANTS, HYPNOTIZES, RAGES,
        FIRE, COLD, NO_FIRE, NO_COLD, LIFE_WARD, ORDER_WARD, DEATH_WARD, CHAOS_WARD, NATURE_WARD, NO_MAGIC, HALF_MAGIC, MOST_MAGIC, SEES_NOT, REBORN
        /* strength and toughness are in the creatures' numbers already */
    };
    static_assert( REBORN < 64, "they are the bits of a uint64_t" );
    uint64_t abilities( const char * word ); /* of a creature by its word in the tables */

    struct Fighter
    {
        uint16_t what;     /* as a Stack's */
        uint8_t side, slot; /* 0 attacks; its place in the army */
        int16_t row, column; /* the far corner of its square of cells */
        uint8_t foot, facing;
        int8_t tower; /* it stands on it, -1 */
        uint8_t on;   /* and so many rows of cells that takes */
        uint8_t level, alignment; /* TOWNS: none */
        int32_t many, first, hurt; /* first: at the beginning; hurt: the wounds of the one who has some */
        int16_t health, least, most;
        float offence[2], defence[2]; /* hand to hand, from far */
        float skin, pierce[2]; /* what of its defence is its own nature's; how much of that in others this one overcomes */
        uint8_t ward;          /* of a hero: by 100 how often no magic does anything to it */
        uint8_t hunts;         /* so much more harm by 100 to the creatures of Death */
        uint8_t finds;         /* and how well it knows the ways, 0..5 */
        uint8_t leads[4];      /* and what the creatures with it have from it: Lead, 0..5 */
        int16_t speed, move, shots;
        int16_t luck, morale;
        uint32_t worth; /* experience for one */
        uint64_t can, own;   /* own: without what lies on it */
        int16_t flesh;       /* its health without that */
        uint8_t ill[ILLS];   /* turns; 255: to the end */
        int16_t power[ILLS]; /* how strong it is, where that matters */
        uint8_t book[26];    /* a bit for each spell it can cast */
        int16_t points, mind; /* for that; and a creature's strength in it, by 100 */
        int32_t poison, gone; /* gone: of the fallen, whom nobody can raise any more */
        int16_t origin;       /* the spell that called it, -1; it is of no army then */
        int8_t leech, saviour; /* who gets of the points it uses; who takes its wounds; -1 */
        int8_t bound; /* by whom, -1 */
        int8_t roll;  /* of this turn, against the morale */
        /* what artifacts and potions do: see Boon and Tonic */
        uint8_t brings[2], safe, tonic, robe, thrift; /* Ills that come with a blow, with a shot; Safe; the first blows do nothing; its spells cost so much less, by 100 */
        bool slips, pierces, reads, bares, chains;    /* past who stands in its way; through wards; the minds of those who have none; nobody has a ward; nobody flees */
        int16_t burns, bolts, wand, charge, gains;    /* harm of fire and lightning with each blow; a wand's spell, -1, its points, and how many come each turn */
        uint8_t learnt[26], flask[26];                /* what of its book is its own; what is in bottles */
        bool moved, waits, defends, answered, mended, sick, rose;
        enum Lead : uint8_t { TACTICS, OFFENCE, DEFENCE, SPIRITS };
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
        bool casts() const
        {
            for ( const uint8_t b : book )
                if ( b )
                    return true;
            return false;
        }
        int32_t fallen() const /* bodies that can be raised */
        {
            return first - many - gone;
        }
        int32_t hits() const
        {
            return many * health - hurt;
        }
        int width() const /* on a tower it fills that */
        {
            return tower >= 0 ? on : foot;
        }
        int range() const
        {
            return is( LONG_WEAPON ) ? 6 : 2;
        }
    };

    struct Act /* something that is seen */
    {
        enum Kind : uint8_t { WALK, STRIKE, ANSWER, SHOT, HURT, FALLS, MENDED, TELLS, TURNS, WAITS, DEFENDS, BLOCKED, CASTS, GLOWS, COMES, RISES, GOES, MOVES, GATE } kind;
        uint8_t who, whom; /* 255: nobody */
        uint8_t with;      /* it begins together with the one before it */
        uint8_t facing;
        int16_t row, column; /* WALK: where it comes to; SHOT: where it falls */
        int16_t from, steps; /* WALK: of Battle::step() */
        int32_t n, dead, left; /* HURT, MENDED: the harm, who fell by it, who is left; GATE: the harm and what is left of it, dead: 1 it opens, 2 it shuts */
        const char * word;   /* of the game's words: what is told */
        int16_t spell;       /* CASTS, GLOWS */
        int8_t luck;         /* HURT: 1 good, -1 bad */
    };

    struct Fort /* the walls of a town or of a garrison, as they stand in the field (siege.cpp) */
    {
        static constexpr int PIECES = 110;
        enum Kind : uint8_t { WALL, GATE, TOWER, FLOOR };
        struct Piece
        {
            uint32_t name;       /* of its pictures */
            int16_t row, column; /* by 16ths */
            uint8_t rows, columns, high, fps;
            Kind kind;
        } piece[PIECES];
        int n;
        uint8_t level;      /* 1 a fort, 2 a citadel, 3 a castle; 0: there is none */
        uint32_t gate[4];   /* its pictures: broken, badly, a little, whole */
        /* kind: of the town, TOWNS: a garrison; it is level 2 */
        bool read( const Store & s, int kind, int walls );
        int front() const; /* the first row before it */
        int moat() const   /* the first of its four rows, 0: none */
        {
            return level > 1 ? ( front() + 1 ) / 2 * 2 : 0;
        }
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
        static constexpr int SIZE = 102, FIGHTERS = 22 /* the last ones are called by spells */, ACTS = 200, STEPS = 700, BUSHES = 90;
        static constexpr uint8_t NOT_THERE = 1, BLOCKED = 2, SLOW = 4, HIDES = 8, WALL = 16, GATE = 32, TOWER = 64, MOAT = 128;
        static constexpr int TOWERS = 4, HIGH = 8 /* rows of cells that a tower takes at most */;
        struct Side
        {
            Stack stack[STACKS];
            int8_t luck = 0, morale = 0; /* of the whole army */
            uint8_t form = 0;            /* Form */
            bool drawn = false;          /* the computer puts everybody where he is best */
        };
        uint8_t dull = 0; /* a bit for each side that does not think of what comes back, and takes heroes lightly: the easiest computer's player */
        enum Over : uint8_t { GOES_ON, FIRST_WON, SECOND_WON, NOBODY_LEFT };

        /* how large the feet of a creature are that comes in the battle, 0: it cannot come */
        void asks( int ( *const foot )( void *, uint16_t ), void * const whom )
        {
            _footOf = foot;
            _asked = whom;
        }
        bool open( const World & w, const Side & first, const Side & second, Ground ground, bool sea, uint32_t seed, const Fort * fort = nullptr, bool goes = true /* false: nobody will walk, less memory */ );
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
        /* siege.cpp */
        struct Tower
        {
            int16_t row, column;
            uint8_t high, size;
        };
        struct Gate
        {
            int16_t row, column, columns, most, left; /* most: 0, there is none */
            bool open;
        };
        const Gate & gate() const
        {
            return _gate;
        }
        bool shut() const /* the gate is whole and nobody has opened it */
        {
            return _gate.left > 0 && !_gate.open;
        }
        const Tower & tower( const int i ) const
        {
            return _tower[i];
        }
        int towers() const
        {
            return _towers;
        }
        int towerAt( int foot, int row, int column ) const; /* that it would climb there, -1 */
        bool climb( int tower, int & row, int & column ) const; /* the acting one can get there in this turn */
        bool besets( int & row, int & column ) const; /* the acting one can strike the gate, and from where */
        bool breach( int row, int column );
        bool reaches( int whom ) const; /* a shot of the acting one can hit it */
        void wait();
        void defend();
        void think(); /* the computer does it */
        /* casting.cpp */
        struct Aim
        {
            int whom = -1, row = -1, column = -1, other = -1; /* other: the second one, for a sacrifice and a martyr */
        };
        int costOf( int who, int spell ) const;
        bool canCast( int spell ) const; /* the acting one: it knows it, has the points for it, and there is somebody for it */
        int32_t powerOf( int who, int spell ) const;
        enum Pays : uint8_t { OWN_POINTS, A_WAND, A_BOTTLE };
        bool pays( int who, int spell, Pays with ) const; /* it has that way */
        int bottles( int who, int spell ) const;          /* so many potions of that are left */
        mutable int8_t uses = -1; /* which way the person has chosen in the book for the next spell: Pays; -1: as it comes */
        bool suits( int spell, int whom ) const; /* one it may be cast on; the second of two: see seconds() */
        bool seconds( int spell, int first, int whom ) const;
        bool places( int spell, int whom, int row, int column ) const; /* where the target may be put */
        bool in( int spell, int row, int column, int whom ) const;     /* it would be hit there */
        bool cast( int spell, const Aim & a );
        int32_t raised( int spell, int whom ) const; /* how many a raising would bring */
        static bool twice( const Spell & s ) /* it needs a second target, or a place for the first */
        {
            return s.does == SACRIFICES || s.does == SHOVES || s.does == TELEPORTS || ( s.does == PUTS && s.ill == PROTECTED );
        }
        bool flee( int side, int32_t paid = 0 ); /* everything that is left is lost, but for heroes, unless it pays; false: it is over, or it cannot */
        int binds() const; /* the one whose shackles let nobody go, -1 */
        int32_t paid() const
        {
            return _paid;
        }
        World::Outcome outcome() const;
        const Fighter & muster( const World & w, const Stack & k, bool sea ); /* what it is worth, without a battle */
        struct Sum /* as the game's windows show it */
        {
            int32_t least, most, health, hurt;
            int16_t attack[2], defence[2], speed, shots /* -1: it does not shoot, 0: without end */, points, luck, morale;
        };
        bool review( const World & w, const Side & s, bool sea, Sum ( &to )[STACKS] ); /* of all together */
        Sum sum( const Fighter & f ) const;                                            /* as it is now */
        int stride( const Fighter & f ) const                                          /* how far it goes, by 100 */
        {
            return moveOf( f );
        }
        static int kindOf( Ill ill ); /* 1 it is good for who has it, -1 bad, 0 neither */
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
        static int32_t powerOf( const World & w, const Stack & s, int spell ); /* of creatures */
        static bool taught( const World & w, int creature, uint8_t ( &spells )[26] ); /* a bit for each spell that it can cast */
        static bool covers( int foot, int row, int column );
        static float overcomes( const Fighter & by, float skin, bool shot ); /* so many times more it does to such a skin */
        static float away( const Fighter & a, const Fighter & b ); /* between their sides, in cells */
        uint32_t looked = 0;
        const char * wrong() const; /* for tests: nullptr, or what is not as it must be */

    private:
        struct Node
        {
            uint16_t cost, from;
        };
        bool add( const World & w, const Side & s, int side );
        void become( const World & w, Fighter & f, const Stack & k ); /* its numbers */
        void mark( int who, bool is );
        void closes( int side );
        uint8_t _form[2] = {};
        bool fits( int foot, int row, int column, int but ) const;
        void rows(); /* what bars the way of who acts, summed up along the rows */
        int inTheWay( int foot, int row, int column, const uint8_t * sums ) const;
        /* siege.cpp */
        void stands( const Fort & f );
        void musters(); /* the garrison behind its wall */
        bool bars( uint8_t cell, bool stranger ) const /* stranger: he cannot open the gate */
        {
            return cell & ( NOT_THERE | BLOCKED ) || ( stranger && cell & GATE && shut() );
        }
        bool atGate( int foot, int row, int column ) const;
        bool inWater( const Fighter & f ) const;
        int over( const Fighter & a, const Fighter & b ) const; /* the wall between them: 0 none, 1 it keeps the blow off, 2 it helps */
        bool guards( const Fighter & f ) const; /* what is behind the wall is safe from what bursts before it */
        void opens();
        void shuts();
        bool keeps( int who ) const; /* he had better stay behind the wall */
        bool manTheWall(); /* the computer: a tower, or a place at the wall */
        bool advance();   /* to the gate */
        bool atItsFoot( bool now, int & row, int & column ) const;
        void home( int who, int row, int column, int tower, int whom );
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
        void passes( Fighter & f ); /* a turn of what lies on it */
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
        /* casting.cpp */
        void renew( Fighter & f ); /* what it can and its health, after something came or went */
        void put( int by, int whom, Ill ill, int turns, int32_t power );
        void take( Fighter & f, Ill ill );
        void ends( Fighter & f, bool good, bool bad );
        int guard( const Spell & s, const Fighter & f ) const; /* of 100, what comes through */
        int friendly( int a, int b ) const; /* 1; -1: an enemy; 0: neither */
        int32_t singe( int by, int whom, const Spell & s, int32_t power, bool with );
        void mend( int whom, int32_t hits, bool raise, const char * word );
        int calls( int by, uint16_t what, int32_t many, int spell ); /* who came, -1: there is no room */
        bool works( int by, int spell, int whom, int32_t power, const Aim & a, bool with );
        double worthOf( int spell, int whom, int32_t power ) const;
        bool magic( double than ); /* the computer casts something that is worth more */
        void acts_( Fighter & f );  /* it does something: what ends then */
        int luckOf( const Fighter & f ) const
        {
            return f.ill[UNLUCKY] ? -10 : f.ill[LUCKY] ? 10 : f.luck + led( f, Fighter::SPIRITS );
        }
        int moraleOf( const Fighter & f ) const
        {
            return f.is( UNDEAD ) || f.is( MACHINE ) ? f.morale : f.ill[SAD] ? -10 : f.ill[GLAD] ? 10 : f.morale + led( f, Fighter::SPIRITS );
        }
        bool barred( int who, int whom ) const; /* it may not strike it */
        void led();                             /* who leads the creatures now */
        int led( const Fighter & f, const Fighter::Lead k ) const
        {
            return f.hero() ? 0 : _led[f.side ^ ( f.ill[CHARMED] != 0 )][k];
        }
        void infect( int by, int whom, Ill ill, int turns, const char * word );
        int32_t chance( int32_t below );
        double value( int whom, int32_t damage ) const;
        Fighter _f[FIGHTERS] = {};
        const World * _world = nullptr;
        int ( *_footOf )( void *, uint16_t ) = nullptr;
        void * _asked = nullptr;
        Tower _tower[TOWERS] = {};
        Gate _gate = {};
        int _towers = 0, _level = 0, _inside = 0, _high = HIGH; /* _inside: the first row that is not */
        bool _within = false;                     /* angle() looks only behind the wall */
        bool _sacred = false; /* nobody is raised */
        uint8_t _drunk = 0;
        decltype( World::Outcome::drunk ) _drink = {};
        Pays pays( int who, int spell ) const; /* with what it casts that now */
        void equips( const World & w, int side ); /* what the heroes of the side wear, for all */
        void hexes( const World & w );            /* and for the others */
        int _n = 0, _acting = -1, _turn = 0, _acts = 0, _steps = 0, _last = 1, _far = 0, _blows = 0, _fled = -1;
        int32_t _paid = 0;
        Over _over = GOES_ON;
        Ground _ground = GRASS;
        bool _sea = false;
        uint32_t _chance = 1;
        int64_t _hits[2] = {};
        uint8_t _led[2][4] = {};
        int _change[2] = {};
        uint8_t *_cell = nullptr, *_who = nullptr, *_sum = nullptr, *_slow = nullptr;
        Node * _node = nullptr;
        uint32_t * _heap = nullptr;
        Act * _act = nullptr;
        Cell2 * _step = nullptr;
        Blow _blow[40] = {};
    };
}
