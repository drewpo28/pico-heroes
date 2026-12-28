/*
 * pico-heroes - see h4.h: what is seen while something is loaded (loading.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* the main menu's picture in the screen's size, kept till it is dropped; nullptr: there is none (without the additions), or no memory */
    const uint16_t * menuPicture( const Store & s );
    void menuPictureDrop();

    /* A picture with the game's own bar below it. It is drawn once, with its palette; afterwards only the bar and the words change, so that
     * another palette may be counted meanwhile: words() before paletteBegin(), step() at any time. */
    class Loading
    {
    public:
        static constexpr int PICTURES = 75;
        /* before a map: one of the campaigns' pictures; MENU: the main menu's */
        static constexpr int MENU = -1;
        bool open( Pack & p, int which, uint8_t * screen, uint16_t * canvas ); /* nothing is on the screen yet */
        void count(); /* the colours; then paletteEnd( true ) */
        void all();
        void words( const char * title, const char * more );
        void step( uint32_t done, uint32_t all ); /* of the part that part() began */
        void part( int from, int to );            /* by 100 */
        void close();
        bool lighter(); /* most of the menu's picture is given up: it stays on the screen. false: there is nothing to give */
        bool is() const
        {
            return _r != nullptr;
        }
        static const char * name( int which );
        static int of( const char * name ); /* a campaign's map knows its own; -1 */
        /* for tests */
        int filled() const
        {
            return _done;
        }

    private:
        struct Room
        {
            Part picture, bar;
            char title[80], more[80];
            uint8_t full[210 * 24];
        };
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        const uint16_t * _menu = nullptr;
        uint16_t * _strip = nullptr; /* what is left of it, from _top on */
        int _top = 0;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _small;
        Box _bar = {}, _fill = {};
        int _done = 0, _from = 0, _to = 100;
        bool _whole = false;
    };
}
