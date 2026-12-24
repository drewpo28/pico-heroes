/*
 * pico-heroes3 - the quest log: what the seers and the guards he met want of him. A window over the map, in its palette.
 * 800x600 coordinates. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    bool questsOpen( const Archives & a ); /* false: lastError, and the map is back */
    void questsClose();
    void questsMouse( int x, int y, bool click, bool held, int wheel );
    void questsMove( int by );
    void questsEnd();
    bool questsDone( int & x, int & y, int & z ); /* z -1: only closed, else the place he wants to see */
}
