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
        uint32_t sizeOf( const char * name ) const; /* 0: it is not there */
        bool read( const char * name, uint8_t * to, uint32_t size ) const; /* a sound: no sign of the card */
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
    constexpr int WATER = 240, WATERS = 5, FOAM = 247, FOAMS = 4; /* these colours go round: that is how the water moves */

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
    void drawMirror( const Canvas & c, const Frame & f, int x, int y ); /* its first column is x - f.x, the others go to the left of it */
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
        /* broken into lines at the spaces and where the text says so, each about the middle; returns how many there are */
        int block( const Canvas * c, int x, int base, int width, int step, const char * s, uint8_t colour = WHITE ) const; /* nullptr: only counts */
        static constexpr uint8_t WHITE = 1;

    private:
        Icn _icn;
    };

    /* ---- what lies in a shadow: for each colour the one that is half as bright ---- */
    bool darkMake( const Agg & a, uint8_t to[256] );
    void darken( const Canvas & c, const Box & b, const uint8_t dark[256] );
    void drawShade( const Canvas & c, const Frame & f, int x, int y, bool mirror, const uint8_t dark[256] ); /* a plain one; the corner as draw() and drawMirror() have it */

    uint8_t * pictureLoad( const Agg & a, const char * name, int w, int h ); /* a .bmp of it: six bytes, then its points; bigFree() it */

    /* ---- what a window says, with a picture or two under it ---- */
    struct Tale
    {
        enum Icon : uint8_t { STUFF = 0, RELIC = 7, SPELL = 8, GOOD_LUCK = 10, BAD_LUCK, GOOD_MORALE, BAD_MORALE, LEARNT, PORTRAIT, SHIELD }; /* SHIELD: a player's crest, value: of whom */
        /* STUFF and up: how much of a Stuff, below 0: so much a day */
        char text[400];
        bool asks, either; /* either: "or" between the two */
        bool held;         /* no buttons: it is there as long as the mouse is held */
        uint8_t icons;
        uint8_t icon[2];
        int32_t value[2];
        __attribute__( ( format( printf, 3, 4 ) ) ) void say( bool question, const char * fmt, ... );
        void show( const int kind, const int32_t much )
        {
            icon[icons & 1] = static_cast<uint8_t>( kind );
            value[icons++ & 1] = much;
        }
    };

    /* ---- the game's window with a text and a button or two ---- */
    class Message
    {
    public:
        static constexpr int ON_MAP = 97, ELSEWHERE = 177;
        ~Message()
        {
            close();
        }
        bool open( const Agg & a, const Tale & t, int x, int y = -1 ); /* y -1: where it always is */
        void close();
        bool isOpen() const
        {
            return _open;
        }
        void draw( const Canvas & c ) const;
        Box box() const; /* with its shadow */
        int buttonAt( int x, int y ) const; /* 0: okay or yes, 1: no, -1 */
        Box buttonBox( int i ) const;
        int buttonLast() const
        {
            return buttons() - 1;
        }
        int pressed = -1;
        /* the paper of this window and of its kin, with its shadow */
        static void sheet( const Canvas & c, const Icn & buybuild, const uint8_t dark[256], int x, int y, int strips );

    private:
        int buttons() const
        {
            return _tale.held ? 0 : _tale.asks ? 2 : 1;
        }
        void captionOf( int i, char to[24] ) const;
        bool _open = false;
        int _x = 0, _y = 0, _strips = 0, _height = 0, _tallest = 0;
        Tale _tale;
        uint8_t _dark[256];
        Icn _frame, _buttons, _plate, _icon[2];
        Font _font, _little;
    };

    /* ---- the window where creatures are hired ---- */
    class Hire
    {
    public:
        static constexpr int X = 160, Y = 16, W = 320, H = 294;
        enum Button { MORE, LESS, MOST, OKAY, CANCEL, BUTTONS, NONE = -1 };
        ~Hire()
        {
            close();
        }
        bool open( const Agg & a, int kind, int available, const int32_t cost[7], int most, bool brief = false ); /* brief: only what they are and cost, no buttons */
        void close();
        bool isOpen() const
        {
            return _back;
        }
        void draw( const Canvas & c ) const; /* the shadow is another matter: once */
        void shade( const Canvas & c ) const;
        static Box box()
        {
            return { X, Y, X + W + 16, Y + H + 16 };
        }
        Box buttonBox( int i ) const;
        int buttonAt( int x, int y ) const;
        bool press( int button ); /* true: it is over; many: so many */
        int pressed = NONE, many = 0;

    private:
        bool _brief = false;
        uint8_t * _back = nullptr;
        uint8_t _dark[256];
        int _kind = 0, _available = 0, _most = 0, _rare = -1;
        int32_t _cost[7];
        Icn _buttons, _bodies, _piles, _plates;
        Font _font, _little;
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
    enum Ground : uint8_t { WATERY, GRASS, SNOW, SWAMP, LAVA, DESERT, DIRT }; /* 20 tiles each */
    enum Group : uint8_t { OBJECTS = 0, MOUNTAINS = 8, TREES, TOWNS_, THINGS, MONSTERS, ARTIFACTS, FLAGS_, GROUPS };
    enum Kind : uint8_t { A_SIGN = 130, A_BUOY, A_SKELETON, A_DEMON, A_CHEST, A_RING, A_CAMPFIRE, A_FOUNTAIN, A_GAZEBO, A_LAMP, A_GRAVEYARD, A_HUT, A_HOUSE, A_CABIN, A_LOG_CABIN, A_SNOW_CABIN,
                          DRAGON_CITY = 150, A_LIGHTHOUSE = 151, A_WATERMILL, AN_OBELISK = 155, AN_OASIS, AN_ORACLE = 161, A_SHRINE, A_WRECK = 163, A_STATUE, A_TENT = 167, LITHS = 169, A_WAGON, A_WHIRLPOOL = 172, A_WINDMILL,
                          A_MINE = 129, A_SAWMILL = 160, A_CAVE = 153, A_MONSTER = 154, A_RESOURCE = 157, A_TOWN_GATE = 168, AN_ARTIFACT = 176, ANY_ARTIFACT = 189, ANY_RESOURCE = 190, ANY_MONSTER = 191,
                          A_TOWN = 192, A_CASTLE = 193, MONSTER_1 = 195, MONSTER_4 = 198, A_HERO = 199 };
    enum Side : uint8_t { KNIGHT, SORCERESS, BARBARIAN, WARLOCK, ANY_SIDE }; /* as the pictures go */
    constexpr int PLAYERS = 4, CREATURES = 28, TOWNS = 36, MINES = 48, PILE = 61;
    constexpr uint8_t JOINS = 0x80; /* with a monster's amount */

    struct Town
    {
        uint8_t x, y; /* the gate */
        uint8_t side; /* a Side */
        bool castle, start;
    };
    constexpr uint8_t THE_DRAGONS = 22, THE_LIGHTHOUSE = 23; /* among the mines */
    struct Mine
    {
        uint8_t x, y, kind; /* a resource: wood, mercury, ore, sulfur, crystal, gems, gold; 22 and 23 the dragons' city and the lighthouse */
    };

    class Map
    {
    public:
        bool open( const char * name );
        int seats() const; /* so many players can begin on it */
        int loopAt( int x, int y ) const; /* the sound of a cell; -1: none */
        const uint8_t * deed( const Town & t ) const; /* what the author said of whose it is; nullptr: nothing */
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
        int ground( const int x, const int y ) const
        {
            const int g = at( x, y ).ground / 20;
            return g < DIRT ? g : DIRT;
        }
        void paint( const Town & t ); /* its pictures, as it is now: a village or a castle */
        void take( int x, int y ); /* what lies there is taken away; what is behind it stays */
        bool settles( int x, int y, int breed ); /* some of these creatures come to live there; false: it is not empty land */
        uint32_t chance( uint32_t n ); /* 0 to n - 1 */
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
        friend bool gamePass( struct Ark &, Map &, class World &, class Rival & );
        void settle(); /* the pass over the cells the game makes before the first day */
        void slope( int x, int y );
        uint8_t * _raw = nullptr;
        Cell * _cell = nullptr;
        const uint8_t * _tail = nullptr;
        uint32_t _tailSize = 0, _seed = 1;
        int _notes = 0;
    };

    /* ---- what is in the picture beside the map ---- */
    struct Actor /* a hero, or a ship */
    {
        static constexpr uint8_t SHIP = ANY_SIDE, NO_COLOUR = 255; /* look; colour: nobody is aboard */
        int16_t x, y; /* the cell's corner, on the way between two of them */
        uint8_t cx, cy; /* the cell it is painted with */
        uint8_t look, colour, frame;
        bool mirror;
    };
    struct Arrow
    {
        uint8_t x, y, frame;
        bool mirror;
    };
    struct Scene
    {
        const Actor * actor = nullptr;
        const Arrow * arrow = nullptr;
        int actors = 0, arrows = 0;
        const uint8_t * flag = nullptr; /* a frame of flag32 + 1 for each cell, as at() counts them */
        const uint8_t * seen = nullptr; /* a bit for each player; nullptr: there is no fog */
        uint8_t eyes = 0; /* whose */
        bool west = false; /* the cells of a row are painted from the right, as the game does when its hero looks there */
        bool dark( const int x, const int y ) const
        {
            return seen && !( Map::in( x, y ) && seen[x * SIZE + y] & eyes );
        }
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
        void land( const Canvas & c, int cross ) const; /* only the ground, the mountains and the woods, and a red cross in this cell */
        /* what moves in this cell has another picture at this tick than at the one before */
        bool moves( int x, int y, uint32_t tick, Box & b ) const;
        static constexpr int TICK = 128; /* ms */
        static Box boxOf( const Actor & a ); /* all it may cover */
        Scene scene;
        mutable uint32_t missing = 0;

    private:
        void layer( const Canvas & c, int x, int y, int which, uint32_t tick ) const;
        void sprite( const Canvas & c, const Icn & i, int n, int x, int y ) const;
        void flag( const Canvas & c, int x, int y, bool upper ) const;
        void hero( const Canvas & c, const Actor & a ) const;
        void fog( const Canvas & c, int x, int y ) const;
        void ground( const Canvas & c, const Box & cells, bool all ) const; /* all: and what lies flat on it */
        const Map * _map = nullptr;
        Icn _icn[GROUPS], _monster, _hero[ANY_SIDE + 1], _colours[PLAYERS], _pennant[PLAYERS], _route, _edge;
        uint8_t * _ground = nullptr, * _stars = nullptr;
        int _grounds = 0;
    };

    /* ---- the creatures ---- */
    enum Can : uint16_t { WIDE = 1, FLIES = 2, TWICE = 4, REACHES = 8, NO_ANSWER = 16, ALWAYS = 32, AROUND = 64, REGROWS = 128, RAISES = 256, DEAD = 512, IMMUNE = 1024 };
    enum Fire : uint8_t { PHYSICAL, RED_FIRE, BLUE_FIRE, ELECTRIC, CLOUD };
    struct Breed
    {
        const char *name, *names, *file; /* of the four files of pictures, without .std and so on */
        uint8_t from; /* a Side; ANY_SIDE: of none */
        uint8_t fire, attack, defense, least, most, health, speed, shots; /* least, most: the damage of one */
        uint16_t can;
    };
    extern const Breed BREED[CREATURES];
    int32_t worthOf( int kind );
    inline constexpr uint8_t CREST[4] = { 0, 2, 1, 3 }; /* a Side's among the four of a colour */
    extern const char * const MORALE[7], * const LUCK[7]; /* from -3 on */

    /* ---- the rules: heroes, their ways, days ---- */
    enum Stuff : uint8_t { WOOD, MERCURY, ORE, SULFUR, CRYSTAL, GEMS, GOLD, STUFFS };
    struct Stack
    {
        uint8_t kind;
        int16_t many; /* 0: nobody */
    };
    constexpr int STACKS = 5, HEROES = 36, OF_ONE = 8, MOST_HEROES = PLAYERS * OF_ONE, BAG = 14;
    enum Effect : uint8_t { STRIKES, SHIELDS, CASTS, KNOWS, CHEERS, LUCKY, PAYS, WALKS, TRAVELS, SAILS, FIRES, IS_BOOK }; /* the first four go as Hero::skill */
    constexpr int RELICS = 37, ULTIMATES = 4;
    struct Relic
    {
        const char *name, *story;
        uint8_t effect;
        int16_t value;
        const char * about;
    };
    struct Charm
    {
        const char * name;
        uint8_t level, icon, weight;
        bool fight; /* for battles */
        const char * about;
    };
    constexpr int SPELLS = 29;
    extern const Relic RELIC[RELICS];
    extern const Charm SPELL[SPELLS];
    enum Spell : uint8_t { BLESS, SLOW, PROTECTION, CURSE, DISPEL, VIEW_RESOURCES, VIEW_MINES, ANTI_MAGIC, CURE, LIGHTNING, BLIND, TURN_UNDEAD, HASTE, VIEW_ARTIFACTS, SUMMON_BOAT, BERSERK, FIREBALL, PARALYZE,
                           TELEPORT, STORM, VIEW_HEROES, VIEW_TOWNS, IDENTIFY_HERO, ARMAGEDDON, RESURRECT, METEORS, TOWN_GATE, VIEW_ALL, DIMENSION_DOOR, NO_SPELL = 255 }; /* as SPELL has them */
    enum Blessing : uint8_t { BY_STATUE = 1, BY_FOUNTAIN = 2, BY_RING = 4, BY_OASIS = 8, BY_BUOY = 16, OF_GRAVES = 32, OF_WRECKS = 64 }; /* until the next battle */
    struct Hero
    {
        static constexpr uint8_t NOBODY = 255; /* the garrison of a town: it may be empty */
        uint8_t id; /* his picture; names[] */
        uint8_t side, owner, x, y, dir; /* dir: from north on with the clock */
        int16_t left; /* the movement of today */
        int32_t experience;
        Stack army[STACKS];
        uint8_t skill[4]; /* attack, defence, power, knowledge */
        uint8_t level;
        uint8_t relics;   /* so many are in the bag */
        uint8_t bag[BAG];
        uint8_t blessed;  /* Blessings */
        bool book;
        uint8_t spells;   /* so many are in it, as he has learnt them */
        struct
        {
            uint8_t spell, times; /* so often he can cast it still */
        } page[SPELLS];
        uint8_t boat; /* the number of the ship he is aboard of, + 1; 0: he is ashore */
        bool sails() const
        {
            return boat;
        }
        int timesOf( int spell ) const; /* 0: he does not know it */
        void learn( int spell ); /* as many times as his knowledge is; what he knows is as new */
        void cast( int spell ); /* once less; after the last time it is gone */
        void forget(); /* no more times than his knowledge is */
        bool casts( bool fight ) const; /* there is something for a battle, or for the map */
        int gives( int effect ) const; /* what his artifacts add */
        int skillOf( const int i ) const
        {
            return skill[i] + gives( i );
        }
        int morale() const; /* without his army */
        int luck() const;
        int mixed() const; /* and what his army adds to the morale */
        bool takes( int relic ); /* false: the bag is full */
        int space() const /* the book lies in the bag too */
        {
            return BAG - book;
        }
        int stacks() const;
        /* what lies in a slot goes to another one of his or of another hero: moved, put together or exchanged. false: that cannot be,
           for nobody gives away the last of his army */
        bool give( int slot, Hero & to, int at );
        bool split( int slot, Hero & to, int at, int many ); /* so many of them, to somebody else */
        bool hand( int relic, Hero & to, int at ); /* at: beyond his last one: at the end */
        bool room( int kind ) const; /* for creatures */
        void joins( int kind, int many );
    };
    struct Ship
    {
        uint8_t x, y, dir;
        uint8_t owner; /* of who has sailed or bought it */
        uint8_t last;  /* the hero who left it here; Hero::NOBODY: it is new */
        bool is, aboard; /* aboard: somebody is, and it is where he is */
    };
    constexpr int SHIPS = 32;
    /* ---- towns ---- */
    enum Building : uint8_t { GUILD, THIEVES, TAVERN, DOCK, WELL, DWELLING, WALLS = DWELLING + 6, BUILDINGS, NO_BUILDING = 255 }; /* six dwellings; WALLS: the castle */
    constexpr int TIERS = 6, FLOORS = 4, SCROLLS = 9;
    struct Plan /* of a building of one side */
    {
        const char *name, *about;
        uint8_t picture;     /* of building.icn */
        int16_t cost[STUFFS];
        uint16_t needs;      /* a bit for each Building */
    };
    const Plan & planOf( int side, int building );
    constexpr int breedOf( const int side, const int tier ) /* who lives there */
    {
        return ( side == KNIGHT ? 0 : side == SORCERESS ? 12 : side == BARBARIAN ? 6 : 18 ) + tier;
    }
    struct Trade
    {
        int16_t gold, rare, growth; /* rare: a Stuff + 1, one of it; 0: none */
    };
    extern const Trade TRADE[4 * TIERS]; /* by the creature's kind */
    struct Keep /* what helps those who defend a town */
    {
        bool town = false, walls = false, tavern = false; /* walls: it is a castle, with a wall and a tower that shoots */
        uint8_t side = 0;                                 /* whose buildings they are */
        uint8_t power = 5, floors = 0;                    /* of the tower: more with each building, and those of the guild */
    };

    struct Burg /* what a town has */
    {
        uint16_t built; /* a bit for each Building */
        uint8_t floors; /* of the guild */
        bool busy;      /* something was built today */
        int16_t many[TIERS]; /* those that can be hired */
        uint8_t scroll[SCROLLS]; /* the guild's spells: 3 on the first floor, 2 on each of the others */
        Hero guard;     /* its garrison; id: NOBODY */
        bool has( const int building ) const
        {
            return built >> building & 1;
        }
        static constexpr int scrolls( const int floors )
        {
            return floors ? 1 + 2 * floors : 0;
        }
    };
    struct Kingdom
    {
        bool plays;
        int32_t funds[STUFFS];
        int16_t home; /* a town */
        bool sees; /* the armies of the others: Identify Hero */
        bool human;
        int8_t days; /* without a town he has so many left; -1: he has one, or it is not counted yet */
        uint8_t level; /* of the computer, as Setup has it */
        uint8_t team;
    };
    /* ---- campaigns: the order of the missions, their words and goals ---- */
    struct Mission
    {
        const char * title;
        uint8_t level; /* of the computers */
        int8_t x, y;   /* the town it is about; -1: none */
        const char *story, *ending;
    };
    constexpr int MISSIONS = 9, THE_EYE = 3, THE_CITY = 9;
    extern const char * const LORDS[4];
    const Mission & missionOf( int id );         /* from 1 on */
    int missionAfter( int lord, int id );        /* 0: that was the last one */
    int missionNumber( int lord, int id );       /* how many it is for him */
    struct Setup /* of a new game */
    {
        enum Level : uint8_t { NO_ONE, DUMB, AVERAGE, SMART, GENIUS, LEVELS };
        uint8_t difficulty = 1;                          /* of the first human: easy, normal, hard, expert */
        uint8_t level[PLAYERS - 1] = { AVERAGE, AVERAGE, AVERAGE }; /* of the computers, after the humans */
        uint8_t other[PLAYERS - 1] = { 1, 1, 1 };        /* the difficulty of the other humans */
        uint8_t humans = 1, colour = 0;                  /* so many at this board; the first one's */
        bool hill = false;                               /* King of the Hill: the computers hold together */
        uint8_t mission = 0, lord = 0;                   /* of a campaign, from 1 on, and whose it is, as LORDS has them */
        int16_t since = 1;                               /* the day it begins on: they are counted through all missions */
        void campaign( int lord, int mission, int day ); /* the settings of a mission */
        int computers() const;
        int rating( const Map & m ) const; /* percent */
    };
    bool scenery( uint8_t kind ); /* only looked at */
    bool lies( uint8_t kind );    /* taken or looked at from the cell beside it */
    int32_t relicWorth( int relic ); /* to the computer, in gold */
    int32_t forceOf( const Stack army[STACKS], const Hero * h, const Keep * keep = nullptr ); /* how the computer rates an army, its hero, the tower */
    extern const char * const HERO_NAMES[HEROES], * const SIDE_NAMES[ANY_SIDE];
    int levelOf( int32_t experience ); /* from 1 on */
    int32_t nextLevelAt( int32_t experience );

    class World
    {
    public:
        /* after each but the first three, when all is shown and done: next(), until that says STOPPED.
           TOOK: a pile; OWNED, TOLD: tale is to be shown, then answer(); GREW: levels, more; HIRE: what, much, hire(); MET_*: a battle, then
           fought(); MOVED: he is somewhere else at once; LOST: the chosen one is gone */
        enum Event { NOTHING, STEPPED, STOPPED, TOOK, OWNED, CAME, MET_MONSTER, MET_HERO, MET_GUARD, MET_TOWN, TOLD, GREW, HIRE, MOVED, LOST, EVENTS };
        Event next();
        Tale tale;
        void answer( bool yes );
        void costOf( int kind, int32_t to[STUFFS] ) const; /* of one of those that are hired out on the map */
        int mostToHire() const;
        void hire( int many );
        const char * nameOf( const Town & t ) const
        {
            return TOWN_NAMES[_townName[&t - _map->town]];
        }
        void nameAt( int x, int y, char to[48] ) const; /* what the right button says of a cell */
        int around( struct Around * to, int most ) const; /* what is heard where the chosen hero stands: soundAround() */
        int song() const; /* of the ground he stands on; -1: nobody is chosen */
        static const char * const TOWN_NAMES[TOWNS];
        bool open( Map & m, const Setup & setup = {} ); /* map.begin() has been */
        Setup setup;
        uint8_t order[PLAYERS] = {}; /* the players, that is their colours, as their turns come */
        int players = 0;
        bool allies( const int a, const int b ) const /* and he himself */
        {
            return a >= 0 && b >= 0 && _kingdom[a].team == _kingdom[b].team;
        }
        void close();
        ~World()
        {
            close();
        }
        int heroes() const
        {
            return _heroes;
        }
        const Hero & hero( const int i ) const
        {
            return _hero[i];
        }
        Hero & papers( const int i ) /* for the hero's screen and for the meeting */
        {
            return _hero[i];
        }
        bool mayDismiss( int hero ) const;
        void dismiss( int hero );
        int heroAt( int x, int y ) const; /* -1: none */
        int mostOf( const Hero & h ) const; /* movement a day, of him or of his ship */
        int shipAt( int x, int y ) const; /* one where nobody is aboard; -1: none */
        const Ship & ship( const int i ) const
        {
            return _ship[i];
        }
        static constexpr int SHIP_GOLD = 1000, SHIP_WOOD = 10;
        enum Launching : uint8_t { CAN_LAUNCH, NO_FUNDS, NO_PLACE };
        Launching mayLaunch( int town ) const; /* from its dock */
        bool launch( int town );
        bool canGo( const Hero & h ) const /* one step at least */
        {
            return h.left >= straight( h, h.x, h.y );
        }
        const Kingdom & kingdom( const int i ) const
        {
            return _kingdom[i];
        }
        int ownerOf( const Town & t ) const
        {
            return _townOwner[&t - _map->town];
        }
        int mineOwner( const int i ) const
        {
            return _mineOwner[i];
        }
        void incomeOf( int player, int32_t to[STUFFS] ) const;
        bool endDay(); /* true: tale says what week it is */

        /* towns; what: the town's number */
        const Burg & burg( const int town ) const
        {
            return _burg[town];
        }
        int besieged() const /* the town whose garrison, or the hero in its gate, was met last; -1 */
        {
            return _siege;
        }
        Keep keep( int town ) const;
        Hero & guard( const int town )
        {
            return _burg[town].guard;
        }
        enum May : uint8_t { MAY, POOR, IS_BUILT, NO_WALLS, NOT_TODAY, NEEDS_MORE, NO_SEA };
        May mayBuild( int town, int building ) const;
        void costOf( int town, int building, int32_t to[STUFFS] ) const; /* the guild: its next floor */
        bool build( int town, int building );
        int growthOf( int town, int tier ) const;
        int mostToHire( int town, int tier ) const;
        bool hire( int town, int tier, int many ); /* into the garrison */
        static constexpr int HERO_COSTS = 2500, BOOK_COSTS = 500;
        enum Hiring : uint8_t { CAN_HIRE, NO_GOLD, TOO_MANY, GATE_TAKEN };
        Hiring mayHire( int town ) const;
        const Hero & offer( const int player, const int i ) const /* one of the two who wait for work */
        {
            return _free[_offer[player][i]];
        }
        bool hireHero( int town, int i ); /* he is the chosen one then */
        bool sellBook( int hero );
        /* what the chosen one casts on the map; tale: what is to be said of it, if anything. false: it has failed, and is not spent */
        bool cast( int spell );
        bool doorOpen(); /* before a cell is chosen for DIMENSION_DOOR; that alone tires him. false: he is too tired, tale */
        bool door( int x, int y ); /* false: nobody can stand there, another cell is to be chosen */
        void teach( int hero, int town ); /* what the guild knows, if he has a book */
        int heroesOf( int player ) const;
        int townsOf( int player ) const;
        /* a player without a town has seven days to take one. begun: what is to be said to him in the morning, in tale; false: nothing.
           He may be out of the game then */
        bool begun( int player );
        void ended( int player ); /* his turn */
        bool falls( int player ); /* true: he has nothing left and has just gone out of the game, tale */
        static constexpr int DAYS_LEFT = 7;
        static const char * const COLOURS[PLAYERS];
        static constexpr int STANDINGS = 8;
        int64_t standing( int player, int row ) const; /* what the thieves know: towns, castles, heroes, gold, common and rare stuffs, obelisks, armies */
        /* the ultimate artifact lies in the ground, and each obelisk uncovers a part of the map of that place */
        static constexpr int PUZZLE = 48;
        int buried() const /* the cell, x * SIZE + y; also when it is there no more. -1: it never was */
        {
            return _buried;
        }
        int obelisks() const;
        int piecesOf( int player ) const;
        void puzzle( int player, uint8_t to[PUZZLE] ) const; /* in which order he gets them */
        bool dig(); /* the chosen one; what is to be said of it is in tale. false: he did not dig */
        int unearthed = -1; /* the artifact, by the last dig() */
        int puzzled = -1; /* so many pieces I had before the obelisk I have just been to; the window sets it back */
        bool advised = false; /* a seer has told me of the others; as above */
        int day = 1, me = 0, chosen = -1; /* chosen: one of my heroes */
        int chosenTown = -1; /* or one of my towns, and no hero then */
        void choose( int hero );
        void chooseTown( int town );
        int wallsOf( int x, int y ) const; /* whose walls these are: a town's; -1: nobody's. Its gate is not of them */
        enum Outcome : int8_t { LOST_IT = -1, GOES_ON, WON };
        Outcome outcome() const; /* of a campaign's mission */
        void lament(); /* in tale, with a question: again? */
        int nextHero( int after ) const; /* one of mine that can go; -1: none */

        /* the way of the chosen one */
        bool plan( int x, int y ); /* false: there is none, and no way is shown */
        int farTo( int x, int y ); /* for the chosen one, in points; -1: no way. Remembered until he or the day is another, or unaim() */
        int pointer( int x, int y ); /* over this cell: a picture of advmice.icn */
        void unaim() /* something may be another on the map */
        {
            _farOf.who = -1;
        }
        bool planned( int x, int y ) const
        {
            return _route && _steps && _route[_steps - 1] == x * SIZE + y;
        }
        void forget();
        int goal() const /* the last cell of the way, x * SIZE + y; -1 */
        {
            return _route && _steps ? _route[_steps - 1] : -1;
        }
        int steps() const
        {
            return _steps;
        }
        bool mayGo() const; /* there is a way, and he can make its first step today */
        bool go( uint32_t ms ); /* along the way */
        void halt()
        {
            _halt = true;
        }
        bool walking() const
        {
            return _walking;
        }
        Event walk( uint32_t ms ); /* to be asked all the time; what a step has led to */
        int what = 0, much = 0, who = -1; /* of the last event: a Stuff or a Kind and how much of it, whom he met */

        /* after MET_MONSTER: what are so many, their cell is there */
        int foeX = 0, foeY = 0;
        bool offers() const; /* they would rather come along */
        void join(); /* he takes them */
        /* how a battle of the chosen one has ended. left: what is alive of his army, theirs: of the other hero's, or [0] the monsters.
           The loser is gone; fled: he can be hired again. gain: of who has won. Afterwards it is as at a step: he has come to something, perhaps */
        void fought( bool won, const Stack left[STACKS], const Stack theirs[STACKS], int32_t gain, bool fled = false, int32_t ransom = 0 ); /* ransom: he paid that to the other and keeps his army */
        int levels = 0; /* so many by the last battle, and of what more */
        uint8_t more[4] = {};

        /* may one go from here to the cell in this direction; whoever stands there. ship: who does it is aboard: over the water, and from it to a free shore */
        bool open( int x, int y, int dir, bool ship = false ) const;
        bool stops( int x, int y, int foe = -1 ) const; /* a way ends here; not for those who hold this cell, if one goes for them */
        int guard( int x, int y ) const; /* the cell of the monster that holds this one; -1 */
        void look( int player, int x, int y, int far );
        bool lifted = false; /* no fog; tell() */
        uint32_t looked = 0; /* cells, by the last plan() */

        void tell( Scene & s ); /* what is to be seen of all this */
        bool dirty( Box & b ); /* what in the picture is another than at the last tell(), piece by piece */
        static constexpr int DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
        static constexpr int STEP_MS = 200;
        int stepMs = STEP_MS;

    private:
        friend class Rival;
        friend bool gamePass( Ark &, Map &, World &, Rival & );
        void banish( int player );
        int straight( const Hero & h, int x, int y ) const;
        int price( const Hero & h, int x, int y, int dir, int left ) const;
        Event visit( Hero & h, int x, int y );
        Event arrive( Hero & h );
        void met( Hero & h, int cell );
        void remove( int hero );
        bool moors( const Hero & h, int x, int y ) const; /* the step to this cell leads into a ship or out of it: it costs nothing, and ends his day */
        void embark( Hero & h, int x, int y );
        bool summon( const Hero & h );
        void grow( Hero & h );
        void learn( Hero & h, int32_t experience );
        struct Site /* a place that remembers something */
        {
            uint8_t x, y, kind;
            uint8_t what;    /* a creature, an artifact, a Stuff, a spell */
            int16_t many;    /* so many of them; which of the fates waits there */
            int16_t week;    /* the last one it gave something */
            uint8_t eyes;    /* the players who were there */
            bool spent;
            uint64_t heroes; /* and the heroes */
        };
        bool settle(); /* the places, before the first day */
        void week();
        Site * siteAt( int x, int y );
        Event place( Hero & h, int x, int y );
        void enter( Hero & h, Site & s ); /* he has said yes, or was not asked */
        void loot( Hero & h, Site & s );  /* its guards are beaten */
        void vanish( int x, int y );
        bool heard( int x, int y ) const;
        void rob( Hero & from, Hero & to );
        bool clear( int x, int y ) const;
        void bury();
        void enlist( Map & m, uint8_t seat[PLAYERS] );
        int dragons() const /* so many guard their city */
        {
            return setup.mission == THE_CITY ? 20 : 5;
        }
        void guess( int player );
        int16_t _buried = -1, _guess[PLAYERS] = {};
        int8_t _trust[PLAYERS] = {};
        uint8_t _ultimate = 0;
        int8_t _finder = -1; /* who has dug it up */
        bool _lies = false;
        int townNear( const Hero & h ) const; /* -1 */
        int freeRelic(); /* one that is nowhere yet; NO_RELIC */
        static constexpr uint8_t NO_RELIC = 255;
        void arrows();
        void flags();
        void touch( const Box & b );
        void touchCell( int x, int y, int around = 0 );
        void place( int i, Actor & a ) const;
        static void place( const Ship & s, Actor & a );
        void create( int player, int side, int x, int y, int id = -1 );
        void recruit( Hero & h, bool hired ) const; /* his first army */
        bool found(); /* what the towns are before the first day */
        void grow( int town, int more, bool month ); /* a week; more: the creature it is named after */
        void defend( Burg & b, int side );
        void capture( int town, int player );
        void man( int hero ); /* he stands in the gate: _siege, and the garrison goes to him */
        int vacant( int side ) const; /* a hero who is free, of this side if there is one */
        void offerNew( int player, int i, int side );
        void retire( const Hero & h ); /* he is free again */
        Burg * _burg = nullptr;
        Hero * _free = nullptr; /* all of them, by their id; only of those who are not in the game it is true */
        uint8_t _offer[PLAYERS][2] = {};
        uint64_t _whole = 0; /* by their id: who has surrendered this week and waits with his army */
        int _siege = -1; /* the town he fights for */
        Map * _map = nullptr;
        Hero _hero[MOST_HEROES];
        int _heroes = 0;
        Ship _ship[SHIPS] = {};
        Kingdom _kingdom[PLAYERS];
        int8_t _townOwner[TOWNS], _mineOwner[MINES];
        uint8_t * _seen = nullptr, * _flag = nullptr;
        bool ways( int goal, int32_t * cost, uint8_t * from ); /* from the chosen one to this cell; -1: to all of them */
        struct Far
        {
            int16_t who, at, left, day;
        };
        static constexpr uint16_t NO_WAY = 0xFFFF;
        Far _farOf = { -1, 0, 0, 0 };
        uint16_t * _far = nullptr, _foeFar = NO_WAY;
        int _foeAt = -1;
        uint16_t * _route = nullptr;
        Arrow * _arrow = nullptr;
        Actor _actor[MOST_HEROES + SHIPS]; /* the ships after the heroes */
        int _steps = 0, _at = 0; /* of the way: how many, and where he is on it */
        bool _walking = false, _halt = false, _west = false, _arrives = false; /* arrives: there is something in his cell, after the battle */
        enum Question : uint8_t { NO_QUESTION, KEEP_GOLD, ENTER, PAY_RANSOM, BUY, JOIN_ME, HIRE_THEM } _question = NO_QUESTION;
        bool tires(); /* a spell that moves him */
        void jump( Hero & h, int x, int y );
        bool _jumped = false, _told = false, _grown = false, _hires = false, _dies = false, _guarded = false, _fighting = false;
        Site * _site = nullptr, * _here = nullptr;
        int _sites = 0;
        uint64_t _relics = 0; /* those that are somewhere */
        uint8_t _townName[TOWNS] = {};
        uint32_t _since = 0;
        int _progress = 0; /* of 256 */
        static constexpr int PIECES = 24;
        Box _dirt[PIECES];
        int _dirts = 0;
    };

    /* ---- a computer's turn: what it buys, where its heroes go. Battles with a human are fought on the field, all others are reckoned ---- */
    class Rival
    {
    public:
        ~Rival()
        {
            close();
        }
        bool open( World & w, Map & m ); /* for a whole game */
        void close();
        void begin( int player );
        /* WORKS: ask again at once; WALKS: the chosen hero is on his way, and a human sees it; FIGHTS: he has met a human's hero or town, what is
           needed is in the world as after an event; when World::fought() is done, go on; DONE: his turn is over */
        enum Doing : uint8_t { WORKS, WALKS, FIGHTS, DONE };
        Doing step( uint32_t ms );
        bool shows = true;    /* his steps, where they are seen */
        bool dragons = false; /* a human's city of dragons has just been taken: to be told, and set back */
        bool ultimate = false; /* the same: it has dug up the ultimate artifact */
        struct
        {
            uint32_t plans, looked, steps, battles, won, built, hired, heroes, ships, digs;
        } count = {};

    private:
        friend bool gamePass( Ark &, Map &, World &, Rival & );
        enum State : uint8_t { IDLE, BUYS, PICKS, SEARCHES, SCORES, GOES, SETTLES };
        static constexpr uint16_t NOWHERE = 0xFFFF;
        static constexpr int CANDIDATES = 900, WAY = 24, FROMS = 40;
        struct Economy
        {
            float ad, b1, b5, f9, worth[STUFFS], mean;
            int32_t income[STUFFS];
        };
        struct Fight
        {
            float p;
            int32_t value;
        };
        struct Deal /* what may be bought */
        {
            enum What : uint8_t { NOTHING, HOUSE, TROOP, HERO } what = NOTHING;
            int8_t town = 0, which = 0;
            int16_t many = 0;
            float score = 0;
            int32_t cost[STUFFS] = {};
        };
        struct Label
        {
            int32_t cost;
            uint16_t cell;
            int16_t next;
        };
        int roll( int least, int most );
        void reckon(); /* the economy */
        void buy();
        void offer( Deal & best, Deal::What what, int town, int which, int many, const int32_t cost[STUFFS], float raw, float noisy );
        float waits( const int32_t cost[STUFFS] ) const;
        bool pays( const int32_t cost[STUFFS] ) const;
        float dearness( const int32_t cost[STUFFS] ) const;
        float houseWorth( int town, int building ) const;
        int32_t bricks( int town ) const;
        int heroesMost() const;
        void sail(); /* a wish for a ship, or for a dock */
        void home( int hero, int town ); /* he and the garrison share the army; the guild */
        float apart( const Hero & h, int town, float & gap ) const;
        void mark();
        void flood( int start, int limit, bool passes, bool sea );
        void label( int cell, int32_t cost );
        Fight fight( const Hero & h, const Stack * army, const Hero * hero, int player, const Keep * keep, const Stack * more = nullptr ) const;
        Fight wild( const Hero & h, int kind, int many ) const;
        float scale( int owner ) const; /* how much more or less it wants what is his: by the level */
        float valueOf( int cell, float & sure, bool raw );
        float stackWorth( const Hero & h, int kind, int many, const int32_t cost[STUFFS], int & n ) const;
        float mineDays( int x, int y ) const;
        float charms( const Hero & h, int spell ) const;
        int32_t potential( int cell, int & sure );
        float rate( int cell, int32_t cost );
        void search();
        bool score( uint32_t since );
        void set( int cell );
        bool digsAt( const Hero & h, int cell ) const;
        static constexpr int TRUSTS = 15, DIG_WORTH = 16200; /* percent; in gold, if it were sure */
        bool grab();
        bool settle( World::Event e ); /* false: a battle with a human */
        void reckonBattle( World::Event e );
        void forgetNear( int x, int y );
        Hero * him();
        World * _w = nullptr;
        Map * _m = nullptr;
        int _me = 0, _id = 0;
        State _state = IDLE;
        World::Event _event = World::NOTHING;
        Economy _e = {};
        bool _hired = false, _shipSeen = false, _again = false;
        uint8_t _done[HEROES] = {};
        uint16_t _goal[HEROES] = {}, _wayTo[WAY] = {}, _froms[FROMS] = {};
        int _ways = 0, _at = 0, _fromsN = 0, _turns = 0, _budget = 0, _grid = 3, _candidates = 0, _next = 0, _best = -1, _bestRate = 0;
        uint8_t _wish[PLAYERS] = {}; /* 1: a ship, 2: a dock */
        int16_t _wishDay[PLAYERS] = {};
        int32_t _holds[STUFFS] = {};
        float _weight = 0;
        /* for each cell */
        uint8_t * _marks = nullptr, * _from = nullptr;
        uint16_t * _guard = nullptr, * _pass = nullptr, * _found = nullptr, * _candidate = nullptr, * _candidateCost = nullptr;
        int32_t * _cost = nullptr, * _pots = nullptr;
        int8_t * _sure = nullptr;
        Label * _label = nullptr;
        int16_t _first[16], _last[16], _unused = -1;
        int _labels = 0, _waiting = 0, _founds = 0;
    };

    /* ---- saved games: all that has changed since the map's file was read, as it lies in memory; both the board and the PC have it alike ---- */
    struct Ark
    {
        uint8_t * at, * end;
        bool writes, fits;
    };
    struct SaveHead
    {
        uint32_t magic, version, size, sum; /* of all after it */
        char map[16]; /* its file */
        char title[16];
        int32_t day;
        uint8_t human, humans, mission, spare;
        uint32_t when; /* higher than that of all games before it */
    };
    bool gamePass( Ark & a, Map & m, World & w, Rival & r );
    constexpr uint32_t SAVE_ROOM = 96 * 1024;
    uint32_t gameSave( uint8_t * to, uint32_t room, const char * mapFile, uint32_t when, Map & m, World & w, Rival & r ); /* when nobody walks and nothing is asked; how long it is, 0: lastError */
    bool saveRight( const SaveHead & h );
    bool gameLoad( const uint8_t * from, uint32_t n, Map & m, World & w, Rival & r ); /* over a game that was opened on the same map. false: lastError; it is spoiled then, or as before */

    /* ---- the window that tells about creatures, in battle and out of it ---- */
    struct Troop
    {
        static constexpr int W = 402, H = 229;
        enum { EXIT, DISMISS };
        int kind = 0, many = 0, attack = 0, defense = 0, shots = 0, morale = 0, luck = 0;
        bool own = false;     /* their own skills too, and the names of morale and luck */
        bool dismiss = false; /* a button for it */
        bool held = false;    /* no buttons at all */
        bool fight = false;   /* as a battle has it: closer rows, its own word for the shots */
        bool left = false;    /* he looks there */
        static bool load( const Agg & a, int kind, Icn & paper, Icn & body );
        void draw( const Canvas & c, const Icn & paper, const Icn & body, const Font & font, int x, int y, int tick, int pressed ) const;
        Box buttonBox( int x, int y, int i ) const;
    };

    /* ---- how many of them are to go ---- */
    class Divide
    {
    public:
        static constexpr int X = 177, Y = 130;
        static constexpr Box FIELD = { X + 110, Y + 115, X + 210, Y + 155 }, BOX = { X - 8, Y, X + 298, Y + 232 };
        enum { MORE, LESS, OKAY, CANCEL, ITEMS, NONE = -1 };
        bool open( const Agg & a, int kind, const char * from, const char * to, int most );
        void close();
        bool isOpen() const
        {
            return _open;
        }
        Box boxOf( int item ) const;
        void draw( const Canvas & c, const uint8_t dark[256], const Font & font, int hot ) const;
        bool change( int item ); /* true: the number is another */
        int key( uint8_t k ); /* the item that is meant; a digit has changed the number */
        int many = 0;

    private:
        bool _open = false;
        int _most = 0;
        char _text[96];
        Icn _frame, _plates, _buttons;
    };

    /* ---- the open book with a hero's spells ---- */
    class Book
    {
    public:
        enum Item { EXIT, FIGHTS, TRAVELS_, BEFORE, NEXT, CHARMS, ITEMS = CHARMS + 4, NONE = -1 };
        enum Shows : uint8_t { BOTH, ONLY_FIGHTS, ONLY_TRAVELS }; /* with a ribbon for each */
        static constexpr int ON_MAP = 49; /* further left: in the middle of the map's window */
        Box box() const; /* with its shade */
        bool open( const Agg & a, const Hero & h, Shows what );
        void close();
        bool isOpen() const
        {
            return _hero;
        }
        void draw( const Canvas & c, const uint8_t dark[256], const Font & little ) const;
        Box boxOf( int item ) const;
        int at( int x, int y ) const;
        int spellOf( int item ) const; /* NONE */
        void turn( int item ); /* a corner or a ribbon */
        const char * hint( int item ) const; /* for the bar */
        static const char * nameOf( int item ); /* what the right button says; nullptr */

    private:
        int list( int to[SPELLS] ) const; /* which pages of his */
        const Hero * _hero = nullptr;
        Shows _shows = BOTH;
        bool _fight = false;
        int _page = 0;
        Icn _pages, _charms;
    };

    /* ---- the window of the adventure options, and what opens from it: the book, the picture of the whole world, the door, the puzzle of the
       obelisks; and the summary of the kingdom ---- */
    class World;
    void drawStandings( const Canvas & c, const World & w, const Font & font, const Icn & flags, int rows ); /* over stonebak.bmp; flags: flag32.icn */
    class Sorcery
    {
    public:
        static constexpr int W = 640, H = 480;
        ~Sorcery()
        {
            close();
        }
        enum Way { OPTIONS_FIRST, BOOK_FIRST, WORLD_FIRST, PUZZLE_FIRST, KINGDOM_FIRST, DIG_FIRST, SEER_FIRST, WAYS };
        bool open( const Agg & a, World & w, const Map & m, const View & v, Way way, uint8_t * screen, uint8_t * band, int bandSize );
        void close(); /* what it covered is there again */
        bool isOpen() const
        {
            return _agg;
        }
        bool choosing() const /* the map is as always, but for a panel; a click there is for door() */
        {
            return _pane == DOOR;
        }
        bool door( int x, int y ); /* a cell; false: it is closed */
        void all();
        void step( uint32_t ms );
        bool mouse( int x, int y, bool click, bool held, bool ask, bool asks ); /* as Papers has it */
        bool key( uint8_t k );
        Box boxOf( int item ) const; /* for tests: */
        int at( int x, int y ) const;
        int spellAt( int item ) const /* of the book; -1 */
        {
            return _pane == BOOK ? _book.spellOf( item - PAGES ) : -1;
        }

    private:
        enum Pane : uint8_t { NO_PANE, OPTIONS, BOOK, WORLD, DOOR, PUZZLES, KINGDOM, SEER };
        enum Item { NONE = -1, OKAY, SEE_WORLD = 10, PUZZLE, CAST, DIG, ENOUGH, EXIT = 20, PAGES = 30, ITEMS = PAGES + Book::ITEMS };
        void pane( Pane p );
        Box paneBox() const;
        void bookOpen();
        void worldOpen( int spell ); /* one of the views; VIEW_ALL, NO_SPELL: what is known */
        void tell( const Tale & t );
        bool act( int item, bool right );
        void draw( const Canvas & c ) const;
        void drawWorld( const Canvas & c ) const;
        void puzzleOpen();
        void drawPuzzle( const Canvas & c ) const;
        void kingdomOpen();
        void drawKingdom( const Canvas & c ) const;
        void dig();
        void seerOpen();
        void part( Box b );
        bool shows( int layer ) const;
        bool known( int x, int y, int layer = NO_SPELL ) const;
        const Agg * _agg = nullptr;
        World * _world = nullptr;
        const Map * _map = nullptr;
        const View * _view = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr, * _under = nullptr, * _paper = nullptr, * _tiles = nullptr;
        int _bandSize = 0, _pressed = NONE, _hot = NONE, _what = NO_SPELL;
        Pane _pane = NO_PANE;
        bool _held = false, _blink[2] = {}; /* the hero, the artifacts */
        uint8_t _dark[256];
        int _cornerX = 0, _cornerY = 0, _relic = -1; /* of the puzzle's map; relic: what is told next */
        uint8_t _piece[World::PUZZLE];
        int _bare = 0, _barer = 0, _fade = 0; /* so many pieces are away, so many will be; how far that is, of 256 */
        uint32_t _since = 0;
        Icn _buttons, _trees, _hills, _towns, _flags, _balls, _letters;
        Font _font, _little;
        Message _message;
        Book _book;
    };

    /* ---- a hero's screen, and the window where two heroes of one player meet ---- */
    class Papers
    {
    public:
        static constexpr int W = 640, H = 480;
        ~Papers()
        {
            close();
        }
        bool open( const Agg & a, World & w, int hero, uint8_t * screen, uint8_t * band, int bandSize );
        bool meet( const Agg & a, World & w, int mover, int other, uint8_t * screen, uint8_t * band, int bandSize );
        void close(); /* what was on the screen is there again */
        bool isOpen() const
        {
            return _agg;
        }
        void all();
        void step( uint32_t ms );
        /* false: it is closed. ask: the right button went down, asks: it is down */
        bool mouse( int x, int y, bool click, bool held, bool ask, bool asks, bool shift );
        enum { BACK = 8, ENTER = 13, ESC = 27, UP = 1, DOWN, EARLIER, LATER };
        bool key( uint8_t k ); /* one of these, a digit or a capital */
        Box boxOf( int item ) const; /* for tests: */
        int at( int x, int y ) const;

    private:
        /* what the mouse can meet, layer by layer: the uppermost has it all */
        enum Item { NONE = -1, YES, NO, EXIT_TROOP = 10, DISMISS_TROOP, MORE = 20, LESS, OKAY, CANCEL, BOOKS = 30,
                    EXIT_HERO = 50, DISMISS_HERO, OF_MORALE, OF_LUCK, OF_EXPERIENCE, SKILLS = 56, ARMY = 60, BAGS = 70, EXIT_MEETING = 100, FACES = 102, ARMIES = 110, BOTH_BAGS = 120, ITEMS = 148 };
        bool begin( const Agg & a, World & w, uint8_t * screen, uint8_t * band, int bandSize );
        bool heroOpen( int hero );
        void heroClose();
        bool act( int item, bool right, bool shift );
        void slot( int side, int i, bool right, bool shift );
        void relic( int side, int i, bool right );
        void troop( int side, int i, bool held );
        void tell( const Tale & t, int then = 0 );
        void tellClose();
        void hint( int x, int y );
        void part( Box b );
        void draw( const Canvas & c ) const;
        void drawHero( const Canvas & c ) const;
        void drawMeeting( const Canvas & c ) const;
        void press( int item );
        void moraleTale( Tale & t ) const;
        void luckTale( Tale & t ) const;
        Hero & of( const int side ) const /* a meeting has two of them */
        {
            return _world->papers( _view >= 0 ? _view : _pair[side] );
        }
        const Agg * _agg = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr, * _under = nullptr, * _paper = nullptr, * _table = nullptr;
        int _bandSize = 0;
        int _pair[2] = { -1, -1 }, _view = -1; /* view: whose screen is there */
        bool _meets = false, _troopOpen = false, _held = false;
        int _tick = 0, _pressed = NONE, _hot = NONE, _then = 0;
        int _side = -1, _slot = -1, _relicSide = -1, _relic = -1; /* what is picked */
        int _troopSide = 0, _troopSlot = 0, _toSide = 0, _toSlot = 0;
        Troop _troop;
        char _hint[72] = "";
        uint8_t _dark[256];
        Icn _parts, _strip, _bodies, _relics, _face, _crest, _swap, _small, _smallRelics, _faces[2], _sheet, _body;
        Font _font, _little;
        Message _message;
        Divide _divide;
        Book _book;
    };

    /* ---- a town: its street, and what is behind the doors there ---- */
    class Street
    {
    public:
        static constexpr int W = 640, H = 480;
        ~Street()
        {
            close();
        }
        bool open( const Agg & a, World & w, const Map & m, int town, Papers & papers, uint8_t * screen, uint8_t * band, int bandSize ); /* who stands at the gate is there too */
        void close(); /* what is on the screen stays: the map is to be drawn anew */
        bool isOpen() const
        {
            return _agg;
        }
        void all();
        void step( uint32_t ms );
        bool mouse( int x, int y, bool click, bool held, bool ask, bool asks, bool shift ); /* as Papers has it */
        bool key( uint8_t k );
        Box boxOf( int item ) const; /* for tests: */
        int at( int x, int y ) const;
        int visitor() const; /* -1 */
        int side() const
        {
            return town().side;
        }
        bool inTavern() const
        {
            return _window == TAVERN_;
        }
        bool still() const /* nothing is just appearing */
        {
            return _fresh.empty();
        }

    private:
        enum Item { NONE = -1, YES, NO, EXIT_TROOP = 10, DISMISS_TROOP, SHARE = 20, HIRES = 30, BUILD_IT = 40, LEAVE_IT, TAKE = 45, LOOK_AT = 47, LEAVE_THEM = 49, LEAVE_TAVERN, EXIT_PAGE = 55, CELLS = 60, SCROLLS_ = 80,
                    EXIT = 100, THE_HERO, SLOTS = 110, HOUSES = 120, ITEMS = HOUSES + BUILDINGS };
        enum Page : uint8_t { OUTSIDE, CASTLE_PAGE, WELL_PAGE, THIEVES_PAGE, GUILD_PAGE };
        enum Window : uint8_t { NO_WINDOW, PLAN, BOOK, SHIPYARD, HEROES_, TAVERN_ };
        static constexpr int RIVER = BUILDINGS, RECRUIT = BUILDINGS; /* among the pictures; among the cells */
        const Burg & burg() const
        {
            return _world->burg( _town );
        }
        const Town & town() const
        {
            return _map->town[_town];
        }
        Hero & army( const int row ) const /* 0: the garrison, 1: the hero */
        {
            return row ? _world->papers( visitor() ) : _world->guard( _town );
        }
        bool houses();
        bool stands( int house ) const;
        int floors() const;
        Box unionOf( int house, int first ) const;
        Frame floor( int i ) const; /* of the guild; w 0: no more */
        bool hit( int house, int x, int y ) const;
        void part( Box b, int level = 64 );
        void draw( const Canvas & c ) const;
        void drawStreet( const Canvas & c ) const;
        void drawPanel( const Canvas & c ) const;
        void drawPage( const Canvas & c ) const;
        void drawWindow( const Canvas & c ) const;
        void drawPlan( const Canvas & c ) const;
        void drawBar( const Canvas & c, const char * text ) const;
        Box windowBox() const;
        void page( Page p );
        bool window( Window w );
        void windowClose();
        void plan( int building, bool held );
        void enter( int house );
        void quick( int house );
        void slot( int row, int i, bool right, bool shift );
        void troop( int row, int i, bool held );
        void tell( const Tale & t, bool dismiss = false );
        void appear( const Box & b, uint32_t wait, uint32_t takes );
        void press( int item );
        void hint( int x, int y );
        void panel();
        bool act( int item, bool right, bool shift );
        const char * cellText( int cell, char * to, int size ) const;
        const Agg * _agg = nullptr;
        World * _world = nullptr;
        const Map * _map = nullptr;
        Papers * _papers = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr, * _ground = nullptr, * _stone = nullptr;
        int _bandSize = 0, _town = 0;
        Page _page = OUTSIDE;
        Window _window = NO_WINDOW;
        uint8_t _plan = 0, _strips = 0, _hidden = NO_BUILDING, _tavernTick = 0, _tier = 0;
        bool _held = false, _troopOpen = false, _heroHidden = false, _dismiss = false, _reads = false;
        int _hot = NONE, _pressed = NONE, _row = -1, _slot = -1, _troopRow = 0, _troopSlot = 0, _toRow = 0, _toSlot = 0, _tick = 0, _beat = 0, _troopTick = 0;
        uint32_t _pending = 0, _now = 0, _freshAt = 0, _freshTakes = 0;
        Box _fresh;
        Troop _troop;
        char _hint[80] = "";
        uint8_t _dark[256], _frame[BUILDINGS + 1] = {};
        Icn _house[BUILDINGS + 1], _strip, _bar, _bodies, _piles, _swap, _crest, _face, _parts, _signs, _sheet, _body, _buybuild, _system, _faces[2], _things, _back;
        Font _font, _little;
        Message _message;
        Divide _divide;
        Hire _hire;
    };

    /* ---- all that is around a game: the menu, a new game, the lists of maps and of saved games, the options, the best players ---- */
    struct MapCard /* what the list of maps shows */
    {
        char file[16];
        char name[16], about[124];
        uint8_t difficulty, size;
        uint8_t humans; /* a bit for each number of them, from one on */
        uint8_t order;  /* the letter its file begins with */
    };
    bool mapCard( const char * path, const char * file, MapCard & to ); /* reads only the head; false: it is none */
    struct SaveCard
    {
        static constexpr int NAME = 13;
        char name[NAME]; /* the file's, without its ending */
        uint32_t when;   /* the newest one first */
    };
    /* ---- the sounds: HEROES.AGG's and the CD's music. Before soundOpen(), and for what is not there, all of this does nothing ---- */
    constexpr int SOUND_RATE = 22050, SOUND_BLOCK = 64; /* frames of one go */
    bool soundOpen( const Agg & a, const char * songs ); /* the folder with heroes00.82m and so on; it may be missing */
    void soundLevel( int effects, int music );           /* as Taste has them */
    void sound( const char * name, int percent = 100 );
    void soundOf( const char * row, int number, int percent ); /* "move", 7: move07.82m */
    void soundPick();                                    /* something is taken up: one of five */
    struct Around
    {
        uint8_t loop, percent;
    };
    void soundAround( const Around * list, int n ); /* what lies near the hero, over and over; those not named here end */
    void soundQuiet();                              /* all but the music */
    enum Song : uint8_t { TOWN_SONG = 29, LOST_SONG = 43, WON_SONG = 44, TAVERN_SONG = 47, MENU_SONG = 48, RIVALS_SONG = 49, TRIUMPH_SONG = 54 }; /* 0 to 6: a Ground's; TOWN_SONG: of four sides */
    void musicPlay( int song ); /* -1: none */
    void musicOnce( int song ); /* and then the one before again */
    int songFor( int kind );    /* a place's; -1: none */
    void soundFeed();           /* the first core, often */
    void soundMix( int16_t * frames ); /* the second one: SOUND_BLOCK frames, left and right */
    struct SoundCount
    {
        uint32_t asked, loads, missing;
        int now, song;
    };
    SoundCount soundCount();

    struct Taste /* as the options have it */
    {
        uint8_t music = 1, effects = 1; /* 0: none, 1 the loudest, 10 the softest */
        uint8_t speed = 2;              /* walk to jump */
        bool saves = true, path = true, sees = true; /* by itself every day; the way before he goes; the enemies' steps */
        int stepMs() const;
    };
    struct Scores
    {
        static constexpr int LINES = 10;
        struct Line
        {
            char who[20], land[16];
            int16_t value; /* the score, or a campaign's days */
            uint8_t lord;  /* a campaign's */
        } line[2][LINES]; /* the maps, the campaigns */
        void begin(); /* as they are at first */
        bool right() const;
        int place( bool campaign, int value ) const; /* the line he would get; LINES: none */
        void add( bool campaign, const Line & l );
        static int points( int days );
        static int creature( bool campaign, int value ); /* which one he is likened to */
    };
    class Desk
    {
    public:
        static constexpr int W = 640, H = 480;
        enum Pane : uint8_t { NO_PANE, MAIN, NEW_GAME, SEATS, SETUP, MAPS, LOAD, SAVE, SCORES, CREDITS, SYSTEM, INFO, LORD, BRIEF, MISSION, TRIUMPH, NAME, ENDING, KING, PANES };
        /* LORD: whose campaign; BRIEF: what a mission is about, before it; MISSION: the same over the map; ENDING: one is won, setup is of the next one; KING: the last one is */
        /* BEGIN: setup, map; LOADS and SAVES: name; NEW and OLD: from the options, he is sure: the menu, or its list of games; TOLD: name, after NAME */
        enum Wish : uint8_t { NOTHING, BEGIN, LOADS, SAVES, NEW, OLD, QUIT, CLOSED, TASTE, TOLD };
        ~Desk()
        {
            close();
        }
        bool open( const Agg & a, Pane p, uint8_t * screen ); /* SYSTEM, INFO, MISSION and SAVE lie over what is there */
        void close(); /* what was there comes back when they lay over it */
        bool isOpen() const
        {
            return _agg;
        }
        Pane pane() const
        {
            return _pane;
        }
        void all();
        void step( uint32_t ms );
        Wish mouse( int x, int y, bool click, bool held, bool ask, bool asks );
        Wish key( uint8_t k ); /* as Papers has them */
        void say( const char * text ); /* over it, until it is read */
        Box boxOf( int item ) const; /* for tests: */
        int at( int x, int y ) const;

        const char * folder = nullptr; /* of the maps */
        const MapCard * maps = nullptr;
        const SaveCard * saves = nullptr;
        int mapCount = 0, saveCount = 0;
        int map = 0;  /* the chosen one */
        Setup setup;
        Taste taste;
        Scores scores;
        int days = 1, percent = 100; /* for TRIUMPH, INFO */
        bool campaigns = false;      /* those of SCORES */
        char name[24] = "";
        int ended = 0;        /* ENDING: the mission that is won */

    private:
        enum Item { NONE = -1, OKAY, CANCEL, FIRST = 10, HARD = 20, FOES = 30, COLOUR = 40, HILL, SCENARIO, UP = 50, DOWN, ROWS = 60, SWITCHES = 80, ITEMS = 90 };
        static constexpr int LINES = 10, SPOTS = 32;
        struct Spot
        {
            int item;
            Box box;
            int8_t set;    /* of pictures; -1: there is nothing to draw */
            int16_t frame; /* the next one: pressed */
            uint8_t key;
        };
        enum Set : uint8_t { OF_MAIN, OF_NEW, OF_SEATS, OF_SETUP, OF_LIST, OF_SCROLL, OF_THUMB, OF_SYSTEM, OF_INFO, OF_SCORES, SMALL_ONES, OF_NAME, OF_FRAME, OF_LORDS, OF_BRIEF, SETS };
        enum Art : uint8_t { HEROES_, RED, STONE_, LIST, MORE_, PANEL, INFO_, SCORES_, CREDITS_, TRIUMPH_, BRIEF_, ARTS };
        bool to( Pane p );
        int spots( Spot to[SPOTS] ) const;
        Box paneBox() const;
        void draw( const Canvas & c ) const;
        void part( const Box & b );
        void art( const Canvas & c, int which, int x, int y ) const;
        void line( const Canvas & c, const Font & f, int x, int y, int w, int how, const char * s, uint8_t colour = Font::WHITE ) const; /* how: -1 left, 0 middle, 1 right */
        void about( const Canvas & c, int x, int y, const MapCard & m ) const;
        Wish act( int item );
        void pick( int i ); /* of the list */
        int count() const;
        int mapOf( int i ) const; /* those that so many can play */
        void fit(); /* the settings to the map */
        void ask( const char * text, Wish then );
        const Agg * _agg = nullptr;
        uint8_t * _screen = nullptr, * _page = nullptr, * _back = nullptr, * _art[ARTS] = {};
        Pane _pane = NO_PANE;
        bool _front = false;
        Wish _then = NOTHING;
        int _pressed = NONE, _first = 0, _chosen = -1, _seats = PLAYERS, _tick = 0, _msgPressed = NONE;
        bool _asked = false, _held = false, _fresh = false; /* the name offered was not touched yet */
        uint8_t _dark[256], _gold = 0, _grey = 0;
        Icn _set[SETS];
        Font _font, _little;
        Message _message;
    };

    /* ---- the game's screen, 640 x 480: its frame, a window on the map, the small map, the buttons and what day it is ---- */
    class Show
    {
    public:
        static constexpr int W = 640, H = 480;
        static constexpr Box WINDOW = { 16, 16, 464, 464 }, SMALL = { 480, 16, 624, 160 }, STATUS = { 480, 392, 624, 464 }; /* on the screen */
        static constexpr int VIEW = 448, BAND = 48; /* VIEW * BAND bytes are what is drawn in, fast memory */
        enum Button { NEXT_HERO, MOVE, KINGDOM, END_TURN, OPTIONS, SYSTEM, BUTTONS, NONE = -1 };

        bool open( const Agg & a, const View & v, const Map & m, const World & w, uint8_t * screen, uint8_t * band );
        void close();
        ~Show()
        {
            close();
        }
        void all(); /* everything anew */
        bool scroll( int x, int y ); /* a click beside the lists: another part of them is shown */
        void go( int x, int y ); /* the corner of the window in the map's picture; what is still on the screen is moved */
        void step( uint32_t tick ); /* what moves by itself */
        void repaint( const Box & b ); /* a part of the map's picture, where it is seen */
        void tell(); /* the lists, the small map and the status anew, as the world is */
        enum Status { AUTO, ARMY, FUNDS, DATE, FIND, NOTE, RIVAL }; /* RIVAL: what: whose turn it is, much: 1 to SAND */
        static constexpr int SAND = 10;
        void status( Status s, int what = 0, int much = 0, const char * note = nullptr ); /* AUTO: the chosen hero's army, or what there is */
        Status shows() const
        {
            return _status;
        }
        static int heroAt( int x, int y ); /* the line of the list under a point; -1 */
        static int townAt( int x, int y );
        int heroOf( int line ) const; /* -1: that line is empty */
        int townOf( int line ) const;
        void press( int button ); /* it looks pressed, the others do not */
        void buttons(); /* those that have become dim, or have not; step() does it too */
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
        unsigned dim() const; /* a bit for each button that does nothing now */
        void statusDraw();
        void lists();
        int most( int list ) const;
        const Agg * _agg = nullptr;
        const View * _view = nullptr;
        const Map * _map = nullptr;
        const World * _world = nullptr;
        uint8_t * _screen = nullptr, * _band = nullptr, * _shelf = nullptr;
        uint8_t * _small = nullptr; /* a colour for each cell */
        uint8_t * _logo = nullptr; /* lies on the small map while the others play */
        uint8_t _dark[256];
        unsigned _dim = 0;
        Icn _buttons, _radar, _stone, _sun, _faces, _plate, _steps, _places, _crests, _bodies, _all, _piles;
        Font _font, _little;
        int _x = 0, _y = 0, _pressed = NONE, _what = 0, _much = 0, _first[2] = {}, _shown = -1, _shownTown = -1; /* first: the uppermost line of each list */
        Icn _scroll, _glass, _shields;
        Status _status = AUTO;
        char _note[64];
        uint32_t _tick = 0;
    };
}
