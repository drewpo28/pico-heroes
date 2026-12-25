/*
 * pico-heroes3 - H3M maps: terrain, what stands on it, the towns' and the heroes' armies. Everything else is read past.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    struct Tile /* as in the file */
    {
        uint8_t terrain, view, river, riverDir, road, roadDir, mirror;
    };
    static_assert( sizeof( Tile ) == 7, "the map's tiles are used as they lie" );

    struct Force /* a stack of an army */
    {
        uint16_t who, many; /* who: a creature's number, NOBODY, or ANY_CREATURE + ... */
    };
    constexpr uint16_t NOBODY = 0xFFFF, ANY_CREATURE = 0x8000; /* + level * 2 (+ 1: the better one) */
    constexpr int ARMY = 7;

    /* the heroes' secondary skills, by the game's numbers */
    enum Ability : uint8_t
    {
        PATHFINDING,
        ARCHERY,
        LOGISTICS,
        SCOUTING,
        DIPLOMACY,
        NAVIGATION,
        LEADERSHIP,
        WISDOM,
        MYSTICISM,
        LUCK,
        BALLISTICS,
        EAGLE_EYE,
        NECROMANCY,
        ESTATES,
        FIRE_MAGIC,
        AIR_MAGIC,
        WATER_MAGIC,
        EARTH_MAGIC,
        SCHOLAR,
        TACTICS,
        ARTILLERY,
        LEARNING,
        OFFENSE,
        ARMORER,
        INTELLIGENCE,
        SORCERY,
        RESISTANCE,
        FIRST_AID,
        ABILITIES
    };
    struct Able
    {
        uint8_t what, level; /* 1 basic, 2 advanced, 3 expert; 0: an empty place */
    };
    constexpr int ABLE = 8; /* a hero has no more */

    /* Artifacts: 0 none, then the game's numbers; a scroll is ART_SCROLL + its spell, a place that a combined one takes ART_LOCK + the place it is at */
    constexpr int WORN = 19, PACK = 64;
    constexpr uint16_t ART_SCROLL = 0x100, ART_LOCK = 0x8000;

    struct Extra /* a town's or a hero's, one in a prison too; or what guards a thing, and what it gives */
    {
        char name[24]; /* "": to be made up */
        Force army[ARMY];
        bool hasArmy;
        bool custom, fort; /* a town: bits say what is built; without them, is there a fort */
        uint8_t bits[6];
        uint8_t hero; /* its number, 255: any */
        uint8_t face; /* its portrait + 1, 0: his usual one */
        bool ownSpells, ownSkills; /* a hero's are the map's, not his usual ones */
        Able able[ABLE];           /* with ownSkills */
        bool ownPrimary;
        uint8_t primary[4];
        uint8_t machines;          /* the war machines he has: bits, the ballista, the tent, the cart */
        int experience;            /* 0: the map does not say */
        uint32_t teaches;          /* a witch: bits of what she may */
        uint8_t spells[9];         /* bits: a hero's, or what a town's guild must have */
        uint8_t never[9];          /* and what it must not */
        bool ownArts, book;        /* a hero's artifacts are the map's; has he a book */
        uint16_t worn[WORN], pack[16]; /* pack[0]: what monsters have with them */
        int goods[7];              /* and these */
        uint32_t text;             /* what the map says there, in Map::text; 0: nothing */
        uint16_t deed;             /* the number of its Deed + 1, 0: none */
        bool stays;                /* a garrison: its army is not to be taken away */
    };
    constexpr uint16_t NO_EXTRA = 0xFFFF;

    /* what an event, a box or a seer gives or takes; and what a seer wants */
    struct Grant
    {
        int experience, mana;
        int8_t morale, luck;
        uint8_t primary[4];
        Able able[ABLE];
        uint16_t art[16];  /* 0: none */
        uint8_t spells[9]; /* bits */
        int goods[7];
        Force army[ARMY];
    };
    enum Errand : uint8_t /* what a seer or a guard asks for, by the format's numbers */
    {
        NO_ERRAND,
        REACH_LEVEL,
        HAVE_SKILLS,
        BEAT_HERO,
        BEAT_MONSTER,
        BRING_ARTS,
        BRING_ARMY,
        BRING_GOODS,
        BE_HERO,
        BE_PLAYER
    };
    struct Deed /* of an event, a box, a seer, a guard with a quest */
    {
        uint8_t players;     /* bits: whom an event waits for */
        bool computer, once; /* for them too; it is gone after it */
        Errand errand;
        uint32_t what;    /* a level, a hero, a player; the format's number of whom to beat */
        int last;         /* the last day, -1: any */
        uint32_t said[3]; /* in Map::text: at first, till it is done, then; 0: the game's own words */
        uint16_t target;  /* the thing to beat, NO_EXTRA: none; the game's part */
        Grant wants, gives;
    };
    struct Dated /* on a day, for players or for a town */
    {
        uint32_t text;
        int goods[7];
        uint8_t players; /* bits */
        bool human, computer;
        uint16_t first, every; /* from 0; every: 0 once */
        uint16_t town;         /* its Extra, NO_EXTRA: it is for the players */
        uint8_t bits[6];       /* what gets built there */
        uint16_t army[7];      /* and who comes into the dwellings */
    };

    constexpr uint16_t SAME_AMOUNT = 0x8000; /* with a monster's amount: they do not get more by the week */
    struct Thing
    {
        uint8_t x, y, z, owner; /* 255: nobody's */
        uint16_t kind;
        uint16_t phase;  /* so that not all of them move in step; till the game begins a town's own number, or that of the town a random dwelling is like, or the one quests know a monster or a hero by */
        uint16_t amount; /* of a resource (gold in hundreds), of monsters; 0: random; of the grail: how far from there it may be; of an abandoned mine: bits of what it may give; of a place for a campaign's hero: his number, 255: by his strength << 8, the best is the highest */
        uint16_t extra;  /* the number of its Extra, NO_EXTRA */
        uint8_t temper;  /* of monsters: 0 compliant, friendly, aggressive, hostile, 4 savage; and STAYS_PUT */
    };
    constexpr uint8_t STAYS_PUT = 8; /* they never flee */

    struct Kind
    {
        char def[13];
        uint8_t priority, id, sub, type; /* type: 2 a creature, 3 a hero, 4 an artifact, 5 a treasure */
        uint8_t block[6], visit[6];      /* rows upwards from the thing's, bit n: n tiles left of its */
        Sprite * sprite;
    };

    constexpr int SPARE_THINGS = 56; /* room for heroes that are not of the map */
    constexpr int NEWCOMERS = 256;   /* and behind them for the creatures that a month brings */
    enum Win : uint8_t /* the format's numbers */
    {
        WIN_ART,
        WIN_ARMY,
        WIN_GOODS,
        WIN_CITY,
        WIN_GRAIL,
        WIN_HERO,
        WIN_TOWN,
        WIN_BEAST,
        WIN_DWELLINGS,
        WIN_MINES,
        WIN_BRING /* an artifact to a town */
    };
    enum Loss : uint8_t
    {
        LOSS_TOWN,
        LOSS_HERO,
        LOSS_TIME
    };

    /* what the map's head says of a player */
    struct Seat
    {
        bool human, computer; /* who may play him; neither: there is none */
        bool anyTown;         /* his kind of town may be left to chance, or chosen */
        uint16_t towns;       /* bits: the kinds he may have */
        bool mainTown, newHero, anyHero; /* he has a main town; a hero comes to its gate; he has a random one on the map */
        uint8_t at[3];        /* the main town's x, y, z */
        uint8_t hero;         /* the main one, 255: none; */
        char name[24];        /* if the map calls him otherwise */
    };
    struct Seats
    {
        Seat of[8];
        uint8_t heroes[20]; /* bits: those that may be chosen */
        uint8_t closed[156]; /* bits: the players a hero is not for */
    };

    struct Map
    {
        uint32_t version = 0;
        int size = 0, levels = 0, kinds = 0, things = 0;
        uint8_t humans = 0;     /* a bit for each player a person may be */
        uint8_t players = 0;    /* and for each there is */
        uint8_t difficulty = 0; /* 0..4 */
        uint8_t win = 255, loss = 255; /* the format's special conditions; 255: none */
        bool alsoUsual = true;  /* all enemies defeated is a victory too */
        uint16_t winWhat = 0;   /* the artifact, creature or resource; a town's hall, 0..2 */
        uint32_t winMany = 0;   /* and how many; its fort, 0..2 */
        uint8_t winAt[3] = {}, lossAt[3] = {}; /* x, y, z of the town, the hero, the monster */
        uint16_t lossDays = 0;
        uint8_t team[8] = {};   /* 255: nobody's friend */
        Seat seat[8] = {};
        uint8_t levelMost = 0;  /* no hero gets further; 0: any level */
        uint8_t awaits[20] = {}; /* a bit for each hero that a campaign is to bring here */
        uint8_t manner[8] = {}; /* how the computer plays for each: 1 warrior, 2 builder, 3 explorer, 0 any */
        uint8_t heroes[20] = {}; /* a bit for each that may be hired */
        uint8_t named[20] = {};  /* and for each that stands on the map for a player */
        uint8_t noSpells[9] = {}; /* a bit for each that is not in this game */
        uint32_t noAble = 0;      /* and for each secondary skill */
        uint8_t noArts[18] = {};  /* and for each artifact */
        char name[64] = "";
        Tile * tile = nullptr;
        Kind * kind = nullptr;
        Thing * thing = nullptr; /* in the order they are drawn */
        int extras = 0;
        Extra * extra = nullptr;
        int shapes = 0;          /* heroes that are others on this map, wherever they come from: their number is in hero */
        Extra * shape = nullptr;
        int deeds = 0, dates = 0;
        Deed * deed = nullptr;
        Dated * dated = nullptr;
        char * text = nullptr; /* of all the extras, each ends with a 0 */
        uint32_t texts = 0;
        char * about = nullptr; /* what the map's author says of it; nullptr: nothing */
        uint32_t left = 0; /* bytes after the last thing read: 0..some for a map read right */

        bool load( const char * file );
        void drop();
        int addKind( const Kind & k ); /* its number, -1: no memory */
        const Tile & at( int x, int y, int z ) const
        {
            return tile[( z * size + y ) * size + x];
        }
        uint32_t bytes() const
        {
            return static_cast<uint32_t>( size * size * levels * sizeof( Tile ) + kinds * sizeof( Kind ) + things * sizeof( Thing ) + ( extras + shapes ) * sizeof( Extra ) + deeds * sizeof( Deed )
                                          + dates * sizeof( Dated ) + texts );
        }

    private:
        int kindRoom = 0, extraRoom = 0, shapeRoom = 0, deedRoom = 0, dateRoom = 0;
        uint32_t textRoom = 0;
    public:
        const Extra * shapeOf( int hero ) const; /* nullptr: he is as always */
        bool addShape( const Extra & e );
        uint32_t addText( const uint8_t * from, uint32_t n ); /* its place, 0: none */
        int addDeed( const Deed & d );                        /* its number + 1, 0: no memory */
        bool addDated( const Dated & d );
    private:
        bool addExtra( const Extra & e );
        bool parse( const uint8_t * data, uint32_t n );
    };

    /* what the list of scenarios shows; kept in a file as it is */
    struct MapHead
    {
        char file[64], name[48];
        uint8_t version, size, levels, difficulty, humans, players, win, loss, alsoUsual, team[8];
    };
    /* the beginning of a map's file; about: what the author says of it, may be nullptr. false: not a map */
    bool mapHead( const char * path, MapHead & to, char * about = nullptr, uint32_t aboutSize = 0 );
    /* the same of a file in memory; awaits: see Map */
    bool mapHead( const uint8_t * file, uint32_t size, MapHead & to, char * about, uint32_t aboutSize, uint8_t * awaits );
    bool mapSeats( const char * path, Seats & to ); /* its players */
}
