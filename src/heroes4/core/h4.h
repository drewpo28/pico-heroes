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

        static constexpr int MOST = 9, ALIAS = 15;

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
        uint16_t model;       /* of World::model; for an army the creature or the hero that is its first, | HERO, NONE */
        uint16_t many;
    };
    constexpr uint8_t ARMY = 255;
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

    /* ---- pictures ---- */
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
        Box moved( const int x, const int y ) const
        {
            return { x0 + x, y0 + y, x1 + x, y1 + y };
        }
    };
    struct Canvas
    {
        uint16_t * px; /* RGB565 */
        int w, h;
    };

    /* 0..15 of over on what is under */
    inline uint16_t mix( const uint16_t under, const uint16_t over, uint32_t v )
    {
        v = ( v + ( v >> 3 ) ) * 2;
        const uint32_t a = ( under | under << 16 ) & 0x07E0F81F, b = ( over | over << 16 ) & 0x07E0F81F;
        const uint32_t m = ( ( a * ( 32 - v ) + b * v ) >> 5 ) & 0x07E0F81F;
        return static_cast<uint16_t>( m | m >> 16 );
    }

    struct Layer
    {
        const uint8_t *colours, *rows, *index, *alpha;
        Word name;
        Box box;
        int depth; /* bits of the alpha: 0, 1: colour 0 is not seen, 4 */
    };
    bool layerRead( Bytes & b, Layer & to );
    void layerDraw( const Canvas & c, const Box & clip, const Layer & l, int x, int y );

    /* an object of the map: the cells it covers, and its pictures */
    struct Object
    {
        int rows, columns, flat, fps, frames, layers;
        const uint8_t * blocked; /* a bit for each cell, column by column */
        bool lies;               /* below what stands */
        int dx, dy;
        const uint8_t *layer, *end, *depths; /* depths: 16 bits for each 32 pixels of its width, from first on */
        int first, columnsDeep;
        Box image, shadow;
        bool flatCell( int row, int column ) const;
    };
    bool objectRead( const uint8_t * p, uint32_t n, Object & to );
    void objectDraw( const Canvas & c, const Box & clip, const Object & o, bool shadow, int frame, int x, int y );

    /* ---- the picture of a map ---- */
    class View
    {
    public:
        bool open( const Store & s, const Map & m, uint32_t cacheBytes );
        void close();
        void draw( const Canvas & c, int x, int y, int level, uint32_t ms ); /* x, y: of the map's picture */

        uint32_t loads = 0, loadedBytes = 0, missing = 0, objects = 0, tiles = 0;

    private:
        struct Model;
        struct Piece;
        struct Kept;
        const uint8_t * get( uint32_t hash, uint32_t & size ); /* stays until the next get() */
        const uint8_t * ground( int what, bool road, int texture );
        void tile( const Canvas & c, const Box & clip, int row, int column, int level, int x, int y );
        void texture( uint16_t * to, int what, bool road, int row, int column, int level, const uint8_t * mask );
        const uint8_t * mask( const Reach & e ) const;
        int light( int row, int column, int level ) const;
        int standsAt( const Thing & t, const Object & o ) const;
        Model * known( int model, const uint8_t *& data, uint32_t & size );
        const uint32_t * tableOf( const uint8_t * data ) const;

        const Store * _store = nullptr;
        const Map * _map = nullptr;
        Model * _model = nullptr;
        Piece * _piece = nullptr;
        Kept * _kept = nullptr;
        int16_t * _high = nullptr; /* of each thing */
        uint16_t *_light = nullptr, *_tile = nullptr;
        uint8_t * _masks = nullptr;
        uint32_t * _maskAt = nullptr;
        uint16_t _maskFirst[33] = {};
        uint32_t _room = 0, _used = 0, _clock = 0;
        int _top = 0; /* the highest corner */
    };
}
