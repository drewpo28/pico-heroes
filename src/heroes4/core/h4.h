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
        static uint32_t hash( const char * s, uint32_t n, uint32_t from = 2166136261u );

        static constexpr int MOST = 7, ALIAS = 15;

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
    constexpr uint8_t ARMY = 255, GONE = 254, A_TOWN = 1, ANY_TOWN = 2, A_MONSTER = 18, A_SPAN = 24, A_RAMP = 25;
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
    };
    struct Hero
    {
        uint16_t who; /* the portrait, NONE: any */
        uint8_t trade, man, level; /* class, 255: any; 0 a woman, 1 a man, 255: as the portrait is */
        char name[21];
    };

    struct Row
    {
        int16_t from, to; /* the columns there are */
    };

    /* A map is a square that stands on its corner, and only the cells inside a rectangle exist: rows go down to the left, columns
     * down to the right, a cell is a rhombus of 64 x 32. */
    class Map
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

        int version = 0, size = 0, levels = 0, maps = 0; /* maps: how many there are in the file */
        uint8_t playing = 0, human = 0; /* a bit for each player */
        uint8_t kinds[PLAYERS] = {};    /* bits of the towns each can have */
        uint32_t bands = 0, heroes = 0;
        Band * band = nullptr;
        Hero * hero = nullptr;
        uint32_t seed = 0, things = 0, reaches = 0, models = 0, unpacked = 0;
        char name[64] = {};
        Thing * thing = nullptr;
        Reach * reach = nullptr;
        uint32_t * model = nullptr; /* hashes of their files' names */
        int modelOf( uint32_t hash ); /* a new one if need be; -1: there are too many */

    private:
        static constexpr uint32_t MODELS = 4096;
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
    bool sequenceRead( const uint8_t * p, uint32_t n, Object & to );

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
        bool open( const char * file, const Store & s );
        void close();
        ~Pack()
        {
            close();
        }
        /* bigFree() them; nullptr: lastError. What the file does not have yet is made */
        Head * object( uint32_t hash );
        Head * group( const char * name, int num, int den ); /* a file of layers or an animation, num / den of its size */
        Head * sequence( uint32_t hash );                    /* of a figure */
        Head * moving( const char * name );                  /* an animation around its middle */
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
        bool add( uint32_t hash, const uint8_t * p, uint32_t n, uint32_t headAt, uint32_t headBytes );
        Head * head( const Slot & s );
        struct Out;
        struct Making;
        bool frames( Making & m, const Object & o );
        Head * finish( Making & m, uint32_t hash, const Object * o );
        const Store * _store = nullptr;
        File * _file = nullptr;
        Slot * _slot = nullptr;
        uint32_t _end = 0, _count = 0, _stamp = 0;
        bool _unsaved = false, _begun = false;
    };

    /* what was read last, till the room is needed: the oldest goes first */
    class Ring
    {
    public:
        bool open( uint32_t bytes );
        void close();
        const uint8_t * get( Pack & p, Ref & r ); /* stays until the next get() */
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
    class Font
    {
    public:
        bool open( const Store & s, const char * name );
        void close();
        int width( const char * s ) const;
        int height() const
        {
            return _height;
        }
        void draw( const Canvas & c, int x, int y, const char * s, uint16_t colour ) const;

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
        void count() const; /* all its colours, for the palette */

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
        bool dirty( Box & b );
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

        uint32_t loads = 0, loadedBytes = 0, missing = 0, tiles = 0, headBytes = 0;
        int grounds() const
        {
            return _slots;
        }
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
        void tile( const Canvas & c, int row, int column, int x, int y );
        void texture( uint16_t * to, int what, bool road, int row, int column, const uint8_t * mask );
        const uint8_t * mask( const Reach & e ) const;
        int light( int row, int column, int level ) const;
        int standsAt( const Thing & t, const Head & o ) const;
        bool masksRead();
        void show( const Canvas & c, const Box & clip, Head & h, int x, int y, What what, int frame );
        void gather();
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
        uint32_t _clock = 0;
        Box _looked = {};
    };

    /* ---- the 640 x 480 picture of the screen, in 256 colours ---- */
    constexpr int SHOW_W = 640, SHOW_H = 480, CANVAS = 10240;
    /* its colours after h3::paletteEnd( true ), from where it is in the picture, so that a scrolled one is the same */
    void toPalette( const Canvas & c, uint8_t * out, int stride );

    class Show
    {
    public:
        void open( View & v, const Map & m, uint8_t * screen, uint16_t * canvas ); /* canvas: CANVAS pixels of fast memory */
        void go( int x, int y, int level ); /* what is still there is moved, the rest is drawn */
        void all();
        bool step( uint32_t ms, uint32_t us ); /* what moves by itself, for about so long; true: something did */
        void paint( const Box & b );          /* of the map's picture */
        /* words over the picture, in its corner; they are put together with it, so nothing flickers */
        void letters( const Font * f );
        void say( int line, const char * s );
        static constexpr int LINES = 3;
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
        bool _drawn = false;
        Box _look = {};
        Box wordsAt() const;
        const Font * _font = nullptr;
        char _line[LINES][64] = {};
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

        enum Held : uint8_t { FREE, OWN, SHIP, ENEMY };
        void hold( const Spot & s, Held who );
        Held held( const Spot & s ) const;
        void guard( int level ); /* the cells that the enemies there keep, two around each; after a change of theirs */
        int guarded( const Spot & s ) const; /* where the enemy is, -1 */

        /* the cheapest way; 0: there is none. left, most: movement today, a day, on land and at sea */
        int find( const Spot & from, bool atSea, const int ( &left )[2], const int ( &most )[2], const Spot & to, Step * steps, int room );
        static int costOf( int ground );
        uint32_t looked = 0; /* cells, the last time */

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
        uint32_t _bridges = 0, _corners = 0;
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
    enum Doing : uint8_t { STANDS, SETS_OFF, WALKS, STOPS };
    struct Creature
    {
        char word[20], name[24];
        uint16_t move, experience;
        uint8_t level, alignment; /* TOWNS: none */
        uint8_t growth;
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
    class World
    {
    public:
        /* the armies, and monsters chosen where the map leaves it open; then the pictures' heads, then dress() */
        bool open( Map & m, const Store & s, uint32_t seed );
        bool dress( Pack & p, View & v );
        void close();
        ~World()
        {
            close();
        }

        int me = 0, day = 1, chosen = -1; /* whose turn it is; the army */
        int armies() const
        {
            return _armies;
        }
        const Army & army( const int i ) const
        {
            return _army[i];
        }
        int mostOf( const Army & a, bool sea ) const; /* movement in a day */
        void nameOf( const Army & a, char * to, uint32_t room ) const;
        void choose( int army ); /* -1: none */
        int nextArmy( int after ) const; /* of mine, one that can still go first; -1 */
        /* the way there is shown; false: there is none. Then go(): as far as today allows */
        bool plan( const Spot & to );
        bool planned( const Spot & to ) const;
        bool go( uint32_t ms );
        bool walking() const
        {
            return _walks;
        }
        enum Event : uint8_t { NOTHING, ARRIVED, TIRED, MET, ENTERED };
        Event walk( uint32_t ms ); /* once more while it walks */
        int met = -1; /* the army it came to */
        Spot entered = {}; /* where the object is */
        void endDay();
        /* what is under a point of the map's picture: where the chosen army goes by it, an object's entry or an army's cell */
        bool aim( int x, int y, int level, Spot & to ) const;
        const Thing * thingAt( const Spot & s ) const; /* the object that is entered there, nullptr */
        bool cellAt( int x, int y, int level, Spot & to ) const;
        int armyOf( const Actor & a ) const
        {
            return a.about;
        }
        Box boxOf( int army ) const; /* where it is seen */
        const Ways & ways() const
        {
            return _ways;
        }
        const Creature & creature( const int i ) const
        {
            return _creature[i];
        }
        uint32_t missing = 0;

    private:
        bool tables( const Store & s );
        void monsters( const Thing & t, Army & a );
        void towns( const int * kind );
        int leader( const Army & a ) const;
        int figure( const Army & a );
        int figure( const char * name );
        Head * head( Figure & f, int doing, int direction );
        void place( int army, int x, int y, int doing, int frame );
        void stand( int army );
        void point( const Spot & s, int & x, int & y ) const; /* the upper corner of a cell as high as one stands */
        void arrows();
        Ways::Held heldBy( const Army & a ) const;
        void enter( const Step & s );
        uint32_t chance( uint32_t below );
        static constexpr int ARROWS = 240, WAY = 700, FLAGS = 260, FIGURES = 110;
        Map * _map = nullptr;
        View * _view = nullptr;
        Pack * _pack = nullptr;
        Ways _ways;
        Army * _army = nullptr;
        Creature * _creature = nullptr;
        Figure * _figure = nullptr;
        Step * _way = nullptr;
        Head *_flag[PLAYERS] = {}, *_ring = nullptr, *_arrow[2][25] = {};
        int _armies = 0, _creatures = 0, _figures = 0, _steps = 0, _shown = 0;
        uint32_t _chance = 1;
        /* the walk: so many steps of _way today, how long they are, and what is played on the way */
        bool _walks = false, _enters = false;
        int _today = 0, _done = 0, _length = 0, _spent = 0, _frames[3] = {}, _rounds = 0;
        uint32_t _since = 0;
        Spot _from = {};
    };

    /* ---- a town ---- */
    class TownScreen
    {
    public:
        bool open( Pack & p, int type, int ground, const char * name, uint8_t * screen, uint16_t * canvas );
        void close();
        void all();
        bool step( uint32_t ms, uint32_t us );
        void point( int x, int y ); /* the building there is lit, its name is shown */
        const char * pointed() const;

    private:
        struct Group
        {
            Head * head;
            uint8_t * data;
        };
        struct House
        {
            const char * name;
            const Ref *body, *shadow, *base;
            int8_t group; /* of its animation, -1 */
            uint8_t frame;
            int16_t dx, dy;
        };
        bool load( Group & g, const char * name, int num, int den );
        const Ref * find( const Group & g, const char * name ) const;
        void draw( const Canvas & c );
        void paint( Box b );
        void house( const Canvas & c, const House & h, int light );
        Box boxOf( const House & h ) const;
        int at( int x, int y ) const;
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
}
