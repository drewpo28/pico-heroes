/*
 * pico-heroes - Heroes of Might and Magic IV: the original game's files. The same code is for the board and the PC (host/h4map.cpp);
 * what the platform gives is that of HoMM3's engine, at the top of src/heroes3/core/h3.h.
 *
 * The layouts of the files and the rules were learned from the descriptions and the reconstructed source of homm4-decomp
 * (github.com/sushi-shi/homm4-decomp); no code is taken from there, nor from the GPL-3.0 engines.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "../../heroes3/core/h3.h"

#include <cstring>

namespace h4
{
    using h3::bigAlloc;
    using h3::bigFree;
    using h3::File;
    using h3::lastError;

    /* bytes that are read one after another; behind the end there are zeros, and ok is false */
    struct Bytes
    {
        const uint8_t *p, *end;
        bool ok = true;

        Bytes( const uint8_t * from, const uint32_t n )
            : p( from )
            , end( from + n )
        {}
        const uint8_t * take( const uint32_t n )
        {
            if ( !ok || n > static_cast<uint32_t>( end - p ) ) {
                ok = false;
                return nullptr;
            }
            const uint8_t * const at = p;
            p += n;
            return at;
        }
        uint32_t u8()
        {
            const uint8_t * const b = take( 1 );
            return b ? b[0] : 0;
        }
        uint32_t u16()
        {
            const uint8_t * const b = take( 2 );
            return b ? b[0] | b[1] << 8 : 0;
        }
        uint32_t u32()
        {
            const uint32_t low = u16();
            return low | u16() << 16;
        }
        int32_t i32()
        {
            return static_cast<int32_t>( u32() );
        }
    };

    /* a word in the files: the length, then the letters */
    struct Word
    {
        const char * s;
        uint32_t n;
        bool is( const char * other ) const; /* large and small letters are the same */
        bool starts( const char * with ) const;
    };
    Word word( Bytes & b );

    /* ---- the archives (.h4r) as one: what stands in a later one hides what the earlier ones have ---- */
    class Store
    {
    public:
        struct Entry
        {
            uint32_t hash, at, packed, size; /* size: its highest four bits are the archive's number, or ALIAS and at is another's hash */
        };
        ~Store()
        {
            close();
        }
        bool open( const char * folder );
        void close();
        /* bigFree() it; first and rest are one name: "adv_object." and the word of a map */
        uint8_t * load( const char * first, const Word & rest, uint32_t & size ) const;
        uint8_t * load( const char * name, uint32_t & size ) const;
        const Entry * find( uint32_t hash ) const;
        uint32_t count() const
        {
            return _count;
        }
        const Entry & entry( const uint32_t i ) const
        {
            return _list[i];
        }
        uint8_t * load( const Entry & e, uint32_t & size ) const;
        File * fileOf( const Entry & e ) const
        {
            return _file[e.size >> 28];
        }
        bool head( uint32_t hash, uint8_t * to, uint32_t n ) const; /* the file's first bytes; it has more than those */
        static uint32_t hash( const char * s, uint32_t n, uint32_t from = 2166136261u );

        static constexpr int MOST = 8, ALIAS = 15;

    private:
        bool list( int archive );
        File * _file[MOST] = {};
        Entry * _list = nullptr;
        uint32_t _count = 0, _room = 0;
    };

    /* ---- a map ---- */
    enum Ground : uint8_t
    {
        WATER, GRASS, ROUGH, SWAMP, LAVA, SNOW, SAND, DIRT, CAVE, RIVER, LAVA_RIVER, ICE, MAGIC, MAGIC_LIFE, MAGIC_ORDER, MAGIC_DEATH, MAGIC_CHAOS, MAGIC_NATURE, MAGIC_MIGHT,
        GROUNDS
    };
    constexpr int PLAYERS = 6, NOBODY = 6;

    struct Reach /* what comes into a cell from beside it */
    {
        uint16_t shape;
        uint8_t set, what; /* what: the ground | its variant << 5; for a road its kind, 0: here the road ends */
    };
    struct Cell
    {
        uint32_t first; /* of its Reaches: the grounds, then the roads */
        uint8_t ground, grounds, roads, over; /* ground | variant << 5; over: the road | the rock << 2 | rock beside it << 4 */
    };
    struct Thing /* what stands on the map */
    {
        uint16_t row, column;
        uint8_t level, owner; /* NOBODY */
        uint8_t kind;         /* ARMY, or its place among the words of the kinds */
        uint8_t boat;         /* an army's: 255 on land; of a town its walls, 0..3, | 4: a random one that looks to the right */
        uint16_t model;       /* of Map::model; for an army of Map::band */
        uint16_t many;        /* of monsters their Band; of a town its type, TOWNS: any */
    };
    constexpr uint8_t ARMY = 255, GONE = 254, A_WAY = 253 /* a gate one may pass */, A_TOWN = 1, ANY_TOWN = 2, A_MONSTER = 18, A_SPAN = 24, A_RAMP = 25;
    constexpr uint16_t HERO = 0x8000, NONE = 0xFFFF;
    constexpr int TOWNS = 6; /* Life, Order, Death, Chaos, Nature, Might */
    constexpr int STACKS = 7;
    struct Stack
    {
        uint16_t what, many; /* a creature, or its place among the map's heroes | HERO; NONE */
    };
    struct Band /* an army as the map has it, or monsters that are chosen at the start */
    {
        Stack stack[STACKS];
        uint32_t least, most; /* so many peasants they are worth; 0: by their level */
        uint8_t level, linked; /* 1..4, 0: any; alignment, TOWNS: any */
        bool more;             /* the first creatures of the owner's town come to it at the start */
        uint8_t patrol;        /* Patrol, or how far from its place it wanders */
    };
    enum Patrol : uint8_t { GUARDS = 0, WANDERS = 255 /* as far as it likes */ };
    struct Site /* a town as the map has it */
    {
        uint32_t thing;
        Stack stack[STACKS]; /* its garrison */
        uint8_t bits[12];    /* six bytes of what is built, six of what may be; for chosen ones */
        bool chosen, held;   /* the map says what is built; who is inside */
        bool taught;         /* and which spells its guilds may teach, and which they must */
        uint8_t may[24], must[24];
        char name[28];
    };
    enum Worn : uint8_t { ON_BOW, ON_FEET, ON_HEAD, ON_RING, ON_BELT = 5, ON_NECK = 9, ON_LEFT, ON_BACK, ON_BODY, ON_RIGHT, WORN, SACK = 255 };
    enum : uint16_t { OF_TOWN = 0x4000, OF_BAND = 0x8000, OF_HERO = 0xC000, OF_ALL = 0xC000, OF_WHO = 0x3FFF };
    constexpr uint16_t A_SCROLL = 0x4000, A_PARCHMENT = 0x8000; /* | a spell: an artifact that is none of the table's */
    struct Gift /* an artifact somebody has: an army by its number, or OF_ something */
    {
        uint16_t of, relic;
        uint8_t at, none; /* Worn */
    };
    struct Hero
    {
        uint16_t who; /* the portrait, NONE: any */
        uint8_t trade, man, level; /* class, 255: any; 0 a woman, 1 a man, 255: as the portrait is */
        char name[21];
        bool named;    /* by the map: a later one of a campaign may ask for it so */
        uint32_t face; /* the hash of the portrait's name */
        bool skilled;      /* the map says what it can do */
        uint8_t skill[36]; /* 0..5: four, the five schools of magic, then those of each; and the spells it knows */
        uint8_t known[24];
        uint8_t first;     /* the basic class it began with + 1: that says where it belongs and how it looks, also when it is of a higher one */
        uint8_t offered;   /* at which level the skill Combat was offered last */
        uint8_t town;      /* that it governs, + 1; 0: none yet */
    };

    /* what is taken, claimed or visited; the order is that of nothing */
    enum Is : uint8_t
    {
        IS_NOTHING, IS_PILE, IS_ANY_PILE, IS_CAMPFIRE, IS_TREASURE, IS_CORPSE, IS_SURVIVOR, IS_FLOTSAM, IS_ARTIFACT, IS_ANY_ARTIFACT, IS_ANY_POTION, IS_WAGON, IS_GEM, IS_BOTTLE, IS_SIGN,
        IS_MINE, IS_DWELLING, IS_ANY_DWELLING, IS_WINDMILL, IS_WEEKLY, IS_ANY_WEEKLY,
        IS_BOOSTER, IS_LODGE, IS_FOUNTAIN, IS_LUCKY, IS_MANA, IS_ARENA, IS_TRAINING, IS_STONE, IS_SPRING, IS_TREE, IS_TEMPLE, IS_ANY_TEMPLE,
        IS_PORTAL, IS_ONE_WAY, IS_EXIT, IS_WHIRLPOOL, IS_TUNNEL, IS_TENT, IS_GATE, IS_GUARD, IS_CHAIN, IS_TOWER, IS_MAPS, IS_WINDOW, IS_EYE, IS_OLD_MINE, IS_GARRISON, IS_SHRINE, IS_ANY_SHRINE,
        IS_SCHOOL, IS_ALTAR, IS_ANY_ALTAR, IS_HUT, IS_QUEST_GATE, IS_QUEST_GUARD, IS_BOX, IS_PRISON, IS_TRIGGER, IS_DELETER,
        IS_LAIR, IS_VEIN, IS_DREAM, IS_CAMP, IS_LIGHT, IS_YARD, IS_REFUGE, IS_HAVEN, IS_GAME, IS_INN, IS_MARKET, IS_FERRY, IS_ORACLE, IS_SMITH, IS_SHELF, IS_ANY_SHELF, IS_OTHER
    };
    struct Kinds /* places.cpp */
    {
        const char * word; /* the first of the game's three for a kind of objects */
        Is is;
    };
    extern const Kinds KIND[];
    /* one more at the end; the room grows by itself */
    template <class T> bool more( T *& list, uint32_t & n, const T & what )
    {
        if ( !( n & ( n - 1 ) ) ) {
            T * const to = static_cast<T *>( bigAlloc( ( n ? n * 2 : 1 ) * sizeof( T ) ) );
            if ( !to )
                return false;
            if ( n )
                memcpy( to, list, n * sizeof( T ) );
            bigFree( list );
            list = to;
        }
        list[n++] = what;
        return true;
    }
    uint8_t kindOf( const Word & w ); /* its place in KIND; 0: it only stands there */
    struct Place /* such an object as the map has it */
    {
        uint32_t thing; /* of Map::thing: they are in this order */
        uint32_t sort;  /* the hash of the second word */
        uint32_t text;  /* of Map::text, 0: none; of a prison: the hero */
        uint8_t kind;   /* of KIND */
        uint8_t number; /* the last digit of the second word */
        uint8_t linked; /* an alignment, TOWNS: any */
        bool guarded;
        uint16_t band; /* by whom: of Map::band, NONE: the map does not say */
        bool stays = false; /* they have sworn not to leave: who joins them stays too */
    };

    struct Shelf /* the same of a conservatory: a bit for each spell */
    {
        uint32_t thing;
        uint8_t may[24], must[24];
    };
    struct Course /* what a school of the map, a town's or an altar left open may teach, and what rather: a bit for each skill; of an altar: for each family */
    {
        uint32_t thing;
        uint8_t may[5], must[5];
    };

    /* ---- the scripts of a map: their bytes are in Map::code, see script.h ---- */
    struct Event
    {
        enum Kind : uint8_t { DAWN, CALLED, STEADY, PLACED, BEGINS, LOSES, WINS, ENTERS }; /* on some days, when a script says so, again and again, where an army steps; before a battle and after it, at a visit */
        uint32_t at;   /* the script, 0: none */
        uint32_t head; /* a text, then seven amounts that the player gets; 0: none */
        uint32_t name; /* script::named() */
        uint32_t of;   /* of Map::thing, ALL: the map's */
        uint16_t hero; /* NONE: not a hero's */
        uint16_t first, every; /* the day; then all so many days, 0: once */
        uint8_t kind, players, who, turn; /* bits: of six players and of nobody; 1 a person, 2 the computer; only in the owner's turn */
        static constexpr uint32_t ALL = 0xFFFFFFFF;
    };
    struct Quest /* texts, scripts and the condition in Map::code; 0: none */
    {
        uint32_t of; /* of Map::thing */
        uint32_t name, log, offer, still, visit, asks, question, done, over;
    };

    constexpr int COLOURS = 12; /* of the oracles */
    struct Riches /* what is buried, for those who have seen enough oracles of a colour */
    {
        uint16_t needed[COLOURS]; /* 65535: all there are */
        uint32_t rewards, marks;
        struct Reward
        {
            uint8_t colour, material; /* 255: an artifact, by its number in the files */
            uint16_t what, spell;
            uint32_t many;
        } reward[48];
        struct Mark /* somewhere around it */
        {
            uint32_t thing;
            uint16_t radius;
            uint8_t colour; /* COLOURS: none */
        } mark[64];
    };
    uint8_t colourOf( const Word & w ); /* COLOURS: none (map.cpp) */

    struct Row
    {
        int16_t from, to; /* the columns there are */
    };

    /* what is known before the game (head.cpp) */
    struct Scene /* before a map of a campaign, or after it */
    {
        char text[640], picture[40], voice[40]; /* as the game calls them; empty: none */
    };
    struct MapWords
    {
        char about[1600], loses[400], wins[400], carries[480];
        Scene scene[2];
    };
    struct MapHead
    {
        uint8_t version = 0, levels = 0, players = 0, maps = 0 /* how many there are in the file */, addition = 0 /* the one it needs */;
        uint16_t size = 0;
        uint8_t playing = 0, human = 0; /* a bit for each player */
        uint8_t level = 1;              /* how hard its author thinks it is, 0..4 */
        uint8_t teams = 0;              /* those that a person can be in */
        bool usual = true; /* who is left alone, or has all the towns, wins; otherwise only what the map's own events say */
        bool many = false; /* made for several persons */
        uint8_t kinds[PLAYERS] = {};    /* bits of the towns each can have */
        uint8_t team[PLAYERS] = {};     /* who has the same number is on one side */
        uint32_t seed = 0;
        char name[64] = {};
        bool read( Bytes & b, MapWords * words = nullptr );
        bool open( const char * file, MapWords * words = nullptr ); /* its beginning is read only */
    };
    /* The campaigns are in the archives. Their maps are called like files: "*03.2" is the third one of the fourth campaign (campaign.cpp) */
    void campaignsAt( const Store * s );
    struct Packed /* a packed map somewhere in a file */
    {
        File * file = nullptr;
        uint32_t at = 0, bytes = 0;
        int maps = 1;
        bool own = false; /* to be closed */
        bool open( const char * name );
        void close();
        ~Packed()
        {
            close();
        }
    };
    struct Habits /* of the person (options.h): how loud, how fast, what is told */
    {
        static constexpr uint8_t OFF = 6; /* the ways of the others are not shown */
        uint8_t sound = 8, music = 7;     /* 0..10 */
        uint8_t fight = 1, army = 1, others = 2; /* each step half as fast again; these are as fast as it is made */
        bool quick = false /* battles are decided at once */, places = false /* the cell under the pointer */, reminds = false /* before a day ends too early */, path = true, moves = true;
        bool damage = true, deaths = true, words = true, shade = true /* where one can go */, grid = false;
        bool roams = true; /* the last choice for Setup::roams */
        bool seen = false; /* the introduction: it comes by itself only once */
        static int pace( const int step, const int usual ) /* by 256 */
        {
            int is = 256;
            for ( int i = usual; i < step; ++i )
                is = is * 362 / 256;
            for ( int i = step; i < usual; ++i )
                is = is * 181 / 256;
            return is;
        }
    };
    extern Habits habits;
    struct Setup /* what a person chooses before the game */
    {
        uint8_t level = 1; /* 0..4 */
        bool roams = true; /* guards may leave their place */
        uint8_t man = 255; /* the colour; 255: the first that is meant for a person */
        uint8_t kind[PLAYERS] = { 255, 255, 255, 255, 255, 255 }; /* of the towns the map leaves open; 255: chosen by lot */
        uint8_t persons = 0; /* a bit for each colour a person plays, by turns at one board; 0: only man */
        static constexpr int NAMED = 16;
        char name[PLAYERS][NAMED] = {}; /* of a person, as it was typed; empty: the colour says who it is */
        int hard() const /* the neutral creatures, by 100 */
        {
            static constexpr uint16_t BY[5] = { 67, 100, 150, 200, 300 };
            return BY[level < 5 ? level : 1];
        }
    };

    /* A map is a square that stands on its corner, and only the cells inside a rectangle exist: rows go down to the left, columns
     * down to the right, a cell is a rhombus of 64 x 32. */
    class Map : public MapHead
    {
    public:
        bool open( const char * file );                 /* a .h4c; of a campaign its first map */
        bool read( const uint8_t * p, uint32_t bytes ); /* unpacked */
        void close();

        const Cell * cell( int row, int column, int level ) const;  /* nullptr: there is none */
        int height( int row, int column, int level ) const;         /* of a corner, 0 outside */
        bool corner( int row, int column ) const;
        /* its place among the cells of a level, -1 */
        int index( int row, int column ) const;
        Row row( const int r ) const /* the columns it has: their cells lie one after another */
        {
            return _row[r];
        }
        uint32_t cells() const
        {
            return _cells;
        }
        /* a cell's upper corner in the picture of size * 32 by size * 16: its 64 x 32 begin 32 to the left */
        int x( const int row, const int column ) const
        {
            return ( size + column - row ) * 32 - size * 16;
        }
        int y( const int row, const int column ) const
        {
            return ( row + column - size ) * 16 + size * 8;
        }

        uint8_t learns[5] = { 255, 255, 255, 255, 255 }; /* a bit for each skill that heroes may begin with there */
        bool mayLearn( const int skill ) const
        {
            return learns[skill >> 3] >> ( skill & 7 ) & 1;
        }
        uint8_t highest[PLAYERS] = {}; /* the level heroes can come to; 0: any */
        struct Relics /* by their numbers in the files: what comes from the map before, and what goes on to the next one */
        {
            uint8_t in[32], out[32];
        };
        Relics * goods = nullptr;
        uint32_t guests = 0;
        struct Guest /* somebody from the map before is there: anybody, or who has that name */
        {
            uint32_t thing;
            uint16_t hero, band; /* the place that is kept free for it */
            char name[24];
        };
        Guest * guest = nullptr;
        uint32_t bands = 0, heroes = 0, sites = 0;
        Band * band = nullptr;
        Site * site = nullptr;
        Hero * hero = nullptr;
        uint32_t things = 0, reaches = 0, models = 0, unpacked = 0;
        Thing * thing = nullptr;
        Reach * reach = nullptr;
        uint32_t * model = nullptr; /* hashes of their files' names */
        uint32_t places = 0, texts = 0;
        Place * place = nullptr;
        char * text = nullptr;
        const Place * placeOf( const Thing & t ) const; /* nullptr: it only stands there */
        uint32_t courses = 0;
        Course * course = nullptr;
        const Course * courseOf( uint32_t thing ) const; /* nullptr: the map does not say */
        uint32_t shelves = 0;
        Shelf * shelf = nullptr;
        const Shelf * shelfOf( uint32_t thing ) const; /* the same */
        uint32_t codes = 0, events = 0, quests = 0;
        uint8_t * code = nullptr;
        Event * event = nullptr;
        Quest * quest = nullptr; /* in the order of their things */
        Riches * riches = nullptr;
        Gift * load = nullptr; /* what heroes and armies carry from the start; the relic is a number of the files */
        uint32_t loads = 0;
        int modelOf( uint32_t hash ); /* a new one if need be; -1: there are too many */

        struct Voice
        {
            uint32_t name[3]; /* of its sound: hashes; when known the first one is it, 0: none */
            bool known;
        };
        uint32_t voices = 0;
        Voice * voice = nullptr; /* of each model the map itself has */
        void voiced( int model, const Word & kind, const Word & sort, const Word & rest );
        uint32_t voiceOf( const Thing & t );

        static constexpr uint32_t MODELS = 4096;

    private:
        bool body( Bytes & b );
        Row * _row = nullptr; /* cells, then corners; with where they begin */
        uint32_t * _start = nullptr;
        Cell * _cell = nullptr;
        uint8_t * _height = nullptr;
        uint32_t _cells = 0, _corners = 0; /* of one level */
    };

    /* ---- pictures: the game's, as they are in its files ---- */
    struct Box
    {
        int x0, y0, x1, y1;
        bool empty() const
        {
            return x0 >= x1 || y0 >= y1;
        }
        Box cut( const Box & b ) const
        {
            return { x0 > b.x0 ? x0 : b.x0, y0 > b.y0 ? y0 : b.y0, x1 < b.x1 ? x1 : b.x1, y1 < b.y1 ? y1 : b.y1 };
        }
        Box with( const Box & b ) const
        {
            return b.empty() ? *this : empty() ? b : Box{ x0 < b.x0 ? x0 : b.x0, y0 < b.y0 ? y0 : b.y0, x1 > b.x1 ? x1 : b.x1, y1 > b.y1 ? y1 : b.y1 };
        }
        Box moved( const int x, const int y ) const
        {
            return { x0 + x, y0 + y, x1 + x, y1 + y };
        }
    };
    struct Layer
    {
        const uint8_t *colours, *rows, *index, *alpha;
        Word name;
        Box box;
        int depth; /* bits of the alpha: 0, 1: colour 0 is not seen, 4 */
        int many;  /* colours */
    };
    bool layerRead( Bytes & b, Layer & to );
    /* an object of the map: the cells it covers, and its pictures */
    struct Object
    {
        int rows, columns, flat, fps, layers;
        const uint8_t * blocked; /* a bit for each cell, column by column */
        /* from version 3, 6: the edges to the column before (row by row in each column), then to the row before (column by column in each
         * row); over which edges one comes into the object, what cannot be crossed (a bit on a bridge, a bit on the ground); then the
         * corners' heights, row by row */
        const uint8_t *triggers, *walls, *heights;
        bool flagged;
        int flagX, flagY;
        bool lies;               /* below what stands */
        int dx, dy;
        const uint8_t *layer, *end, *depths; /* depths: 16 bits for each 32 pixels of its width, from first on */
        int first, deep;
        bool flatCell( int row, int column ) const;
    };
    bool objectRead( const uint8_t * p, uint32_t n, Object & to );
    bool sequenceRead( const uint8_t * p, uint32_t n, Object & to, bool bare = false ); /* bare: without a version of its own */

    /* ---- a part of a larger picture that is being drawn, in 16 bits (RGB565) ---- */
    struct Canvas
    {
        uint16_t * px;
        int x, y, w, h; /* what of the picture it holds */
        Box box() const
        {
            return { x, y, x + w, y + h };
        }
        uint16_t * at( const int px_, const int py ) const
        {
            return px + ( py - y ) * w + px_ - x;
        }
    };
    /* 0..15 of over on what is under */
    inline uint16_t mix( const uint16_t under, const uint16_t over, uint32_t v )
    {
        v = ( v + ( v >> 3 ) ) * 2;
        const uint32_t a = ( under | under << 16 ) & 0x07E0F81F, b = ( over | over << 16 ) & 0x07E0F81F;
        const uint32_t m = ( ( a * ( 32 - v ) + b * v ) >> 5 ) & 0x07E0F81F;
        return static_cast<uint16_t>( m | m >> 16 );
    }
    inline uint16_t lit( const uint16_t p, const int light ) /* 16: as it is */
    {
        const int r = ( p >> 11 ) * light >> 4, g = ( p >> 5 & 63 ) * light >> 4, b = ( p & 31 ) * light >> 4;
        return static_cast<uint16_t>( ( r > 31 ? 31 : r ) << 11 | ( g > 63 ? 63 : g ) << 5 | ( b > 31 ? 31 : b ) );
    }

    /* ---- the pictures unpacked, in a file of our own: each frame is read by itself, and its colours are ready ---- */
    struct Ref /* a layer there */
    {
        int16_t x0, y0, x1, y1;
        uint32_t name;   /* the hash of its name */
        uint32_t at, bytes;
        uint32_t cached; /* its place in a Ring + 1 */
        uint16_t frame;  /* from 1; 0: it belongs to all of them, or to none */
        uint8_t kind;    /* 0: all of a row is seen, 1: but for colour 0, 4: with an alpha */
        uint8_t what;    /* PICTURE, SHADOW, OTHER */
        Box box() const
        {
            return { x0, y0, x1, y1 };
        }
    };
    enum What : uint8_t { PICTURE, SHADOW, OTHER };
    struct Tint /* its commonest colours, for the palette */
    {
        uint16_t colour[16], weight[16];
    };
    enum Foot : uint8_t { TRIGGERS = 1, WALLS = 2, HEIGHTS = 4 };
    struct Head /* of a file: then come the bits of its flat cells, the depths, the Refs */
    {
        int16_t x0, y0, x1, y1; /* of all its pictures and shadows */
        int16_t ix0, ix1;       /* of the pictures */
        int16_t first;          /* column of 32 pixels that has the first depth */
        uint16_t deep, refs, bytes;
        uint8_t rows, columns, lies, fps;
        uint16_t frames;
        uint8_t direct; /* the pixels are colours themselves */
        uint8_t flat;
        uint8_t foot; /* what stands behind the Refs: TRIGGERS, WALLS, HEIGHTS */
        uint8_t flagged;
        int16_t flagX, flagY;
        uint32_t from, size; /* where all its layers are */
        Tint tint;
        const uint8_t * flats() const
        {
            return reinterpret_cast<const uint8_t *>( this + 1 );
        }
        const int16_t * depths() const
        {
            return reinterpret_cast<const int16_t *>( flats() + ( rows * columns + 31 ) / 32 * 4 );
        }
        /* the blocked cells, then as in Object */
        const uint8_t * steps() const
        {
            return reinterpret_cast<const uint8_t *>( const_cast<Head *>( this )->ref() + refs );
        }
        Ref * ref()
        {
            return reinterpret_cast<Ref *>( const_cast<int16_t *>( depths() ) + ( deep + 1 ) / 2 * 2 );
        }
    };
    /* a layer as it is drawn */
    void skinDraw( const Canvas & c, const Box & clip, const Ref & r, const uint8_t * data, bool direct, int x, int y, int light = 16 );
    bool skinSeen( const Ref & r, const uint8_t * data, bool direct, int x, int y ); /* the pixel x, y of its picture is more there than not */

    class Pack
    {
    public:
        static constexpr uint32_t SIZE = 256u << 20; /* all the maps, the towns and the windows are some 130 MB */
        bool open( const char * file, const Store & s, uint32_t size = SIZE );
        bool room( uint32_t bytes ); /* false: there was not so much left, and the file has begun anew: all is unpacked again */
        void close();
        ~Pack()
        {
            close();
        }
        /* bigFree() them; nullptr: lastError. What the file does not have yet is made */
        Head * object( uint32_t hash );
        Head * group( const char * name, int num, int den ); /* a file of layers or an animation, num / den of its size */
        bool has( const char * name, int num, int den ); /* such a group, unpacked */
        Head * sequence( uint32_t hash, int num = 1, int den = 1, uint32_t before = 0 ); /* of a figure */
        Head * moving( const char * name, int num = 1, int den = 1 ); /* an animation around its middle; smaller, for the battle: over its foot */
        bool ground( const char * name, uint32_t & at, uint32_t & bytes );
        static constexpr uint32_t GROUND = sizeof( Tint ) + 512 + 400 + 110000; /* the most one has */
        bool read( uint32_t at, void * to, uint32_t n );
        bool sync();
        const Store & store() const
        {
            return *_store;
        }
        uint32_t made = 0, used() const
        {
            return _end;
        }

    private:
        struct Slot
        {
            uint32_t hash, at, bytes;
        };
        static constexpr uint32_t SLOTS = 8192, TABLE = 512, DATA = 131072;
        Slot * slot( uint32_t hash );
        struct Out;
        bool leave( Out & o );
        bool add( uint32_t hash, const uint8_t * p, uint32_t n, uint32_t headAt, uint32_t headBytes, uint32_t gone = 0 );
        Head * head( const Slot & s );
        struct Making;
        bool frames( Making & m, const Object & o, int num = 1, int den = 1 );
        Head * finish( Making & m, uint32_t hash, const Object * o );
        const Store * _store = nullptr;
        File * _file = nullptr;
        Slot * _slot = nullptr;
        uint32_t _end = 0, _count = 0, _stamp = 0, _size = 0;
        bool _unsaved = false;
    };

    /* what was read last, till the room is needed: the oldest goes first */
    class Ring
    {
    public:
        bool open( uint32_t bytes );
        void close();
        const uint8_t * get( Pack & p, Ref & r ); /* stays until the next get() */
        uint32_t size() const { return _size; }
        uint32_t reads = 0, readBytes = 0;

    private:
        struct Block
        {
            uint32_t size;
            Ref * owner;
        };
        void drop();
        uint8_t * _mem = nullptr;
        uint32_t _size = 0, _at = 0, _old = 0, _lap = 0, _count = 0;
        bool _over = false;
    };

    /* ---- letters: they are not made smaller, a smaller font stands for them ---- */
    struct Tip /* of what is in a window: a row of the game's table of help */
    {
        const char *window = nullptr, *item = nullptr, *name = nullptr; /* of the town that it is about; without an item: all that is told */
        bool yellow = false; /* the window has something of its own for the right button there */
        int skill = -1, well = 0; /* or that, of a hero */
    };
    class Font
    {
    public:
        bool is() const
        {
            return _data != nullptr;
        }
        bool open( const Store & s, const char * name );
        void close();
        int width( const char * s ) const;
        int height() const
        {
            return _height;
        }
        void draw( const Canvas & c, int x, int y, const char * s, uint16_t colour, uint16_t shade = 0 ) const;

    private:
        uint8_t * _data = nullptr;
        uint16_t * _letter = nullptr; /* where they are, in fours */
        int _first = 0, _count = 0, _height = 0;
        bool _levels = false;
        struct Shape
        {
            int w, h, before, behind;
            const uint8_t * p;
        };
        bool shape( char ch, Shape & to ) const;
    };

    /* ---- what the player has seen of the map (fog.cpp) ---- */
    class View;
    class Figures;
    class Fog
    {
    public:
        enum Seen : uint8_t { DARK, KNOWN, SEEN };
        enum Which : uint8_t { ALL, LAND, SEA };
        bool open( const Map & m, bool several = false /* persons who play by turns */ );
        void turns( int from, int to, View & v ); /* another person looks: what each knows is kept, what is seen now is not */
        void close();
        ~Fog()
        {
            close();
        }
        Seen at( const int row, const int column, const int level ) const /* SEEN outside of the map */
        {
            const int i = _cell && !lifted ? _map->index( row, column ) : -1;
            return i < 0 ? SEEN : static_cast<Seen>( _cell[_map->cells() * level + i] & 3 );
        }
        bool dark( const uint32_t cell ) const /* its index, those of the level before counted */
        {
            return who < PLAYERS ? !( _other[cell >> 2] >> who & 1 ) : _cell && !lifted && !( _cell[cell] & 3 );
        }
        Seen best( const Thing & t, int rows, int columns ) const
        {
            Seen is = DARK;
            for ( int r = 0; r < rows && is != SEEN; ++r )
                for ( int c = 0; c < columns && is != SEEN; ++c )
                    if ( !_cell || _map->index( t.row + r, t.column + c ) >= 0 )
                        if ( const Seen k = at( t.row + r, t.column + c, t.level ); k > is )
                            is = k;
            return is;
        }
        /* everything is looked at anew: what nobody sees now stays known */
        void begin();
        void look( int row, int column, int rows, int columns, int level, int range, Seen how = SEEN, Which which = ALL );
        int end( View & v ); /* how many cells are not as before */
        uint8_t who = NOBODY; /* a computer's player has its turn: begin(), look() and dark() are about what it knows */
        uint32_t known() const;      /* so many cells the person has seen */
        bool pass( struct Ark & a ); /* save.h */
        bool lifted = false; /* there is none: for tests, and who wants to look around */

    private:
        const Map * _map = nullptr;
        uint8_t * _cell = nullptr;
        uint8_t * _other = nullptr; /* a bit for each computer's player who knows one of the four cells there */
        uint8_t * _mans = nullptr;  /* several persons: a bit for each who knows the cell, and does not look now */
    };

    /* ---- the picture of a map ---- */
    struct Actor /* what moves about there, or comes and goes: a figure, a flag, an arrow */
    {
        Head * head;     /* not its own; nullptr: nothing */
        int16_t x, y;    /* where its picture's 0, 0 is in the map's */
        int16_t depth;   /* as an object's: -1 - row - column; LIES */
        uint16_t frame;
        uint8_t level;
        uint8_t runs;    /* frames in a second, 0: the frame is given */
        uint16_t about;  /* whose it is, NONE */
        Box box() const
        {
            return Box{ head->x0, head->y0, head->x1, head->y1 }.moved( x, y );
        }
    };
    constexpr int16_t LIES = 32767;

    class View
    {
    public:
        using Told = void ( * )( uint32_t done, uint32_t all );
        bool open( Pack & p, const Map & m, Told told = nullptr ); /* then wake() */
        void close();
        /* fewer grounds where the memory ends before */
        bool wake( uint32_t groundBytes, uint32_t ringBytes ); /* the memory of what is drawn: lent to another screen by rest() */
        void rest();
        bool yield( int least = 6 ); /* memory for a large window, also when h3::roomAlloc() finds none: one ground less, till regain() or the next wake(); false: there are few enough */
        bool bare() const /* no memory is left for the objects till regain(): only what is under a window may be drawn so */
        {
            return !_ring.size();
        }
        void regain();
        /* who has more to give when the grounds are given, before the objects' pictures go, and takes it back first: the ways' search */
        void lends( bool ( * const more )( void * ), void ( * const first )( void * ), uint32_t ( * const has )( void * ), void * const whose )
        {
            _more = more, _first = first, _has = has, _whose = whose;
        }
        static constexpr uint32_t SPARE = 8192;
        static uint8_t * spare(); /* so much fast memory, for somebody else while it is at rest */
        void calm() /* only the grounds stay, for land() */
        {
            _ring.close();
        }
        void land( const Canvas & c, const struct Spot & at, int moat = NO_MOAT ); /* moat: the first of its two rows, from there */
        static constexpr int NO_MOAT = 1000;
        void count() const; /* all its colours, for the palette */
        uint16_t meanOf( int ground ) const; /* the colour it has from far */

        void look( const Box & b, int level ); /* which part of the map's picture draw() will be asked for */
        void draw( const Canvas & c );
        /* the next object that moves: false when all have had their turn since the last time it said so */
        bool step( uint32_t ms, Box & changed );
        const Thing * under( int x, int y, int * actor = nullptr ); /* what stands there; or the Actor's place, -1 */

        /* places for Actors; what a change of theirs covers is collected for dirty() */
        bool actors( int most );
        void put( int place, const Actor & a );
        const Actor & actor( const int place ) const
        {
            return _actor[place];
        }
        int actorsMost() const
        {
            return _actors;
        }
        bool dirty( Box & b );
        /* the fog: draw() lays it over the picture. What a change of it covers is collected in blocks of BLOCK_W x BLOCK_H */
        bool fog( const Fog * f );
        void changed( int row, int column, int level );
        bool veiled( const Box & on, Box & b ); /* the next of them there; those that are not are forgotten */
        static constexpr int BLOCK_W = 128, BLOCK_H = 80, OVER = 4 * BLOCK_H; /* OVER: the hills of the first rows stand above the picture's edge, and the blocks begin so far above it */
        void drop( Thing & t ); /* it is no longer there */
        void wears( Thing & t, uint16_t model ); /* it looks otherwise now */
        const Head * headOf( const Thing & t ) const
        {
            return t.kind >= GONE ? nullptr : _head[t.model];
        }
        int highOf( const Thing & t ) const /* how high it stands */
        {
            return _high[&t - _map->thing];
        }
        Box looked() const
        {
            return _looked;
        }

        static inline bool steady = false; /* for tests: every picture of the objects whatever is read, a picture does not depend on the clock then */
        uint32_t loads = 0, loadedBytes = 0, missing = 0, tiles = 0, headBytes = 0;
        int grounds() const
        {
            return _slots;
        }
        int above( const int level ) const /* how far over the picture's upper edge the ground of the first rows rises */
        {
            return level >= 0 && level < 2 ? _above[level] : 0;
        }
        uint32_t holds() const { return static_cast<uint32_t>( _slots ) * ( Pack::GROUND + 16 ) + _ring.size() + ( _has ? _has( _whose ) : 0 ); } /* what may give way */
        uint32_t seen() const
        {
            return _nears;
        }
        const Ring & ring() const
        {
            return _ring;
        }

    private:
        struct Near;
        struct Piece;
        struct Slot;
        const uint8_t * ground( int what, bool road, int texture );
        void tile( const Canvas & c, int row, int column, int x, int y, const Cell * even = nullptr ); /* even: that one, without heights */
        void texture( uint16_t * to, int what, bool road, int row, int column, const uint8_t * mask );
        const uint8_t * mask( const Reach & e ) const;
        int light( int row, int column, int level ) const;
        int standsAt( const Thing & t, const Head & o ) const;
        bool masksRead();
        void show( const Canvas & c, const Box & clip, Head & h, int x, int y, What what, int frame );
        void gather();
        int shade( int row, int column ) const; /* of a corner, 0..16 */
        bool hidden( int row, int column ) const; /* nothing of the cell is seen */
        void veil( const Canvas & c );
        const Fog * _fog = nullptr;
        uint16_t * _star = nullptr; /* where those of each column begin, then their rows and colours */
        static constexpr int BLOCKS_H = 52, BLOCKS_W = 64;
        uint32_t _block[BLOCKS_H][BLOCKS_W / 32] = {}; /* rows of blocks, a bit for each; the largest maps have more of both: there they begin again, which is meant tells what is seen */
        void mark( const Box & b );
        static bool turn( const Head & h, uint16_t & is, uint16_t frame, int x, int y, Box & changed );
        static constexpr int SEEN = 400, MARKS = 6;
        Actor * _actor = nullptr;
        uint16_t * _seen = nullptr; /* the Actors in the part looked at, the far ones first */
        int _actors = 0, _seens = 0, _marks = 0;
        Box _mark[MARKS] = {};
        bool _stale = false; /* _seen is of before a change */

        Pack * _pack = nullptr;
        const Map * _map = nullptr;
        Head ** _head = nullptr; /* of each model; nullptr: there is no such picture */
        int16_t * _high = nullptr; /* of each thing */
        Near * _near = nullptr;
        Piece * _piece = nullptr;
        Slot * _slot = nullptr;
        uint8_t * _masks = nullptr;
        uint32_t * _maskAt = nullptr;
        uint16_t _maskFirst[33] = {};
        uint16_t _light[256] = {};
        Ring _ring;
        int _slots = 0, _nears = 0, _pieces = 0, _lying = 0, _turn = 0, _level = 0, _top = 0, _from = 0, _to = 64;
        int16_t _above[2] = {};
        uint8_t _most = 0; /* the slots of the last wake() */
        uint8_t _again = 0; /* grounds read instead of others since _againAt, ms */
        uint8_t _coarse = 0; /* the objects show every second picture of theirs (1), every fourth (2) */
        uint32_t _readAt = 0, _readWas = 0; /* what the ring had read then, ms */
        uint32_t _againAt = 0;
        bool _held = false, _tight = false;
        bool ( *_more )( void * ) = nullptr;
        void ( *_first )( void * ) = nullptr;
        uint32_t ( *_has )( void * ) = nullptr;
        void * _whose = nullptr;
        uint32_t _ringMost = 0;
        uint32_t _clock = 0;
        Box _looked = {};
    };

    /* ---- the 640 x 480 picture of the screen, in 256 colours ---- */
    constexpr int SHOW_W = 640, SHOW_H = 480, CANVAS = 9600; /* 640 fewer than there were: the pointer's picture has to be in the fast memory, too */
    /* its colours after h3::paletteEnd( true ), from where it is in the picture, so that a scrolled one is the same */
    void toPalette( const Canvas & c, uint8_t * out, int stride );

    /* the line of figures over the map and the towns: in the screen's first rows, where the frame has nothing to tell. No font: it is away. After a
       change Show::strip() or TownScreen::strip() */
    struct Strip
    {
        static constexpr int HIGH = 16, CELLS = 6;
        const Font * font;
        const char * name[CELLS];
        char value[CELLS][12];
        void draw( const Canvas & c ) const; /* in the screen's pixels */
    };
    extern Strip strip;

    class Notice;
    class Deal;
    class Panel;
    class Scroll;
    class Show
    {
    public:
        void open( View & v, const Map & m, uint8_t * screen, uint16_t * canvas ); /* canvas: CANVAS pixels of fast memory */
        void go( int x, int y, int level ); /* what is still there is moved, the rest is drawn */
        void again(); /* somebody else has had the view look elsewhere (the view of the world): it looks where the map is shown once more */
        void all();
        bool step( uint32_t ms, uint32_t us ); /* what moves by itself, for about so long; true: something did */
        void paint( const Box & b );          /* of the map's picture */
        /* words over the picture, in its corner; they are put together with it, so nothing flickers */
        void letters( const Font * f );
        void say( int line, const char * s );
        void strip();
        void frame( const Panel * p ) /* it stands around the map, nullptr: the map is on the whole screen; then all() */
        {
            _panel = p;
            _drawn = false;
        }
        const Box & window( int i = 0 ) const; /* where the map is on the screen: its corner is x(), y() */
        int windows() const;
        void screen( const Box & b ); /* that part of the screen is drawn */
        void over( const Notice * n ) /* what stands before it; then paint( its box ) */
        {
            _over = n;
        }
        void deal( const Deal * d ); /* the same, but then all(): its colours may be others */
        void bare() /* till the window goes: no land under it, there is no memory for that */
        {
            _bare = true;
        }
        void hide( const bool is ) /* nothing but the message: another person sits down */
        {
            _hidden = is;
        }
        void menu( const Scroll * m ) /* the same */
        {
            _menu = m;
        }
        void rise( const Store & store, int x, int y, const char * s ); /* words go up from there for a moment */
        static constexpr int LINES = 2;
        int x() const
        {
            return _x;
        }
        int y() const
        {
            return _y;
        }
        int level() const
        {
            return _level;
        }

    private:
        View * _view = nullptr;
        const Map * _map = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        int _x = 0, _y = 0, _level = 0;
        bool _drawn = false, _hidden = false, _bare = false;
        const Panel * _panel = nullptr;
        Box _look = {};
        Box on() const; /* what of the map's picture may be seen */
        void part( const Box & on, bool map );
        Box wordsAt() const;
        const Font * _font = nullptr;
        char _line[LINES][100] = {};
        const Notice * _over = nullptr;
        const Scroll * _menu = nullptr;
        const Deal * _deal = nullptr;
        void given( const Canvas & c ); /* to the screen, or to the palette */
        void land(); /* what the deal shows of the map */
        uint8_t * _to = nullptr; /* the canvas goes there */
        static constexpr int RISES = 3;
        struct
        {
            int x, y, up; /* and as far to the left */
            uint32_t since;
            char s[48];
        } _rise[RISES] = {};
        Font _big;
        Box riseAt( int i ) const;
    };

    /* ---- where one can go (way.cpp) ---- */
    /* directions clockwise from the upper right: the even ones go over a cell's side, the odd ones over its corner */
    constexpr int DIRECTIONS = 8;
    extern const int8_t ROW_BY[DIRECTIONS], COLUMN_BY[DIRECTIONS];
    struct Spot
    {
        int16_t row, column;
        uint8_t level;
        bool up; /* on a bridge */
        bool is( const Spot & s ) const
        {
            return row == s.row && column == s.column && level == s.level && up == s.up;
        }
    };
    struct Step
    {
        int16_t row, column;
        uint8_t up, direction;
        uint8_t sea;    /* on board of a ship then */
        uint8_t enters; /* it is no place to stand: what is there is entered, or an army met */
        uint32_t cost;  /* from the beginning */
    };
    class Ways
    {
    public:
        bool open( const Map & m, const View & v ); /* after the pictures' heads are there */
        void close();
        ~Ways()
        {
            close();
        }
        bool there( const Spot & s ) const; /* one can stand there as such */
        bool bridge( const Spot & s ) const;
        bool ramp( const Spot & s ) const;
        bool sea( const Spot & s ) const;
        bool blocked( const Spot & s ) const; /* not by armies */
        int height( const Spot & s ) const;   /* of who stands there */
        bool next( const Spot & from, int direction, Spot & to ) const; /* the cell there, up or down a ramp */
        bool wall( const Spot & from, int direction ) const;            /* between the two */
        bool entry( const Spot & from, int direction ) const;           /* an object is entered so */
        bool enters( const Spot & s ) const; /* an object is entered there, from one side or another */
        static bool enters( const Thing & t, const Head & h, const Spot & s ); /* this one is */
        void renew( const Thing & was, const Head & h, const View & v );       /* it is gone, or bars nothing more */
        const Fog * fog = nullptr; /* no way leads through the dark */
        uint32_t easy = 0; /* the grounds that cost no more than grass: a bit for each */
        bool hat = false;  /* it goes on board and ashore as if that were nothing */
        uint32_t less = 0; /* and so much less the others cost, down to grass */
        bool calls = false; /* the army can call a ship to any water beside it */
        enum Ghost : uint8_t { STANDS_THERE, PASSES /* only enemies are in its way */, GOES_THROUGH } ghost = STANDS_THERE; /* what the search is for: a caravan */

        enum Held : uint8_t { FREE, OWN, SHIP, ENEMY };
        void hold( const Spot & s, Held who );
        Held held( const Spot & s ) const;
        const void * with = nullptr; /* what minds() is asked with */
        bool ( *minds )( const void * with, const Spot & enemy, bool keeps ) = nullptr; /* false: that enemy is not known of; keeps: or lets the army pass by. nullptr: all do */
        bool reaches( const Spot & enemy, const Spot & s ) const;
        template <class F> void around( const Spot & enemy, const F & f ) const;
        void guard( int level ); /* the cells that the enemies there keep, two around each; after a change of theirs */
        int guarded( const Spot & s ) const; /* where the enemy is, -1 */

        /* the cheapest way; 0: there is none. left, most: movement today, a day, on land and at sea */
        int find( const Spot & from, bool atSea, const int ( &left )[2], const int ( &most )[2], const Spot & to, Step * steps, int room );
        /* the same in two parts, to choose between: to nullptr: everywhere, as far as limit; then what it costs, and the way to one */
        bool search( const Spot & from, bool atSea, const int ( &left )[2], const int ( &most )[2], const Spot * to, uint32_t limit = 0xFFFFFFFF );
        static constexpr uint32_t NEVER = 0xFFFFFFFF;
        uint32_t costTo( const Spot & to ) const;
        int path( const Spot & from, const Spot & to, Step * steps, int room ) const;
        static int costOf( int ground );
        void slim();  /* the search's room is free for something else: it is some 800 KB on the largest maps */
        bool whole(); /* and there again; search() sees to it, too, but then there may be no memory */
        bool spare(); /* slim(), if there is something and no search goes on; costTo() and path() know nothing then */
        uint32_t holds() const; /* the bytes that are */
        uint32_t looked = 0; /* cells, the last time */
        uint32_t times = 0;  /* it was searched */

    private:
        struct Node;
        struct Bridge
        {
            uint16_t cell;
            uint8_t level;
            int16_t height;
        };
        uint16_t bits( const Spot & s ) const;
        uint16_t * at( const Spot & s );
        void stamp( const Thing & t, const Head & h, uint8_t * heights );
        void rock( int row, int column, int level );
        void fast( int row, int column, int level );
        const Bridge * bridgeAt( const Spot & s ) const;
        int node( const Spot & s ) const;
        bool climbs( const Spot & from, int direction ) const;
        const Map * _map = nullptr;
        uint16_t * _bits = nullptr;
        uint16_t * _fast = nullptr; /* the same for the search, without ramps and bridges */
        uint8_t * _guard = nullptr;
        Bridge * _bridge = nullptr;
        Node * _node = nullptr;
        uint16_t * _heap = nullptr;
        uint32_t _bridges = 0, _corners = 0, _nodes = 0;
        uint32_t _low = 1, _high = 0; /* the nodes of the cells that the last search wrote; none */
        bool _searching = false;
    };

    /* ---- the armies and the days (world.cpp) ---- */
    struct Figure /* who is seen on the map */
    {
        int16_t x, y, flagX, flagY;
        uint16_t length[3]; /* of the way it goes as it sets off, in each round of steps, as it stops */
        uint8_t fps[4];
        uint32_t sequence[4][DIRECTIONS]; /* hashes, 0: none */
        Head * head[4][DIRECTIONS];
        uint32_t name;
    };
    enum class Doing : uint8_t { STANDS, SETS_OFF, WALKS, STOPS }; /* a class: World has a WALKS of its own, and once it was taken for this one */
    struct Creature
    {
        char word[20], name[24];
        uint16_t move, experience;
        uint8_t level, alignment; /* TOWNS: none */
        uint8_t growth;
        uint16_t health, cost[7]; /* of each Material */
        uint8_t least, most, attack, defence, speed, shots; /* damage */
        uint8_t points, mind; /* for its spells, and by 100 how strong one is in them */
        char one[24];
    };
    struct Army
    {
        Stack stack[STACKS];
        Spot at;
        uint8_t owner, boat; /* NOBODY; 255: on land, or the alignment of its ship */
        uint8_t facing;
        bool there;
        int16_t figure;
        int32_t left; /* movement today */
        bool empty() const;
    };
    /* ---- what is taken and visited (places.cpp) ---- */
    enum Material : uint8_t { GOLD, WOOD, ORE, CRYSTAL, SULFUR, MERCURY, GEMS, MATERIALS };
    struct Say /* what the game answers to a visit, and what it asks */
    {
        enum Kind : uint8_t { NOTHING, NOTE, RISES, TELLS, ASKS, CHEST, RUNS, CHOOSES, LEARNS, HIRES, TRADES, SELLS }; /* a line in the corner; words that rise from the map; windows; RUNS: the enemy would rather not fight, World::shies(); then: World::lessons(), Lesson; who is hired at the Place of[0], 1 in of[1]: a hero; a market: Deal; Smith at the Place of[0] */
        enum Set : uint8_t { MATERIAL, STAT, LUCK, ITEM, ARMOR, WEAPON, CREATURE, SPELL /* and the other four schools */, SKILL = SPELL + 5 /* and the other eight families */, SPECIAL = SKILL + 9 /* artifacts, too */, FACE /* of a hero, and the other five alignments */, SETS = FACE + 6 };
        struct Icon
        {
            Set set;
            uint32_t name; /* of its layer */
            char words[56];
            uint8_t well; /* a skill: how well, 1.. */
            bool framed;  /* a spell, a skill */
        };
        enum Layout : uint8_t { PLAIN, REFUGE, REVIVED, RAISED /* after a battle: icon[0] is the skill, then who lives again, who was raised */, SURRENDER /* icon[0] is the price, then the heroes who leave */, TELEPORT /* the rows are places, of[]: three of them at a time, each with a small map of where it is */, LAMP /* a wish: each row has its icon, of[] below MATERIALS is a material, above it an artifact */, TRANSFORM /* a town's creatures, of[]: row * STACKS + place; several are chosen, the answer is 1 + a bit for each; row[0] names the button of all */, BOOTY /* the artifacts of the beaten: of[ALLOTTED] of them come first, five at most, then the heroes of the army who may have them, of[] is the artifact or the hero, of[SEAT + i] the hero's place in the army; the answer is 1 + three bits for each artifact: 0, or 1 + which of the heroes has it */, PICKS, ARENA, VORTEX, TREE /* the last icon is what it costs */, LAYOUTS }; /* a window of the game's own for it: a sanctuary; icon[0] is given to one of the heroes, who are the rows and the other icons; the same in a coliseum; and at a vortex, where the words of a hero's icon say what that one gains and of[SEAT + i] is the place in the army of the hero of[i] */
        enum { SEAT = 8, ALLOTTED = 15 };
        Kind kind;
        Layout layout;
        uint32_t above; /* a small picture of morale over each of the pictures, with the word under it: what each one gained in a temple; 0: none */
        char gained[8];
        bool poor;        /* there is no OK */
        bool lives;       /* row[0]: the name of a figure of battles that is shown there, of[0]: the town whose ground it stands on */
        uint8_t icons, rows;
        int16_t x, y, level; /* in the map's picture: over the place */
        int16_t of[16];   /* what each row stands for */
        const char * tune; /* of the window; nullptr */
        char title[56], text[5200], left[96], right[96]; /* the chest's two sides; the longest text of the campaigns has 5083 bytes */
        char row[16][48];
        Icon icon[8];
    };
    struct State /* of a Place in the game */
    {
        uint16_t many;
        uint16_t what[3]; /* artifacts; a creature; the Place at the other end */
        uint8_t kind;     /* a Material; of a shrine: a bit for each player who has been there, and many is its spell; of a school too: what[] and many are its skills */
        uint8_t left;     /* days */
    };
    struct Deeds /* of a hero */
    {
        uint32_t experience;
        int16_t points, more; /* spell points; so many more than its level gives */
        int8_t attack, defence, speed;
        uint8_t level, spells; /* STRENGTH, SPEED, VIGOR and what else potions give till the next battle; SIGHT till the next day */
        uint8_t worn;          /* so many artifacts */
        int16_t hurt;          /* wounds, till the next day */
        bool dead;             /* till it comes to a town */
        uint8_t known[26];     /* a bit for each spell; it can cast those of the levels its schools have */
        uint8_t dreams;        /* so many Dream Teachers it has seen */
        uint8_t leads;         /* of those who are as noble the one with more of it governs the town */
        int16_t body;          /* so much more health than its level gives */
        uint16_t calls;        /* what its Summoning has gathered: so much experience creatures may be worth */
    };
    struct March /* what an army has from what it visited */
    {
        uint32_t blessed; /* by which kinds of places, till the next battle */
        int8_t luck, morale;
        uint8_t left[9]; /* days: the boosters, then the lodges */
        uint8_t sailor;  /* of an empty ship: who left it, + 1 */
        uint8_t mired;   /* a bit for each stack that goes half as far on its next turn */
        uint8_t finds;   /* today every ground is like a road */
        uint8_t form; /* Form */
        uint8_t patrol;  /* as in Band */
        int16_t homeRow, homeColumn; /* 0, 0: where it stands */
        uint8_t heading; /* of one that wanders: a direction + 1, 0: none */
        uint8_t none[3];
    };
    enum Form : uint8_t { LOOSE, TIGHT, SQUARE, FORMS };
    enum : uint8_t { SIGHT = 8 /* of Deeds::spells: Visions */, LUCKY_ = 16, MERRY_ = 32, ICY_ = 64, ANGEL_ = 128 /* till it is needed */ };
    extern const uint16_t FASTER[4]; /* what the boosters give a day */
    extern const uint8_t EASIER[5];  /* the ground of each lodge */
    /* what an artifact does for who wears it (relics.cpp): B_ALL_ for the creatures that march with the hero */
    enum : uint8_t
    {
        B_NOTHING, B_STRIKE, B_SHOT, B_GUARD, B_GUARD_NEAR, B_ALL_GUARD, B_ALL_HARM, B_SPEED, B_ALL_SPEED, B_MOVE, B_ALL_MOVE, B_MORALE, B_LUCK, B_HEALTH, B_WARD, B_ALL_WARD, B_ROBE,
        B_CAN /* a Can */, B_ALL_CAN, B_HAS /* an Ill */, B_FOES_HAVE, B_BLOW_PUTS, B_SHOT_PUTS, B_SAFE /* Safe */, B_FIRE, B_FIRE_MORE /* for each level */, B_BOLT, B_BOLT_MORE, B_SLIPS, B_PIERCES, B_READS_MINDS,
        B_BARES, B_CHAINS, B_FEARS_NO_DEATH, B_WELL, B_SPRING, B_DEARER, B_CUT, B_ALL_CUT, B_POWER, B_BOOK, B_TOME, B_WAND, B_BOTTLE, B_TRAINS, B_WALKS, B_SAILS, B_GROUND, B_HAT, B_SEES, B_THRIFT, B_SONG /* a spell, as a scroll gives it */, B_KNOWS /* a spell, as a book has it */,
        B_GROWS /* 4: a level of creatures each */, B_PAYS = B_GROWS + 4 /* 7: a material each */
    };
    enum Safe : uint8_t { SAFE_MIND = 1, SAFE_FEAR = 2, SAFE_BLIND = 4, SAFE_FORGET = 8, SAFE_ENDS = 16, SAFE_STUN = 32 };
    struct Boon
    {
        uint8_t what;
        int16_t n = 0;
        const char * word = nullptr;
    };
    struct Relic /* an artifact */
    {
        uint32_t word, picture; /* hashes; 0: it has none, so chance does not choose it */
        uint8_t boon, fits, none[2];          /* relics.cpp */
        uint8_t level, used, set, number; /* that of the files, 255: none; 0 an item, a treasure, minor, major; 8: a potion; Say::Set */
    };
    struct Pair
    {
        uint16_t a, b;
    };
    /* ---- towns (towns.cpp): the numbers are those of the bits in the maps ---- */
    enum Building : uint8_t
    {
        VILLAGE_HALL, TOWN_HALL, CITY_HALL, FORT, CITADEL, CASTLE, SHIPYARD, CARAVAN, PRISON, TAVERN, SMITHY, GRAIL, DWELLING /* 8 of them, two for each level */, GUILD = 20 /* 5 */, LIBRARY = 25 /* 2 */,
        SEMINARY = 27, STABLES, ABBEY, UNIVERSITY, TREASURY, TRANSFORMER, AMPLIFIER, ACADEMY, GROUNDS_OF_TRAINING, VORTEX, PORTAL, RAINBOW, GROVE, PENS, DAMPENER, ARENA_OF_HONOR,
        BUILDINGS
    };
    constexpr int DWELLINGS = 8, SUMMONED = 8; /* the ninth place of who may be hired: the portal's */
    enum May : uint8_t { MAY, BUILT, NEVER, NEEDS, TODAY, POOR, FOREIGN };
    struct Town
    {
        uint32_t thing;
        uint64_t built, legal;
        uint32_t pool[DWELLINGS + 1]; /* 700 for each who waits; of the portal 700 for each point of experience */
        Stack stack[STACKS];
        uint16_t summons; /* whom the portal calls */
        uint8_t spells[26]; /* that its guilds can teach, when they are built */
        uint8_t type, today, tavern, vortex; /* something was built today; days till the next hero, till the vortex is there again */
        uint8_t course[4]; /* the skills its seminary or university teaches */
        uint8_t spent; /* how much of their day, in hundredths, those have behind them who came in today */
        char name[28];
    };
    struct Caravan /* they are on their way, or wait before a full town */
    {
        Stack stack[STACKS];
        int32_t day;   /* they are there */
        uint32_t from; /* of Map::thing */
        uint8_t town, owner, none[2];
    };
    struct Captive /* a hero in the prison of a town */
    {
        uint16_t hero;
        uint8_t town, owner;
    };
    struct Convoys
    {
        Captive * cell;
        uint32_t cells;
        Caravan * list;
        uint32_t many;
        Stack load[STACKS]; /* row 2 of a town: those who are to go */
        int town;           /* who is hired in a dwelling goes there, -1 */
        char news[PLAYERS][1200]; /* what each person is told in the morning */
    };
    struct Offer /* a hero in the tavern */
    {
        uint32_t row; /* of table.heroes */
        uint32_t face;
        uint8_t trade, man;
        int32_t cost; /* -1: such ones do not come here */
        char name[24];
        char life[500];
    };

    uint32_t needs( int level ); /* the experience a hero has when it comes to a level */
    void replaced( char * s, uint32_t room, const char * what, const char * by ); /* every such %word of a text */
    struct Tiding /* what the person is told of a hero's skill */
    {
        enum Kind : uint8_t { STUDIES, RETURNS, RISES, CHARMED, BRIBED, CLASSED, SPOILS /* what: the artifacts of the beaten */ };
        uint8_t kind : 4, whose : 4; /* spells that came with it; the fallen, who live again; the dead of the enemy; who left the person's army; it has another class */
        uint8_t skill;
        uint16_t hero;
        Stack what[STACKS];
    };

    /* ---- where skills are taught (teach.cpp) ---- */
    struct Class
    {
        enum Form : uint8_t { UNIVERSITY, SCHOOL, GUILD, HUT, ALTAR } form; /* a hero and one of four skills; one of two for some heroes; what they know better; one for nothing; and gone then */
        int16_t place, town;       /* of Map::place, or -1 and of World::town() */
        uint8_t skills, skill[4];
        uint8_t pupils, inside;    /* so many, and of them in the town */
        uint16_t pupil[2 * STACKS]; /* heroes who live */
        int32_t price;             /* for each hero and skill */
    };
    struct Lesson_ /* one skill for one hero */
    {
        enum Fit : uint8_t { YES, KNOWS, LEARNT /* here */, FULL /* it knows five families */, UNREADY } fit;
        uint8_t skill, to; /* what it is taught, perhaps something that is needed first */
        uint8_t needs, well; /* UNREADY: that first */
        bool other;          /* not what the course is called */
    };
    struct Diploma /* what a hero was taught at a university */
    {
        uint16_t place, hero; /* OF_TOWN | a town */
        uint8_t course, skill, to, none;
        static constexpr uint16_t OF_TOWN = 0x8000;
    };
    struct Sway /* who would leave the army that was met and join: by Charm, and by Diplomacy for gold (joins.cpp) */
    {
        Stack who[2][STACKS];
        int16_t hero[2]; /* whose skill it is, -1 */
        int32_t cost;
        bool any( const int how ) const
        {
            return who[how][0].what != NONE;
        }
    };

    struct Cue /* whom a script is about */
    {
        uint16_t own, other, hero; /* stacks; its army or garrison, the other one; NONE */
        uint8_t player, foe;       /* their owners */
        bool inside;               /* own is a garrison */
        uint32_t thing;            /* of Map::thing */
    };
    struct Beat; /* events.cpp */
    namespace kept /* words of the game that are always there: _word[], after the materials */
    {
        enum Kept { AND = MATERIALS, EXPERIENCE, LUCK, MORALE, MOVEMENT, QUICK, DAMAGE, POINTS, HEALTH, DEFENCE, DAY, KEPTS };
    }

    class Table;
    struct Spell; /* magic.h */
    class Battle;
    /* what is seen of a spell on the map: it works, it is resisted */
    inline constexpr const char * AURA[2] = { "animation.spell.adventure.mire", "animation.spell.adventure.magic resistance" };
    class World
    {
    public:
        /* magic.cpp */
        int spells() const
        {
            return _spells;
        }
        const Spell & spell( int i ) const;
        bool knows( int hero, int spell ) const; /* and can cast it */
        int powerOf( int hero, int spell ) const;
        int mostPoints( int hero ) const;
        void rests( int hero ); /* it has them all again */
        int schoolLevel( int hero, int school ) const; /* 0..5 */
        bool learnSpell( int hero, int spell );
        /* skills.cpp */
        int choices( int hero, uint8_t ( &to )[3] );      /* the skills it is offered at its next level; how many */
        void levelUp( int hero, int skill, bool tells );  /* it has it now, and learned that; -1: nothing */
        int ripe() const; /* a hero of the person's who may choose one: Choice; -1 */
        void raise( int hero, uint32_t experience, bool asked ); /* asked: the person chooses what it learns, when ripe() says so */
        int earned( int hero ) const;                     /* the level its experience is enough for */
        void ripens( int hero );                          /* it chooses by itself, till it has that */
        void learnSkill( int hero, int skill, bool tells );
        bool tidings( Say & s );                          /* what is told of it, one after another, till it says false */
        void nameOfSkill( int skill, char * to, uint32_t room ) const;
        void titleOfSkill( int skill, int well, char * to, uint32_t room ) const; /* Advanced Life Magic */
        int basicOf( int hero ) const;                    /* the basic class it began with */
        int bestOf( const Stack ( &s )[STACKS], int skill, int * who = nullptr ) const; /* how well the best one there knows it, who lives */
        int governor( int town ) const; /* a hero, -1 */
        int playerOf( int hero ) const; /* NOBODY */
        /* teach.cpp: what is taught at the place that is visited, or in a town */
        bool lessons( int town, Class & c ) const;
        Lesson_ lesson( const Class & c, int hero, int i ) const;
        int teach( const Class & c, int hero, int i ); /* it is paid and learnt: the skill, -1: it was not possible */
        void told( const Class & c, const char * key, char * to, uint32_t room, int skill = -1 ) const; /* the place's words; skill: the one they name where the place has several, -1: its first, UNNAMED: "%skill_name" stays */
        enum { UNNAMED = -2 };
        /* charms.cpp: the spells on the map. They are cast by a hero of the chosen army */
        enum Cast : uint8_t { REFUSED /* say has the reason */, WORKED, WHOM /* a hero of needy() is to be chosen */, WHERE /* an army: mires() */, GATED /* the army is at a town now: gate */ };
        bool castable( int hero, int spell, int how = 0 /* World::with */ ) const;
        Cast cast( int hero, int spell, int whom = -1 );
        int needy( uint16_t ( &who )[STACKS] ) const; /* heroes with wounds */
        bool mires( int hero, int army ) const;       /* whether that one can be the target */
        bool mire( int hero, int army );              /* false: they all resisted; say has a word for it */
        int healthOf( int hero ) const;
        uint16_t barsOf( int hero ) const; /* heroBars() */
        void moves( int army, const Spot & to, uint8_t boat );
        /* shade.cpp */
        int hides( const Stack ( &s )[STACKS] ) const; /* 0..5 */
        int spies( const Stack ( &s )[STACKS] ) const; /* whom they find */
        int farthest( const Army & a ) const; /* cells it sees */
        bool unseen( int army, int player ) const;
        void menace( uint32_t * steps ) const; /* shade.cpp: a bit for each step of the way where an enemy who is seen may come to in his turn */
        /* an army; or HELD | a Thing that somebody may be inside of: a town, a pass, a mine that is held */
        static constexpr int HELD = 0x100000;
        struct Force
        {
            const Stack ( *stack )[STACKS];
            const Thing * on; /* nullptr: an army */
            Spot at;
            uint8_t owner, walls;
            bool sea;
        };
        bool force( int of, Force & f ) const;
        int heldAt( const Thing & t ) const; /* HELD | it, -1 */
        int insight( int of ) const; /* how much the person knows of it, 0..5, as of a skill */
        int outlook( int of );        /* the chosen army against it: 0 it is lost for sure, 2 they are alike, 4 it wins easily; -1 */
        int gate = -1;
        bool shines( uint32_t ms ); /* once more while a spell is seen on the map */
        /* joins.cpp: before the battle with an army */
        bool sways( Sway & s ) const;   /* false: nobody would */
        bool sway( const Sway & s, int how ); /* 0 Charm, 1 Diplomacy: they are with the chosen army now, and there may be nobody left to fight */
        struct Told /* what the texts say of a spell */
        {
            const char * name;
            uint32_t icon;
            int school, level;
        };
        Told told( int spell ) const;
        int oneOf( int school, int level ); /* any that is taught; -1 */
        int caster( int army ) const; /* its first hero with a spell, -1 */
        bool reads( int hero ) const; /* it lives and has one */
        bool teaches( int town, int spell ) const; /* its guilds, now */
        /* towns.cpp */
        int towns() const
        {
            return _towns;
        }
        const Town & town( const int i ) const
        {
            return _town[i];
        }
        const Thing & where( const Town & t ) const
        {
            return _map->thing[t.thing];
        }
        int townOf( const Thing & t ) const; /* -1 */
        static const char * wordOf( int type, int building ); /* as its picture is called; nullptr: such towns have none */
        uint32_t progress( const Town & t ) const;            /* what is built, in hundredths, a byte each: of the common buildings, of the magic, of the creatures */
        const uint16_t * costOf( const int type, const int building ) const
        {
            return _cost[type * BUILDINGS + building];
        }
        May may( int town, int building ) const;
        void needs( int town, int building, char * to, uint32_t room ) const; /* in the game's words */
        void titleOf( int type, int building, char * to, uint32_t room, char * help = nullptr, uint32_t helpRoom = 0 ) const;
        bool build( int town, int building );
        /* who is hired: 0..7 of the dwellings, SUMMONED. SITE | a Place instead of a town: a dwelling or a tavern on the map, for the chosen army */
        static constexpr int SITE = 0x10000;
        int livesIn( int town, int dwelling ) const; /* a creature, -1 */
        int waiting( int town, int dwelling ) const;
        void prices( int town, int creature, uint16_t ( &to )[MATERIALS] ) const; /* of one, for who hires there */
        int growth( int town, int dwelling, int fine = 100 ) const; /* in a week; fine 1: a hundred times as many, exactly */
        int payable( int town, int dwelling ) const; /* of those who wait; 0 also when there is no room */
        bool roomFor( int town, int creature ) const;
        bool hire( int town, int dwelling, int n );
        bool hireAll( int town );
        void summon( int town, int creature );
        const uint16_t * summoned( int & n ) const /* who may be called */
        {
            n = _calls;
            return _call;
        }
        /* the army at the gate, -1; who is inside and who is there change places. Rows: 0 the garrison, 1 the army */
        int gateOf( int town ) const;
        bool guests( const int town ) const /* it is an ally's, and the player's army may stand before its gate: that army is row 1 then, and nothing else can be touched */
        {
            const uint8_t owner = where( _town[town] ).owner;
            return me < PLAYERS && owner < PLAYERS && owner != me && friends( owner, me );
        }
        Stack stackOf( int town, int row, int slot ) const;
        /* shops.cpp: a town's smith, or at SITE | a Place one of the map or a conservatory */
        static constexpr int WARES = 9, POTIONS = 5;
        void wares( int place, uint16_t ( &to )[WARES] ) const; /* artifacts; NONE */
        int32_t costOf( int relic ) const;
        Stack customer( int where, int row, int slot ) const;
        int transforms( int town, int row, int slot, bool does ); /* the undead transformer: -1 they cannot become undead, 0 too few of them, else how many come of it; does: and so they do */
        bool buys( int where, int row, int slot, int relic, int32_t cost );
        const Thing & thingAt( int place ) const
        {
            return _map->thing[_map->place[place].thing];
        }
        void houses( int town );      /* the grail that is brought there */
        int brings( int town ) const; /* it, a Gift; -1 */
        /* caravans.cpp. Row 2 of a town: the caravan that is made ready there */
        enum Road : uint8_t { OPEN, HELD_UP /* by an enemy */, NO_ROAD };
        int stations( int town, bool from, uint32_t * to, int most ) const; /* of Map::thing: where they may come from, or go to */
        Road road( uint32_t from, int town, int & days );
        bool loaded() const;
        void hires( int town ); /* who is hired in a dwelling now goes to row 2: they are for that town. -1: no more */
        bool moveRow( int town, int from, int to );
        bool unload( int town ); /* they do not go */
        bool send( uint32_t from, int town, int days );
        int caravans() const;
        const Caravan & caravan( int i ) const;
        bool arrived( const Caravan & c ) const;
        bool admits( int caravan, int row );
        bool yard(); /* the room for all that */
        bool gated( int town ) const; /* an army is at its gate, or could be */
        int nobles( int town, uint16_t ( &to )[2 * STACKS] ) const; /* who may govern it, the best first */
        bool appoints( int town, int hero ); /* false: another one is better */
        bool mayMove( int town, int row, int slot, int row2, int slot2, int n ) const;
        Stack lags( int row, int slot, int row2, int slot2 ) const; /* between two armies: who has walked too far today to go over; NONE */
        bool move( int town, int row, int slot, int row2, int slot2, int n = 0 ); /* 0: all of them */
        bool moveAll( int town, int to );
        /* the same for two armies of the map, row 0 and 1, with PAIR for the town: one alone gets a second one beside it, that is there when somebody goes to it */
        static constexpr int PAIR = 0x20000;
        /* and with SITE | a Place for the town, a mine or a pass that is held by the player or an ally: row 0 are its guards, row 1 the army at it. -1: none, one may come out of an own one.
           false: it is no such place. What the window says is in say then, inn is the SITE | Place till it is shown */
        bool lodges( const Thing & t, int army );
        int inn = -1;
        int lodger() const /* the army there, -1 */
        {
            return _lodger;
        }
        bool lodging( int site ) const; /* there is an army, or room for one */
        const Thing * passAt( const Spot & s ) const; /* the pass whose open gate that is, nullptr */
        bool couple( int army, int other = -1 );
        int uncouple(); /* who is empty is gone; the army that is chosen then, -1 */
        int paired( const int row ) const /* -1 */
        {
            return _pair[row];
        }
        void dismiss( int slot ); /* of row 0 */
        void forms( int army, int how );
        void arrive( int town ); /* what the town does for the heroes who are there, once it is looked at */
        /* the tavern */
        static constexpr int TRADES_ = 11;
        void offers( int town, int man, Offer ( &to )[TRADES_] ) const; /* of each class one; without a name: there is none */
        bool hireHero( int town, const Offer & o );
        bool shipAt( int town, Spot & to ) const;
        bool buyShip( int town );
        static constexpr int32_t SHIP_GOLD = 1000, SHIP_WOOD = 10;
        bool phrase( const char * key, char * to, uint32_t room ) const; /* of the game's words; false: empty */
        const char * spoken( const char * word, bool man, char * to, uint32_t room ) const; /* "%he", "%His".. in the game's language */
        void speaks( char * text, uint32_t room, bool man ) const; /* all of these in a text */
        /* what the small windows tell (hint.cpp); held: the right button is, and more is told */
        bool advice( const char * window, const char * item, bool held, char * to, uint32_t room ) const;
        void tellStack( const Stack & s, char * to, uint32_t room ) const;
        void tellCreature( int what, bool held, char * to, uint32_t room ) const; /* its name, or what is told of it */
        void tellRelic( int relic, bool held, char * to, uint32_t room ) const; /* an artifact's name; held: and what it does */
        void tellGift( uint32_t gift, bool held, char * to, uint32_t room ) const; /* what a creature can do, by the hash of its picture */
        void tellMastery( int skill, int well, bool held, char * to, uint32_t room ) const;
        void tellLeader( const Army & a, char * to, uint32_t room ) const;
        uint32_t tellSpot( const Spot & s, char * to, uint32_t room ) const;
        void tellGround( const Spot & s, bool held, char * to, uint32_t room ) const;
        void tellThing( const Thing & t, bool held, char * to, uint32_t room );

        /* events.cpp: what the map's own events, quests and scripts do */
        bool busy() const;   /* there is something to be done: stir(), as soon as nothing else is shown */
        bool stir();         /* on with it; true: say has something for the person, or there is a battle. Then busy() again */
        bool acting() const; /* it is in the middle of it */
        bool heralds();      /* before a battle: what happens then; true: stir() first, and ask again */
        bool resumes( uint32_t ms ); /* the army that something happened to on its way goes on */
        void comes( const Thing & t ); /* the chosen army is in a town of its own */
        bool questDone( uint32_t place ) const; /* by the player whose turn it is */
        const Quest * questOf( uint32_t thing ) const;
        void rouse( uint32_t event ); /* for tests: that one happens now */

        /* sites.cpp */
        bool knocks( const Thing & t ); /* an army of the person's is hidden there: whether it comes out is asked */
        /* the market: so much of the one is given for so much of the other; dear: 3, at a trading post 2 */
        static void rate( int from, int to, int dear, int & gives, int & gets );
        bool shares( int player ) const; /* an ally who may be given something */
        bool share( int player, int material, int32_t n );
        bool trade( int from, int to, int dear, int times );

        /* the oracles */
        int needed( int colour ) const; /* 0: the map has none of it */
        int seen( int colour ) const;   /* by the person */
        const Spot * buried( int colour ) const; /* where, when the person has seen enough; nullptr */
        void dig(); /* the chosen army; the answer is in say */
        int puzzle = -1; /* a colour: another oracle was seen */

        int32_t funds[PLAYERS][MATERIALS] = {};
        Say * say = nullptr;
        void visit(); /* what was ENTERED: the answer is in say */
        void answer( int choice ); /* 0: no, or the gold; 1: yes, or the experience; the row + 1. Then there may be more to say */
        bool jumped = false; /* the army is somewhere else now */
        void nameOf( const Thing & t, char * to, uint32_t room );
        const char * nameOf( const Material m ) const
        {
            return _word[m];
        }
        const Deeds & deeds( const int hero ) const
        {
            return _deeds[hero];
        }
        const State * stateOf( const Thing & t ) const;
        /* relics.cpp */
        template <class F> void worn( const int hero, const F & f ) const /* and what its class gives */
        {
            for ( const Boon * b = gifted( hero ); b && b->what; ++b )
                f( *b );
            for ( uint32_t i = 0; _deeds[hero].worn && i < _gifts; ++i )
                if ( _gift[i].of == ( OF_HERO | hero ) && _gift[i].at != SACK )
                    for ( const Boon * b = boons( _gift[i].relic ); b && b->what; ++b )
                        f( *b );
            for ( int set = 0; _deeds[hero].worn > 1 && set < 5; ++set )
                for ( const Boon * b = whole( hero, set ); b && b->what; ++b )
                    f( *b );
        }
        const Boon * gifted( int hero ) const; /* nullptr */
        const Boon * whole( int hero, int set ) const; /* what those have who wear all that belongs together; nullptr */
        const Boon * boons( int relic ) const; /* till one does nothing; nullptr */
        int boon( int hero, int what ) const;
        int boonOf( const Stack ( &s )[STACKS], int what ) const; /* the best hero's */
        int trained( int hero, const char * skill ) const;
        uint32_t boots( const Stack ( &s )[STACKS] ) const;
        int asks( int hero, int spell ) const; /* so many points */
        int mightOf( int hero, int spell ) const; /* by 100 more */
        bool scrolled( int hero, int spell ) const;
        bool booked( int hero, int spell ) const;
        int bottles( int hero, int spell ) const;
        int holds( int hero, int spell, bool wand ) const; /* the artifact with it that the hero drinks or uses: a gift(), -1 */
        void spelled( char * text, uint32_t room, int spell, int32_t power, const char * name = nullptr, bool man = true ) const; /* what the game's words about a spell leave open */
        uint8_t with = 0; /* what the book said of the next spell: 1 the hero's own points, 2 a potion; 0: as it comes */
        void drink( int hero, int spell );
        bool places( int relic, uint8_t & first, uint8_t & last ) const;
        bool twoHanded( int relic ) const;
        Gift * wornAt( int hero, int at );
        bool puts( uint32_t gift, uint16_t of, uint8_t at );
        void hand( int relic, uint16_t to );
        bool carries( uint16_t whose, const Stack * s, const Gift & g ) const;
        void spoils( uint16_t whose, const Stack * s, int heir );
        void allots( const Say & s, int answer ); /* Say::BOOTY: the heroes the person chose have the artifacts */
        void nameOf( int relic, bool article, char * to, uint32_t room ) const;
        int relicNumbered( uint32_t number, uint32_t spell ) const; /* of the files; -1 */
        bool common( const int relic ) const /* it can be found */
        {
            return relic >= 0 && relic < _relics && _relic[relic].picture;
        }
        void looks( int relic, Say::Set & set, uint32_t & layer ) const; /* its picture */
        bool bottled( const int relic ) const /* a potion */
        {
            return relic >= 0 && relic < _relics && _relic[relic].level == 8;
        }
        void describe( int relic, Say & s );          /* its name and what it does */
        void tellSkill( int hero, int skill, Say & s ) const;
        const Gift & gift( const uint32_t i ) const
        {
            return _gift[i];
        }
        bool learned( const int hero, const int spell ) const
        {
            return _deeds[hero].known[spell >> 3] >> ( spell & 7 ) & 1;
        }
        const March & march( const int army ) const
        {
            return _march[army];
        }
        uint32_t relics() const
        {
            return _gifts;
        }

        bool pass( struct Ark & a ); /* the whole game out or in: save.h */
        /* the armies, and monsters chosen where the map leaves it open; then the pictures' heads, then dress() */
        void speaks( const Store & s ) /* phrase() without a map */
        {
            _store = &s;
        }
        bool open( Map & m, const Store & s, uint32_t seed, const Setup & how = Setup() );
        /* campaign.cpp: before open(); it stays the caller's. nullptr: no campaign */
        void travels( struct Journey * j )
        {
            _journey = j;
        }
        const struct Journey * journey() const
        {
            return _journey;
        }
        bool departs(); /* the map is won: who and what goes on is in the journey now */
        bool dress( Pack & p, View & v );
        void lean();    /* the armies' pictures are not kept: while the map is not shown and something else needs the room */
        void lean( uint32_t wants ); /* only when there is not so much memory */
        void dressed(); /* they are there again */
        void close();
        ~World()
        {
            close();
        }

        int me = 0, day = 1, chosen = -1; /* whose turn it is; the army */
        Setup setup;
        bool friends( const int a, const int b ) const /* one and the same, or on one side */
        {
            return a == b || ( a >= 0 && b >= 0 && a < PLAYERS && b < PLAYERS && _map->team[a] == _map->team[b] );
        }
        int armies() const
        {
            return _armies;
        }
        const Army & army( const int i ) const
        {
            return _army[i];
        }
        int mostOf( const Army & a, bool sea, bool tomorrow = false ) const; /* movement in a day */
        void nameOf( const Army & a, char * to, uint32_t room ) const;
        void choose( int army ); /* -1: none */
        int nextArmy( int after ) const; /* of mine, one that can still go first; -1 */
        /* the way there is shown; false: there is none. Then go(): as far as today allows */
        bool plan( const Spot & to );
        bool planned( const Spot & to ) const; /* by the last plan(): there, or to another entry of what stands there */
        bool go( uint32_t ms );
        bool walking() const
        {
            return _walks;
        }
        enum Event : uint8_t { NOTHING, ARRIVED, TIRED, MET, ENTERED };
        Event walk( uint32_t ms ); /* once more while it walks */
        int met = -1; /* the army it came to */
        Spot entered = {}; /* where the object is */
        void endDay(); /* the next day begins, the others have had their turns */

        struct Outcome /* of the chosen army, then of the other */
        {
            int8_t won, fled;        /* the side, -1 */
            int32_t paid;            /* gold, by who fled: it surrendered, and keeps its creatures */
            int32_t left[2][STACKS]; /* -1: it was not there */
            int16_t hurt[2][STACKS]; /* the wounds of heroes */
            int16_t points[2][STACKS]; /* their spell points; -1: none */
            uint8_t angel[2];          /* a bit for each whose angel was not needed */
            struct
            {
                uint16_t hero;
                uint8_t spell;
            } drunk[24]; /* hero NONE: no more */
        };

        /* ---- the computer's players (rivals.cpp) ---- */
        int eye = 0; /* the person, who looks at the screen; NOBODY: the computer plays for all */
        enum Turn : uint8_t { THINKS, WALKS, FIGHTS, DONE }; /* WALKS: it is seen; FIGHTS: hosts() with the person, then fought() */
        void yield( bool first = false ); /* the person's turn is over: rival() again and again until it is DONE, then it is the next day; first: before the first day, for those who come before the person */
        Turn rival( uint32_t ms );
        bool turning() const
        {
            return _phase != MINE || replaying();
        }
        /* past.cpp: what the others did since the person's last turn, as the picture shows it */
        bool replays() const; /* there was something to see */
        bool replay();
        bool replay( uint32_t ms ); /* again and again; false: it is over, and all is as before */
        void replayEnd();
        bool replaying() const;
        int replayed() const; /* the army that walks just now, -1 */
        int poseLevel() const; /* where that is */
        enum Ending : uint8_t { GOES_ON, WON, LOST } ending = GOES_ON;
        bool news( char * to, uint32_t room ); /* what the person is told in the morning; false: nothing */
        bool news( Say & s );                  /* the same as a window, also how the game ended */
        bool plays( int player ) const;        /* it is still in the game */
        bool human( const int player ) const /* a person plays it */
        {
            return eye < PLAYERS && player >= 0 && player < PLAYERS && ( player == eye || setup.persons >> player & 1 );
        }
        bool sided( int player ) const; /* a person's, or on the side of one */
        bool fell() const               /* the person who looks is out, but not the others: yield() */
        {
            return ending == GOES_ON && _phase == MINE && eye < PLAYERS && _outs >> eye & 1;
        }
        static const char * colour( int player ); /* for the log */
        const char * colour( int player, char * to, uint32_t room ) const; /* in the game's language */
        const char * person( int player, char * to, uint32_t room ) const; /* the name that was typed for it, else its colour */
        const char * side( int alignment, char * to, uint32_t room ) const;
        void beaten( const int player ) /* as a script does it; for tests */
        {
            falls( player );
            ends();
        }
        bool reckon( Outcome & o );            /* a battle without a field */
        int32_t strength( const Stack ( &s )[STACKS] ) const;
        struct
        {
            uint32_t battles, towns, visits, buildings, heroes, ships, quests, events, circles, prowls, hunts, seizes, carts, jailed, freed;
        } tale = {}; /* what they did, for tests */
        /* wars.cpp: a battle is to be fought, against whom */
        enum Against : uint8_t { PEACE, AN_ARMY, A_PLACE, A_CASTLE, A_SCRIPT, A_GAME /* the coliseum's: one hero alone */ };
        struct Host
        {
            Stack stack[STACKS];
            int8_t luck, morale;
            uint8_t player; /* NOBODY */
            uint8_t form; /* Form */
            uint8_t walls, kind; /* what it stands behind: 0 nothing.. 3 a castle; the town's kind, TOWNS: a garrison */
        };
        Against against() const /* after visit(), answer() and challenge() */
        {
            return _against;
        }
        void spare(); /* there is no battle after all */
        bool challenge(); /* the army that was MET; false: it is no enemy */
        bool shies(); /* after that: it is wild and so weak that it would run; the person is asked once: answer() 1 it may, 2 the battle, 3 at once */
        bool hasty() const /* that battle is a quick one */
        {
            return _hasty;
        }
        bool hosts( Host ( &h )[2], Spot & at, bool & sea );
        bool fought( const Outcome & o ); /* then there may be something to say */
        /* what is under a point of the map's picture: where the chosen army goes by it, an object's entry or an army's cell */
        bool aim( int x, int y, int level, Spot & to ) const;
        enum Points : uint8_t { P_ARROW, P_MOVES, P_ACTS, P_FIGHTS, P_MEETS, P_SAILS, P_SAILS_IN, P_LANDS }; /* as Pointers::Which */
        Points points( int x, int y, int level, int & days ); /* what a click there would do; days: after today, 3: or more */
        const Thing * thingAt( const Spot & s ) const; /* the object that is entered there, nullptr */
        bool cellAt( int x, int y, int level, Spot & to ) const;
        int around( struct Around * to, int most ); /* what is heard around the chosen army (around.cpp) */
        struct Mark /* a sign in the view of the world */
        {
            int16_t x, y; /* in the map's picture */
            uint8_t level, icon, owner;
            bool flag;
        };
        int marks( Mark * to, int most ) const;
        const char * tuneOf( int place ) const;
        int called( char * to, size_t room, uint16_t what ) const; /* what the figure of a creature or a hero in battles is called, and its sounds */
        int armyOf( const Actor & a ) const
        {
            return a.about;
        }
        Box boxOf( int army ) const; /* where it is seen */
        const Fog & fog() const
        {
            return _fog;
        }
        void lift( bool is ); /* the fog */
        uint32_t changes = 1, owns = 1; /* how often something else was seen, taken or claimed */
        int leaderOf( const Army & a ) const
        {
            return leader( a );
        }
        const Hero & hero( const int i ) const
        {
            return _map->hero[i];
        }
        int schoolOf( const int hero ) const
        {
            return alignmentOf( hero );
        }
        bool casts( int hero ) const; /* it is of a class of magic */
        enum Exit : uint8_t { EXITS, NO_TOWN, TOO_CLOSE, SHUT_IN };
        /* wealth.cpp: what the player whose turn it is has */
        enum Source : uint8_t { OF_TOWNS, OF_MINES, OF_HEROES, OF_GARRISONS, SOURCES };
        void income( int32_t ( &to )[SOURCES][MATERIALS], int who = -1 /* -1: me */ ) const; /* of the next morning, but for mills */
        /* score.cpp */
        struct Fame /* what is counted for the end */
        {
            uint16_t battles, points, quests; /* won; what those were worth; done */
        } fame[PLAYERS] = {};
        bool cheated = false; /* the fog was lifted: then the game is worth nothing */
        void acclaims( int player, int32_t mine, int32_t theirs ); /* a battle was won; how strong both were */
        struct Standing /* of all players, and the most there may be */
        {
            struct Of
            {
                bool plays;
                int32_t towns, army, income; /* in gold */
            } of[PLAYERS];
            int32_t towns, army, income;
        };
        void standing( Standing & s ) const;
        struct Score
        {
            enum Part : uint8_t { DIFFICULTY, MAP, TIME, BATTLES, ARMY, WEALTH, QUESTS, ARTIFACTS, EXPLORED, HERO_, TOWNS_, PARTS };
            int32_t many[PARTS], points[PARTS]; /* of the first two: 0..4, and by 100 */
            int32_t all, days;
            int hero, town = -1; /* the best one; the kind of the person's first town; -1 */
        };
        void score( Score & s ) const; /* of the person's side */
        bool goal( bool loses, char * to, uint32_t room ) const; /* what the map's scripts say the person has to do, or must not let happen */
        int payOf( const Town & t ) const;                       /* gold in a day */
        struct Enlisted
        {
            uint16_t hero, army; /* NONE: in no army on the map */
            int16_t town;        /* -1 */
            Spot at;             /* column -1: on its way */
            const Stack ( *with )[STACKS];
        };
        int roll( Enlisted * to, int most ) const; /* the heroes */
        struct Errand
        {
            uint32_t thing;
            const Quest * quest; /* nullptr: the tent of a key */
        };
        int errands( Errand * to, int most ) const; /* what was asked and is not done yet */
        void tellErrand( const Errand & e, char * to, uint32_t room );
        bool lifeOf( int hero, char * to, uint32_t room ) const; /* the story of who has that face */
        /* captives.cpp */
        int captives( int town, uint16_t * to, int most ) const; /* their numbers */
        const Captive & captive( const int i ) const
        {
            return _convoys->cell[i];
        }
        void releases( int town );
        void jails( const Stack ( &s )[STACKS], int owner, int winner, int here /* a town, -1: the nearest */, const Spot & at );
        bool unheard( Say & s ); /* the news */
        const char * nameless( int hero ) const; /* its name, or "a hero" */
        int refuge( int player, Exit * why = nullptr ) const; /* a town of its side to flee to, the nearest to the chosen army, -1 */
        int32_t ransom( const Stack ( &s )[STACKS] ) const;   /* what it costs all of them to surrender */
        int persuades( const Stack ( &s )[STACKS], int & skill ) const; /* the hero who is the best at it, -1 */
        const Head * flag( const int player ) const
        {
            return _flag[player];
        }
        const Ways & ways() const
        {
            return _ways;
        }
        const Creature & creature( const int i ) const
        {
            return _creature[i];
        }
        int creatures() const
        {
            return _creatures;
        }
        uint32_t missing = 0;

    private:
        struct Play;
        Play * _stage = nullptr;
        bool stage( const uint16_t * who );
        void unstage();
        bool passStage( struct Ark & a );
        Stack * stacksOf( uint16_t whose );
        uint16_t armyFor( const Cue & c, int target );
        int heroFor( const Cue & c, int target );
        int playerFor( const Cue & c, int target ) const;
        int heroCalled( uint32_t name ) const;
        int townCalled( uint32_t name ) const;
        int cellOf( int hero ) const;
        bool holder( const h4::Event & e, Cue & c );
        int32_t numberOf( uint32_t & at, const Cue & c );
        bool conditionOf( uint32_t & at, const Cue & c );
        bool holdsRelic( uint16_t whose, int relic ) const;
        bool shows( uint32_t text, Say::Kind kind );
        int arises( const Stack & s, int owner, const Spot & beside );
        void changed( uint16_t whose );
        void owned( const Thing & t );
        void detonates( uint32_t name );
        bool acts( Beat & f );
        bool allows( const h4::Event & e, int owner ) const;
        bool happens( uint32_t i, const Beat & f, Cue & c );
        bool replies( int choice );
        void dawns();
        void settlesDown();
        void calls( uint8_t kind, uint32_t of, uint16_t hero, const Cue & c );
        void settled( int won, bool script );
        void orphans( int army, bool forever );
        void unyard();
        void unlist( int caravan );
        bool joins( Stack ( &from )[STACKS], Stack ( &to )[STACKS] ) const;
        int camps( Stack ( &s )[STACKS], int town, int player ); /* the army, -1 */
        void arrives( int player );
        void raids( int town, int player );
        int cellIn( int hero ) const;
        void hears( const char * text, int player ); /* a person is told it, as soon as it looks */
        struct Aloud /* a person is told something in another one's turn, or in the morning, which is still the others': the words are needed */
        {
            bool & mute;
            const bool was;
            explicit Aloud( bool & m ) : mute( m ), was( m ) { mute = false; }
            ~Aloud() { mute = was; }
            Aloud( const Aloud & ) = delete;
            Aloud & operator=( const Aloud & ) = delete;
        };
        Convoys * _convoys = nullptr;
        int16_t _pair[2] = { -1, -1 }, _lodger = -1;
        void billets( int place, int army );
        void billeted( int site );
        void drawnUp( int army, int most ); /* it is another one now, and has so much of its day at most */
        Stack ( &foes() )[STACKS];
        bool farewell( char * to, uint32_t room ) const;
        bool marked( const Spot & at, uint32_t * which = nullptr ) const;
        void treads( bool goesOn );
        void placed( uint32_t name, uint32_t thing );
        bool meets( const Quest & q, int army );
        void gates( int army );
        void opens( Thing & t, State & s, bool open );
        void questVisit();
        bool quest( Beat & f );
        void frees( int place );
        void unchain( int place ); /* places.cpp: a guard and its chains are gone */

        bool tables( const Store & s );
        bool spells( const Store & s );
        bool weights( const Store & s );
        void taught( int hero );
        bool classOf( int place, int town, Class & c ) const;
        void draws( const Course * from, uint64_t only, uint64_t usual, int n, uint8_t ( &to )[4] );
        void campus( Town & t, const Course * from );
        void campus( Place & p, State & s );
        void enrols( bool hasHero );
        static int courseAt( const State & s, int i );
        int studies( const Class & c, bool now );
        bool been( int place, int hero, bool now );
        void remove( Army & a, const Stack ( &s )[STACKS] );
        int weightOf( int hero, int skill ) const;
        int likes( int hero, const uint8_t ( &from )[3], int n );
        void tide( const Tiding & t, int player );
        int eases( const Stack ( &s )[STACKS] ) const;
        void grounds( int army, bool calls = false ); /* what they cost it */
        /* shade.cpp */
        void shies( int army ); /* whom it slips by */
        bool minds( const Spot & s, bool keeps ) const;
        int ambush( const Spot & s, bool there ) const; /* an army, -1 */
        void slips();
        void slipped();
        struct Slip
        {
            uint16_t hero;
            uint32_t experience;
        } _slip[STACKS] = {};
        uint32_t _shies = 0;
        uint8_t _sly = 0;
        int ferry( const Spot & to ) const;            /* the nearest empty ship of the player, -1 */
        int sailor( int army ) const;                  /* its hero who can call one, -1 */
        void begins( int player );                     /* its turn */
        void pays( int hero, int spell );
        Cast refuses( const char * key, int spell );
        void shine( int which, int army );
        Actor _shine = {};
        int _shinePlace = 0;
        uint32_t _shineSince = 0;
        Head * _aura[2] = {};
        void pays( int hero, int32_t ( &to )[MATERIALS] ) const; /* what it brings the next morning */
        void wakes( int hero, int owner, Stack ( &with )[STACKS] );
        void afterwards( Stack ( &won )[STACKS], const Stack ( &own )[STACKS], const Stack ( &theirs )[STACKS], int player );
        void settles( int town, const Stack ( &s )[STACKS] );
        void guilds( Town & t, const uint8_t * must, const uint8_t * may );
        void study( int town, const Stack ( &s )[STACKS] );
        void monsters( const Thing & t, Army & a );
        void towns( const Store & s, const int * kind );
        void ready( Stack ( &s )[STACKS], int kind );
        bool found( const Store & s, const int * kind );
        bool possible( const Town & t, int building, uint64_t asked ) const;
        void add( Town & t, int building );
        void grow();
        int newArmy();
        int passage() const;
        void moor();
        void quarters( int army, int town ); /* the artifacts of an army that is no more, and back */
        bool into( Stack ( &s )[STACKS], uint16_t what, int n ) const;
        void once( int town, int which, const Stack ( &s )[STACKS] );
        Stack * rowOf( int town, int row, bool make );
        void settled( int town ); /* after a change of the army at the gate */
        bool enterTown( Thing & t );
        void christen( const Store & s );
        static uint32_t walled( const Thing & t, int walls );
        /* sites.cpp */
        struct Sites;
        Sites * _sites = nullptr;
        bool sited();
        void unsited();
        bool sets( uint32_t place );
        void nights( uint32_t place );
        void plunders();
        void wished( int what );
        int32_t hoards( uint32_t place ) const;
        bool calledOn();
        void recruits();
        bool settlesOn( int choice, int of );
        void played( bool won );
        Stack ( &gladiators() )[STACKS];
        int champion() const;
        void speaksOf( const uint16_t * who, int n );
        bool sheltered( const Thing & t ) const;
        bool emerges( uint32_t place );
        void looks( Thing & t, uint16_t model );
        bool passSites( struct Ark & a );
        int coloured( uint32_t place ) const;
        int looked( int player, int colour ) const;
        void buries( uint32_t place, int colour );
        bool shipBy( const Thing & t, Spot & to ) const;
        bool launches( const Spot & at, uint8_t kind );
        const Stack ( &hirersOf( int town ) const )[STACKS];
        void joined(); /* somebody is new in the chosen army */
        /* wars.cpp */
        void squat( Stack ( &s )[STACKS], int material );
        void listOf( const Stack ( &s )[STACKS], bool the, char * to, uint32_t room, bool counted = false ) const;
        void numbered( char * text, uint32_t room, const Stack ( &s )[STACKS], bool counted ) const; /* its %creatures */
        void foretold( char * text, uint32_t room, const Force & f ); /* how such a battle would end, behind it */
        void faces( const Stack ( &s )[STACKS], bool counted ); /* pictures of all of them */
        void face( int hero, const char * caption );
        int insight( const Force & a ) const;
        int outlook( const Force & f );
        void useful( const Place & p, char * to, uint32_t room ); /* what is told of it, for whom knows it, too */
        void warns( const char * key );
        Stack ( &defenders() )[STACKS];
        void vanish( int army, int heir ); /* who gets its artifacts, -1 */
        bool flees( int army, int town, bool keeps );
        int leaves( int town, int to ); /* the garrison becomes an army beside another town, -1 */
        void reshape( int army );
        const char * wordAnd() const;
        /* rivals.cpp */
        struct Rank;
        enum Phase : uint8_t { MINE, NEXT, TOWNS_, ARMIES, CARTS, GOES, FIGHT, WILD };
        struct Mind /* of an army, for today */
        {
            uint16_t place, town; /* where it was last */
            uint8_t plans;
            bool sleeps;
        };
        bool remembers();
        bool _kept = false; /* it was read from a saved game: dress() leaves all as it is */
        bool judge();
        void dismiss();
        int ranks( const Stack ( &s )[STACKS], bool sea, Rank ( &to )[STACKS] );
        int clash( Rank ( &r )[2][STACKS], const int ( &n )[2], int walls, int luck );
        int32_t gains( const Stack ( &theirs )[STACKS], int walls, bool sea, int whose );
        void spurs( Rank ( &r )[STACKS], int foe ) const;
        int32_t worthOf( uint32_t place, int heroes, const uint16_t ( &who )[STACKS] );
        uint32_t entryOf( const Thing & t, Spot & s ) const;
        bool besieged( int town ) const;  /* a stronger enemy is near */
        void carts( int which );          /* the caravans of the computer: a dwelling's, and after the last those of the towns */
        bool aims();
        void passes();
        void seat( int player );
        Turn turns( uint32_t ms );
        /* wild.cpp */
        bool prowls( int army ) const;
        bool prowl( bool again );
        Turn wild( uint32_t ms );
        Turn back();
        bool visible() const;
        void talks();
        void hires();
        void drills( int town );
        void rules( int town );
        void judged();
        void falls( int player );
        void ends();
        void holds();
        bool hasKey( const Place & p ) const; /* places.cpp */
        int fervour( const Army & a, int of ) const;
        const char * useOf( const Place & p ) const; /* why the chosen army need not go there: a string's name, or nullptr */
        static int32_t begunWith( int level, int material );
        template <class F> void troops( int player, const F & does ) const; /* all its lists of creatures */
        /* campaign.cpp */
        struct Journey * _journey = nullptr;
        struct Aboard
        {
            int is; /* of Journey::rest, -1 */
        };
        Aboard * _aboard = nullptr; /* for each of Map::guest, only while it opens */
        void boards();
        void lands();
        bool guest( int hero, bool there ) const;
        Battle * _judge = nullptr;
        uint8_t * _been = nullptr; /* a bit for each player who was at the place */
        Mind * _mind = nullptr;
        Phase _phase = MINE;
        bool _lean = false, _mute = false, _seen = false, _wilds = false /* they had their turn */;
        uint8_t _beat = 0; /* of the army that is nobody's */ /* _mute: nobody reads the words */
        int _turn = 0, _which = 0;
        struct Was /* where a person was when the turn ended */
        {
            Spot to;
            int16_t chosen;
            bool going;
        } _was[PLAYERS] = {};
        uint8_t _outs = 0, _fallen[PLAYERS] = {} /* those each has not been told of */, _sails = 0, _held = 0;
        int8_t _sole = -1; /* the person when nobody else has towns, and _held for so many days */
        bool _usual = false;
        int sole() const;
        int chief( int player ) const; /* the first person on its side, else itself */
        void looks( int player );      /* that person has the screen now */
        /* places.cpp */
        bool settle( const Store & s );
        bool relics( const Store & s );
        static void fitted( Relic & r, const Word & word, const Word & slot );
        bool wears( int hero, int relic, int at );
        void counts( int hero );
        bool laden();                /* what the map gives them */
        void numbers( const Store & s );
        int relic( int level );
        void picture( Thing & t, const char * file );
        void tunnels();
        void weekly( State & s, bool any );
        void newDay();
        void hardens();
        void flags();
        void gain( int player, int material, int32_t n );
        void take( Thing & t );
        bool words( const Place & p, const char * key, char * to, uint32_t room );
        void put( const char * what, const char * by );
        void put( int32_t n, int material );
        void icon( Say::Set set, uint32_t layer, const char * caption, int well = 0, bool framed = false );
        void iconOf( int material, int32_t n, bool daily = false );
        void iconOf( const char * stat, int32_t n, int word, const char * whose = nullptr );
        void give( int relic, uint16_t to = NONE ); /* to an army, or OF_TOWN | a town; NONE: the chosen army */
        void pictureOf( int relic, const char * name );
        void tells( const char * key );
        int heroesOf( const Army & a, uint16_t ( &who )[STACKS] ) const;
        void namesOf( const uint16_t * who, int n, char * to, uint32_t room ) const;
        bool visited( int hero, bool now );
        void learn( int hero, uint32_t experience );
        void bless( int slot, int luck, int morale );
        void gem( int hero );
        void learnOfTree( int hero );
        void whirl( Army & a );
        int alignmentOf( int hero ) const;
        bool exitOf( const Thing & t, bool sea, Spot & to, bool anyhow = false /* though somebody stands there */ ) const;
        void jump( uint32_t place );
        int leader( const Army & a ) const;
        int figure( const Army & a );
        int figure( const char * name );
        bool searches( const Spot & to, Spot & end );
        Head * head( Figure & f, Doing doing, int direction );
        void place( int army, int x, int y, Doing doing, int frame );
        struct Pose /* an army as it is seen */
        {
            Spot at;
            int16_t figure;
            uint8_t facing, owner;
            bool there, empty, seen;
            bool is( const Pose & p ) const
            {
                return there == p.there && ( !there || ( at.is( p.at ) && figure == p.figure && owner == p.owner && empty == p.empty ) );
            }
        };
        struct Past;
        Past * _past = nullptr;
        void picture( int army, const Pose & p, int x, int y, Doing doing, int frame );
        Pose poseOf( int army ) const;
        void pastOpen();
        void pastClose();
        bool pastGives(); /* its memory, but not in the middle of the show */
        void pastEnds();   /* the person's turn */
        void pastBegins(); /* that of the one who sits here */
        void pastSwap( int event );
        void pastStand( int army );
        bool pastSeen( int event ) const;
        void notes( int army );
        void notes( const Thing & t, int what ); /* 1: it has another owner, 2: it will be gone, 3: it will look otherwise */
        bool regained( const Thing & t ) const; /* by another one than was written down */
        void stand( int army );
        void point( const Spot & s, int & x, int & y ) const; /* the upper corner of a cell as high as one stands */
        void arrows();
        void sees( const Army & a );
        void watch(); /* what is seen now from everything that is the player's */
        Fog _fog;
        Ways::Held heldBy( const Army & a ) const;
        void enter( const Step & s );
        void strides( bool goes ); /* its sound */
        uint32_t chance( uint32_t below );
        static constexpr int ARROWS = 240, WAY = 700, FIGURES = 110;
        Map * _map = nullptr;
        View * _view = nullptr;
        Pack * _pack = nullptr;
        Ways _ways;
        Army * _army = nullptr;
        Creature * _creature = nullptr;
        Figure * _figure = nullptr;
        Step * _way = nullptr;
        Head *_flag[PLAYERS] = {}, *_ring = nullptr, *_arrow[3][25] = {};
        static constexpr int HEROES = 128; /* bytes of _hired */
        static constexpr int SPARE = 32; /* armies there may be more than at the start */
        Town * _town = nullptr;
        uint16_t ( *_cost )[MATERIALS] = nullptr;
        uint16_t _live[TOWNS][DWELLINGS] = {}, _call[8] = {};
        uint8_t * _hired = nullptr; /* a bit for each of table.heroes */
        uint32_t _heroRoom = 0;
        uint32_t _pointed = 0, _pointedCost = 0, _asks = 0; /* points(): of which army, and what the way took */
        Spot _pointedAt = {};
        bool _pointedAll = false, _pointedFights = false; /* the way ends at who guards the cell */
        int _towns = 0, _calls = 0, _room = 0, _spells = 0;
        Spell * _spell = nullptr;
        uint8_t * _weight = nullptr; /* how likely each skill is for each class */
        Tiding _tide[6] = {};
        int _tides = 0;
        int _armies = 0, _creatures = 0, _figures = 0, _steps = 0, _shown = 0;
        uint32_t _chance = 1;
        /* the walk: so many steps of _way today, how long they are, and what is played on the way */
        bool _walks = false, _enters = false;
        uint8_t _wasBoat = 255;
        Spot _asked = {}; /* of the last plan() */
        int _today = 0, _done = 0, _length = 0, _spent = 0, _frames[3] = {}, _rounds = 0;
        uint32_t _since = 0;
        Spot _from = {};

        const Store * _store = nullptr;
        Table * _table = nullptr; /* the texts, while something is visited */
        int _named = -1;          /* told(): the skill the words name */
        char ( *_word )[24] = nullptr;
        State * _state = nullptr;
        Deeds * _deeds = nullptr;
        March * _march = nullptr;
        Relic * _relic = nullptr;
        Pair * _visit = nullptr; /* a place, a hero */
        Gift * _gift = nullptr;
        Diploma * _diploma = nullptr;
        uint32_t _visits = 0, _gifts = 0, _diplomas = 0;
        int _relics = 0, _at = -1; /* the Place that is visited */
        uint8_t _keys[PLAYERS] = {};
        Against _against = PEACE;
        void shied( int choice );
        bool _stands = false, _hasty = false; /* shies() has been asked; and what was said */
        char _beaten[200] = {}; /* who guarded what is visited, right after a battle */
    };

    struct Part /* a layer that is kept in the memory */
    {
        Ref ref;
        uint8_t * data;
    };
    int faceIn( Pack & p, const World & w, int hero ); /* the school whose pictures have its face: a map may give it that of another one (notice.cpp) */
    bool partRead( const Pack & p, Part & to, const Head * h, uint32_t name ); /* that there is no such layer is no mistake: it is empty then */
    void partGrey( Part & p ); /* as the game shows the dead */
    void partFade( Part & p, uint16_t to ); /* a quarter of it is left on a ground of that colour */
    struct Frame /* nine parts around what is inside (notice.cpp) */
    {
        Part part[9];
        Box all, fill, inside; /* as in the file */
    };
    bool frameRead( Pack & p, Frame & f, const char * group );
    void frameDraw( const Canvas & c, const Frame & f, const Box & b );
    void frameDrop( Frame & f );
    int wrapped( const Font & f, const char * s, int wide, char * to, int room ); /* rows one after another; how many */

    /* ---- a window of the game's (notice.cpp): it stands over the map's picture ---- */
    struct Slider /* beside a text that is longer than its window */
    {
        Part part[4];
        bool read( Pack & p );
        void drop();
        void draw( const Canvas & c, const Box & track, int first, int seen, int many ) const;
        static int hit( const Box & track, int x, int y, int seen ); /* so many rows on; 0: not there */
        static constexpr int WIDE = 32;
    };
    class Panel;
    class Notice
    {
    public:
        static void charts( Panel * p ); /* who draws the small maps of a teleporter's window; without one there are only names */
        bool open( Pack & p, const Font & f, const Say & s, int x, int y ); /* the picture's corner that is on the screen; false: lastError */
        bool figured = false; /* a window whose figure cannot be shown is not opened: who has memory to give asks again */
        void close();
        bool is() const
        {
            return _say != nullptr;
        }
        Box box() const /* on the screen */
        {
            return _box;
        }
        void draw( const Canvas & c ) const; /* in the screen's pixels */
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        Box solid() const; /* nothing under it is seen there */
        bool point( int x, int y, Box & changed );
        int click( int x, int y, Box & changed ); /* as World::answer(), -1: nothing yet */
        int spoil( int x, int y, bool & hero ) const; /* Say::BOOTY: the artifact there that is not given yet, or the hero; -1 */
        bool lets( int x, int y, Box & changed ); /* the button is let go there: what was dragged is given */
        int key( bool yes, Box & changed );
        bool step( uint32_t ms, Box & changed ); /* at each turn: who is shown there lives */
        bool scroll( int by, Box & changed ); /* rows of a text that is too long for the screen */
        static bool prepare( Pack & p );                   /* all its pictures into the file, while there is memory */
        static void count( Pack & p, uint16_t * canvas ); /* their colours, for the palette */
        Box spot( const int i ) const /* for tests: where a picture is */
        {
            return _icon[i];
        }

    private:
        void put( const Canvas & c, const Part & p, int x, int y ) const;
        int wrap( const char * s, int wide, char * to, int room ) const; /* rows one after another; how many */
        int widest( const char * rows, int n ) const;
        void rows( const Canvas & c, const char * rows, int n, const Box & in ) const;
        int at( int x, int y ) const;
        void place();
        bool laidRead(); /* a Say::Layout: its pictures, where its parts are, how it is drawn, what is under the pointer */
        void laidPlace();
        void laidDraw( const Canvas & c ) const;
        int laidAt( int x, int y ) const;
        void charted(); /* the small maps of the rows that are seen */
        static Panel * _charts;
        uint16_t * _chart = nullptr;
        int _ox = 0, _oy = 0; /* where the window is in its layer */
        int _told = 0; /* rows of the text, where _rows are the places */
        Box whole( int i, Box & in ) const; /* a picture with what is around it */
        static constexpr int ICONS = 8;
        const Say * _say = nullptr;
        const Font * _font = nullptr;
        Pack * _pack = nullptr;
        struct Pictures
        {
            Frame box, paper;
            Slider slider;
            Part banner, title, ok[3], cancel[3], icon[ICONS], mark[ICONS] /* how well a skill is known */, ring, rim, chest[8] /* and the parts of a Say::Layout */, ground, lit /* the ring of who is chosen */, above /* Say::above */;
            Box face, frame; /* where the picture is in a ring, in a rim */
            Figures * live;
            char text[5400], words[ICONS + 2][72];
        };
        Pictures * _p = nullptr;
        int _rows = 0, _page = 0, _from = 0, /* so many rows at once, and the first of them */ _lines[ICONS + 2] = {}, _over = 0, _picked = 0, _tall = 0 /* the tallest of the pictures */;
        Box _box = {}, _text = {}, _paper = {}, _track = {}, _yes = {}, _no = {}, _icon[ICONS] = {}, _word[ICONS + 2] = {}, _list = {}, _show = {};
    };

    /* ---- what stands around the map (panel.cpp): the game's own panel of 800 x 600, 4/5 as large, so it fits the screen ---- */
    class Panel
    {
    public:
        enum Hit : uint8_t { NOTHING, THE_MAP, MINI, ARMY, TOWN, SLOT, END_TURN, LEVEL, SPELLS, LEAVE, GAME, UP_ARMIES, DOWN_ARMIES, UP_TOWNS, DOWN_TOWNS };
        struct Point
        {
            Hit hit = NOTHING;
            int which = -1; /* an army; a Thing; a slot of the army */
            bool operator==( const Point & o ) const
            {
                return hit == o.hit && which == o.which;
            }
        };
        static bool prepare( Pack & p );
        bool open( Pack & p, const Map & m, const View & v, const World & w ); /* after World::dress(), before View::wake() */
        void close();
        ~Panel()
        {
            close();
        }
        void count( uint16_t * canvas ) const; /* its colours, for the palette */
        static constexpr int WINDOWS = 2; /* where the map is seen: a large one, and a small one beside the resources */
        static const Box WINDOW[WINDOWS];
        void tell( int x, int y, int level ); /* what is new since the last time; the map's part that is seen */
        bool dirty( Box & b );                /* on the screen */
        void draw( const Canvas & c ) const;  /* in the screen's pixels */
        Point at( int x, int y ) const;
        void point( int x, int y );
        void scroll( Hit way );
        void reveal( int army ); /* the list is scrolled to it */
        void middle( int x, int y, int & mapX, int & mapY ) const; /* what the small map shows there */
        /* for the towns' own list, when the panel is closed too */
        static const char * const LAND[9];
        static int landOf( const Map & m, const Thing & town ); /* of LAND */
        const Map & map() const
        {
            return *_map;
        }
        bool near( const Thing & town, uint16_t * to, int w, int h ); /* all of its level, and where it is */
        bool whole( int level, uint16_t * to, int w, int h );         /* all of it */
        void leaving( Say & s, int x, int y ) const;
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */ /* the game's own question before the main menu, for a Notice in the middle there */

    private:
        static constexpr int STATICS = 40, PICTURES = 40, ITEMS = 110, DIRTY = 40, LISTED = 64, ROWS = 3;
        enum Kind : uint8_t { NONE_, PART, WORDS, SMALL_MAP, NEAR_MAP, EDGE, HERO_BARS, TOWN_BARS };
        struct Item
        {
            uint32_t id; /* of what is drawn: so another picture in the same place is another item */
            const Part * part;
            Box clip;
            int16_t x, y;
            uint16_t colour;
            Kind kind;
            char s[37];
        };
        struct Picture
        {
            uint32_t id;
            bool used;
            Part part;
        };
        const Part & fixed( const char * name ) const;
        const Part * picture( const char * group, uint32_t name, bool grey = false );
        Item * add( Kind k, const Box & clip );
        void put( const Part * p, uint32_t id, int x, int y );
        void put( const Part * p, uint32_t id, int x, int y, const Box & clip );
        void words( const Box & in, const char * s, uint16_t colour, const Font & f );
        void mark( const Box & b );
        void army( int row, int army );
        void town( int row, int thing );
        void slots();
        void owners();
        void small( int level );
        void dots( int level ); /* the armies on it */
        void beacon( const Thing & town, int w, int h, int & x, int & y ) const; /* where it is on a map of w x h */
        bool lend();  /* _cell, while the panel is closed */
        uint16_t colourAt( int x, int y, int level ) const; /* of the map's picture */
        Pack * _pack = nullptr;
        const Map * _map = nullptr;
        const View * _view = nullptr;
        const World * _world = nullptr;
        Part * _static = nullptr;
        Picture * _picture = nullptr;
        Item *_item = nullptr, *_was = nullptr;
        uint16_t * _small = nullptr;
        uint8_t * _cell = nullptr; /* whose it is, 0: nobody's place; | 128: one cannot go there */
        int _statics = 0, _items = 0, _wases = 0, _marks = 0, _level = -1, _firstArmy = 0, _firstTown = 0, _armies = 0, _towns = 0;
        uint32_t _seen = 0, _owned = 0;
        uint16_t _list[LISTED] = {}, _town[LISTED] = {};
        uint32_t _dots = 0; /* where the armies are that are seen */
        uint32_t _name[STATICS] = {};
        char _date[60] = {};
        Font _font, _large;
        Point _over = {};
        Box _mark[DIRTY] = {};
    };

    /* what lies under a hero's ring where creatures have their number: its health over its spell points; x, y: the ring's 82 x 82, on the screen */
    constexpr int HERO_BAR = 21; /* pixels */
    void heroBars( const Canvas & c, const Box & clip, int x, int y, uint16_t bars );
    /* 1234567 as 1,234,567, 1,234.5k, 1,234k or 1.2M: as much as there is room for */
    void shorten( int32_t n, const Font & f, int wide, char * to, size_t room, const char * after = "" );
    constexpr int NUMBER_W = 23; /* under a ring */
    /* World::progress() over a town's little picture, whose corner is x, y */
    void townBars( const Canvas & c, const Box & clip, int x, int y, uint32_t progress );

    /* ---- the windows of a town (deal.cpp): the game's own, 4/5 as large ---- */
    class Deal
    {
    public:
        enum Kind : uint8_t { NONE_, HALL, STRUCTURE, WALLS, HIRE, HERO_, SPLIT, MARKET /* what: how dear it is */, PUZZLE /* a colour, -1 */, GIVE /* to one's allies */ };
        enum Answer : uint8_t { STAYS, SHUT, DEALT }; /* DEALT: something in the town is another now, and the window may be another, too */
        bool open( Pack & p, World & w, int town, Kind k, int what = 0, View * gives = nullptr ); /* gives: what gives way when there is no memory; a building; a dwelling; for SPLIT row, slot, row, slot, three bits each */
        void close();
        ~Deal()
        {
            close();
        }
        bool is() const
        {
            return _kind != NONE_;
        }
        Kind kind() const
        {
            return _kind;
        }
        Box box() const
        {
            return _box;
        }
        void draw( const Canvas & c ) const;
        const Spot * looks( Box & at ) const; /* the map is seen there, around that cell; nullptr */
        bool point( int x, int y, Box & changed );
        Answer click( int x, int y, Box & changed );
        Answer key( bool yes, Box & changed );
        bool drag( int x, int y, Box & changed ); /* the button is held */
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */
        bool step( uint32_t ms, Box & changed );  /* at each turn: the creatures in it live */
        const char * silent() const; /* for tests: a hint without words, nullptr */
        static bool prepare( Pack & p );
        static void count( Pack & p, int type, uint16_t * canvas );

    private:
        static constexpr int PARTS = 140, ITEMS = 270, SPOTS = 40, TOLD = 130, LETTERS = 5000, FIGURE = 0xFFFF /* Item::letters: Figures, that of the font's number */;
        enum { YES = 1, NO, LESS, MORE, BAR, MAN, WOMAN, UTMOST, CELL = 10, PORTRAIT = 40, PANE = 60, CALLED = 70, OURS = 80, THEIRS = 90, ORACLE = 100, FLAG = 112 };
        struct Item
        {
            const Part * part; /* nullptr: words, from letters on */
            int16_t x, y;
            Box box;
            uint16_t letters, colour;
            uint8_t font; /* 0 the small one */
        };
        struct Spot_ /* what may be clicked, and its three pictures */
        {
            Box box;
            const Part *is, *lit, *off;
            uint8_t id;
            bool dead, own; /* own: the pictures lie in the window as its other layers do */
        };
        const Part * part( const char * group, uint32_t name, int num = 0 /* of GROUND_DEN */ );
        const Part * part( const char * group, const char * name );
        void lives( int i, uint16_t who, const Box & in );
        Box at( const char * layer ) const; /* of the window's own group, on the screen */
        void put( const Part * p, int x, int y, const Box & clip = { 0, 0, SHOW_W, SHOW_H } );
        void own( const char * layer, int dx = 0, int dy = 0 );
        void middle( const Part * p, const Box & in );
        void words( const Box & in, const char * s, uint16_t colour = 0x0020, int font = 0, bool left = false );
        void lines( const Box & in, const char * s, uint16_t colour = 0x0020 );
        void number( const char * layer, int32_t n );
        void button( int id, const char * group, const char * layer, bool dead );
        void lay();
        void hall();
        void gifts( const uint16_t * who, int n, uint32_t ( *gift )[4] ) const;
        void structure();
        void walls();
        void hire();
        void hero();
        void split();
        void market();
        void give();
        void puzzle();
        void tells( const Box & b, const char * window, const char * item, int material = 0 );
        void said( int n, bool held, char * to, uint32_t room ) const;
        void gives( const Box & b, uint32_t gift, uint16_t what = 0, uint8_t well = 0 );
        void bar( const char * layer );
        void purse( const char * const ( &names )[7] );
        void cost( const uint16_t * cost, int n, const char * icon, const char * text, int icons );
        int spot( int x, int y ) const;
        int fromBar( int x ) const;
        Answer does( int id );
        Pack * _pack = nullptr;
        World * _world = nullptr;
        View * _gives = nullptr;
        Kind _kind = NONE_;
        int _town = 0, _what = 0, _n = 0, _most = 0, _over = 0, _man = 1, _trade = -1, _for = -1, _from = 0;
        int _parts = 0, _items = 0, _spots = 0, _letters = 0, _told = 0;
        bool _all = false;
        Box _box = {};
        const char * _group = nullptr;
        Head * _head = nullptr;
        struct Room
        {
            Part part[PARTS];
            uint32_t id[PARTS];
            Item item[ITEMS];
            Spot_ spot[SPOTS];
            struct Told /* what there is a hint about */
            {
                Box at;
                const char *window, *item; /* a row of the table of help; without it: */
                uint32_t gift;             /* what a creature can do */
                uint16_t what;             /* else a creature, a skill */
                uint8_t well;              /* how well */
            } told_[TOLD];
            char letters[LETTERS];
            Offer offer[World::TRADES_];
            Figures * figures;
            char recruit[64], total[24], available[24], hired[24], title[32], purchase[24], requires_[24], male[16], female[16], growth[32];
            char trade[World::TRADES_][20];
            char heading[40], intro[300], no[24], told[80];
        };
        Room * _r = nullptr;
        Frame _frame = {};
        Font _font, _small;
        Box _bar = {};
    };

    /* ---- a town ---- */
    class TownScreen
    {
    public:
        bool open( Pack & p, int type, int ground, const char * name, uint8_t * screen, uint16_t * canvas ); /* with all there can be, to look at */
        bool open( Pack & p, World & w, Panel & panel, int town, uint8_t * screen, uint16_t * canvas ); /* the panel was open once */
        void close();
        enum Click : uint8_t { STAYS, LEAVES, ELSEWHERE };
        Click click( int x, int y, bool half ); /* half: a group is to be divided */
        Click key( bool yes );
        void drag( int x, int y ); /* the button is held */
        int other() const /* the town that was clicked in the list */
        {
            return _other;
        }
        int town() const /* World::town(), -1 */
        {
            return _world ? _town : -1;
        }
        const Deal & deal() const;
        const Notice & notice() const;
        bool learns() /* once: its school was clicked */
        {
            const bool is = _learns;
            _learns = false;
            return is;
        }
        bool sells() /* once: the smith was */
        {
            const bool is = _sells;
            _sells = false;
            return is;
        }
        int yards() /* once: that window (Yard::Kind) is to open over it; -1 */
        {
            const int is = _yard;
            _yard = -1;
            return is;
        }
        void strip();
        void changes(); /* another window changed who is there, or who governs */
        void greets(); /* once it is seen: what the one who came has with him */
        bool reads() /* once: the guild was clicked, its book is to open */
        {
            const bool is = _reads;
            _reads = false;
            return is;
        }
        static Box slot( int row, int i ); /* where its click is */
        /* all towns' pictures into the file, once: unpacking takes twice the memory that a town needs, and beside a large map there is less */
        static bool prepare( Pack & p, void ( *told )( int done ) = nullptr );
        static bool grounds( Pack & p, const World & w, const Map & m ); /* what the towns of a map stand on: after World::open(), before View::open() takes the memory */
        void all();
        bool step( uint32_t ms, uint32_t us );
        void point( int x, int y );
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */ /* the building there is lit, its name is shown */
        const char * pointed() const;

    private:
        struct Group
        {
            Head * head;
            uint8_t * data;
            uint32_t name;
            bool used;
        };
        struct House
        {
            const Ref *body, *shadow, *base;
            int8_t group; /* of its animation, -1 */
            uint8_t frame, building; /* 255: not one of World's */
            int16_t dx, dy;
        };
        bool load( Group & g, const char * name, int num, int den );
        const Ref * find( const Group & g, const char * name ) const;
        void draw( const Canvas & c );
        void paint( Box b );
        void house( const Canvas & c, const House & h, int light );
        Box boxOf( const House & h ) const;
        int at( int x, int y ) const;
        bool begin( Pack & p, int type, int ground, const char * name, uint8_t * screen, uint16_t * canvas );
        bool opens( Pack & p, World & w, Panel & panel, int town, uint8_t * screen, uint16_t * canvas );
        bool _lent = false; /* it has the room of the sounds */
        bool houses(); /* what is built, as it is seen */
        bool grows();  /* the same, after something was built */
        Box freshAt() const;
        int8_t _fresh = -1, _freshness = 0; /* of _house: it appears, from 0 to 15 */
        uint32_t _freshSince = 0;
        bool faces();  /* who is in the two rows */
        void panel( const Canvas & c );
        void low() /* the panel is drawn anew */
        {
            paint( { 0, PANEL_Y_, SHOW_W, SHOW_H } );
        }
        void tells( const char * title, const char * text );
        void ask( Say::Kind kind );
        void deals( Deal::Kind k, int what );
        void visit( int building );
        void answer( int choice );
        void moved();
        void yard( int kind );
        void transformer();
        Click after( Deal::Answer a, const Box & b );
        int button( int x, int y ) const;
        static constexpr int PANEL_Y_ = 304, NEAR_W = 37, NEAR_H = 39;
        struct Extra /* what needs the World */
        {
            Part ring[6][2], inset, half[3], ok[3], frame[2], arrow[2];
            Part face[2][STACKS], view[2][3], lord;
            uint32_t faceIs[2][STACKS], viewIs[2], lordIs;
            uint16_t near[2][NEAR_W * NEAR_H]; /* the map about the towns of the list */
            char title[32][32];
            Deal deal;
            Notice notice;
            Say say;
        };
        World * _world = nullptr;
        Panel * _panel = nullptr;
        Extra * _x = nullptr;
        int _type = 0, _town = 0, _pick = -1, _other = -1, _button = 0, _firstTown = 0, _asked = 0;
        bool _half = false, _reads = false, _learns = false, _sells = false;
        int8_t _yard = -1;
        Group _group[36] = {};
        House _house[32] = {};
        int _groups = 0, _houses = 0, _under = -1, _turn = 0, _frame = 0;
        Font _font, _small;
        char _name[40] = {};
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Pack * _pack = nullptr;
        bool _open = false;
    };

    template <class F> void World::troops( const int player, const F & does ) const
    {
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == player )
                does( _army[i].stack );
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == player )
                does( _town[i].stack );
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Thing & t = _map->thing[p.thing];
            if ( Force f; t.owner == player && t.kind != GONE && townOf( t ) < 0 && force( HELD | static_cast<int>( p.thing ), f ) )
                does( *f.stack );
        }
        for ( int i = 0; i < caravans(); ++i )
            if ( caravan( i ).owner == player )
                does( caravan( i ).stack );
    }
}
