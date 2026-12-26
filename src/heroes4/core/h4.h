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
        uint8_t boat;         /* an army's: 255 on land */
        uint16_t model;       /* of Map::model; for an army the creature or the hero that is its first, | HERO, NONE */
        uint16_t many;        /* of an army's first; of a town its type, TOWNS: any */
    };
    constexpr uint8_t ARMY = 255, A_TOWN = 1, ANY_TOWN = 2;
    constexpr uint16_t HERO = 0x8000, NONE = 0xFFFF;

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
        /* where a cell's 64 x 32 begin in the picture of size * 32 by size * 16 */
        int x( const int row, const int column ) const
        {
            return ( size + column - row ) * 32 - size * 16;
        }
        int y( const int row, const int column ) const
        {
            return ( row + column - size ) * 16 + size * 8;
        }

        int version = 0, size = 0, levels = 0, maps = 0; /* maps: how many there are in the file */
        uint32_t seed = 0, things = 0, reaches = 0, models = 0, unpacked = 0;
        char name[64] = {};
        Thing * thing = nullptr;
        Reach * reach = nullptr;
        uint32_t * model = nullptr; /* hashes of their files' names */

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
        bool lies;               /* below what stands */
        int dx, dy;
        const uint8_t *layer, *end, *depths; /* depths: 16 bits for each 32 pixels of its width, from first on */
        int first, deep;
        bool flatCell( int row, int column ) const;
    };
    bool objectRead( const uint8_t * p, uint32_t n, Object & to );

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
        bool ground( const char * name, uint32_t & at );
        static constexpr uint32_t GROUND = sizeof( Tint ) + 512 + 400 + 110000; /* the most one has */
        uint32_t groundBytes( uint32_t at ) const;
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
        static constexpr uint32_t SLOTS = 4096, TABLE = 512, DATA = 65536;
        Slot * slot( uint32_t hash );
        bool add( uint32_t hash, const uint8_t * p, uint32_t n, uint32_t headAt, uint32_t headBytes );
        Head * head( const Slot & s );
        struct Out;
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
    class View
    {
    public:
        using Told = void ( * )( uint32_t done, uint32_t all );
        bool open( Pack & p, const Map & m, uint32_t groundBytes, uint32_t ringBytes, Told told = nullptr );
        void close();
        /* fewer grounds where the memory ends before */
        bool wake( uint32_t groundBytes, uint32_t ringBytes ); /* the memory of what is drawn: lent to another screen by rest() */
        void rest();
        void count() const; /* all its colours, for the palette */

        void look( const Box & b, int level ); /* which part of the map's picture draw() will be asked for */
        void draw( const Canvas & c );
        /* the next object that moves: false when all have had their turn since the last time it said so */
        bool step( uint32_t ms, Box & changed );
        const Thing * under( int x, int y ); /* what stands there */

        uint32_t loads = 0, loadedBytes = 0, missing = 0, tiles = 0, headBytes = 0;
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
        void show( const Canvas & c, const Box & clip, const Near & n, What what, int frame );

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
    };

    /* ---- a town ---- */
    constexpr int TOWNS = 6; /* Life, Order, Death, Chaos, Nature, Might */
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
