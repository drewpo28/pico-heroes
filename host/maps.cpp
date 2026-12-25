/*
 * pico-heroes3 - reads every map given to it to the end.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>

#include "../src/heroes3/core/map.h"
#include "platform.h"

int main( int argc, char ** argv )
{
    int bad = 0, most = 0, kinds = 0;
    uint32_t bytes = 0;
    int deeds = 0, hunts = 0, dates = 0;
    size_t longest = 0;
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
        for ( int d = 0; d < m.deeds; ++d ) {
            const h3::Deed & q = m.deed[d];
            deeds += 1;
            for ( const uint32_t t : q.said )
                longest = t && strlen( m.text + t ) > longest ? strlen( m.text + t ) : longest;
            if ( q.errand != h3::BEAT_HERO && q.errand != h3::BEAT_MONSTER )
                continue;
            int n = 0;
            for ( int t = 0; t < m.things; ++t ) {
                const int id = m.kind[m.thing[t].kind].id;
                const bool hero = id == 34 || id == 70 || id == 62, monster = id == 54 || ( id >= 71 && id <= 75 ) || ( id >= 162 && id <= 164 );
                n += ( q.errand == h3::BEAT_HERO ? hero : monster ) && m.thing[t].phase == ( q.what & 0xFFFF );
            }
            ++hunts;
            if ( n != 1 )
                printf( "HUNT %s: a quest for %u, %d of them\n", name, q.what, n );
        }
        dates += m.dates;
        for ( int e = 0; e < m.extras; ++e )
            longest = m.extra[e].text && strlen( m.text + m.extra[e].text ) > longest ? strlen( m.text + m.extra[e].text ) : longest;
        for ( int e = 0; e < m.dates; ++e )
            longest = m.dated[e].text && strlen( m.text + m.dated[e].text ) > longest ? strlen( m.text + m.dated[e].text ) : longest;
        most = m.things > most ? m.things : most;
        kinds = m.kinds > kinds ? m.kinds : kinds;
        bytes = m.bytes() > bytes ? m.bytes() : bytes;
        m.drop();
    }
    printf( "%d maps, %d bad; at most %d objects, %d kinds, %u KB in memory; %zu KB while loading\n", argc - 1, bad, most, kinds, bytes / 1024,
            memoryPeak / 1024 );
    printf( "%d events, boxes, seers and guards, %d of them want somebody beaten; %d dated events; the longest text: %zu\n", deeds, hunts, dates, longest );
    return bad != 0;
}
