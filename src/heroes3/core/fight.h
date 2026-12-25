/*
 * pico-heroes - the rules of a battle, without a picture: who stands where, whose turn it is, what a blow does.
 * The rules follow VCMI's (GPL-2.0-or-later) where the original's texts do not say them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "world.h"

namespace h3
{
    constexpr int HEX_COLS = 17, HEX_ROWS = 11, HEXES = HEX_COLS * HEX_ROWS; /* the first and the last column are not stood on */
    constexpr int GUESTS = 6; /* those that magic makes, in a battle */
    constexpr int MACHINES = 4; /* a side's */
    constexpr int FIGHTERS = 2 * ( ARMY + MACHINES ) + GUESTS, NO_HEX = 255, HERE_ALL = 255;

    /* what a creature does beside its numbers: bits */
    enum Does : uint32_t
    {
        WIDE = 1 << 0,
        FLIES = 1 << 1,
        SHOOTS = 1 << 2,
        TWICE = 1 << 3,
        GOOD_HANDS = 1 << 4, /* a shooter as good in a melee */
        FAR_SHOT = 1 << 5,   /* no loss for the distance */
        NO_ANSWER = 1 << 6,  /* its blow is not answered */
        ANSWERS_TWICE = 1 << 7,
        ANSWERS_ALL = 1 << 8,
        JOUSTS = 1 << 9, /* the longer the way, the stronger the blow */
        STANDS_CHARGE = 1 << 10,
        ALL_AROUND = 1 << 11,
        BREATH = 1 << 12, /* the hex behind too */
        THREE_HEADS = 1 << 13,
        RETURNS = 1 << 14,
        REGENERATES = 1 << 15,
        DEATH_BLOW = 1 << 16,
        UNDEAD = 1 << 17,
        LIFELESS = 1 << 18,
        CLOUD = 1 << 19, /* its shot hurts those beside too */
        DRAINS = 1 << 20,
        STARES = 1 << 21,
        OVER_WALLS = 1 << 22, /* shoots over them as well */
        BREAKS = 1 << 23,     /* walls, by its shots */
        BREAKS_MORE = 1 << 24 /* two at once */
    };
    enum Ward : uint16_t /* against magic: bits */
    {
        NO_MIND = 1 << 0,
        NO_FIRE = 1 << 1,
        NO_BLIND = 1 << 2,
        OF_WATER = 1 << 3,
        OF_AIR = 1 << 4,
        OF_EARTH = 1 << 5,
        OF_FIRE = 1 << 6,
        AURA = 1 << 7, /* those beside it resist too */
        MIRROR = 1 << 8,
        CHEAPER = 1 << 9, /* its hero's spells */
        DEARER = 1 << 10  /* the enemy's */
    };
    struct Nature
    {
        uint32_t does;
        int8_t morale, luck;
        uint8_t cut;     /* %: of the enemy's defense */
        uint8_t missile; /* in MISSILES, 255: none, or a ray */
        uint8_t level;   /* 1..7 */
        uint8_t king;    /* 1..: the slayers' prey */
        uint8_t above;   /* spells up to this level do nothing to it */
        uint8_t resist;  /* %: that a spell does nothing */
        uint8_t less;    /* %: of the spells' damage */
        uint16_t ward;   /* Ward */
    };
    extern const Nature NATURES[FIGHTING];
    extern const char MISSILES[][9];

    struct Obstacle
    {
        char name[9];
        uint32_t where; /* a bit for each ground, then for each Field from the shore on */
        bool whole;     /* a picture with a place of its own: w, h */
        bool front;     /* stands among the creatures, else lies on the ground */
        int16_t w, h;
        uint16_t first;
        uint8_t tiles;
    };
    extern const Obstacle OBSTACLES[];
    extern const int OBSTACLE_KINDS;
    extern const int16_t OBSTACLE_TILES[];

    /* ---- sieges ---- */
    enum Part : uint8_t /* what the catapult can break */
    {
        WALL_UPPER,
        WALL_OVER, /* the gate */
        WALL_BELOW,
        WALL_LOWER,
        THE_GATE,
        TOWER_UPPER,
        TOWER_LOWER,
        TOWER_KEEP,
        PARTS
    };
    constexpr uint8_t PART_HEX[PARTS] = { 29, 78, 130, 182, 96, 12, 183, 50 };
    constexpr int GATE_OUT = 95, GATE_IN = 96, GATE_BRIDGE = 94, CATAPULT_HEX = 120;
    constexpr uint8_t MACHINE_HEX[2][MACHINES] = { { CATAPULT_HEX, 52, 154, 18 }, { 134, 66, 168, 32 } }; /* from CATAPULT on */
    enum Piece : uint8_t /* the pictures: the parts first */
    {
        BACK_WALL = PARTS,
        UPPER_STILL,
        LOWER_STILL,
        ARCH,
        MOAT,
        BANK,
        BATTLEMENT, /* of the three towers, before their shooters */
        SHOOTER = BATTLEMENT + 3,
        PIECES = SHOOTER + 3
    };
    struct SiegeFacts
    {
        char name[3];
        uint8_t shooter; /* the creature in the towers */
        uint8_t hurts;   /* the moat */
        bool mines;      /* instead of it */
        bool broad;      /* it is under the bridge too */
        int16_t at[PIECES][2];
    };
    extern const SiegeFacts SIEGES[];
    /* who hurts, when it is no stack */
    constexpr uint8_t BY_MAGIC = 255, BY_TOWER = 254, BY_MOAT = 253;
    constexpr int TOWN_MINE = 4; /* a grade of land mines */

    enum Charm : uint8_t /* the spells that matter by name, by their numbers */
    {
        QUICKSAND = 10, LAND_MINE, FORCE_FIELD, FIRE_WALL, EARTHQUAKE, MAGIC_ARROW, ICE_BOLT, LIGHTNING, IMPLOSION, CHAIN, FROST_RING, FIREBALL, INFERNO, METEORS, DEATH_RIPPLE,
        DESTROY_UNDEAD, ARMAGEDDON, SHIELD, AIR_SHIELD, FIRE_SHIELD, FROM_AIR, FROM_FIRE, FROM_WATER, FROM_EARTH, ANTI_MAGIC, DISPEL, MAGIC_MIRROR, CURE, RESURRECTION,
        ANIMATE_DEAD, SACRIFICE, BLESS, CURSE, BLOODLUST, PRECISION, WEAKNESS, STONE_SKIN, DISRUPTING_RAY, PRAYER, MIRTH, SORROW, FORTUNE, MISFORTUNE, HASTE, SLOW, SLAYER,
        FRENZY, TITANS_BOLT, COUNTERSTRIKE, BERSERK, HYPNOTIZE, FORGETFULNESS, BLIND, TELEPORT, REMOVE_OBSTACLE, CLONE, FIRE_ELEMENTAL, EARTH_ELEMENTAL, WATER_ELEMENTAL, AIR_ELEMENTAL
    };
    static_assert( AIR_ELEMENTAL == SPELLS - 1, "the spells' numbers" );
    constexpr int CHARMS = BLIND + 1 - SHIELD; /* those that last on a stack */
    /* what creatures do to those they strike: these follow the spells in the game's table */
    enum Knack : uint8_t
    {
        STONE_GAZE = SPELLS, POISON, BIND, DISEASE, PARALYZE, AGE, DEATH_CLOUD, THUNDERBOLT, DISPEL_HELPFUL, DEATH_STARE, ACID_BREATH
    };
    static_assert( ACID_BREATH == SPELLS + BEASTLY - 1, "the creatures' spells' numbers" );
    constexpr int ILLS = AGE + 1 - STONE_GAZE; /* those that last */

    struct Fighter
    {
        uint16_t who, many, was; /* was: at the start; many 0: dead */
        int16_t hp;              /* of the first one */
        uint8_t side, slot, at;  /* at: its head's hex; the tail of a wide one is behind */
        uint8_t shots, answers;  /* left */
        bool waited, acted, defends, cheered;
        /* of magic */
        uint8_t turns[CHARMS], grade[CHARMS]; /* rounds to go, and how well it was cast */
        int16_t rays;   /* of the defense, for good */
        uint16_t risen; /* of many: only till the end of the battle */
        bool guest;     /* made by magic, or a war machine: not of the army */
        uint8_t stays;  /* a clone: rounds to go; 0: no clone */
        /* of other creatures: beasts.cpp */
        uint8_t ill[ILLS]; /* rounds to go, 255: till something ends it */
        uint8_t venom;     /* %: of its life that the poison has taken */
        uint8_t holder;    /* who has bound it */
        uint8_t casts, rests; /* its own spells to go; the round when it may cast again by itself */
        bool gone;         /* nothing is left of the dead */
        bool keeps;        /* a guest that stays with the army */
        uint64_t artful;   /* a bit for each charm that was cast by a master of it */
    };
    struct Spot /* something of magic on the field */
    {
        uint8_t id;   /* QUICKSAND .. FIRE_WALL */
        uint8_t at, hexes, hex[3];
        uint8_t turns; /* 255: for the whole battle */
        uint8_t grade, side;
    };
    constexpr int SPOTS = 24;

    enum Told : uint8_t
    {
        TOLD_WALK,   /* one hex: from, to */
        TOLD_FLY,
        TOLD_STRIKE, /* who, whom, to: the hex it is at */
        TOLD_SHOOT,
        TOLD_HURT,   /* whom, sum, killed: after a blow, all of them at once */
        TOLD_STARE,  /* killed by a look */
        TOLD_DRAIN,  /* who: sum life, killed: how many rose */
        TOLD_HEAL,
        TOLD_TENT,   /* who: the tent, whom, sum: life */
        TOLD_WAIT,
        TOLD_DEFEND,
        TOLD_MORALE,
        TOLD_FREEZE,
        TOLD_LUCK,
        TOLD_DEATH_BLOW,
        TOLD_ROUND,
        TOLD_CAST,   /* sum: the spell, to: where, from: the hex of the second choice, killed: whose hero */
        TOLD_CHARM,  /* whom: it is under the spell sum now */
        TOLD_RESIST, /* whom */
        TOLD_RISE,   /* whom: sum of life, killed: how many stood up */
        TOLD_JUMP,   /* who, from, to */
        TOLD_COME,   /* who: a new one */
        TOLD_GO,     /* who: a clone is no more */
        TOLD_FADE,   /* who: the spell sum is over */
        TOLD_SPOTS,  /* what lies on the field is another */
        TOLD_TRAP,   /* who, to, sum: which spell's, 0: the moat */
        TOLD_TOWER,  /* from: the tower, whom, to */
        TOLD_WALL,   /* who: the catapult or the cyclopes; from: the part, to: its hex, sum: how much, killed: what is left of it */
        TOLD_QUAKE,  /* the same, by magic */
        TOLD_KNACK,  /* who: does sum to whom, or to all of the following; the blows follow */
        TOLD_LEECH,  /* who: sum spell points; killed: 0 the enemy loses them, 1 its hero gets them */
        TOLD_FEAR,   /* who: loses its turn */
        TOLD_OVER
    };
    struct Tell
    {
        Told what;
        uint8_t who, whom, from, to;
        uint16_t many; /* of the one it is about, after it */
        int sum, killed;
    };

    enum Do : uint8_t
    {
        DO_MOVE,
        DO_STRIKE, /* from the hex to: may be where it stands */
        DO_SHOOT,
        DO_WAIT,
        DO_DEFEND,
        DO_BREAK, /* target: a hex of the walls */
        DO_HEAL,
        DO_TRICK, /* target: a creature casts its spell there */
        /* before the first round, by who knows more of tactics: DO_MOVE and these */
        DO_PICK, /* target: another stack is to be moved */
        DO_START
    };
    struct Order
    {
        Do what;
        uint8_t to;     /* the head's hex */
        uint8_t target; /* a hex of the enemy */
    };

    struct FightSide
    {
        Force army[ARMY];
        bool hero, tight; /* his stacks begin side by side */
        bool tunnel;      /* a way out of his town */
        int attack, defense;
        uint8_t can[ABILITIES]; /* 0..3 */
        uint8_t machines;       /* machineBit() */
        /* his magic */
        bool book;
        int power, mana;
        uint8_t spells[9];
        /* what his artifacts do */
        int8_t cheer, fortune, quick; /* morale, luck, speed */
        uint8_t shooting, resisting, raising; /* % */
        uint8_t harm[4], lasting;    /* % of the damage by School's bits; rounds */
        uint8_t life, lifePart, heals, dragons;
        uint8_t ceiling, ward;       /* levels of spells; 0: none */
        bool noMorale, noLuck, noMagic, noRetreat, bare, company, farShots, wallShots, endless, betterDead;
        uint8_t immune[9], expert[9]; /* bits of spells; expert: he casts it so whatever he has learnt */
        struct
        {
            uint8_t id, power;
        } opens[4];
        /* what he is a master of */
        uint8_t id, level;
        uint8_t used[9]; /* bits of the spells he has cast */
        const HeroFacts & facts() const { return HEROES[hero && id < 156 ? id : 145]; }
        int more( int what, int value ) const { return facts().craft == CRAFT_SKILL && facts().of[0] == what ? value * ( 100 + 5 * level ) / 100 : value; }
        bool master( int spell ) const { return facts().craft == CRAFT_SPELL && facts().of[0] == spell; }
    };
    FightSide fightSide( const Hero & h ); /* all but the army */
    int specialGift( const HeroFacts & h, int level, int who, int what ); /* what his specialty adds to a creature's attack 0, defense 1, speed 2 */
    enum Wants : uint8_t /* what a spell is to be aimed at */
    {
        WANTS_NOTHING, /* it is cast at once */
        WANTS_STACK,
        WANTS_HEX,
        WANTS_STONE,
        WANTS_TWO /* a stack, then another one, or a place */
    };

    struct Fight
    {
        Fighter f[FIGHTERS];
        int count;
        FightSide side[2]; /* 0 attacks, from the left */
        uint8_t ground;    /* the map's */
        uint8_t field;     /* Field */
        bool blocked[HEXES];
        struct
        {
            uint8_t kind, at;
            bool gone;
        } stone[12];
        int stones;
        int round, now; /* now: whose turn, -1: it is over */
        int winner;     /* -1: not yet */
        bool fled, sold; /* sold: he paid for it, and has his army */
        int8_t morale[2]; /* of the armies, without the creatures' own */
        uint8_t last;     /* the side that went last */
        uint32_t seed;
        Spot spot[SPOTS];
        int spots;
        bool cast[2];   /* this round */
        uint8_t summons; /* the only spell of the elementals for this battle, 0 */
        uint8_t far[HEXES], by[HEXES]; /* for the one whose turn it is: hexes to go, the hex before */

        uint8_t arranging; /* the stacks are placed yet: columns from the side's own edge; now: the one that is moved */
        Siege siege;
        uint8_t wall[PARTS]; /* what is left of them */
        uint8_t stonesLeft;       /* the attacker's hero aims the catapult: stones to go; nobody's turn yet */

        Tell tell[160]; /* what happened since tells was put to 0 */
        int tells;

        void begin( const FightSide & left, const FightSide & right, uint8_t ground, uint8_t field, uint32_t seed, const Siege & siege = {}, bool around = false ); /* around: the right one stands around the left one */
        bool act( const Order & o ); /* false: it cannot be done, nothing happened */
        Order think() const;         /* what the computer would do */
        bool canFlee() const { return !side[0].noRetreat && !side[1].noRetreat; }
        bool canFlee( const int who ) const { return canFlee() && !( who && siege.fort && !side[1].tunnel ); }
        void slay( int whose ); /* all of the side, by a code */
        void flee( int who = 0, bool forGold = false ); /* the side's hero leaves the field */

        const Nature & nature( int i ) const
        {
            return NATURES[f[i].who];
        }
        int speed( int i ) const;
        int guard( int i ) const; /* its defense */
        int full( int i ) const; /* the life of one of them, unhurt */
        bool dragon( int i ) const { return ( f[i].who >= 26 && f[i].who <= 27 ) || ( f[i].who >= 68 && f[i].who <= 69 ) || ( f[i].who >= 82 && f[i].who <= 83 ) || ( f[i].who >= 132 && f[i].who <= 135 ); }
        int tail( int i, int at ) const; /* -1: it has none */
        int tail( int i ) const
        {
            return tail( i, f[i].at );
        }
        int at( int hex ) const; /* the living one that stands there, -1 */
        bool stands( int i, int hex ) const; /* could it stand there with its head */
        bool canGo( int hex ) const { return now >= 0 && ( arranging ? zone( hex ) : far[hex] <= speed( now ) ); }
        bool zone( int hex ) const; /* it can be placed there before the battle */
        bool machine( int i ) const { return f[i].who >= CREATURES; }
        bool led( int i ) const; /* its hero orders what it does; false: a machine that acts by itself */
        bool fed( int i ) const; /* the cart has shots for it */
        bool canHeal( int j ) const; /* the tent whose turn it is */
        bool canShoot( int i ) const; /* has shots, and nobody is beside */
        bool canStrike( int from, int target ) const; /* the one whose turn it is, its head on from */
        bool farAway( int i, int j ) const; /* half the damage for the distance */
        bool walled( int i, int j ) const;  /* and for the walls */
        bool gateOpen() const;              /* somebody stands in it */
        bool gateHolds( int side ) const;   /* and lets nobody of this side through */
        bool wet( int i, int hex ) const;   /* the moat would hurt it there */
        bool canBreak( int i ) const;       /* walls */
        bool aiming() const { return stonesLeft && winner < 0; } /* the catapult waits for a DO_BREAK */
        uint8_t wallFull( int part ) const  /* unbroken; 0: a tower without a shooter */
        {
            return !siege.fort ? 0 : part <= WALL_LOWER ? ( siege.fort == 3 ? 3 : 2 ) : part == THE_GATE || siege.fort == 3 || ( siege.fort == 2 && part == TOWER_KEEP ) ? 2 : 0;
        }
        bool outside( int hex ) const;      /* of the walls' line */
        int order( uint8_t * to, int most ) const; /* those who go next */
        /* the damage of i to j: the least and the most */
        void guess( int i, int j, bool shot, int walked, int & low, int & high ) const;
        int spirits( int i ) const; /* its morale */
        int chance( int i ) const;  /* its luck */
        int left( int side ) const; /* stacks alive, without the guests */
        void remains( int side, Force * to ) const; /* the army after the battle */
        /* ---- magic: cast.cpp ---- */
        bool under( int i, int id ) const
        {
            return f[i].turns[id - SHIELD] != 0;
        }
        int effect( int i, int id ) const /* 0: it is not under it */
        {
            return under( i, id ) ? worldSpell( id ).effect[f[i].grade[id - SHIELD]] + ( f[i].artful >> ( id - SHIELD ) & 1 ? art( i, id ) : 0 ) : 0;
        }
        /* ---- what creatures can do beside blows: beasts.cpp ---- */
        bool ill( int i, int id ) const { return f[i].ill[id - STONE_GAZE] != 0; }
        bool still( int i ) const { return under( i, BLIND ) || ill( i, STONE_GAZE ) || ill( i, PARALYZE ); } /* it does nothing */
        bool held( int i ) const;       /* it cannot leave its place */
        bool tricks( int i ) const;     /* it has a spell that it is told to cast */
        bool canTrick( int hex ) const; /* the one whose turn it is, there */
        int demons( int d ) const;      /* that come out of this dead stack */
        int trickSpell( int i ) const;  /* 0: one of several */
        int spellBy( int i, int id, int j ) const; /* the damage of a creature's spell */
        int art( int i, int id ) const; /* how much more a master's spell does on this one */
        int mastery( int side, int id, int j ) const; /* %: more of its damage, or life */
        bool gifted( int i ) const; /* its hero is a master of such creatures */
        int trained( int i, int what ) const; /* so it has more: 0 of attack, 1 of defense */
        int team( int i ) const { return f[i].side ^ under( i, HYPNOTIZE ); } /* who leads it now */
        bool foe( int i, int j ) const { return i != j && ( under( i, BERSERK ) || team( i ) != team( j ) ); }
        int grade( int side, int id ) const; /* 0..3 */
        int price( int side, int id ) const;
        Wants wants( int id ) const; /* of the one whose turn it is */
        int cannot( int id ) const; /* why it cannot be cast now: a line of the game's texts; 0: it can */
        int stance( const int i ) const { const int more = guard( i ) / 5; return more > 1 ? more : 1; } /* what defending adds */
        bool aims( int id, int hex ) const;             /* a good first choice */
        bool aimsNext( int id, int hex, int to ) const; /* and a second one */
        bool castSpell( int id, int hex = NO_HEX, int to = NO_HEX ); /* false: nothing happened */
        int area( int id, int grade, int hex, uint8_t * to ) const;  /* its hexes: at most 19 */
        int lying( int hex, int side ) const; /* the dead or thinned out one there, -1 */
        int spellDamage( int id, int grade, int side, int j ) const;
        int against( int id, double sum, int j ) const; /* what is left of it, on this one */
        double spellForce( int id, int g, int s ) const; /* the same before it comes to whom it hurts */
        int spotAt( int hex ) const;

        void dicesOf( int i, int & low, int & high ) const; /* the damage of one of them */
        int strength( int i, int j, bool shot ) const;      /* its attack against j */

    private:
        void open(); /* the first round */
        void opening(); /* spells of artifacts */
        void machines(); /* the towers and the catapult, before all others */
        bool throwAt( int who, int part ); /* false: nothing is left to break */
        void breakWall( Told how, int who, int part, int much );
        void soak( int i );
        Order march( const Order & otherwise ) const;
        uint32_t dice();
        int roll( int n );
        void add( Told what, int who, int whom, int from, int to, int sum = 0, int killed = 0 );
        void reach();
        int next( const bool * acted, const bool * waited, uint8_t lastSide ) const;
        void newRound();
        void advance();
        bool over();
        int percent( int i, int j, bool shot, int walked, int more ) const;
        int hurt( int j, int damage );
        void strike( int i, int j, bool shot, int hex, int walked );
        void go( int i, int to );
        /* ---- */
        bool takes( int id, int grade, int j ) const;
        bool resists( int j );
        void charm( int j, int id, int turns, int grade );
        struct Caster
        {
            int side, grade, turns;
            int64_t sum; /* of life */
            double force; /* of damage */
            bool hero;
        };
        void cause( const Caster & c, int id, int hex, int to, bool all );
        bool suits( int id, int grade, int j ) const; /* a creature's knack on this one */
        void afflict( int i, int j, int id, int grade );
        void afterwards( int i, int j, bool shot );
        bool wakes( int i ); /* its turn begins; false: it is lost */
        void reborn( int j );
        bool trick( int hex );
        int goodFor( int j, uint8_t * to ) const; /* the spells that a genie may cast on it */
        double dreams( Order & to ) const; /* what the best place for its spell is worth */
        void wither( int j, int mood ); /* the spells on it: -1 the bad ones, 1 the good ones, 0 all */
        void damage( int i, int j, int sum );
        void raise( int j, int64_t life, bool forNow );
        bool trap( int i, int from ); /* it came from there to its hex; true: no further */
        int stoneAt( int hex, uint8_t * to, int & n ) const; /* its number, -1; and all of its hexes */
        int mine() const { return team( now ); }
        int newcomer( int who, int many, int side, int hex );
        void fade(); /* a round is over */
    };

    /* ---- wits.cpp: the computer's hero ---- */
    struct Cast
    {
        uint8_t id, hex, to; /* id 0: none */
    };
    void ponderBegin( const Fight & f, bool seen ); /* a spell for the one whose turn it is; seen: more thoroughly */
    bool ponder( const Fight & f, uint64_t until, Cast & to ); /* true: he has thought it over */
    bool hopeless( const Fight & f, int me ); /* his hero better leaves */
    struct Haste /* a battle that nobody sees: how far it is thought of */
    {
        int thought[2] = { -1, -1 }, blows = 0;
        bool ponders = false;
    };
    bool fightOut( Fight & f, Haste & h, uint64_t until, int stays = -1 ); /* the computer plays for both; true: it is over, or without an end (no winner). stays: whose hero never flees */
    int eagleEye( const Fight & f, int side, const Hero & h, uint8_t * to ); /* the spells that he learns of the enemy's: at most SPELLS */

    uint8_t beastCasts( int who ); /* how many times it can use a spell of its own in a battle */
    bool beside( const Fight & t, int i, int hex, int j ); /* would i with its head there stand next to j */
    bool spellLasts( int id ); /* on a stack, for some rounds */
    int spellMood( int id ); /* 1 for his own, -1 against the enemy, 0: neither */
    int hexNear( int hex, int dir ); /* 0 up and left, then clockwise; -1: none */
    int hexFar( int a, int b );
    inline bool hexField( const int hex )
    {
        return hex >= 0 && hex < HEXES && hex % HEX_COLS > 0 && hex % HEX_COLS < HEX_COLS - 1;
    }
    /* the places of the stacks that wild creatures make, by how strong the hero is against them */
    void fightSplit( int who, int many, double ratio, Force * to );
    double armyStrength( const Force * army );
    int armyKinds( const Force * army, bool company, bool & mixed ); /* of how many towns it is; mixed: the undead are among the living */
    int armyMorale( const Force * army, bool company = false ); /* company: those that are not evil are as of one town */ /* by how its creatures get on */
}
