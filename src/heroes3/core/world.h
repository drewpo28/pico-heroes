/*
 * pico-heroes - the game on the adventure map: the heroes, where one can walk, what lies there.
 * The rules follow VCMI's (GPL-2.0-or-later) where the original's texts do not say them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "arts.h"
#include "map.h"
#include "towns.h"
#include "words.h"

namespace h3
{
    enum Resource
    {
        WOOD,
        MERCURY,
        ORE,
        SULFUR,
        CRYSTAL,
        GEMS,
        GOLD,
        RESOURCES
    };

    struct Step
    {
        uint8_t x, y, dir;
        uint8_t turn; /* 0: today */
    };
    constexpr uint8_t UNFOUND = 255; /* .dir: only where he goes is known, the way is found when he is chosen or sent */

    constexpr uint8_t NOWHERE = 255;
    struct Hero
    {
        uint8_t x, y, z;     /* NOWHERE: in a garrison */
        uint8_t town;        /* whose garrison, NOWHERE: on the map */
        uint8_t owner, type; /* type: 0..17, two for a town */
        uint8_t dir;         /* 0 up, then clockwise */
        bool walking;
        uint16_t done; /* pixels of the 32 between x, y and the next tile */
        uint8_t tight, plain; /* his stacks stand together at a battle's beginning; he does without his Tactics */
        int points, most; /* of movement: left today, a day's */
        bool sleeps;
        uint8_t id;       /* 0..155: the portrait */
        uint8_t skill[4]; /* attack, defense, power, knowledge: his own, see value() */
        int mana, experience;
        bool book;         /* of magic: without it no spell is learnt */
        uint8_t machines;  /* machineBit() of each he has */
        uint8_t level;     /* from 1; behind the experience for as long as the player has not chosen a skill */
        uint8_t noWisdom, noSchool; /* levels since these were offered */
        Able able[ABLE];   /* in the order they were learnt */
        uint8_t spells[9]; /* a bit for each he knows */
        char name[24], rank[24];
        Force army[ARMY];
        Step path[256];
        int steps, at; /* the path from the tile after the hero's: path[at] is next */
        uint16_t worn[WORN], pack[PACK]; /* artifacts */
        uint8_t packed;
        /* till his next battle, or as long as is said */
        bool stables, drank;    /* till the week's end, the day's */
        int8_t cheer, fortune;  /* what places did to the army's morale and luck */
        uint32_t blessed;       /* a bit for each kind of them: once a battle */
        uint8_t boat;           /* he is in one: 1 + its type; 0: he is not */
        /* spells till the day's end: 1 + a fifth of the % that a tile takes more; how often he went through the door; 1 + how well */
        uint8_t fly, wade, doors, disguise, visions;
        uint8_t face; /* 1 + the portrait, if it is another than his usual one */
        uint8_t tricks; /* ENDLESS, LUCKY, BRAVE: by a code, for good */
        int portrait() const { return face ? face - 1 : id; }
        int gives( int gift, int of = -1 ) const; /* what those he wears do, all together */
        int value( int i ) const;                 /* a primary skill with them */
        const HeroFacts & facts() const { return HEROES[id < 156 ? id : 145]; } /* who is nobody is a master of nothing */
        int more( int what, int value ) const; /* what a skill gives him, with his specialty */
        int can( const int what ) const /* 0..3 */
        {
            for ( const Able & a : able )
                if ( a.what == what && a.level )
                    return a.level;
            return 0;
        }
    };
    struct WorldBoat /* nobody is in it. type: 0 of the dead, 1 of a castle, 2 of a fortress */
    {
        uint8_t x, y, z, type, dir;
    };
    constexpr int BOATS = 64;
    constexpr int WANDERING = 8, MOST_HEROES = 16; /* a player's: on the map, with those in garrisons */
    constexpr int HERO_COST = 2500, OFFERS = 2;

    struct Creature
    {
        char name[26], plural[26];
        uint16_t cost[RESOURCES];
        uint16_t growth, horde, hp, speed, attack, defense, low, high, shots;
        uint16_t few, lots; /* in a wild group on the map */
        int value;          /* in the eyes of the computer */
    };
    constexpr int CREATURES = 145;
    /* the war machines follow the creatures in the game's tables */
    enum : uint16_t
    {
        CATAPULT = CREATURES,
        BALLISTA,
        TENT,
        CART,
        FIGHTING /* how many of all that fight */
    };
    enum : uint16_t /* creatures that do something on the map */
    {
        CRYSTAL_DRAGON = 133,
        SHARPSHOOTER = 137,
        NOMAD = 142,
        ROGUE = 143
    };
    int creatureHome( int who ); /* the ground its town is at home on; 255: none. fight.cpp */
    constexpr int machineBit( const int who ) /* in what a hero has; the catapult is always there */
    {
        return 1 << ( who - BALLISTA );
    }

    constexpr int SPELLS = 70, BEASTLY = 11 /* the creatures', after them */, GUILD = 5, SCROLLS = 6, BOOK_COST = 500;
    enum School /* bits */
    {
        EARTH = 1,
        WATER = 2,
        FIRE = 4,
        AIR = 8
    };
    struct Spell
    {
        char name[28], brief[24];
        uint8_t level, schools;
        bool battle;       /* else it is for the map */
        uint8_t cost[4];   /* by how well its school is known */
        uint8_t power;     /* for each point of the hero's */
        uint16_t effect[4];
        uint8_t chance[9];            /* in the guilds, by the town's type */
    };

    struct Town
    {
        uint16_t thing;
        uint8_t type, owner; /* 255: nobody's */
        uint8_t x, y, z;     /* its gate */
        bool built;          /* something, today */
        uint64_t has;        /* a bit a Building */
        uint16_t pool[LEVELS]; /* creatures for hire */
        Force guard[ARMY];
        uint8_t spells[GUILD][SCROLLS]; /* what the guild has or will have, by levels; 255: nothing */
        char name[24];
        /* what the special buildings have; see yards.inc */
        uint16_t caller, callers; /* the portal of summoning: who came, how many are left */
        uint16_t sold;            /* by its merchants of artifacts: a bit a ware, the month above them */
        uint8_t drained;          /* the mana vortex, this week */
        uint8_t spring, springs;  /* the mystic pond: which resource, how much */
    };

    enum BuildState
    {
        BUILT,
        CAN,
        NEEDS, /* another building first */
        POOR,
        TODAY, /* one a day */
        NEVER
    };

    struct World
    {
        int day; /* from 0 */
        int have[RESOURCES];
        uint8_t player; /* the person's colour */
        Hero list[MOST_HEROES + 1]; /* the player's; the last place is for none: nowhere, without movement */
        int heroes, now;            /* now: the chosen one, MOST_HEROES: none is on the map */
        Hero offer[OFFERS];         /* in the taverns this week */
        bool offered[OFFERS];
        const Hero & hero() const
        {
            return list[now];
        }
        char message[96];
        uint32_t messageMs; /* for how long yet */
    };

    /* ---- what is chosen before a game ---- */
    constexpr uint8_t ANYONE = 255, NO_ONE = 254, NO_PLAYER = 255;
    enum Bonus : uint8_t
    {
        BONUS_ANY,
        BONUS_ART,
        BONUS_GOLD,
        BONUS_GOODS,
        BONUSES
    };
    struct Setup /* it is saved as it lies; all of it 0: nothing was chosen */
    {
        uint8_t who[8];   /* 0: the computer, else the number of a person */
        uint8_t town[8];  /* its kind; ANYONE: any */
        uint8_t hero[8];  /* ANYONE, NO_ONE */
        uint8_t bonus[8]; /* Bonus */
        char name[8][16]; /* the persons' */
        uint8_t limit;    /* minutes for a turn of a person, 0: as many as he likes */
        uint8_t kept[3];
    };
    enum SetupPart
    {
        SETUP_TOWN,
        SETUP_HERO,
        SETUP_BONUS
    };
    constexpr int worldRare( const int type ) /* what a town of this kind gives as a bonus; RESOURCES: wood and ore */
    {
        constexpr uint8_t is[TOWN_TYPES] = { RESOURCES, CRYSTAL, GEMS, MERCURY, RESOURCES, SULFUR, RESOURCES, RESOURCES, MERCURY };
        return is[type % TOWN_TYPES];
    }
    Setup setupUsual( const Seats & s, uint8_t persons, const Setup * names = nullptr );
    bool setupMay( const Setup & now, const Seats & s, int player, SetupPart part ); /* there is something to choose */
    void setupNext( Setup & to, const Seats & s, int player, SetupPart part, int by );  /* by: -1, 1 */
    void setupTake( Setup & to, const Seats & s, int player ); /* the next person plays this one; who did goes where that one was */
    int setupPersons( const Setup & s );
    void worldSetup( const Setup * s, int first = NO_PLAYER ); /* for the next worldStart(); nullptr: nothing is chosen. first: who of the persons is at the board */
    const Setup & worldSetup();
    Setup worldCame(); /* the same with what "random" turned out to be in this game */
    bool saveSetup( const uint8_t * save, uint32_t n, Setup & to, int & player ); /* of a saved game; false: nothing was chosen for it */
    /* several persons at one board: when the turn comes to another of them, worldHanded() says so once; the one at the
     * board is he then, and all that was drawn for the other one is not right any more */
    bool worldSeveral();
    bool worldHanded();
    bool worldMorning(); /* he looks at it: what the new day has for him; false: nothing new */
    bool worldLeaves();  /* he is out of the game, the others play on: worldEndTurn() */
    const char * worldPersonName( int player );

    /* before the sprites are loaded: random things become real ones, the first player gets the map's heroes, or one.
     * false: nobody to play for (the map can still be looked at) */
    bool worldStart( Map & map, const Lod & texts, uint32_t seed );
    void worldDifficulty( int level ); /* 0 easy .. 4 impossible: what the next worldStart() gives */
    void worldDrop();
    void worldRivals( bool play ); /* the computer plays for the others from the next worldStart() on; else they only stand there */
    const World & world();
    struct Figures /* what the maker of maps wants to know of the rules */
    {
        int value[CREATURES];
        uint16_t growth[CREATURES], few[CREATURES], lots[CREATURES]; /* how many stand on a map at the start: from, to */
        uint8_t level[SPELLS], schools[SPELLS], home[80]; /* home: who lives in a dwelling, by its sub */
    };
    bool worldFigures( const Lod & texts, Figures & to ); /* without a world too */
    bool worldNewcomer( int thing ); /* creatures that came with a month: the last ones on the map's list, wherever they stand */
    bool worldPlays();
    constexpr int MOST_LEVELS = 74;
    int worldExperience( int level ); /* what a level needs */
    int worldLearnt( const Hero & h, int experience ); /* what he makes of it */
    int worldManaMost( const Hero & h );
    /* a hero of the player's comes to the next level, one level at a time; nullptr: nobody does */
    struct Rise
    {
        int hero;
        uint8_t level, primary; /* primary: 0 attack .. 3 knowledge: he has it already */
        Able choice[2];         /* as he would have it */
        int choices;
    };
    const Rise * worldRise();
    void worldRose( int choice );
    /* about: without the name. false: this version has nothing yet for it to work on */
    bool worldAbility( int what, int level, char * name, uint32_t size, char * about = nullptr, uint32_t aboutSize = 0 );
    bool worldMayDismiss();
    int worldArtsOf( const Hero & h ); /* how many artifacts he has */
    bool worldDismiss( int hero ); /* for good, one in a garrison too; false: he is the last thing the player has */
    /* a place on the map has something to say, or to choose from */
    enum AskSet : uint8_t /* where its pictures are */
    {
        ASK_RESOURCE, /* by Resource */
        ASK_SKILL,    /* the primary ones, then experience */
        ASK_ARMY,     /* a creature + 2 */
        ASK_ART,      /* by its number */
        ASK_MORALE,   /* 3 + how much */
        ASK_LUCK,
        ASK_ABLE,     /* a secondary skill * 3 + 2 + its level */
        ASK_SPELL,
        ASK_HALL, /* the buildings of a kind of town, and of the others after it */
        ASK_SETS = ASK_HALL + TOWN_TYPES
    };
    struct Ask
    {
        char title[40], text[2048]; /* title: may be empty */
        char option[8][40];
        struct
        {
            uint8_t set, frame;
        } picture[8]; /* of each option but the refusal */
        int options;  /* 0: only to be read */
        bool refusal; /* the last option is one */
        bool all;     /* nothing to choose from: these he gets */
        bool plain;   /* yes or no, without pictures: two options */
        bool news;    /* a place says it and that is all: panelNews() may have it */
    };
    bool worldAsks( const Lod & texts, Ask & to ); /* once */
    bool worldFound( Ask & to ); /* what he picked up, for panelNews(); once, and only with prefs.corner */
    void askShow( Ask & to, AskSet set, int frame, const char * under ); /* one more picture of what it is about: nothing to choose */
    void askOr( Ask & to ); /* yes or no: the refusal too */
    void worldAnswer( int option );
    enum HireState
    {
        HIRE_CAN,
        HIRE_POOR,
        HIRE_MANY,
        HIRE_GATE, /* another hero stands there */
        HIRE_NOBODY
    };
    /* ---- places with a window of their own: the chosen hero is there ---- */
    enum StallKind : uint8_t
    {
        STALL_POST,      /* resources for resources */
        STALL_BLACK,     /* resources for artifacts */
        STALL_FREELANCE, /* creatures for resources */
        STALL_ALTAR,     /* creatures or artifacts for experience */
        STALL_UNIVERSITY,
        STALL_FORT, /* on a hill: creatures made better */
        STALL_DWELLING,
        STALL_TAVERN,
        STALL_GARRISON, /* an army there, or those who found no place in the hero's */
        STALL_DOCK,     /* where boats are built */
        STALL_RELICS,   /* artifacts for resources: the other side of a town's STALL_BLACK */
        STALL_BONES,    /* creatures become skeletons */
        STALL_GIVE,     /* resources for another player: the other side of STALL_POST, and of a town's market */
        STALL_THIEVES,  /* a den of them: what is known of the players. This one and the next have no stall.cpp */
        STALL_PUZZLE    /* another obelisk was seen */
    };
    struct Stall
    {
        StallKind kind;
        int thing;
        char name[40];
        int town;         /* it is one of the buildings there: worldYardClose() after it; -1 */
        uint8_t building;
    };
    /* the towns' special buildings */
    struct YardIs
    {
        StallKind kind;
        bool guest; /* only for a hero at the gate */
    };
    bool worldYard( const Town & t, int building, YardIs & what ); /* it has a window of its own */
    bool worldYardOpen( int town, int building ); /* worldStall() says it then; false: a hero must be there */
    void worldYardClose();
    int worldTownGives( int town, int lines[4] ); /* to the heroes who are there; lines of genrltxt.txt that tell of it: how many */
    int worldPerk( const Hero & h, int gift );    /* what all his player's heroes have by buildings */
    void worldPond( const Town & t, int & what, int & many ); /* this week */
    int worldGates( int from, int * to, int most ); /* the towns a castle gate leads to */
    bool worldGate( int from, int to );
    const Force * worldStacks(); /* whom the transformer takes */
    int worldBones( int who );   /* what one becomes there: himself, a skeleton, a bone dragon */
    bool worldBonesMake( int cell );
    bool worldRelicRate( int art, int resource, int & gives, int & gets );
    bool worldRelicSell( int place, int resource ); /* of the doll */
    constexpr int WARES = 7, STALL_MARKETS = 5; /* its rates are those of so many markets */
    constexpr int TUITION = 2000;
    bool worldStall( Stall & to ); /* once */
    const Force * worldPost( int thing );                  /* who stands there, or waits: 7 cells */
    /* a stack of the player's; hero, town: whose it is or where he stands, -1 */
    int worldBetterHere( const Force & f, int hero, int town, int sum[RESOURCES] ); /* what it can become and for how much, NOBODY */
    bool worldImproveHere( const Force & f, int hero, int town ); /* false: it cannot, or he is too poor */
    void worldDismissForce( const Force & f );
    int worldTownOf( int hero ); /* the player's town he is in or at, -1 */
    bool worldPostMay( int thing, int from, int to ); /* it lets them go, or lets them in */
    bool worldPostMove( int thing, int from, int to ); /* cells 0..6 there, 7..13 the hero's */
    void worldPostLeave();                                 /* those who wait go away */
    int worldWare( int thing, int n );                 /* the black market's: an artifact, 0: sold */
    int worldWarePrice( int art, int resource );
    bool worldWareBuy( int thing, int n, int resource );
    bool worldHireling( int who, int want, int & gives, int & gets ); /* what so many creatures bring */
    bool worldHirelingSell( int cell, int want, int times );
    int worldOffering( int who ); /* experience for a creature on the altar */
    int worldRelic( int art );    /* for an artifact; 0: it is not taken */
    bool worldOfferArmy( const int * many ); /* of each stack; one creature stays */
    void worldOfferArts( const uint16_t * arts, int count ); /* they are not on the hero any more */
    bool worldGood( const Hero & h ); /* he does not sacrifice the living */
    bool worldEvil( const Hero & h ); /* nor he artifacts */
    void worldCourses( int thing, uint8_t to[4] ); /* the skills a university teaches */
    enum CourseState
    {
        COURSE_CAN,
        COURSE_KNOWN,
        COURSE_FULL,
        COURSE_POOR
    };
    CourseState worldCourseState( int what );
    bool worldCourse( int what );
    int worldBetter( int who );      /* what a creature becomes, NOBODY */
    void worldBetterCost( int cell, int sum[RESOURCES] ); /* at the hill fort */
    bool worldImprove( int cell );
    int worldDwelling( int thing, int slot, int & many ); /* who waits there, NOBODY; 4 slots */
    bool worldDwellingHire( int thing, int slot, int many );
    HireState worldInnState( int offer );
    bool worldInnHire( int offer );
    void worldStep( uint32_t ms );
    void worldClick( int x, int y, int z ); /* a tile of the hero's level: a path there; the same again: go */
    /* what a click there would do, for the pointer */
    enum Aim
    {
        AIM_NOTHING,
        AIM_LATER, /* not known yet: ask again, a frame's share of the search is done each time */
        AIM_HERO,
        AIM_TOWN,
        AIM_MOVE,
        AIM_ATTACK,
        AIM_VISIT,
        AIM_MEET, /* another hero of the player's */
        AIM_SAIL, /* on the water, or into a boat */
        AIM_LAND,
        AIM_FLOATING /* a thing on the water */
    };
    Aim worldLook( int x, int y, int z, int & turn ); /* turn: 0 today, 1 tomorrow... */
    /* ---- the heroes: numbers in world().list ---- */
    int worldWanderers( int * to = nullptr ); /* those on the map; to: room for WANDERING */
    void worldSelect( int hero );
    /* ---- artifacts ---- */
    void worldArt( uint16_t art, char * name, uint32_t size, char * about = nullptr, uint32_t aboutSize = 0 );
    bool worldArtMove( int a, int from, int b, int to ); /* places of two heroes, or of one: artMove() */
    int worldArtWhole( int hero, int place );            /* what it would make with the others he wears; 0 */
    bool worldArtJoin( int hero, int whole );
    bool worldArtSplit( int hero, int place );
    /* ---- the sea ---- */
    void worldLands( const Lod & sprites ); /* after worldStart(): where there is cursed ground and the like; the masks are with the sprites */
    int worldBoats( const WorldBoat *& list );
    enum DockState : uint8_t
    {
        DOCK_CAN,
        DOCK_POOR,
        DOCK_TAKEN, /* a boat lies there already */
        DOCK_NONE   /* there is no water where it could be let down */
    };
    constexpr int BOAT_GOLD = 1000, BOAT_WOOD = 10;
    /* of a town, or, town -1, of a shipyard on the map */
    DockState worldDockState( int town, int thing );
    int worldDockBoat( int town ); /* the type of the boats built there */
    bool worldDockBuild( int town, int thing );
    /* ---- the spells for the map ---- */
    enum CastState : uint8_t
    {
        CAST_NOT,  /* worldAsks() says why */
        CAST_DONE,
        CAST_AIM,  /* it wants a tile: worldCastAt() */
        CAST_TOWN, /* it wants a town: worldPortal() */
        CAST_VIEW  /* the world is shown */
    };
    enum MapSpell : uint8_t /* by their numbers */
    {
        SUMMON_BOAT,
        SCUTTLE_BOAT,
        VISIONS,
        VIEW_EARTH,
        DISGUISE,
        VIEW_AIR,
        FLY,
        WATER_WALK,
        DIMENSION_DOOR,
        TOWN_PORTAL
    };
    CastState worldCast( int spell );
    bool worldCastMay( int spell, int x, int y ); /* a tile of the hero's level */
    void worldCastAt( int spell, int x, int y );
    int worldPortals( int * towns, int most ); /* those he may go to; the nearest first */
    void worldPortal( int town );
    int worldTheirCasts( int spell ); /* how often the computer players did it: for the checks */
    /* what a spell shows of the world; a tile unseen too. -1: nothing, else a picture of vwsymbol.def without the owner's row */
    struct Mark
    {
        uint8_t x, y, what, owner; /* owner: 0..7, 8 nobody */
    };
    int worldMarks( int z, int spell, Mark * to, int most ); /* spell: VIEW_EARTH, VIEW_AIR, -1: only what is seen */
    /* ---- battles ---- */
    struct Siege
    {
        uint8_t fort;  /* 0: there are no walls, 1 fort, 2 citadel, 3 castle */
        uint8_t type;  /* the town's */
        uint8_t built; /* how many buildings, without the improved ones: the towers' strength */
    };
    enum Field : uint8_t /* what of the place matters more than the ground */
    {
        FIELD_LAND,
        FIELD_SHORE,
        FIELD_SHIP, /* its deck */
        FIELD_CURSED,
        FIELD_MAGIC,
        FIELD_HOLY,
        FIELD_EVIL, /* fog */
        FIELD_CLOVER,
        FIELD_LUCID,
        FIELD_FIERY,
        FIELD_ROCKS,
        FIELD_CLOUDS,
        FIELD_SHIPS, /* two of them, side by side */
        FIELDS
    };
    struct Battle
    {
        Force army[2][ARMY]; /* who attacks and who defends */
        int thing;           /* the wild creatures, or the town */
        uint8_t ground;      /* where it is */
        uint8_t field;       /* Field */
        uint32_t seed;
        Siege siege;
        char name[64]; /* of the other side */
        bool around;   /* they stand around the hero's army */
        bool hush;     /* no magic there */
        const Hero * hero; /* of army[1]; nullptr */
        const Hero * left; /* of army[0], who attacks */
        uint8_t mine;      /* the person's side: 1 when he is attacked */
        bool both;         /* both sides are persons at this board */
        uint8_t home;      /* 1 + the town whose buildings help army[1], 0 */
    };
    enum Outcome
    {
        BATTLE_WON,
        BATTLE_LOST,
        BATTLE_FLED,
        BATTLE_SOLD /* surrendered: for worldRansom() he and his army are free */
    };
    struct FightSide;
    void worldAtHome( FightSide & s, const Battle & b ); /* what a town's buildings do for its defenders */
    const Battle * worldBattle(); /* to be fought now, once; nullptr: none */
    /* how it ended: what is left of the two armies, the experience for it */
    /* mine, theirs and how: the person's */
    int worldGold( int player );
    void worldSide( int side ); /* before all these, when both are persons: whose the result is */
    void worldFought( Outcome how, const Force * mine, const Force * theirs, int experience, Outcome theirHow = BATTLE_LOST ); /* theirHow: when he won */
    /* ---- the end of the game ---- */
    /* ---- codes, see cheats.inc: "vcmiteleport 10 20" ---- */
    enum : uint8_t
    {
        ENDLESS = 1,
        LUCKY = 2,
        BRAVE = 4
    };
    enum Cheat : uint8_t
    {
        CHEAT_NONE,  /* world().message says why */
        CHEAT_DONE,  /* and what it did */
        CHEAT_BATTLE /* nothing is done: battleCheat() */
    };
    Cheat worldCheat( const char * line, int town, int x, int y ); /* the town it may be for, the tile of the pointer; -1: none */
    void worldCheats();  /* one was used in a battle */
    bool worldCheated(); /* ever in this game */

    enum Ending : uint8_t
    {
        GOES_ON,
        WON,
        LOST
    };
    bool worldJudge();    /* when nothing waits: is it over, by the usual rules and the map's; true: worldAsks() has something to say of it */
    Ending worldEnding(); /* when that was read */
    struct Result
    {
        int days, base, points; /* base: without the difficulty */
        int difficulty;
        char rank[26]; /* the creature that is as good */
    };
    int scoreCreature( int points ); /* scores.cpp */
    Result worldResult(); /* as it stands now */
    /* before worldFought(): the mana that is left to the person's hero and to the other one, his war machines */
    void worldMana( int left, int theirs = -1, const uint8_t * learnt = nullptr, int spells = 0 ); /* learnt: by the person's hero, of the enemy's */
    void worldMachines( int left );
    int worldRansom( const Hero & h, const Force * army ); /* what his surrender costs */
    int worldNext();                          /* the next one that can still go today, -1 */
    int worldMet();                           /* the chosen one came to this one, once; -1 */
    /* stacks between two heroes: cell 0..6 of the first, 7..13 of the second */
    bool worldTrade( int a, int b, int from, int to );
    void worldForm( int hero, bool tight, bool plain ); /* how his army stands in a battle */
    void worldDivide( const Force & from, const Force & to, int there ); /* of the first one's creatures so many in the second, the rest in the first */
    void worldGo();
    void worldStop();
    void worldEndTurn();
    bool worldTurning(); /* the others play: worldStep() does it, till the new day */
    /* their last turn once more, as far as the person sees it: worldStep() shows it, the game itself waits */
    bool worldPast(); /* there is something to show */
    bool worldReplay();
    bool worldReplaying();
    void worldReplayEnd(); /* it is enough; also by itself */
    void worldPastHold( bool on ); /* the next loading is of the same game for another person: it is kept */
    void worldChanges( int thing ); /* the scene's: before one becomes another */
    /* another player's hero, as far as the person sees him */
    struct Stranger
    {
        uint8_t x, y, z, dir, type, owner, boat; /* the last three as in Hero */
        bool walking;
        uint16_t done;
        uint8_t id;
    };
    constexpr int STRANGERS = 56;
    int worldStrangers( Stranger * to );
    const Hero * worldMover(); /* the one of them who walks where the person sees it; nullptr */
    bool worldClosed( int x, int y, int z ); /* nobody can stand there or come to it */
    bool worldSeen( int x, int y, int z ); /* the player knows the tile; one outside of the map: false */
    void worldLookAround(); /* what is seen from all that the player has: at once for the heroes' steps, this is for any other change */
    void worldName( int x, int y, int z, char * to, uint32_t size ); /* what stands there */

    struct Shows /* the same for one who looks closer */
    {
        const Hero * hero;
        const Town * town;
        bool close; /* all is known of the two: theirs is the player's side, or a spell shows it */
        char title[80], text[400];
    };
    bool worldTell( const Lod & texts, int x, int y, int z, Shows & to );
    void worldCell( const Lod & texts, const char * file, int line, int column, char * to, uint32_t size ); /* of a table of the game's */
    void worldCreatureAbout( const Lod & texts, int who, char * to, uint32_t size ); /* what it can do beside its numbers, "" */

    /* ---- towns ---- */
    int worldTowns();
    const Town & worldTown( int i );
    int worldEntered(); /* the town the player goes into now, once; -1: none */
    void worldEnter( int i );
    int worldVisitor( const Town & t ); /* the hero at its gate, -1 */
    int worldKeeper( const Town & t );  /* the hero in its garrison, -1 */
    const Force * worldGuard( const Town & t ); /* what stands in the garrison: the hero's army, if one is there */
    /* the hero at the gate into the garrison, the one there out of it, or both */
    enum SwapState
    {
        SWAPPED,
        SWAP_NOBODY,
        SWAP_ROOM, /* the armies do not go together */
        SWAP_MANY  /* there are eight on the map */
    };
    SwapState worldSwap( int town );
    HireState worldHireState( const Town & t, int offer );
    bool worldHire( int town, int offer );
    void worldRumor( const Lod & texts, char * to, uint32_t size ); /* this week's */
    /* resources for another player of the game: he has them at once; a person at this board hears of it at the beginning of his turn */
    int worldOthers( uint8_t to[8] ); /* whom he may give them: how many */
    const char * worldColour( int player ); /* "Red" */
    bool worldGive( int resource, int player, int sum );
    /* the market: so many of one resource for so many of another. The more markets, the better; false: the same resource */
    bool marketRate( int markets, int give, int want, int & gives, int & gets );
    int worldMarkets(); /* in the player's towns */
    bool worldDeal( int give, int want, int times, int markets = -1 ); /* -1: the player's own */
    /* ---- magic ---- */
    const Spell & worldSpell( int id );
    void worldSpellAbout( const Lod & texts, int id, char * to, uint32_t size );
    int worldGuild( const Town & t );                 /* its level, 0: none */
    int worldScrolls( const Town & t, int level );    /* how many spells the level (0..4) has */
    bool worldKnows( const Hero & h, int spell ); /* by his artifacts too */
    int worldMastery( const Hero & h, int spell ); /* 0..3: of the best of its schools */
    bool worldBuyBook( int hero ); /* he is in a town with a guild; its spells are learnt at once */
    int worldSmith( const Town & t, int id ); /* the war machine that is sold in the building, 0: none is */
    bool worldBuyMachine( int hero, int who );
    void worldResource( int r, char * name, uint32_t size );
    enum WordOf : uint8_t
    {
        WORD_SPELL,
        WORD_CREATURES, /* many of them */
        WORD_BUILDING   /* by the town's kind * 64 + its id */
    };
    void worldWord( const Lod & texts, WordOf of, int n, char * to, uint32_t size ); /* what it is called; no game needs to be there */
    void worldLine( const Lod & texts, const int * lines, int count, char * to, uint32_t each ); /* of the game's general texts */
    BuildState worldBuildState( const Town & t, int id );
    const uint16_t * worldCost( const Town & t, int id ); /* by Resource */
    uint64_t worldMissing( const Town & t, int id );      /* what is to be built before */
    void worldBuilding( const Town & t, int id, char * name, uint32_t size, char * about = nullptr, uint32_t aboutSize = 0 );
    bool worldBuild( int town, int id );
    const Creature & worldCreature( int who );
    int worldGrowth( const Town & t, int level ); /* a week */
    bool worldRecruit( int town, int level, int who, int many ); /* into the garrison, or to the hero at the gate */
    /* stacks: cell 0..6 the garrison's, 7..13 the hero's at the gate */
    bool worldMove( int town, int from, int to );
    void worldIncome( int sum[RESOURCES] ); /* a day, all of it */
    int worldTownIncome( const Town & t );  /* gold */
    /* ---- the windows about the kingdom: realm.inc ---- */
    struct Quest /* one that a seer or a guard told of */
    {
        uint8_t x, y, z;
        int days; /* left, 0: as many as he likes */
        char text[200], limit[80]; /* what is wanted; till when */
    };
    int worldQuests( uint16_t * to, int most ); /* their things, in the order they were told */
    void worldQuest( int thing, Quest & to );
    void worldObelisks( int & seen, int & all ); /* seen: by him and his allies */
    bool worldGrailAt( int & x, int & y, int & z ); /* where it was buried; false: nowhere */
    struct Holding /* what he owns beside towns and mines */
    {
        uint8_t picture; /* of flagport.def */
        uint8_t count;
        uint16_t thing; /* one of them */
    };
    int worldHoldings( int mines[RESOURCES], Holding * to, int most );
    void worldHoldingName( const Holding & of, char * to, uint32_t size );
    int worldTaverns(); /* in his towns: so well the thieves tell of the others */
    enum Rank : uint8_t
    {
        RANK_TOWNS,
        RANK_HEROES,
        RANK_GOLD,
        RANK_COMMON, /* wood and ore */
        RANK_RARE,
        RANK_OBELISKS,
        RANK_ARTS,
        RANK_ARMY,
        RANK_INCOME,
        RANK_KINDS
    };
    struct Best /* of a player's */
    {
        int hero, who;    /* a hero's portrait, a creature; -1 */
        uint8_t skill[4];
        uint8_t manner;   /* 1 warrior, 2 builder, 3 explorer, 4 a person, 0 none */
        char name[24];
    };
    struct Ranks
    {
        int players;
        uint8_t who[8];           /* their colours */
        uint8_t place[RANK_KINDS][8];  /* of each: 0 the first */
        int64_t value[RANK_KINDS][8];
        Best best[8];
    };
    void worldRanks( Ranks & to );
    void worldSleep( bool yes );
    void worldDig(); /* the chosen hero, for the grail: a whole day */
    int worldHoles( const uint8_t ( *&at )[3] ); /* x, y, z of those dug */
    const char * worldMapName();

    /* the scene's part: a thing looks different now, or is not there (its z is NOWHERE) */
    void sceneThing( int number );
    void sceneTile( int x, int y ); /* of the hero's level: an arrow comes or goes */
    void sceneSeen( int y, int x0, int x1, int z ); /* in this row, both ends in: some of them are known now */
    void sceneShow( int x, int y, int z ); /* the view goes there for a while, after the windows; several one after another */
}
