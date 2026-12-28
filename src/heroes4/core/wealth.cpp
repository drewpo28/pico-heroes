/*
 * pico-heroes - see h4.h: what a player has, for the window of the kingdom and the quest log (realm.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    /* The game leaves out the heroes in towns and the interest of a treasury, although they pay; here it is all that comes */
    void World::income( int32_t ( &to )[SOURCES][MATERIALS], const int who_ ) const
    {
        const int who = who_ < 0 ? me : who_;
        memset( to, 0, sizeof to );
        const auto heroes = [&]( const Stack ( &s )[STACKS], const Source from ) {
            for ( const Stack & k : s )
                if ( k.what != NONE && k.what & HERO )
                    pays( k.what & ~HERO, to[from] );
        };
        int32_t interest = 0;
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == who ) {
                to[OF_TOWNS][GOLD] += payOf( _town[i] );
                if ( _town[i].built >> TREASURY & 1 )
                    interest += static_cast<int32_t>( ( funds[who][GOLD] + interest ) * int64_t{ 137 } / 10000 ); /* one after another */
                heroes( _town[i].stack, OF_HEROES );
            }
        to[OF_TOWNS][GOLD] += interest;
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Thing & t = _map->thing[p.thing];
            if ( t.owner != who || t.kind == GONE || townOf( t ) >= 0 )
                continue;
            if ( KIND[p.kind].is == IS_MINE && _state[i].kind < MATERIALS )
                to[OF_MINES][_state[i].kind] += _state[i].many;
            if ( Force f; force( HELD | static_cast<int>( p.thing ), f ) )
                heroes( *f.stack, OF_GARRISONS );
        }
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == who )
                heroes( _army[i].stack, OF_HEROES );
    }

    int World::roll( Enlisted * const to, const int most ) const
    {
        int n = 0;
        const auto adds = [&]( const Stack ( &s )[STACKS], const Spot & at, const int army, const int town ) {
            for ( const Stack & k : s )
                if ( k.what != NONE && k.what & HERO && n < most )
                    to[n++] = { static_cast<uint16_t>( k.what & ~HERO ), static_cast<uint16_t>( army < 0 ? NONE : army ), static_cast<int16_t>( town ), at, &s };
        };
        const auto at = []( const Thing & t ) { return Spot{ static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false }; };
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == me )
                adds( _army[i].stack, _army[i].at, i, -1 );
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == me )
                adds( _town[i].stack, at( where( _town[i] ) ), -1, i );
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Thing & t = _map->thing[p.thing];
            if ( Force f; t.owner == me && t.kind != GONE && townOf( t ) < 0 && force( HELD | static_cast<int>( p.thing ), f ) )
                adds( *f.stack, at( t ), -1, -1 );
        }
        for ( int i = 0; i < caravans(); ++i )
            if ( const Caravan & c = caravan( i ); c.owner == me )
                adds( c.stack, arrived( c ) ? at( where( _town[c.town] ) ) : Spot{ -1, -1, 0, false }, -1, -1 );
        return n;
    }

    /* the places where one was told what to do, till it is done; then the tents whose keys one has */
    int World::errands( Errand * const to, const int most ) const
    {
        int n = 0;
        for ( uint32_t i = 0; i < _map->quests && n < most; ++i ) {
            const Quest & q = _map->quest[i];
            const Thing & t = _map->thing[q.of];
            const State * const s = stateOf( t );
            if ( s && t.kind != GONE && s->many >> me & 1 && !( s->many >> 8 >> me & 1 ) )
                to[n++] = { q.of, &q };
        }
        for ( uint32_t i = 0; i < _map->places && n < most; ++i )
            if ( const Place & p = _map->place[i]; KIND[p.kind].is == IS_TENT && hasKey( p ) )
                to[n++] = { p.thing, nullptr };
        return n;
    }
    void World::tellErrand( const Errand & e, char * const to, const uint32_t room )
    {
        /* many maps have no words for the log: then the quest's name, or its place's */
        for ( const uint32_t at : { e.quest ? e.quest->log : 0, e.quest ? e.quest->name : 0 } ) {
            const uint8_t * const text = at ? _map->code + at : nullptr;
            if ( const int n = text ? text[0] | text[1] << 8 : 0 ) {
                snprintf( to, room, "%.*s", n, reinterpret_cast<const char *>( text + 2 ) );
                return;
            }
        }
        nameOf( _map->thing[e.thing], to, room );
    }

    bool World::lifeOf( const int hero, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        for ( Table list( *_store, "table.heroes" ); list.row(); )
            if ( Store::hash( list.cell( 0 ).s, list.cell( 0 ).n ) == _map->hero[hero].face ) {
                copy( to, room, list.cell( 4 ) );
                break;
            }
        return to[0];
    }
}
