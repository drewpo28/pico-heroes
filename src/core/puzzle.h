/*
 * pico-heroes3 - the puzzle: a map of the grail's place under pieces that go with each obelisk he has seen. A screen of its
 * own over the map, with its own palette. 800x600 coordinates. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "tip.h"

namespace h3
{
    bool puzzleOpen( const Archives & a ); /* false: lastError, and the map is back */
    void puzzleClose();
    void puzzleStep( uint32_t ms ); /* the pieces fade away */
    void puzzleMouse( int x, int y, bool click, bool held );
    void puzzleEnd();
    bool puzzleDone();
}
