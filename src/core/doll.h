/*
 * pico-heroes3 - a hero's artifacts on a screen: the places on him and five of his pack. One is taken with a click and hangs
 * at the pointer till the next one. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    struct Tip;
    struct Doll
    {
        int hero = 0; /* in world().list */
        int x = 0, y = 0; /* what the places are counted from */
        int first = 0;    /* of the pack */
    };
    constexpr int DOLL_LEFT = 100, DOLL_RIGHT = 101; /* the pack's arrows; else a place, -1: nothing */

    bool dollLoad( const Archives & a ); /* its sprites, among the screen's others */
    void dollStop();                     /* the screen is closed */
    void dollDraw( const Band & b, const Doll & d );
    int dollAt( const Doll & d, int x, int y );
    void dollTouch( const Doll & d );
    void dollName( const Doll & d, int at, char * to, uint32_t size ); /* what lies there, "" */
    /* a click there: takes, puts, tells of what is clicked again; false: it does not go there */
    bool dollTip( const Doll & d, int at, Tip & to ); /* the right button's */
    bool dollClick( Doll * dolls, int count, int which, int at );
    int dollHeld( Sprite *& things ); /* the frame at the pointer; 0: none is */
    bool dollHolds( int hero, int place ); /* it is what hangs there, or a lock of it */
    int dollFrom();                         /* the place it was on, -1 */
    void dollDrop();                        /* it stays where it was */
    /* once: something to be told; asks: yes or no is wanted, for dollAnswer() */
    bool dollSays( const char *& title, const char *& text, bool & asks );
    void dollAnswer( bool yes );
}
