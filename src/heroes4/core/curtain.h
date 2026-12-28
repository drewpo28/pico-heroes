/*
 * pico-heroes - nobody sees how a picture is painted: it is made in the slow memory and comes to the screen at once, right after the
 * beam has left it. The copy runs faster than the beam. All that is painted goes through toPalette(), where it is caught.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* the whole screen, for a picture with other colours: what was there stays till rises(). false: there is no memory for it */
    bool curtainFalls( uint8_t * screen );
    bool curtainIs();
    void curtainRises(); /* wait for the frame's end, h3::nextFrame(), before: then the colours are the new ones too */
    void curtainDrops(); /* nothing of it is shown */
    uint8_t * curtainAt( uint8_t * screen ); /* what is painted already stands there */
    /* what toPalette() has to do with it; false: nothing */
    bool curtainTakes( const Canvas & c, uint8_t * out, int stride );

    /* for a part of the screen that is painted once from end to end: only what changes is kept, as far as there is room */
    class Change
    {
    public:
        Change( const Box & b, uint8_t * screen, int least = 12000 ); /* pixels: less than that is painted while nobody can follow */
        ~Change();
        Change( const Change & ) = delete;
        Change & operator=( const Change & ) = delete;

    private:
        bool _mine = false;
    };
}
