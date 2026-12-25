/* pico-heroes3 - for the PC checks that are not about it: no wild creature joins, flees or talks, all of them fight at once. h3moods has the rest.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include "../src/heroes3/core/scene.h"
/* those that a month brought go again: they may watch the place that is tried. h3rules has them */
inline void alone()
{
    h3::Map & m = const_cast<h3::Map &>( h3::map() );
    for ( int i = m.things - 1; i >= 0 && h3::worldNewcomer( i ); --i )
        m.thing[i].z = h3::NOWHERE;
    h3::worldLookAround();
}
inline void savages()
{
    h3::Map & m = const_cast<h3::Map &>( h3::map() );
    for ( int i = 0; i < m.things; ++i )
    {
        h3::Thing & t = m.thing[i];
        const uint8_t id = m.kind[t.kind].id;
        t.temper = 4 | h3::STAYS_PUT;
        if ( ( id == 54 || ( id >= 71 && id <= 75 ) || ( id >= 162 && id <= 164 ) ) && t.extra != h3::NO_EXTRA )
            m.extra[t.extra].text = 0;
    }
}
