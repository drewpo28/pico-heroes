/*
 * pico-heroes2 - the music: a MIDI file player and a small FM synthesiser for it.
 *
 * Each note is one sine carrier modulated by one sine modulator (a second carrier, a few
 * cents off, for ensembles); the drums are a falling tone and noise. The patches are made
 * up here for the General MIDI program numbers: no samples, no sound bank to load.
 * It renders BLOCK frames at a time: the MIDI events and the envelopes run once a block.
 *
 * No calls out of here while it plays: core 1 runs it from SRAM (H2_SND), the MIDI bytes
 * and the patch tables are read where they are.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#ifndef H2_SND
#define H2_SND
#endif

namespace
{
namespace h2synth /* nameless outside: its functions go into one SRAM section with sound.cpp's */
{
    constexpr int RATE = 22050;
    constexpr int BLOCK = 32;
    constexpr int VOICES = 24;
    constexpr int SINE = 512;

    /* attack, decay and release in ms (decay and release: to a thousandth) */
    struct Patch
    {
        uint8_t mod;     /* modulator's frequency, halves of the note's */
        uint8_t car;     /* carrier's */
        uint8_t depth;   /* modulation index, 1/16 radian */
        uint8_t feed;    /* modulator into itself, 0..7 */
        uint16_t attack;
        uint16_t decay;
        uint8_t sustain; /* of 255 */
        uint16_t release;
        uint16_t mdecay; /* the brightness: from depth down to msustain of it */
        uint8_t msustain;
        uint8_t detune;  /* the second carrier, cents; 0: none */
        uint8_t level;   /* of 255 */
    };

    enum : uint8_t
    {
        PIANO, EPIANO, HARPSI, BELL, MARIMBA, ORGAN, REED, GUITAR, EGUITAR, DIST, BASS, VIOLIN, CELLO, PIZZ, HARP, TIMP,
        STRINGS, CHOIR, HIT, TRUMPET, HORN, BRASS, SAX, OBOE, CLARINET, FLUTE, LEAD, PAD, PLUCK, PATCHES
    };

    inline constexpr Patch patches[PATCHES] = {
        /* mod car depth feed  att   dec sus  rel  mdec msus det lev */
        { 2, 2, 24, 1, 2, 4500, 0, 350, 1200, 30, 0, 230 },      /* PIANO */
        { 2, 2, 14, 0, 2, 5000, 0, 400, 1500, 40, 4, 220 },      /* EPIANO */
        { 6, 2, 34, 2, 1, 2600, 0, 180, 1600, 90, 0, 170 },      /* HARPSI */
        { 7, 2, 30, 0, 1, 5000, 0, 1500, 2500, 50, 0, 170 },     /* BELL */
        { 8, 2, 16, 0, 1, 900, 0, 300, 150, 0, 0, 240 },         /* MARIMBA */
        { 4, 2, 14, 1, 12, 1000, 230, 120, 1000, 230, 5, 150 },  /* ORGAN */
        { 2, 2, 26, 3, 40, 1000, 220, 150, 1000, 230, 6, 150 },  /* REED */
        { 6, 2, 18, 1, 2, 2400, 0, 250, 500, 40, 0, 220 },       /* GUITAR */
        { 2, 2, 22, 2, 2, 3500, 0, 250, 1500, 90, 0, 190 },      /* EGUITAR */
        { 2, 2, 60, 5, 4, 4000, 180, 200, 3000, 200, 8, 110 },   /* DIST */
        { 2, 2, 26, 1, 3, 3000, 40, 150, 600, 40, 0, 255 },      /* BASS */
        { 2, 2, 24, 3, 70, 1000, 230, 200, 800, 190, 4, 160 },   /* VIOLIN */
        { 2, 2, 28, 3, 80, 1000, 230, 250, 900, 170, 4, 190 },   /* CELLO */
        { 2, 2, 22, 1, 2, 600, 0, 200, 200, 20, 0, 240 },        /* PIZZ */
        { 4, 2, 12, 0, 2, 2800, 0, 700, 700, 30, 0, 235 },       /* HARP */
        { 3, 2, 18, 0, 2, 1600, 0, 700, 220, 20, 0, 255 },       /* TIMP */
        { 2, 2, 20, 2, 130, 1500, 220, 420, 1500, 180, 11, 150 },/* STRINGS */
        { 2, 2, 9, 0, 150, 1500, 230, 450, 1500, 220, 12, 190 }, /* CHOIR */
        { 2, 2, 56, 4, 4, 1500, 40, 400, 700, 60, 14, 180 },     /* HIT */
        { 2, 2, 40, 1, 35, 700, 210, 130, 500, 180, 0, 165 },    /* TRUMPET */
        { 2, 2, 20, 0, 55, 900, 215, 200, 600, 160, 5, 215 },    /* HORN */
        { 2, 2, 38, 2, 40, 900, 215, 180, 600, 180, 9, 150 },    /* BRASS */
        { 2, 2, 32, 3, 30, 900, 215, 150, 700, 190, 0, 160 },    /* SAX */
        { 6, 2, 22, 1, 35, 900, 220, 120, 900, 210, 0, 170 },    /* OBOE */
        { 4, 2, 22, 0, 35, 900, 225, 130, 900, 220, 0, 185 },    /* CLARINET */
        { 2, 2, 5, 0, 50, 900, 225, 150, 900, 200, 0, 220 },     /* FLUTE */
        { 2, 2, 36, 4, 8, 1000, 220, 150, 1500, 190, 7, 130 },   /* LEAD */
        { 2, 2, 16, 1, 300, 2500, 210, 900, 3000, 150, 13, 160 },/* PAD */
        { 6, 2, 26, 1, 1, 1500, 0, 250, 500, 40, 0, 200 },       /* PLUCK */
    };

    inline constexpr uint8_t programs[128] = {
        PIANO, PIANO, PIANO, PIANO, EPIANO, EPIANO, HARPSI, HARPSI,             /* pianos */
        BELL, BELL, BELL, MARIMBA, MARIMBA, MARIMBA, BELL, PLUCK,               /* chromatic percussion */
        ORGAN, ORGAN, ORGAN, ORGAN, REED, REED, REED, REED,                     /* organs */
        GUITAR, GUITAR, EGUITAR, EGUITAR, PIZZ, DIST, DIST, BELL,               /* guitars */
        BASS, BASS, BASS, BASS, BASS, BASS, BASS, BASS,                         /* basses */
        VIOLIN, VIOLIN, CELLO, CELLO, STRINGS, PIZZ, HARP, TIMP,                /* strings */
        STRINGS, STRINGS, STRINGS, STRINGS, CHOIR, CHOIR, CHOIR, HIT,           /* ensembles */
        TRUMPET, TRUMPET, BRASS, TRUMPET, HORN, BRASS, BRASS, BRASS,            /* brass */
        SAX, SAX, SAX, SAX, OBOE, OBOE, OBOE, CLARINET,                         /* reeds */
        FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE,                 /* pipes */
        LEAD, LEAD, FLUTE, LEAD, LEAD, CHOIR, LEAD, LEAD,                       /* leads */
        PAD, PAD, PAD, CHOIR, PAD, PAD, PAD, PAD,                               /* pads */
        PAD, PAD, BELL, PAD, PAD, PAD, PAD, PAD,                                /* effects */
        PLUCK, PLUCK, PLUCK, PLUCK, MARIMBA, REED, VIOLIN, OBOE,                /* ethnic */
        BELL, BELL, MARIMBA, MARIMBA, TIMP, TIMP, TIMP, HIT,                    /* percussive */
        PLUCK, FLUTE, PAD, FLUTE, BELL, PAD, PAD, HIT,                          /* noises */
    };

    struct Drum
    {
        uint16_t hz;     /* the tone */
        uint8_t drop;    /* how far it falls: 0 stays, 255 to nothing */
        uint8_t tone;    /* levels of 255 */
        uint8_t noise;
        uint8_t bright;  /* the noise: 1 through a high-pass, 0 through a low-pass */
        uint16_t decay;  /* ms to a thousandth */
    };

    /* by note, 35..59; the rest take the nearest by kind (drumOf) */
    inline constexpr Drum drums[25] = {
        { 60, 120, 255, 10, 0, 450 },  { 65, 130, 255, 20, 0, 400 },  { 900, 60, 90, 90, 1, 90 },    /* kicks, side stick */
        { 190, 60, 130, 170, 1, 320 }, { 0, 0, 0, 200, 1, 260 },      { 210, 60, 110, 190, 1, 280 }, /* snare, clap, snare */
        { 85, 60, 230, 20, 0, 700 },   { 0, 0, 0, 110, 1, 90 },       { 100, 60, 230, 20, 0, 650 },  /* tom, closed hat, tom */
        { 0, 0, 0, 100, 1, 130 },      { 120, 60, 230, 20, 0, 600 },  { 0, 0, 0, 120, 1, 700 },      /* pedal hat, tom, open hat */
        { 145, 60, 230, 20, 0, 550 },  { 170, 60, 230, 20, 0, 500 },  { 0, 0, 0, 170, 1, 2400 },     /* toms, crash */
        { 200, 60, 230, 20, 0, 450 },  { 3100, 0, 25, 90, 1, 1500 },  { 0, 0, 0, 160, 1, 1800 },     /* tom, ride, china */
        { 2300, 0, 90, 50, 1, 900 },   { 0, 0, 0, 110, 1, 300 },      { 0, 0, 0, 150, 1, 1300 },     /* ride bell, tambourine, splash */
        { 560, 0, 150, 30, 1, 200 },   { 0, 0, 0, 170, 1, 2600 },     { 220, 0, 60, 120, 1, 700 },   /* cowbell, crash, vibraslap */
        { 3300, 0, 25, 90, 1, 1500 },                                                                /* ride */
    };

    struct Voice
    {
        const Patch * p; /* nullptr with drum: a drum */
        const Drum * drum;
        uint32_t phC, phC2, phM;
        uint32_t incC, incC2, incM;
        uint32_t age;
        int32_t env;     /* Q15 << 8 */
        int32_t menv;
        int32_t gainL, gainR; /* as the last block ended, Q15 */
        int32_t lastM;
        int32_t noiseZ;
        uint16_t kEnv, kMenv; /* a block's factor, Q16 */
        uint8_t ch, note, vel;
        uint8_t stage;   /* 0 free, 1 attack, 2 decay, 3 released */
        bool held;       /* the key is up, the pedal holds it */
    };

    struct Channel
    {
        uint8_t program, volume, expression, pan, wheel;
        bool pedal;
        int16_t bend;    /* -8192..8191 */
    };

    /* what a stopped track goes on from */
    struct Place
    {
        uint32_t at;     /* offset of the next event */
        int32_t wait;    /* ticks to it, Q8 */
        uint32_t tempo;
        uint8_t running;
        Channel ch[16];
    };

    struct Synth
    {
        int16_t sine[SINE];
        uint32_t noteInc[128];
        uint16_t loud[128];  /* velocity, volume, expression: squared, Q15 */
        int16_t panL[128];
        Voice v[VOICES];
        const uint8_t * mid; /* the event bytes, nullptr: nothing plays */
        uint32_t midLen;
        uint16_t ppqn;
        uint32_t ticksQ8;    /* a block's ticks, Q8... */
        uint32_t ticksFrac;  /* ...with what the division leaves carried over */
        bool loop;
        volatile bool ended;
        Place now;
        uint32_t ages;
        uint32_t noise;
        uint32_t lfo;

        /* ---- core 0, with the synth stopped ---- */
        void init()
        {
            for ( int i = 0; i < SINE; ++i )
                sine[i] = static_cast<int16_t>( lrintf( 32767.0f * sinf( 6.2831853f * i / SINE ) ) );
            for ( int i = 0; i < 128; ++i ) {
                noteInc[i] = static_cast<uint32_t>( 440.0 * pow( 2.0, ( i - 69 ) / 12.0 ) * 4294967296.0 / RATE );
                loud[i] = static_cast<uint16_t>( i * i * 32767 / ( 127 * 127 ) );
                panL[i] = static_cast<int16_t>( lrintf( 32767.0f * cosf( 1.5707963f * i / 127 ) ) );
            }
            noise = 0x1234567;
            mid = nullptr;
            quiet();
        }

        void quiet()
        {
            for ( Voice & x : v )
                x.stage = 0;
        }

        void resetPlace( Place & p ) const
        {
            p.at = 0;
            p.wait = -1; /* the first delta not read yet */
            p.tempo = 500000;
            p.running = 0;
            for ( Channel & c : p.ch )
                c = { 0, 100, 127, 64, 0, false, 0 };
        }

        /* a format 0 file (Music::Xmi2Mid makes them); from == nullptr: from its start */
        bool start( const uint8_t * file, uint32_t len, bool looped, const Place * from )
        {
            mid = nullptr;
            quiet();
            if ( len < 22 || file[0] != 'M' || file[1] != 'T' || file[2] != 'h' || file[3] != 'd' )
                return false;
            uint32_t at = 8 + ( uint32_t( file[4] ) << 24 | file[5] << 16 | file[6] << 8 | file[7] );
            ppqn = static_cast<uint16_t>( file[12] << 8 | file[13] );
            if ( !ppqn || ( ppqn & 0x8000 ) || at > len - 8 )
                return false;
            if ( file[at] != 'M' || file[at + 1] != 'T' || file[at + 2] != 'r' || file[at + 3] != 'k' )
                return false;
            const uint32_t n = uint32_t( file[at + 4] ) << 24 | file[at + 5] << 16 | file[at + 6] << 8 | file[at + 7];
            at += 8;
            midLen = n < len - at ? n : len - at;
            if ( from )
                now = *from;
            else
                resetPlace( now );
            loop = looped;
            ended = false;
            ticksFrac = 0;
            setTempo();
            mid = file + at;
            return true;
        }

        /* ---- from here on core 1 ---- */
        void H2_SND setTempo()
        {
            /* ticks a block, Q24 >> 16: 32 / RATE s is 1451.2 us */
            constexpr uint32_t BLOCK_US_Q4 = 16u * 1000000u * BLOCK / RATE;
            /* ppqn is up to 32767: ppqn * BLOCK_US_Q4 < 2^30 */
            const uint32_t num = ppqn * BLOCK_US_Q4;
            const uint32_t t = now.tempo ? now.tempo : 1;
            /* Q8 whole and the rest as Q16 of it, in 32-bit divisions */
            const uint32_t whole = num / t;
            uint32_t rest = num % t;
            uint32_t q = whole;
            for ( int i = 0; i < 20; ++i ) { /* 4 bits make Q8 of ticks from Q4, 16 more the fraction */
                rest <<= 1;
                q <<= 1;
                if ( rest >= t ) {
                    rest -= t;
                    q |= 1;
                }
            }
            ticksQ8 = q >> 16;
            ticksRem = q & 0xFFFF;
        }
        uint32_t ticksRem;

        uint8_t H2_SND byte()
        {
            return now.at < midLen ? mid[now.at++] : 0;
        }

        uint32_t H2_SND varlen()
        {
            uint32_t r = 0;
            for ( int i = 0; i < 4; ++i ) {
                const uint8_t b = byte();
                r = r << 7 | ( b & 0x7F );
                if ( !( b & 0x80 ) )
                    break;
            }
            return r;
        }

        static uint16_t H2_SND fade( uint32_t ms ) /* a block's factor for 60 dB in ms: 1 - ln(1000) * block / time */
        {
            const uint32_t blocks = ( ms ? ms : 1 ) * ( RATE / 100 ) / ( 10 * BLOCK ) + 1;
            const uint32_t d = 452700u / blocks; /* 6.9078 in Q16 */
            return static_cast<uint16_t>( d > 60000 ? 5536 : 65535 - d );
        }

        void H2_SND pitch( Voice & x )
        {
            const Channel & c = now.ch[x.ch];
            uint32_t inc = noteInc[x.note];
            /* the bend, +-2 semitones, and the wheel's vibrato: 2^x near 1 as 1 + x + x^2 / 2 */
            const int32_t tri = static_cast<int32_t>( ( lfo & 0x80000000u ? ~lfo : lfo ) >> 16 ) - 16384;
            const int32_t semi = c.bend * 8 + ( ( tri * c.wheel ) >> 9 ); /* Q15 */
            if ( semi ) {
                const int32_t e = ( semi * 3785 ) >> 16; /* ln 2 / 12, Q15 */
                inc += static_cast<int32_t>( inc >> 15 ) * ( e + ( ( e * e ) >> 16 ) );
            }
            x.incC = ( inc >> 1 ) * x.p->car;
            x.incM = ( inc >> 1 ) * x.p->mod;
            x.incC2 = x.incC + ( x.incC >> 15 ) * ( x.p->detune * 19u ); /* a cent is 18.9 in Q15 */
        }

        void H2_SND noteOn( uint8_t ch, uint8_t note, uint8_t vel )
        {
            Voice * x = &v[0];
            uint32_t worst = 0;
            for ( Voice & o : v ) { /* a free one, else the released, else the oldest */
                const uint32_t score = !o.stage ? ~0u : ( o.stage == 3 ? 0x40000000u : 0 ) + ( ages - o.age );
                if ( score > worst ) {
                    worst = score;
                    x = &o;
                }
            }
            *x = {};
            x->age = ages++;
            x->ch = ch;
            x->note = note;
            x->vel = vel;
            if ( ch == 9 ) {
                const int i = note < 35 ? 0 : note > 59 ? ( note < 70 ? 13 : 17 ) : note - 35;
                x->drum = &drums[i];
                x->incC = ( x->drum->hz * 194783u ); /* 2^32 / RATE */
                x->incM = x->incC;
                x->env = 32767 << 8;
                x->kEnv = fade( x->drum->decay );
                x->stage = 2;
                return;
            }
            x->p = &patches[programs[now.ch[ch].program]];
            x->menv = 32767 << 8;
            x->kEnv = fade( x->p->decay );
            x->kMenv = fade( x->p->mdecay );
            x->stage = 1;
            pitch( *x );
        }

        void H2_SND release( Voice & x )
        {
            if ( x.drum )
                return;
            x.stage = 3;
            x.held = false;
            x.kEnv = fade( x.p->release );
        }

        void H2_SND noteOff( uint8_t ch, uint8_t note )
        {
            for ( Voice & x : v ) {
                if ( x.stage && x.stage != 3 && x.ch == ch && x.note == note && !x.held ) {
                    if ( now.ch[ch].pedal )
                        x.held = true;
                    else
                        release( x );
                }
            }
        }

        void H2_SND control( uint8_t ch, uint8_t what, uint8_t val )
        {
            Channel & c = now.ch[ch];
            if ( what == 1 )
                c.wheel = val;
            else if ( what == 7 )
                c.volume = val;
            else if ( what == 10 )
                c.pan = val;
            else if ( what == 11 )
                c.expression = val;
            else if ( what == 64 ) {
                c.pedal = val >= 64;
                if ( !c.pedal )
                    for ( Voice & x : v )
                        if ( x.stage && x.ch == ch && x.held )
                            release( x );
            }
            else if ( what == 121 ) {
                c.wheel = 0;
                c.expression = 127;
                c.pedal = false;
                c.bend = 0;
            }
            else if ( what == 120 || what == 123 ) {
                for ( Voice & x : v )
                    if ( x.stage && x.ch == ch && !x.drum )
                        release( x );
            }
        }

        /* the events of this block; false: the track is over */
        bool H2_SND events()
        {
            if ( now.wait < 0 )
                now.wait = static_cast<int32_t>( varlen() << 8 );
            ticksFrac += ticksRem;
            now.wait -= static_cast<int32_t>( ticksQ8 + ( ticksFrac >> 16 ) );
            ticksFrac &= 0xFFFF;
            while ( now.wait <= 0 ) {
                if ( now.at >= midLen )
                    return false;
                uint8_t st = mid[now.at];
                if ( st & 0x80 ) {
                    ++now.at;
                    if ( st < 0xF0 )
                        now.running = st;
                }
                else
                    st = now.running;
                const uint8_t ch = st & 15;
                const uint8_t kind = st >> 4;
                if ( st == 0xFF ) {
                    const uint8_t type = byte();
                    const uint32_t n = varlen();
                    if ( type == 0x2F )
                        return false;
                    if ( n > midLen - now.at )
                        return false;
                    if ( type == 0x51 && n == 3 ) {
                        now.tempo = uint32_t( mid[now.at] ) << 16 | mid[now.at + 1] << 8 | mid[now.at + 2];
                        setTempo();
                    }
                    now.at += n;
                }
                else if ( st >= 0xF0 ) {
                    const uint32_t n = varlen();
                    if ( n > midLen - now.at )
                        return false;
                    now.at += n;
                }
                else if ( kind < 8 )
                    return false; /* no status yet: not a MIDI track */
                else {
                    const uint8_t a = byte() & 0x7F;
                    const uint8_t b = kind == 0xC || kind == 0xD ? 0 : byte() & 0x7F;
                    if ( kind == 9 && b )
                        noteOn( ch, a, b );
                    else if ( kind == 8 || kind == 9 )
                        noteOff( ch, a );
                    else if ( kind == 0xB )
                        control( ch, a, b );
                    else if ( kind == 0xC )
                        now.ch[ch].program = a;
                    else if ( kind == 0xE )
                        now.ch[ch].bend = static_cast<int16_t>( ( b << 7 | a ) - 8192 );
                }
                now.wait += static_cast<int32_t>( varlen() << 8 );
            }
            return true;
        }

        /* the envelopes a block on; the voice's level, Q15 */
        int32_t H2_SND envelope( Voice & x )
        {
            if ( x.drum ) {
                x.env = static_cast<int32_t>( ( static_cast<uint32_t>( x.env >> 8 ) * x.kEnv ) >> 8 );
                x.incC = x.incM - ( x.incM >> 15 ) * ( ( ( 32767 - ( x.env >> 8 ) ) * x.drum->drop ) >> 8 );
                if ( x.env < 32 << 8 )
                    x.stage = 0;
                return x.env >> 8;
            }
            const Patch & p = *x.p;
            if ( x.stage == 1 ) {
                x.env += ( 32767 << 8 ) / static_cast<int32_t>( 1 + p.attack * ( RATE / 50 ) / ( 20 * BLOCK ) );
                if ( x.env >= 32767 << 8 ) {
                    x.env = 32767 << 8;
                    x.stage = 2;
                }
            }
            else {
                const int32_t floor = x.stage == 2 ? p.sustain * 128 << 8 : 0;
                if ( x.env > floor )
                    x.env = floor + static_cast<int32_t>( ( static_cast<uint32_t>( ( x.env - floor ) >> 8 ) * x.kEnv ) >> 8 );
                if ( x.env < 32 << 8 )
                    x.stage = 0;
            }
            const int32_t mfloor = p.msustain * 128 << 8;
            if ( x.menv > mfloor )
                x.menv = mfloor + static_cast<int32_t>( ( static_cast<uint32_t>( ( x.menv - mfloor ) >> 8 ) * x.kMenv ) >> 8 );
            return x.env >> 8;
        }

        /* adds BLOCK frames to l and r; gain Q15. Returns false when the track has ended */
        bool H2_SND render( int32_t * l, int32_t * r, int32_t gain )
        {
            if ( !mid )
                return false;
            if ( !ended && !events() ) {
                if ( loop && now.at > 8 ) {
                    resetPlace( now );
                    setTempo();
                    for ( Voice & x : v )
                        if ( x.stage )
                            release( x );
                }
                else
                    ended = true;
            }
            lfo += static_cast<uint32_t>( 5.5 * 4294967296.0 * BLOCK / RATE );
            bool any = false;
            for ( Voice & x : v ) {
                if ( !x.stage )
                    continue;
                any = true;
                const Channel & c = now.ch[x.ch];
                const int32_t env = envelope( x );
                if ( x.p )
                    pitch( x );
                /* loudness: envelope, velocity, the channel's two volumes, the patch */
                int32_t g = ( env * loud[x.vel] ) >> 15;
                g = ( g * loud[c.volume] ) >> 15;
                g = ( g * loud[c.expression] ) >> 15;
                if ( x.p )
                    g = ( g * x.p->level ) >> 8;
                g = ( g * gain ) >> 15;
                const int32_t gl = ( g * panL[c.pan] ) >> 15;
                const int32_t gr = ( g * panL[127 - c.pan] ) >> 15;
                int32_t al = x.gainL << 8;
                int32_t ar = x.gainR << 8;
                const int32_t dl = ( ( gl << 8 ) - al ) / BLOCK;
                const int32_t dr = ( ( gr << 8 ) - ar ) / BLOCK;
                x.gainL = gl;
                x.gainR = gr;
                if ( x.drum )
                    drumBlock( x, l, r, al, ar, dl, dr );
                else
                    toneBlock( x, l, r, al, ar, dl, dr );
            }
            return any || !ended;
        }

        void H2_SND toneBlock( Voice & x, int32_t * l, int32_t * r, int32_t al, int32_t ar, int32_t dl, int32_t dr )
        {
            /* a radian is 2^32 / 2 pi of phase: the modulator's Q15 times k */
            uint32_t depth = static_cast<uint32_t>( ( x.p->depth * ( x.menv >> 8 ) ) >> 7 ) * ( 20861u / 16u ) >> 8;
            if ( x.note > 72 ) /* high notes duller: the sidebands would fold back at this rate */
                depth = depth * ( 132u - x.note ) / 60u;
            const int feed = x.p->feed;
            uint32_t pc = x.phC;
            uint32_t p2 = x.phC2;
            uint32_t pm = x.phM;
            int32_t m = x.lastM;
            const bool two = x.p->detune != 0;
            for ( int i = 0; i < BLOCK; ++i ) {
                m = sine[( pm + ( feed ? static_cast<uint32_t>( m ) << ( 9 + feed ) : 0 ) ) >> 23];
                pm += x.incM;
                const uint32_t bend = static_cast<uint32_t>( m ) * depth;
                int32_t s = sine[( pc + bend ) >> 23];
                pc += x.incC;
                if ( two ) {
                    s = ( s + sine[( p2 + bend ) >> 23] ) >> 1;
                    p2 += x.incC2;
                }
                l[i] += ( s * ( al >> 8 ) ) >> 15;
                r[i] += ( s * ( ar >> 8 ) ) >> 15;
                al += dl;
                ar += dr;
            }
            x.phC = pc;
            x.phC2 = p2;
            x.phM = pm;
            x.lastM = m;
        }

        void H2_SND drumBlock( Voice & x, int32_t * l, int32_t * r, int32_t al, int32_t ar, int32_t dl, int32_t dr )
        {
            const Drum & d = *x.drum;
            for ( int i = 0; i < BLOCK; ++i ) {
                noise = noise * 1664525u + 1013904223u;
                const int32_t w = static_cast<int32_t>( noise ) >> 17; /* Q14 */
                x.noiseZ += ( w - x.noiseZ ) >> 2;
                const int32_t n = d.bright ? w - x.noiseZ : x.noiseZ * 2;
                const int32_t s = ( sine[x.phC >> 23] * d.tone + 2 * n * d.noise ) >> 8;
                x.phC += x.incC;
                l[i] += ( s * ( al >> 8 ) ) >> 15;
                r[i] += ( s * ( ar >> 8 ) ) >> 15;
                al += dl;
                ar += dr;
            }
        }
    };
}
}
