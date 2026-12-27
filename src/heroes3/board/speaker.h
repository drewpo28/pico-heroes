/* pico-heroes - the sound's way out: murr-sdk's I2S, PWM or HDMI at 22050 Hz (HDMI at 44100). SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <cstdint>

namespace h3
{
    void soundMix( int16_t * frames );
}
void speakerStart( bool hdmi, void ( *mix )( int16_t * ) = h3::soundMix ); /* or changes the output; mix: 64 frames, left and right */
bool speakerHasHdmi();
const char * speakerName(); /* the output in use */
void speakerHold( bool on ); /* on: the second core is out of the mixing, and stays so */
void speakerPump();          /* the second core, over and over in its idle time */
void speakerStats( uint32_t & us, uint32_t & dry ); /* since the last call: the second core's time in it, times the ring ran dry */
