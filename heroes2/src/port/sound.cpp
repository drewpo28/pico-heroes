/*
 * pico-heroes2 - the engine's Audio, Mixer and Music (engine/audio.h) without SDL.
 *
 * Core 1 mixes in its idle time, so the sound goes on while the engine loads a map: up to
 * 32 channels of WAV data and the MIDI music (synth.h) into murr-sdk's ring, 22050 Hz
 * stereo; the ring's DMA interrupt is core 0's. HDMI takes 44100: each frame and the mean
 * of it and the next; the ring is then emptied by the picture's line interrupt. All that core 1 runs is in SRAM; it reads
 * the samples and the MIDI file where they lie in PSRAM.
 *
 * The two cores: core 0 clears a channel's `on`, waits while core 1 is inside a block
 * (`mixing`) and is then alone with the channel; a set `on` hands it over. Nothing is
 * copied: a block of memory given back to the heap is taken off its channel first
 * (h2soundFreed, from heap.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "audio.h"
#include "dir.h"
#include "frank/audio.h"
#include "frank/video.h"
#include "h2display.h"
#include "h2sound.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define H2_SND __attribute__( ( noinline, section( ".time_critical.h2snd" ) ) )
#include "synth.h"

namespace
{
    constexpr int CHANNELS = 32;
    constexpr int BLOCK = h2synth::BLOCK;
    constexpr int32_t SFX_GAIN = 20000;   /* Q15, at full volume: a few at once before the clip */
    constexpr int32_t MUSIC_GAIN = 14000;

    struct Channel
    {
        const uint8_t * block; /* the WAV, as the engine holds it */
        const uint8_t * data;
        uint32_t frames;
        uint32_t pos;
        uint32_t frac; /* Q16 */
        uint32_t step;
        int32_t left;  /* Q15 */
        int32_t right;
        uint8_t channels;
        uint8_t bytes; /* a sample's */
        bool loop;
        volatile bool on;
    };

    Channel chan[CHANNELS];
    int channelsWanted = 8;
    h2synth::Synth synth;

    volatile bool ready;   /* the output runs */
    volatile bool twice;   /* at 44100 Hz */
    bool hdmiWanted;
    uint32_t lastOut;      /* core 1: the frame before, for the one between */
    volatile bool mixing;  /* core 1 is inside a block */
    volatile bool muted;
    volatile int32_t sfxVolume = 32767; /* Q15 */
    volatile int32_t musicVolume = 32767;
    volatile bool musicOn;
    volatile int32_t musicFade; /* Q15 << 8 */
    int32_t fadeStep = 32767 << 8;
    bool opened;           /* Audio::Init() was here */
    const uint8_t * musicBlock;

    volatile uint32_t mixUs;
    volatile uint32_t dry;

    struct Track
    {
        const uint8_t * data;
        uint32_t size;
        bool stopped; /* there is a place to go on from */
        h2synth::Place place;
    };
    std::map<uint64_t, Track> tracks;
    Track * current;
    bool currentResumes;

    /* the engine's own curve (engine/audio.cpp): percent to a linear Q15 */
    int32_t volumeOf( const int percent )
    {
        if ( percent <= 0 )
            return 0;
        if ( percent >= 100 )
            return 32767;
        return static_cast<int32_t>( ( std::exp( std::log( 11.0f ) * percent / 100 ) - 1 ) / 10 * 32767 );
    }

    /* core 1 is out of the block it was in, and the next one sees what was written before */
    void waitMixer()
    {
        __dmb();
        while ( mixing )
            tight_loop_contents();
        __dmb();
    }

    /* angle: clockwise from the front; distance: 0 here .. 255 not heard */
    void place( Channel & c, const int16_t angle, const uint8_t distance )
    {
        int a = angle % 360;
        if ( a < 0 )
            a += 360;
        const int side = a <= 90 ? a : a <= 270 ? 180 - a : a - 360; /* -90 left .. 90 right */
        const int32_t level = ( 255 - distance ) * 32767 / 255;
        c.left = side > 0 ? level * ( 90 - side ) / 90 : level;
        c.right = side < 0 ? level * ( 90 + side ) / 90 : level;
    }

    uint32_t le( const uint8_t * p, const int n )
    {
        uint32_t v = 0;
        for ( int i = n; i-- > 0; )
            v = v << 8 | p[i];
        return v;
    }

    void stopMusic()
    {
        if ( !current )
            return;
        musicOn = false;
        waitMixer();
        if ( currentResumes && !synth.ended ) {
            current->place = synth.now;
            current->stopped = true;
        }
        else
            current->stopped = false;
        synth.mid = nullptr;
        musicBlock = nullptr;
        current = nullptr;
    }

    void startMusic( Track & t, const Music::PlaybackMode mode )
    {
        stopMusic();
        const bool resume = mode == Music::PlaybackMode::RESUME_AND_PLAY_INFINITE;
        if ( !synth.start( t.data, t.size, mode != Music::PlaybackMode::PLAY_ONCE, resume && t.stopped ? &t.place : nullptr ) ) {
            printf( "h2: this music is not a MIDI file\n" );
            return;
        }
        current = &t;
        currentResumes = resume;
        musicBlock = t.data;
        musicFade = 0;
        __dmb();
        musicOn = true;
    }

    void openOutput()
    {
        h2displayHold( true ); /* core 1 out of the ring */
        const bool hdmi = hdmiWanted && frank_audio_available( FRANK_AUDIO_HDMI );
        ready = false;
        twice = hdmi;
        if ( hdmi )
            ready = frank_audio_switch( FRANK_AUDIO_HDMI, h2synth::RATE * 2 ) >= 0;
        if ( !ready ) {
            twice = false;
            /* where the board has a DAC for sure, no probe for one */
#if defined( FRANK_AUDIO_I2S_DAC_PCM5100A )
            ready = frank_audio_switch( FRANK_AUDIO_I2S, h2synth::RATE ) >= 0;
#else
            ready = frank_audio_switch( FRANK_AUDIO_AUTO, h2synth::RATE ) >= 0;
#endif
        }
        h2displayHold( false );
        printf( "h2: sound %s\n", ready ? frank_audio_name() : "none" );
    }

    /* ---- core 1 ---- */
    void H2_SND mixChannel( Channel & c, int32_t * l, int32_t * r, const int32_t gain )
    {
        const int32_t gl = ( c.left * gain ) >> 15;
        const int32_t gr = ( c.right * gain ) >> 15;
        const uint8_t * d = c.data;
        const uint32_t size = c.channels * c.bytes;
        uint32_t pos = c.pos;
        uint32_t frac = c.frac;
        for ( int i = 0; i < BLOCK; ++i ) {
            const uint8_t * p = d + pos * size;
            int32_t a;
            int32_t b;
            if ( c.bytes == 1 ) {
                a = ( p[0] - 128 ) << 8;
                b = c.channels == 2 ? ( p[1] - 128 ) << 8 : a;
            }
            else {
                a = static_cast<int16_t>( p[0] | p[1] << 8 );
                b = c.channels == 2 ? static_cast<int16_t>( p[2] | p[3] << 8 ) : a;
            }
            l[i] += ( a * gl ) >> 15;
            r[i] += ( b * gr ) >> 15;
            frac += c.step;
            pos += frac >> 16;
            frac &= 0xFFFF;
            if ( pos >= c.frames ) {
                if ( !c.loop ) {
                    c.on = false;
                    break;
                }
                pos = 0;
            }
        }
        c.pos = pos;
        c.frac = frac;
    }

    /* above 3/4 of full scale the peaks are pressed together */
    inline int32_t soft( int32_t v )
    {
        constexpr int32_t KNEE = 24576;
        if ( v > KNEE )
            v = KNEE + ( ( v - KNEE ) >> 2 );
        else if ( v < -KNEE )
            v = -KNEE + ( ( v + KNEE ) >> 2 );
        return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
    }
}

void H2_SND h2soundPump()
{
    if ( !ready )
        return;
    uint32_t room = frank_audio_free();
    const uint32_t need = twice ? BLOCK * 2 : BLOCK;
    if ( room < need )
        return;
    const uint32_t t0 = time_us_32();
    if ( room >= FRANK_AUDIO_RING )
        ++dry;
    for ( int n = 0; n < 8 && room >= need; ++n, room -= need ) {
        int32_t l[BLOCK];
        int32_t r[BLOCK];
        uint32_t out[BLOCK * 2];
        for ( int i = 0; i < BLOCK; ++i )
            l[i] = r[i] = 0;

        mixing = true;
        __dmb();
        const int32_t sfx = muted ? 0 : ( sfxVolume * SFX_GAIN ) >> 15;
        for ( Channel & c : chan )
            if ( c.on )
                mixChannel( c, l, r, sfx );
        if ( musicOn ) {
            int32_t fade = musicFade + fadeStep;
            if ( fade > 32767 << 8 )
                fade = 32767 << 8;
            musicFade = fade;
            const int32_t gain = muted ? 0 : ( ( ( musicVolume * MUSIC_GAIN ) >> 15 ) * ( fade >> 8 ) ) >> 15;
            if ( !synth.render( l, r, gain ) )
                musicOn = false;
        }
        __dmb();
        mixing = false;

        uint32_t was = lastOut;
        uint32_t * o = out;
        for ( int i = 0; i < BLOCK; ++i ) {
            const int32_t a = soft( l[i] );
            const int32_t b = soft( r[i] );
            if ( twice )
                *o++ = static_cast<uint16_t>( ( static_cast<int16_t>( was ) + a ) / 2 )
                       | static_cast<uint32_t>( ( static_cast<int16_t>( was >> 16 ) + b ) / 2 ) << 16;
            was = static_cast<uint16_t>( a ) | static_cast<uint32_t>( b ) << 16;
            *o++ = was;
        }
        lastOut = was;
        frank_audio_write( out, need );
    }
    mixUs = mixUs + ( time_us_32() - t0 );
}

/* ---- core 0 ---- */
void h2soundFreed( const void * p )
{
    for ( Channel & c : chan ) {
        if ( c.on && c.block == p ) {
            c.on = false;
            waitMixer();
        }
    }
    if ( musicBlock && musicBlock == p )
        stopMusic();
}

bool h2soundPlays( const void * p )
{
    for ( const Channel & c : chan )
        if ( c.on && c.block == p )
            return true;
    return musicBlock && musicBlock == p;
}

void h2soundStats( uint32_t & us, uint32_t & dryTimes )
{
    static uint32_t lastUs;
    static uint32_t lastDry;
    const uint32_t u = mixUs;
    const uint32_t d = dry;
    us = u - lastUs;
    dryTimes = d - lastDry;
    lastUs = u;
    lastDry = d;
}

bool h2soundHasHdmi()
{
    return frank_audio_available( FRANK_AUDIO_HDMI );
}

const char * h2soundName()
{
    return frank_audio_name();
}

bool h2soundHdmi()
{
    return hdmiWanted;
}

void h2soundSetHdmi( const bool on )
{
    if ( on == hdmiWanted )
        return;
    hdmiWanted = on;
    if ( opened )
        openOutput();
}

bool h2soundLostHdmi()
{
    if ( !hdmiWanted || !frank_video_dvi_forced() )
        return false;
    hdmiWanted = false; /* murr-sdk has the board's own output on already, at 44100 Hz */
    return true;
}

namespace Audio
{
    void Init()
    {
        if ( opened )
            return;
        synth.init();
        openOutput();
        opened = true;
    }

    void Quit()
    {
        Mixer::Stop();
        stopMusic();
    }

    void Mute()
    {
        muted = true;
    }

    void Unmute()
    {
        muted = false;
    }

    bool isValid()
    {
        return ready;
    }
}

namespace Mixer
{
    void SetChannels( const int num )
    {
        channelsWanted = std::clamp( num, 1, CHANNELS );
    }

    int getChannelCount()
    {
        return ready ? channelsWanted : 0;
    }

    int Play( const uint8_t * ptr, const uint32_t size, const bool loop, const std::optional<std::pair<int16_t, uint8_t>> position )
    {
        /* the engine's WAV headers are always the plain 44 bytes */
        if ( !ready || !ptr || size <= 44 || le( ptr, 4 ) != 0x46464952 )
            return -1;
        const uint32_t channels = le( ptr + 22, 2 );
        const uint32_t rate = le( ptr + 24, 4 );
        const uint32_t bits = le( ptr + 34, 2 );
        if ( ( channels != 1 && channels != 2 ) || ( bits != 8 && bits != 16 ) || rate < 4000 || rate > 96000 ) {
            printf( "h2: a sound of %u channels, %u bits, %u Hz\n", static_cast<unsigned>( channels ), static_cast<unsigned>( bits ),
                    static_cast<unsigned>( rate ) );
            return -1;
        }
        const uint32_t frames = ( size - 44 ) / ( channels * bits / 8 );
        if ( !frames )
            return -1;

        for ( int i = 0; i < channelsWanted; ++i ) {
            Channel & c = chan[i];
            if ( c.on )
                continue;
            waitMixer(); /* core 1 ended it by itself: out of its last block? */
            c.block = ptr;
            c.data = ptr + 44;
            c.frames = frames;
            c.pos = 0;
            c.frac = 0;
            c.step = ( rate << 15 ) / h2synth::RATE << 1;
            c.channels = static_cast<uint8_t>( channels );
            c.bytes = static_cast<uint8_t>( bits / 8 );
            c.loop = loop;
            if ( position )
                place( c, position->first, position->second );
            else
                place( c, 0, 0 );
            __dmb();
            c.on = true;
            return i;
        }
        return -1;
    }

    void setVolume( const int volumePercentage )
    {
        sfxVolume = volumeOf( volumePercentage );
    }

    void setPosition( const int channelId, const int16_t angle, const uint8_t distance )
    {
        if ( channelId >= 0 && channelId < CHANNELS )
            place( chan[channelId], angle, distance );
    }

    void Stop( const int channelId )
    {
        for ( int i = 0; i < CHANNELS; ++i )
            if ( channelId < 0 || i == channelId )
                chan[i].on = false;
        waitMixer();
    }

    bool isPlaying( const int channelId )
    {
        return channelId >= 0 && channelId < CHANNELS && chan[channelId].on;
    }
}

namespace Music
{
    bool Play( const uint64_t musicUID, const PlaybackMode playbackMode )
    {
        const auto it = tracks.find( musicUID );
        if ( !ready || it == tracks.end() )
            return false;
        startMusic( it->second, playbackMode );
        return true;
    }

    /* v is the engine's cache of MIDI files, which keeps it: no copy */
    void Play( const uint64_t musicUID, const std::vector<uint8_t> & v, const PlaybackMode playbackMode )
    {
        if ( !ready || v.empty() )
            return;
        Track & t = tracks[musicUID];
        t = {};
        t.data = v.data();
        t.size = static_cast<uint32_t>( v.size() );
        startMusic( t, playbackMode );
    }

    void Play( const uint64_t, const std::string & file, const PlaybackMode )
    {
        printf( "h2: %s: no player for music files\n", file.c_str() );
    }

    void setVolume( const int volumePercentage )
    {
        musicVolume = volumeOf( volumePercentage );
    }

    void SetFadeInMs( const int timeMs )
    {
        const int blocks = std::max( 1, timeMs * h2synth::RATE / 1000 / BLOCK );
        fadeStep = ( 32767 << 8 ) / blocks + 1;
    }

    void Stop()
    {
        stopMusic();
    }

    bool isPlaying()
    {
        return musicOn;
    }

    void setMidiSoundFonts( const ListFiles & ) {}
    void setMidiTimidityCfg( const std::string & ) {}
}
