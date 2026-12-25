/*
 * pico-heroes3 - the towns' tables.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "towns.h"

namespace h3
{
#include "towns.inc"
#include "heroes.inc"

    const char * creatureGround( const int who )
    {
        for ( int n = 0; n < TOWN_TYPES; ++n )
            for ( int l = 0; l < LEVELS; ++l )
                if ( TOWNS[n].creature[l][0] == who || TOWNS[n].creature[l][1] == who )
                    return TOWNS[n].creatures;
        return "crbkgneu";
    }
}
