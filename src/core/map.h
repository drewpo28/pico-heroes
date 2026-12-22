/*
 * pico-heroes3 - H3M maps: terrain and what stands on it. Everything else is read past.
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

    struct Thing
    {
        uint8_t x, y, z, owner; /* 255: nobody's */
        uint16_t kind;
        uint16_t phase; /* so that not all of them move in step */
    };

    struct Kind
    {
        char def[13];
        uint8_t priority, id;
        Sprite * sprite;
    };

    struct Map
    {
        uint32_t version = 0;
        int size = 0, levels = 0, kinds = 0, things = 0;
        char name[64] = "";
        Tile * tile = nullptr;
        Kind * kind = nullptr;
        Thing * thing = nullptr; /* in the order they are drawn */
        uint32_t left = 0; /* bytes after the last thing read: 0..some for a map read right */

        bool load( const char * file );
        void drop();
        const Tile & at( int x, int y, int z ) const
        {
            return tile[( z * size + y ) * size + x];
        }
        uint32_t bytes() const
        {
            return static_cast<uint32_t>( size * size * levels * sizeof( Tile ) + kinds * sizeof( Kind ) + things * sizeof( Thing ) );
        }

    private:
        bool parse( const uint8_t * data, uint32_t n );
    };
}
