/*
 * pico-heroes2 - what the patched engine asks of the port: the sprite cache,
 * the frame and the clock. host/h2mem.cpp is the bench's implementation.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>

/* Big tables that must not take SRAM (the SDK's section, zeroed at boot) */
#ifdef PICO_ON_DEVICE
#define H2_PSRAM_BSS __attribute__( ( section( ".psram_bss" ) ) )
#else
#define H2_PSRAM_BSS
#endif

namespace fheroes2
{
    class Image;
}

/* The image's pixels become evictable: they may move or go to the card
 * whenever something is allocated, and come back in h2pgTouch(). A pointer
 * from image() or transform() lives until the next image is touched. */
void h2pgRegister( fheroes2::Image & img );
void h2pgDrop( uint32_t & slot );                          /* pixels gone for good; slot = 0 */
void h2pgTouch( uint32_t slot, bool write );               /* pixels wanted now */
void h2pgMoved( uint32_t slot, fheroes2::Image * now );    /* the Image object itself moved */

/* a finished 8-bit frame (w x h); only x, y, rw, rh in it changed since the last one */
void h2frame( const uint8_t * px, int w, int h, int x, int y, int rw, int rh );
void h2palette( const uint8_t * rgb768 );
void h2delay( uint32_t ms );

/* memcpy() for the pixels: 3 times as fast from PSRAM to PSRAM (compose.cpp) */
#ifdef PICO_ON_DEVICE
void h2copy( void * to, const void * from, size_t n );
#else
#include <cstring>
inline void h2copy( void * to, const void * from, size_t n )
{
    memcpy( to, from, n );
}
#endif

/* host bench only (H2_BENCH) */
void h2aggRead( const char * name, size_t n );
