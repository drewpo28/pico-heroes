/* pico-heroes3 - see box.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "box.h"

#include <algorithm>

namespace h3
{
    bool Box::begin( const Archives & a )
    {
        cache = cacheLend( 768 * 1024 );
        mark = spritesMark();
        open = true;
        lastError = nullptr;
        return back.load( a.pictures, "diboxbck.pcx" ) && ( frame = spriteLoad( a.sprites, "dialgbox.def" ) );
    }

    bool Box::show( const bool ok, const int width, const int height, const Cover draw )
    {
        if ( !ok || !swapSync() ) {
            const char * const why = lastError;
            close();
            lastError = why ? why : "a picture of the window is missing";
            return false;
        }
        back.remap();
        w = std::max( 2 * CORNER, width );
        h = std::max( 2 * CORNER, height );
        x = ( GAME_W - w ) / 2;
        y = std::max( 0, ( GAME_H - h ) / 2 );
        cacheGive( cache );
        before = sceneOver( draw, x, y, w, h );
        return true;
    }

    void Box::close()
    {
        if ( !open )
            return;
        open = false;
        if ( before.there )
            sceneBack( before );
        before = {};
        back.drop();
        frame = nullptr;
        spritesRelease( mark );
        cacheGive( cache );
    }

    void Box::draw( const Band & b ) const
    {
        sceneUnder( b, before.draw );
        textCover( x, y, w, h );
        const Band in = b.cut( x, y, w, h );
        if ( !in.w )
            return;
        for ( int v = y; v < y + h; v += back.h )
            for ( int u = x; u < x + w; u += back.w )
                back.draw( in, u, v );
        const int right = x + w - CORNER, low = y + h - CORNER;
        const Band across = b.cut( x + CORNER, y, w - 2 * CORNER, h ), down = b.cut( x, y + CORNER, w, h - 2 * CORNER );
        for ( int u = x + CORNER; across.w && u < right; u += CORNER ) {
            h3::draw( across, *frame, 6, u, y );
            h3::draw( across, *frame, 7, u, low );
        }
        for ( int v = y + CORNER; down.w && v < low; v += CORNER ) {
            h3::draw( down, *frame, 4, x, v );
            h3::draw( down, *frame, 5, right, v );
        }
        for ( int i = 0; i < 4; ++i )
            h3::draw( b, *frame, i, i & 1 ? right : x, i & 2 ? low : y );
    }
}
