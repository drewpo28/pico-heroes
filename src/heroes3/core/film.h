/*
 * pico-heroes3 - the original's films (Smacker): a file of its own in the folder of the archives, or one in VIDEO.VID.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"
#include "mp3.h"

namespace h3
{
    class Film
    {
    public:
        static constexpr int ROW = 20, ROWS = 32;
        int w = 0, h = 0, frames = 0, ms = 0; /* ms: a frame's time */
        uint8_t * px = nullptr;               /* a byte a pixel */
        uint8_t rgb[256][3];
        int16_t from[ROWS], to[ROWS]; /* what next() changed in each ROW rows of pixels: from <= x < to */
        bool fresh;                   /* next() changed the colours */

        bool open( const char * dir, const char * name ); /* the first frame is there after next(); false: no such film, or no memory: lastError */
        bool next();                                      /* false: there are no more, or the file is spoiled */
        void again() /* from the beginning; after the last frame a round film has a small one that leads to the first */
        {
            _around = _round && _at == frames;
            if ( !_around )
                _at = 0;
        }
        void drop();
        const Pipe & sound() const { return _pipe; } /* size 0: it has none that this can play */

    private:
        struct Tree
        {
            uint32_t * node;  /* a branch: BRANCH | its right one, the left one follows it; a leaf: a value, or LAST | which of the last three */
            uint32_t * quick; /* where the next 8 bits lead: a node << 4 | how many of them it takes */
            uint32_t size;
            uint16_t last[3];
        };
        struct Bits;
        File * _file = nullptr;
        uint32_t _data = 0; /* where the first frame lies */
        uint32_t * _size = nullptr;
        uint8_t * _type = nullptr;
        uint8_t * _chunk = nullptr;
        uint32_t _room = 0, _where = 0;
        int _at = 0;
        bool _round = false, _around = false;
        Tree _tree[4] = {};
        Pipe _pipe; /* 16 bits, stereo, at SOUND_RATE */
        bool _packed = false, _heard = false;

        bool head( uint32_t at, uint32_t bytes );
        static bool plant( Tree & t, Bits & b, uint32_t bytes );
        static uint32_t pick( Tree & t, Bits & b );
        void heard( const uint8_t * p, uint32_t n );
        bool picture( const uint8_t * p, uint32_t n );
    };
}
