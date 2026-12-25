/*
 * pico-heroes3 - the game's own window over the map: its leather, its frame of the player's colour, and what it takes to
 * be there for a while. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    struct Box
    {
        bool open = false;
        int x = 0, y = 0, w = 0, h = 0;

        bool begin( const Archives & a );           /* then the window's own sprites are loaded; false: lastError */
        bool show( bool ok, int width, int height, Cover draw ); /* in the middle; ok: they all are there; false: it is closed again */
        void close();
        void draw( const Band & b ) const; /* the map around it, too */
        void touchAll() const
        {
            touch( x, y, w, h );
        }

    private:
        static constexpr int CORNER = 64;
        int mark = 0;
        uint32_t cache = 0;
        Under before = {};
        Image back;
        Sprite * frame = nullptr;
    };
}
