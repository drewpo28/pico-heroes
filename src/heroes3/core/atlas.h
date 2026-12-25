/*
 * pico-heroes3 - the world from above: the map in small in its window, with signs for what is there, and what they mean at
 * the right. By itself, or with what a spell shows. In the map's palette. 800x600 coordinates.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    bool atlasOpen( const Archives & a, int spell ); /* VIEW_EARTH, VIEW_AIR, -1: none. false: lastError, and the map is back */
    void atlasClose(); /* the map is seen where it was */
    void atlasMouse( int x, int y, bool click, bool held, int wheel );
    void atlasMove( int dx, int dy ); /* tiles */
    void atlasZoom( int step );       /* 0..2: 7, 11, 16 pixels a tile */
    void atlasLevel();                /* the other one */
    void atlasEnd();
    bool atlasDone();
    bool atlasPuzzle(); /* once done: the puzzle is wanted */
}
