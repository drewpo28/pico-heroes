/*
 * pico-heroes - see speaker.h. After pico-heroes2's sound.cpp: the second core mixes in its idle
 * time into the driver's ring, whose DMA interrupt is the first core's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "speaker.h"

#include <cstdio>

#include "../core/sound.h"
#include "frank/audio.h"
#include "frank/video.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace
{
    volatile bool ready, twice, held, inside;
    volatile uint32_t spent, dry;
    void ( *mixer )( int16_t * );
}

void speakerHold( const bool on )
{
    held = on;
    __dmb();
    while ( on && inside )
        tight_loop_contents();
}

bool speakerHasHdmi()
{
    return frank_audio_available( FRANK_AUDIO_HDMI );
}

const char * speakerName()
{
    return ready ? frank_audio_name() : "none";
}

void speakerStart( const bool hdmi, void ( *const mix )( int16_t * ) )
{
    speakerHold( true );
    mixer = mix;
    ready = twice = false;
    if ( hdmi && speakerHasHdmi() )
        ready = twice = frank_audio_switch( FRANK_AUDIO_HDMI, h3::SOUND_RATE * 2 ) >= 0;
    if ( !ready ) {
#if defined( FRANK_AUDIO_I2S_DAC_PCM5100A ) /* a DAC for sure: no probe for one */
        ready = frank_audio_switch( FRANK_AUDIO_I2S, h3::SOUND_RATE ) >= 0;
#else
        ready = frank_audio_switch( FRANK_AUDIO_AUTO, h3::SOUND_RATE ) >= 0;
#endif
    }
    speakerHold( false );
    printf( "h3: sound %s\n", speakerName() );
}

void __not_in_flash_func( speakerPump )()
{
    if ( !ready || held )
        return;
    constexpr uint32_t BLOCK = h3::SOUND_BLOCK;
    const uint32_t room = frank_audio_free(), need = twice ? BLOCK * 2 : BLOCK;
    if ( room < need )
        return;
    inside = true;
    __dmb();
    if ( !held ) {
        const uint32_t t = time_us_32();
        if ( room >= FRANK_AUDIO_RING )
            dry = dry + 1;
        uint32_t frames[BLOCK];
        mixer( reinterpret_cast<int16_t *>( frames ) );
        if ( twice ) { /* each frame after the mean of it and the one before */
            static uint32_t was;
            uint32_t out[BLOCK * 2];
            for ( uint32_t i = 0; i < BLOCK; ++i ) {
                const uint32_t f = frames[i];
                out[2 * i] = static_cast<uint16_t>( ( static_cast<int16_t>( was ) + static_cast<int16_t>( f ) ) / 2 )
                             | static_cast<uint32_t>( ( static_cast<int16_t>( was >> 16 ) + static_cast<int16_t>( f >> 16 ) ) / 2 ) << 16;
                out[2 * i + 1] = was = f;
            }
            frank_audio_write( out, BLOCK * 2 );
        }
        else
            frank_audio_write( frames, BLOCK );
        spent = spent + ( time_us_32() - t );
    }
    __dmb();
    inside = false;
}

void speakerStats( uint32_t & us, uint32_t & dryTimes )
{
    static uint32_t lastUs, lastDry;
    const uint32_t u = spent, d = dry;
    us = u - lastUs;
    dryTimes = d - lastDry;
    lastUs = u;
    lastDry = d;
}
