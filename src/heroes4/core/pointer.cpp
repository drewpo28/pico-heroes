/*
 * pico-heroes - see front.h: the pointers. The game has a picture for each thing a click may do, and of each four: without a number, with 2, 3 and 4+, for the
 * days the army needs.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "front.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    namespace
    {
        const char * const POINT = "animation.sample_cursor", *const EDGES = "layers.cursor.scroll";
        const char * const CURSOR[] = { "layers.cursor.move", "layers.cursor.activate", "layers.cursor.attack", "layers.cursor.exchange", "layers.cursor.boat_move", "layers.cursor.boat_activate", "layers.cursor.anchor" };
        const char * const ONE[3][3] = { { "layers.cursor.wait", "Layer 1", nullptr }, { "layers.cursor.split", "Layer 1", nullptr }, { "layers.cursor.combat.cast_spell", "frame_01", "hot_spot" } };
        const char * const EDGE[DIRECTIONS] = { "north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest" };
    }

    bool Pointers::prepare( Pack & p )
    {
        const char * const names[] = { POINT, EDGES, CURSOR[0], CURSOR[1], CURSOR[2], CURSOR[3], CURSOR[4], CURSOR[5], CURSOR[6], ONE[0][0], ONE[1][0], ONE[2][0] };
        return groups( p, names, sizeof names / sizeof *names );
    }

    bool Pointers::open( Pack & p )
    {
        memset( static_cast<void *>( _part ), 0, sizeof _part );
        memset( _spot, 0, sizeof _spot );
        bool ok = true;
        const auto read = [&]( const Head * const h, const int i, const char * const layer, const char * const spot ) {
            ok = ok && h && partRead( p, _part[i], h, hashed( layer ) ) && _part[i].data;
            Part s = {};
            if ( ok && spot && partRead( p, s, h, hashed( spot ) ) ) {
                _spot[i][0] = static_cast<int16_t>( s.ref.x0 );
                _spot[i][1] = static_cast<int16_t>( s.ref.y0 );
                bigFree( s.data );
            }
        };
        Head * h = p.group( POINT, 4, 5 );
        read( h, 0, "frame 001", nullptr );
        bigFree( h );
        for ( int k = 0; k < 7; ++k ) {
            h = p.group( CURSOR[k], 4, 5 );
            for ( int n = 0; n < 4; ++n ) {
                const char layer[2] = { static_cast<char>( '1' + n ), 0 };
                read( h, 1 + k * 4 + n, layer, "hot_spot" );
            }
            bigFree( h );
        }
        h = p.group( EDGES, 4, 5 );
        for ( int i = 0; i < 8; ++i ) {
            char spot[24];
            snprintf( spot, sizeof spot, "%s_hot_spot", EDGE[i] );
            read( h, 29 + i, EDGE[i], spot );
        }
        bigFree( h );
        for ( int i = 0; i < 3; ++i ) {
            h = p.group( ONE[i][0], 4, 5 );
            read( h, 37 + i, ONE[i][1], ONE[i][2] );
            bigFree( h );
        }
        if ( !ok )
            lastError = "a pointer's picture is missing";
        return ok;
    }

    void pointerMade( const Part & p, uint16_t * const canvas, uint8_t * const to, const int room, const int rows, int & w, int & h )
    {
        w = std::min( p.ref.x1 - p.ref.x0, room );
        h = std::min( p.ref.y1 - p.ref.y0, rows );
        /* over black, and over white: what differs little is there, and its edge becomes dark, not of the colour that is behind it */
        uint16_t * const light = canvas + w * h;
        std::fill( canvas, light, 0 );
        std::fill( light, light + w * h, 0xFFFF );
        for ( uint16_t * const px : { canvas, light } ) {
            const Canvas c{ px, 0, 0, w, h };
            skinDraw( c, c.box(), p.ref, p.data, true, -p.ref.x0, -p.ref.y0 );
        }
        for ( int j = 0; j < h; ++j )
            for ( int i = 0; i < w; ++i ) {
                const uint16_t v = canvas[j * w + i], over = light[j * w + i];
                const bool gone = ( over >> 5 & 63 ) > ( v >> 5 & 63 ) + 34;
                const uint8_t is = h3::paletteNearest( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3 );
                to[j * room + i] = gone ? 255 : is == 255 ? 254 : is;
            }
    }

    bool Pointers::made( const Which which, const int n, uint16_t * const canvas, uint8_t * const to, int & w, int & h, int & x, int & y ) const
    {
        const int i = at( which, n );
        const Part & p = _part[i];
        if ( !p.data )
            return false;
        pointerMade( p, canvas, to, WIDE, HIGH, w, h );
        x = which == ARROW ? 0 : std::clamp( _spot[i][0] - p.ref.x0, 0, w - 1 );
        y = which == ARROW ? 0 : std::clamp( _spot[i][1] - p.ref.y0, 0, h - 1 );
        return true;
    }
}
