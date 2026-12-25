/*
 * pico-heroes3 - the music: MPEG 1 layer III at 44100 Hz, played at 22050.
 *
 * Only the lower half of the frequencies is computed, by a synthesis of 16 bands instead of 32: half
 * the work and half the memory (6.5 KB), and the game's sounds are at 22050 Hz as well. What the
 * game's files do not have is not here: other rates, free format, the intensity stereo.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <atomic>
#include <cstdint>

namespace h3
{
    /* bytes from one core to the other */
    struct Pipe
    {
        uint8_t * ring = nullptr;
        uint32_t size = 0;                  /* a power of two */
        std::atomic<uint32_t> put{ 0 }, got{ 0 }; /* bytes since the start */
        std::atomic<bool> last{ false };    /* no more will come */
        uint32_t has() const
        {
            return put.load( std::memory_order_acquire ) - got.load( std::memory_order_relaxed );
        }
        uint32_t room() const
        {
            return size - ( put.load( std::memory_order_relaxed ) - got.load( std::memory_order_acquire ) );
        }
        uint8_t at( const uint32_t i ) const /* from what comes next */
        {
            return ring[( got.load( std::memory_order_relaxed ) + i ) & ( size - 1 )];
        }
        void took( const uint32_t n )
        {
            got.store( got.load( std::memory_order_relaxed ) + n, std::memory_order_release );
        }
    };

    class Mp3
    {
    public:
        static constexpr int FRAMES = 16; /* of one go */
        void start();
        /* adds FRAMES of sound, level: 65536 as it is. false: nothing came through the pipe in time, or its end */
        bool play( Pipe & p, int32_t * left, int32_t * right, float level );

    private:
        static constexpr int BANDS = 16, SLOTS = 18, KEPT = 342; /* values of a granule; the bands of values below 288 end there */
        struct Granule
        {
            uint16_t bits, pairs;
            uint8_t gain, squeeze, block, table[3], region[3], low[3], ones, reuse;
            bool mixed, preflag, coarse;
        };
        struct Bits;

        float _value[2][KEPT];              /* a granule's: 18 of each band */
        float _over[2][BANDS * 9];          /* what the last one leaves to the next */
        float _slot[2][16][BANDS];          /* the last 16 slots after the transform */
        uint8_t _scale[2][40];              /* for a frame's second granule, which may take them again */
        Granule _granule[2][2];
        int _next = SLOTS;                  /* the slot to be played */
        int _which = 2;                     /* the granule after this one */
        int _channels = 2, _reserve = 0, _bytes = 0, _at = 0; /* _at: in bits */
        uint32_t _newest = 0;
        bool _good = false, _middle = false;

        bool frame( Pipe & p );
        void granule( int g );
        void values( Bits & b, const Granule & g, float * to, const float * scale, int end );
        void bands( Bits & b, const Granule & g, uint8_t * scale, float * to, bool second ) const;
        void slot( int c, const float * from, float * to, float level );
    };
}
