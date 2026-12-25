/*
 * pico-heroes2 - where core 0's time goes (perf.cpp): once a second a line on the
 * console and the figures on the screen (display.cpp draws them, F12 toggles).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

void h2perfIdle( uint32_t us );                  /* the engine asleep (h2delay) */
void h2perfCopy( uint32_t us );                  /* a frame copied to the picture */
void h2perfFile( uint32_t us, uint32_t bytes );  /* the game's files read or written */
uint32_t h2perfNow();
void h2perfMap( uint32_t startedUs );            /* the adventure map drawn, begun at h2perfNow() */
void h2perfFlush( uint32_t startedUs );          /* of that, making the cells (compose.cpp) */
void h2perfCell( int how );                      /* a cell: 0 left as it was, 1 moved, 2 made */
void h2perfTick();                               /* often, from core 0: the second's report */
void h2perfShow( bool on );
bool h2perfShown();
void h2perfToggle();                             /* the figures on the screen on or off */
