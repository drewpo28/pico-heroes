/*
 * pico-heroes2 - the adventure map drawn a cell at a time (compose.cpp).
 *
 * The engine draws the map in layers, each over all the tiles, into a frame in PSRAM that
 * takes 16 MB/s. Between begin and end its blits are written down instead, and each 32x32
 * cell is then made in SRAM, its own blits in the same order, and goes out once.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace fheroes2
{
    class Image;
}

/* the window x, y, w, h of dst; its cells start at ox, oy (the first tile's corner, at or before x, y),
 * that tile being tx, ty of the map */
void h2composeBegin( fheroes2::Image & dst, int32_t x, int32_t y, int32_t w, int32_t h, int32_t ox, int32_t oy, int32_t tx, int32_t ty );
/* false: not taken (nothing is being written down, or not to dst): draw it yourself. What was
 * written down before is on dst by then. copy: Copy(), else Blit(). All inside the window. */
bool h2composeBlit( const fheroes2::Image & src, int32_t sx, int32_t sy, fheroes2::Image & dst, int32_t dx, int32_t dy, int32_t w, int32_t h, bool flip, bool copy );
void h2composeEnd();
/* what comes next draws on dst by itself */
void h2composeFlush();

/* A cell made of the same blits as in the last picture is not made again: it is left as it is,
 * or copied from the picture in SRAM if the map has scrolled. For that: */
extern uint32_t h2displayTouched; /* one more each time somebody takes the engine's frame to draw on it (Display::image()) */
void h2composeShown( const uint8_t * px, int32_t x, int32_t y, int32_t w, int32_t h ); /* this much of the frame went to the picture, no cursor on it */
void h2composeCursor( int32_t x, int32_t y, int32_t w, int32_t h );                    /* the cursor was on it, here */

/* Set before Redraw() when nothing on the map has changed since the last one, only its position:
 * then the tiles for which this is false need not be drawn. */
extern bool h2composeScrolled;
bool h2composeWants( int32_t x, int32_t y );

extern bool h2composeOff; /* for comparing the two (tools/remote.sh key 240) */

/* ---- the battlefield (battle_interface.cpp, image.cpp) ----
 * The engine makes each battle frame anew: the ground, 640x443, to a surface, all the troops on
 * it, the surface to its frame, that to the picture. Here what is drawn on the surface after
 * h2arenaBegin() is written down the same way, only the cells made of something new are made, and
 * only they go on. Whatever draws on the surface in a way not known here (Image::image()) makes
 * its cells, or all of them, unknown: then they are drawn as before. */
extern const fheroes2::Image * h2arenaSurface;                                     /* nullptr: no battle */
bool h2arenaBegin( fheroes2::Image & surface, const fheroes2::Image & ground );    /* ground: Copy() of all of it; false: do it yourself */
void h2arenaStable( const fheroes2::Image & image );                               /* its pixels and its place do not change */
void h2arenaGround();                                                              /* but the ground's just did */
void h2arenaDrop();
/* for image.cpp, when out is the surface; the rectangle is inside it. false: draw it yourself */
bool h2arenaBlit( const fheroes2::Image & src, int32_t sx, int32_t sy, int32_t dx, int32_t dy, int32_t w, int32_t h, bool flip, bool copy );
bool h2arenaFill( int32_t dx, int32_t dy, int32_t w, int32_t h, uint8_t colour );
void h2arenaPart( int32_t x, int32_t y, int32_t w, int32_t h ); /* you draw on this part, through one image() */
void h2arenaTaken( bool write );                                /* the surface's image() */
/* the surface to the top of the engine's frame; false: do it yourself. Drawing on the frame
 * afterwards makes the next one whole, unless h2displayTouched is put back. */
bool h2arenaShow( fheroes2::Image & display );
/* after h2arenaShow(): this part of the frame was drawn over, for this one time */
void h2arenaOver( int32_t x, int32_t y, int32_t w, int32_t h );
void h2arenaCursor( int32_t x, int32_t y, int32_t w, int32_t h ); /* the cursor is on the frame that goes to the picture */
/* the engine's frame to the picture; false: do it yourself */
bool h2arenaFrame( uint8_t * frame, const uint8_t * px, int32_t x, int32_t y, int32_t w, int32_t h, int32_t stride, int32_t height );

/* Memory for what lives no longer than one Redraw() of the map: taken by moving a pointer,
 * given back all at once by the next h2composeBegin(). */
void * h2scratch( size_t n );
void h2scratchFree( void * p );

template <class T>
struct h2scratchAllocator
{
    using value_type = T;
    h2scratchAllocator() = default;
    template <class U>
    h2scratchAllocator( const h2scratchAllocator<U> & )
    {}
    T * allocate( const size_t n )
    {
        return static_cast<T *>( h2scratch( n * sizeof( T ) ) );
    }
    void deallocate( T * p, size_t )
    {
        h2scratchFree( p );
    }
    bool operator==( const h2scratchAllocator & ) const
    {
        return true;
    }
    bool operator!=( const h2scratchAllocator & ) const
    {
        return false;
    }
};
