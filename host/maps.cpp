/*
 * pico-heroes3 - reads every map given to it to the end.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>

#include "../src/core/map.h"
#include "platform.h"

int main( int argc, char ** argv )
{
    int bad = 0, most = 0, kinds = 0;
    uint32_t bytes = 0;
    for ( int i = 1; i < argc; ++i ) {
        h3::Map m;
        const char * name = strrchr( argv[i], '/' ) ? strrchr( argv[i], '/' ) + 1 : argv[i];
        if ( !m.load( argv[i] ) ) {
            ++bad;
            printf( "BAD  %s: %s\n", name, h3::lastError );
            continue;
        }
        if ( m.left > 124 ) {
            ++bad;
            printf( "LEFT %s: %u bytes\n", name, m.left );
        }
        most = m.things > most ? m.things : most;
        kinds = m.kinds > kinds ? m.kinds : kinds;
        bytes = m.bytes() > bytes ? m.bytes() : bytes;
        m.drop();
    }
    printf( "%d maps, %d bad; at most %d objects, %d kinds, %u KB in memory; %zu KB while loading\n", argc - 1, bad, most, kinds, bytes / 1024,
            memoryPeak / 1024 );
    return bad != 0;
}
