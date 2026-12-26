/*
 * pico-heroes - the first screen: which of the four games. Drawn at 640x480 from the games'
 * own pictures on the card; a game that is not there says what to copy.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    enum StartItem
    {
        START_HEROES1, /* its pictures are here, the game is not yet */
        START_HEROES2,
        START_HEROES3,
        START_HEROES4,
        START_BOARD, /* the settings */
        START_ITEMS
    };
    struct StartFacts
    {
        const char * heroes2; /* HEROES2.AGG */
        const Lod * heroes3;  /* H3bitmap.lod, open; or nullptr */
        const char * need2;   /* the file a game lacks; nullptr: it has them all */
        const char * need3;
        int maps2, maps3;
        const char * version;
        const char * heroes1; /* its HEROES.AGG and heroes4.h4r; nullptr: they are not there */
        const char * heroes4;
        int maps1, maps4;
        bool ( *read )( void * to, uint32_t n ); /* what startKeep() wrote, from its beginning on; nullptr: there is none */
    };

    /* after skinLoad() */
    bool startLoad( const StartFacts & f ); /* a megabyte and a half of PSRAM until startDrop(); makes the palette */
    bool startNew(); /* it was put together, not read: worth startKeep() */
    bool startKeep( bool ( *write )( const void * from, uint32_t n ) ); /* the whole page for the next time, 1 MB */
    void startDrop();
    bool startHas( StartItem i ); /* its files are there */
    void startDraw( uint8_t * out, StartItem chosen ); /* 640x480; draws what changed since */
    void startTouch(); /* all of it is to be drawn: somebody else drew into the picture */
    int startAt( int x, int y ); /* what is under a point of 640x480; -1: nothing */
}
