/*
 * pico-heroes3 - tests: where the person's heroes were going when he ended his turn they still go the next day.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>
#include <cstdio>

#include "../src/heroes3/core/world.h"

struct Ways
{
    struct Way
    {
        bool is;
        uint8_t id, x, y, z, toX, toY;
    } way[8][h3::MOST_HEROES] = {};
    uint32_t luck = 99;
    int set = 0, kept = 0, shut = 0, walked = 0, bad = 0;

    int dice( const int n )
    {
        luck = luck * 1664525 + 1013904223;
        return static_cast<int>( ( luck >> 8 ) % static_cast<uint32_t>( n ) );
    }
    void wrong( const char * what, const int a, const int b )
    {
        if ( ++bad < 20 )
            printf( "WRONG: day %d, player %d: %s (%d, %d)\n", h3::world().day + 1, h3::world().player, what, a, b );
    }
    /* before the turn is over: each gets a way of his own */
    void give()
    {
        using namespace h3;
        const World & w = world();
        const int now = w.now;
        for ( int i = 0; i < MOST_HEROES; ++i ) {
            Way & to = way[w.player][i];
            to.is = false;
            if ( i >= w.heroes || w.list[i].z == NOWHERE )
                continue;
            worldSelect( i );
            const Hero & h = w.list[i];
            const int far = dice( 2 ) ? 40 : 12;
            for ( int n = 0; n < 30 && !to.is; ++n ) {
                const int x = h.x + dice( far * 2 + 1 ) - far, y = h.y + dice( far * 2 + 1 ) - far;
                if ( x < 0 || y < 0 || x >= map().size || y >= map().size )
                    continue;
                int days;
                Aim aim = worldLook( x, y, h.z, days );
                for ( int k = 0; aim == AIM_LATER && k < 10000; ++k )
                    aim = worldLook( x, y, h.z, days );
                if ( aim != AIM_MOVE && aim != AIM_VISIT && aim != AIM_ATTACK )
                    continue;
                if ( h.at < h.steps && h.path[h.steps - 1].x == x && h.path[h.steps - 1].y == y )
                    continue; /* a second click would send him */
                worldClick( x, y, h.z );
                if ( h.steps > h.at && h.steps < 256 )
                    to = { true, h.id, h.x, h.y, h.z, h.path[h.steps - 1].x, h.path[h.steps - 1].y }, ++set;
            }
        }
        worldSelect( now );
    }
    /* the next day, before anything is done */
    void check()
    {
        using namespace h3;
        const World & w = world();
        const int now = w.now;
        for ( Way & to : way[w.player] )
            for ( int i = 0; i < w.heroes && to.is; ++i ) {
                const Hero & h = w.list[i];
                if ( h.id != to.id || h.x != to.x || h.y != to.y || h.z != to.z )
                    continue;
                to.is = false;
                worldSelect( i );
                if ( h.at >= h.steps ) { /* somebody may have shut it */
                    worldClick( to.toX, to.toY, h.z );
                    if ( h.at < h.steps )
                        wrong( "his way is forgotten", h.id, i == now );
                    else
                        ++shut;
                    continue;
                }
                const Step & last = h.path[h.steps - 1], & first = h.path[h.at];
                if ( last.x != to.toX || last.y != to.toY )
                    wrong( "he goes elsewhere", last.x * 1000 + last.y, to.toX * 1000 + to.toY );
                if ( first.dir > 7 || first.x - h.x > 1 || h.x - first.x > 1 || first.y - h.y > 1 || h.y - first.y > 1 )
                    wrong( "the way does not begin where he stands", first.x * 1000 + first.y, h.x * 1000 + h.y );
                ++kept;
            }
        for ( Way & to : way[w.player] )
            to.is = false;
        worldSelect( now );
    }
};
