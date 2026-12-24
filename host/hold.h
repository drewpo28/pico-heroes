/* pico-heroes3 - the right button on the PC: held at many points of a screen it shows its window, which is drawn in pieces as at
 * once, and leaves everything as it was. Only for one program at a time. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/core/tip.h"
#include "platform.h"

/* what: bool( x, y, Tip & ), the screen's own; show: draws into out; save: a name of a picture. Gives how many things are wrong */
template <class What, class Show, class Save, size_t N>
int hold( const h3::Archives & a, uint8_t ( &out )[N], const std::string & name, const int tries, What what, Show show, Save save )
{
    static uint32_t r = 1;
    static bool saved[8];
    static std::string last;
    if ( last != name )
        memset( saved, 0, sizeof saved );
    last = name;
    const auto roll = [&]( const int m ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
    std::vector<uint8_t> before( N ), held( N );
    h3::touchAll();
    show();
    memcpy( before.data(), out, N );
    int bad = 0, shown = 0;
    const auto wrong = [&]( const char * s, const h3::Tip & t, const int x, const int y ) { printf( "WRONG: the right button on %s at %d,%d (%s): %s\n", name.c_str(), x, y, t.title, s ), ++bad; };
    for ( int k = 0; k < tries && bad < 5; ++k ) {
        const int x = roll( h3::GAME_W ), y = roll( h3::GAME_H );
        static h3::Tip t;
        t = {};
        if ( !what( x, y, t ) )
            continue;
        ++shown;
        if ( t.kind == h3::Tip::TEXT && !t.title[0] && !t.text[0] )
            wrong( "an empty window", t, x, y );
        if ( strchr( t.title, '{' ) || strchr( t.text, '{' ) || strstr( t.text, "%d" ) || strstr( t.text, "%s" ) )
            wrong( t.text, t, x, y );
        const size_t memory = memoryNow;
        const uint32_t cache = h3::cacheSize();
        const int sprites = h3::spriteCount();
        if ( !h3::tipOpen( a, t, x, y ) ) {
            wrong( h3::lastError, t, x, y );
            continue;
        }
        show();
        memcpy( held.data(), out, N );
        h3::touchAll();
        show();
        const auto where = [&]( const uint8_t * a ) {
            int n = 0, x0 = 9999, y0 = 9999, x1 = 0, y1 = 0;
            for ( size_t i = 0; i < N; ++i )
                if ( const int u = int( i % h3::OUT_W ), v = int( i / h3::OUT_W ); a[i] != out[i] )
                    ++n, x0 = std::min( x0, u ), x1 = std::max( x1, u ), y0 = std::min( y0, v ), y1 = std::max( y1, v );
            printf( "  %d pixels of 640x480 from %d,%d to %d,%d\n", n, x0, y0, x1, y1 );
        };
        if ( memcmp( held.data(), out, N ) )
            wrong( "drawn anew it is another", t, x, y ), where( held.data() );
        if ( !memcmp( before.data(), out, N ) )
            wrong( "nothing is seen", t, x, y );
        const int kind = t.kind * 2 + ( t.kind == h3::Tip::BEAST ? t.spells > 0 : !t.close );
        if ( !saved[kind] || ( t.kind == h3::Tip::TEXT && strlen( t.text ) > 250 && !saved[1] ) )
            save( name + "-hold" + std::to_string( kind ) ), saved[t.kind == h3::Tip::TEXT && saved[0] ? 1 : kind] = true;
        h3::tipClose();
        show();
        if ( memcmp( before.data(), out, N ) )
            wrong( "it leaves something behind", t, x, y ), where( before.data() );
        if ( h3::spriteCount() != sprites || ( h3::cacheSize() == cache && memoryNow != memory ) || h3::cacheSize() + 512 * 1024 < cache )
            wrong( "it keeps memory", t, x, y ), printf( "  sprites %d %d, memory %zu %zu, cache %u %u\n", sprites, h3::spriteCount(), memory, memoryNow, cache, h3::cacheSize() );
    }
    printf( "the right button on %s: %d windows of %d\n", name.c_str(), shown, tries );
    return bad;
}
