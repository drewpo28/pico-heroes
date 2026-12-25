/*
 * pico-heroes2 - the picture (display.cpp): what main() starts, and its overlays.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

/* 640x480 on the board's output, core 1 scanning out. Before the engine allocates:
 * the PIO back-end takes 24 KB of the SRAM heap here. */
bool h2displayStart();

/* The engine asleep (false) or at work (true): at work and no frame shown for a
 * while, the memory card icon is lit until the next frame. */
void h2displayBusy( bool on );
/* The card is about to be read or written: the icon is lit for half a second */
void h2displayCard( bool write );

/* The icon wanted at all; the brightness, 1 to 9, 5: the game's own colours */
void h2displaySetIcon( bool on );
bool h2displayIcon();
void h2displaySetBrightness( int level );
int h2displayBrightness();

/* Two lines on a black screen before the engine draws; nullptr: black again */
void h2displayNotice( const char * what, const char * more );

void h2osdShow( bool on ); /* the bar with the figures (h2bar.h), F12 */
const uint8_t * h2picture( int x, int y ); /* for compose.cpp: what is on the screen */

/* Core 1 kept from reading the flash and the PSRAM (the sound's mixing): it is out of them
 * when this returns. The picture goes on, from SRAM. */
void h2displayHold( bool on );
