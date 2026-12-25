/* pico-heroes3 - for the PC tests: the events of the day are read before the hero does anything. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <algorithm>

#include "../src/heroes3/core/world.h"

inline void hearAll( const h3::Lod & texts )
{
    static h3::Ask q;
    for ( int n = 0; n < 20 && h3::worldAsks( texts, q ); ++n )
        h3::worldAnswer( std::max( q.options - 1, 0 ) );
}
