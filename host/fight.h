/*
 * pico-heroes3 - a battle of the map without its screen, for the PC checks.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "../src/heroes3/core/fight.h"

/* the battle that waits, if there is one, is fought by the computer; the hero wins in any case, so that the walk goes on */
inline bool fightWaiting()
{
    using namespace h3;
    const Battle * const b = worldBattle();
    if ( !b )
        return false;
    static Fight f;
    FightSide s[2] = {};
    for ( int i = 0; i < 2; ++i )
        for ( int k = 0; k < ARMY; ++k )
            s[i].army[k] = b->army[i][k];
    f.begin( s[0], s[1], b->ground, b->field, b->seed );
    for ( int i = 0; f.winner < 0 && i < 5000; ++i ) {
        f.tells = 0;
        f.act( f.think() );
    }
    static Force mine[ARMY], theirs[ARMY];
    for ( int k = 0; k < ARMY; ++k ) {
        mine[k] = f.winner ? s[0].army[k] : Force{ NOBODY, 0 };
        theirs[k] = { NOBODY, 0 };
    }
    for ( int i = 0; i < f.count && !f.winner; ++i )
        if ( !f.f[i].side && f.f[i].many && f.f[i].slot < ARMY ) /* not one that was called */
            mine[f.f[i].slot] = { f.f[i].who, f.f[i].many };
    worldFought( BATTLE_WON, mine, theirs, 100 );
    return true;
}
