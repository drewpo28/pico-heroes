/*
 * pico-heroes2 - the sound (sound.cpp): mixed by core 1 in its idle time.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

void h2soundPump();                  /* core 1, over and over: fills the output's ring */
void h2soundFreed( const void * p ); /* core 0: this block goes back to the heap: not played any more */
bool h2soundPlays( const void * p ); /* core 0: does a channel or the music play from this block? */
void h2soundStats( uint32_t & mixUs, uint32_t & dry ); /* since the last call: core 1's time in it, times the ring ran dry */

/* The sound's output: the board's own (a DAC or PWM), or the HDMI cable. Any time, before
 * Audio::Init() too; switching to HDMI blanks the picture for a moment, as the monitor has to
 * take the link anew. DEL held at power-on (murr-sdk) goes back to the board's own. */
bool h2soundHasHdmi();
bool h2soundHdmi();
const char * h2soundName(); /* the output in use */
void h2soundSetHdmi( bool on );
bool h2soundLostHdmi(); /* once, after HDMI was asked for and DEL took it away: to be saved */
