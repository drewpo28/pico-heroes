/*
 * pico-heroes - the films of Heroes IV: data/movies.h4r, Bink of the kind "BIKi", pictures in blocks of 8 x 8 and sound.
 *
 * Written after FFmpeg's description of the format in code (libavcodec/bink.c, binkdsp.c, binkaudio.c, libavformat/bink.c, by
 * Konstantin Shishkov, Peter Ross and others, LGPL-2.1-or-later); the numbers in filmdata.h are from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    class Film
    {
    public:
        static constexpr int WIDEST = 800, MOST_SOUND = 4096;
        static void from( const char * folder ); /* where movies.h4r is; without it no film opens */
        static bool there( const char * name );  /* "win_battle_intro" */

        ~Film()
        {
            close();
        }
        /* the canvas is used while next() works. false: lastError */
        bool open( const char * name, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r;
        }
        int width() const
        {
            return _w;
        }
        int height() const
        {
            return _h;
        }
        int pictures() const
        {
            return _n;
        }
        int at() const /* the one that is seen now; -1: none yet */
        {
            return _at;
        }
        uint32_t whenUs( const int picture ) const /* since the first one */
        {
            return static_cast<uint32_t>( static_cast<uint64_t>( picture ) * _den * 1000000 / _num );
        }
        bool next(); /* false: that was the last one, or the file is broken (then lastError is not nullptr) */
        bool ahead(); /* one more picture is read and its sound is there, long before next() makes it; false: no room, or there are no more */
        int read() const; /* how many were read */
        void again(); /* from the first one; what is seen stays till next() */
        /* four pixels of five, as everything of the game is here: the corner in the screen's pixels */
        void draw( const Canvas & c, int x, int y ) const;
        void paint( uint8_t * screen, const Box & where, int x, int y ) const; /* the same in the palette's colours, at once */
        Box box( const int x, const int y ) const
        {
            return { x, y, x + _w * 4 / 5, y + _h * 4 / 5 };
        }

        Box changed( int x, int y ) const; /* by the last next() */
        void paintNew( uint8_t * screen, const Box & where, int x, int y ); /* paint(), of what changed since the last time only */

        /* the colours of all films, 256 for each, are found once and kept in a file. It takes some minutes; false: lastError, none is there then */
        static bool learn( const char * file, uint16_t * canvas, void ( *told )( int done, int all ) );
        static bool count( const char * name, uint32_t weight ); /* into the palette that is counted now */

        /* the sound of the picture that was read last: 22050 a second, left and right by turns */
        const int16_t * sound( int & frames ) const;
        struct Took
        {
            uint32_t readUs, soundUs, pictureUs, bytes;
        };
        Took took() const; /* the last next(), and the last ahead() */
        static Took all; /* of every film since the start; bytes: how many pictures */
        const uint8_t * look( int plane, int & wide, int & high ) const; /* the light and the two colours as they are: for the test */

    private:
        struct Rest;
        bool plane( int which );
        void hear( const uint8_t * p, uint32_t n );
        void colours() const;
        Rest * _r = nullptr;
        int _w = 0, _h = 0, _n = 0, _at = -1;
        uint32_t _num = 1, _den = 1;
    };

    /* one that is seen while something else goes on: a first film and one that goes round after it, each may be nullptr. With their sound */
    class Reel
    {
    public:
        bool open( const char * first, const char * round, uint16_t * canvas ); /* false: neither is there */
        void close();
        bool is() const
        {
            return film.is();
        }
        bool step( uint32_t ms ); /* true: there is another picture. The canvas is used */
        bool over() const /* nothing more comes */
        {
            return _over;
        }
        Box changed( const int x, const int y ) const /* since the last picture that was seen; its corner on the screen */
        {
            return _changed.moved( x, y );
        }
        Film film;
        uint32_t late = 0, worst = 0; /* pictures nobody saw; us for one, for tests */

    private:
        const char * _round = nullptr;
        uint16_t * _canvas = nullptr;
        bool hears(); /* reads ahead; false: nothing was read */
        uint32_t _from = 0;
        uint64_t _heard = 0; /* frames of sound since the first picture */
        Box _changed = {};
        bool _began = false, _over = false, _goesRound = false;
    };

    /* over the whole screen, in a frame of the game */
    class Cinema
    {
    public:
        static bool prepare( Pack & p );
        /* the logos have another frame. Counts its colours: between paletteBegin() and paletteEnd() */
        enum Frame : uint8_t { LOGO, PROLOGUE, NONE };
        bool open( Pack & p, const char * name, Frame f, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        bool step( uint32_t ms ); /* false: it is over */
        const Reel & reel() const
        {
            return _reel;
        }
        uint32_t paintUs = 0; /* all pictures since open(): for tests */

    private:
        static constexpr int SIDES = 4;
        struct Room
        {
            Part side[SIDES];
        };
        void draw( const Canvas & c ) const;
        Room * _r = nullptr;
        Reel _reel;
        Box _at = {}, _free = {};
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
    };
}
