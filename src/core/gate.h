/*
 * pico-heroes3 - the list of the towns a spell can take the hero to. A window over the map, in its palette.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    bool gateOpen( const Archives & a, int from = -1 ); /* from: a town whose Castle Gate it is; false: lastError, and the map is back */
    void gateClose();
    void gateMouse( int x, int y, bool click, bool held, int wheel ); /* 800x600 */
    void gateMove( int by );
    void gateEnd( bool go ); /* Enter, Esc */
    bool gateDone( int & town ); /* -1: none */
}
