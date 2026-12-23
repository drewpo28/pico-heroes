/*
 * pico-heroes3 - the chosen hero's book of spells, a window over the map in the map's palette. The spells
 * can be read about; none can be cast yet.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    bool bookOpen( const Archives & a ); /* false: lastError, and the map is back */
    void bookClose();
    void bookMouse( int x, int y, bool click, int wheel ); /* 800x600 */
    void bookTurn( int pages );
    void bookSchool( int by );  /* the next bookmark, or the one before */
    void bookBattle( bool yes ); /* the spells for battles, or for the map */
    bool bookDone();
    bool bookSays( const char *& title, const char *& text ); /* something to tell, once */
}
