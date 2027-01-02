/*
 * pico-heroes - see h4.h: the heroes in the towns' prisons. Who is beaten and does not flee is brought to the town of the battle, or to the
 * winner's town that is the nearest; who takes the town, or looks into the prison of a town of his own, lets his people out.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "h4.h"

namespace h4
{
    int World::captives( const int town, uint16_t * const to, const int most ) const
    {
        int n = 0;
        for ( uint32_t i = 0; _convoys && i < _convoys->cells && n < most; ++i )
            if ( _convoys->cell[i].town == town )
                to[n++] = static_cast<uint16_t>( i );
        return n;
    }
    int World::cellIn( const int hero ) const
    {
        for ( uint32_t i = 0; _convoys && hero >= 0 && i < _convoys->cells; ++i )
            if ( _convoys->cell[i].hero == hero )
                return static_cast<int>( i );
        return -1;
    }

    /* the fallen of a player who was beaten: they live, but there. before: is the winner still to take the town he fought for? */
    void World::jails( const Stack ( &s )[STACKS], const int owner, const int winner, const int here, const Spot & at )
    {
        if ( owner >= PLAYERS || winner >= PLAYERS || !yard() )
            return;
        int town = here;
        for ( int i = 0, least = 0; here < 0 && i < _towns; ++i )
            if ( const Thing & t = where( _town[i] ); t.owner == winner ) {
                const int r = t.row - at.row, c = t.column - at.column, far = r * r + c * c;
                if ( town < 0 || far < least )
                    town = i, least = far;
            }
        if ( town < 0 )
            return;
        char list[160] = "";
        size_t n = 0;
        for ( const Stack & k : s ) {
            if ( k.what == NONE || !( k.what & HERO ) || cellIn( k.what & ~HERO ) >= 0 )
                continue;
            Captive * const now = static_cast<Captive *>( bigAlloc( ( _convoys->cells + 1 ) * sizeof( Captive ) ) );
            if ( !now )
                break;
            if ( _convoys->cells )
                memcpy( now, _convoys->cell, _convoys->cells * sizeof( Captive ) );
            bigFree( _convoys->cell );
            _convoys->cell = now;
            const uint16_t hero = static_cast<uint16_t>( k.what & ~HERO );
            now[_convoys->cells++] = { hero, static_cast<uint8_t>( town ), static_cast<uint8_t>( owner ) };
            ++tale.jailed;
            _deeds[hero].dead = false;
            _deeds[hero].hurt = 0;
            n += static_cast<size_t>( snprintf( list + n, sizeof list - n, "%s%s", n ? ", " : "", nameless( hero ) ) );
            n = std::min( n, sizeof list - 1 );
        }
        if ( !n || ( !human( owner ) && !human( winner ) ) )
            return;
        const Aloud aloud( _mute );
        char text[400];
        phrase( "combat_results_prisoner.misc", text, sizeof text );
        replaced( text, sizeof text, "%town", _town[town].name );
        replaced( text, sizeof text, "%heroes", list );
        for ( const int p : { owner, winner } )
            hears( text, p );
    }

    const char * World::nameless( const int hero ) const
    {
        return _map->hero[hero].name[0] ? _map->hero[hero].name : "a hero";
    }

    /* whom the player has there: into the garrison, to the army at the gate, or before the town; who is of a player that is no more goes with him */
    void World::releases( const int town )
    {
        if ( !_convoys || !_convoys->cells )
            return;
        const Thing & t = where( _town[town] );
        const int player = t.owner;
        if ( player >= PLAYERS )
            return;
        char list[2][160] = { "", "" };
        size_t n[2] = {};
        for ( uint32_t i = 0; i < _convoys->cells; ) {
            const Captive c = _convoys->cell[i];
            const int owner = plays( c.owner ) ? c.owner : player;
            if ( c.town != town || !friends( owner, player ) ) {
                ++i;
                continue;
            }
            const uint16_t is = static_cast<uint16_t>( HERO | c.hero );
            const int gate = owner == player ? gateOf( town ) : -1;
            bool out = owner == player && into( _town[town].stack, is, 1 );
            if ( !out && gate >= 0 && _army[gate].owner == owner && into( _army[gate].stack, is, 1 ) ) {
                out = true;
                changed( static_cast<uint16_t>( gate ) );
            }
            if ( !out && std::count_if( _army, _army + _armies, [owner]( const Army & a ) { return a.there && a.owner == owner && !a.empty(); } ) < 8 ) {
                Spot at{};
                out = exitOf( t, false, at ) && arises( { is, 1 }, owner, at ) >= 0;
            }
            char( &to )[160] = list[!out];
            size_t & k = n[!out];
            k += static_cast<size_t>( snprintf( to + k, sizeof to - k, "%s%s", k ? ", " : "", nameless( c.hero ) ) );
            k = std::min( k, sizeof to - 1 );
            if ( out ) {
                ++tale.freed;
                _convoys->cell[i] = _convoys->cell[--_convoys->cells];
                ++changes;
                ++owns;
            }
            else
                ++i;
        }
        if ( !human( player ) )
            return;
        const Aloud aloud( _mute );
        for ( int k = 0; k < 2; ++k ) {
            if ( !n[k] )
                continue;
            char text[500];
            phrase( k ? "town_unfreed_prisoner.misc" : "town_free_prisoner.misc", text, sizeof text );
            replaced( text, sizeof text, "%hero_names", list[k] );
            replaced( text, sizeof text, "%town_name", _town[town].name );
            hears( text, player );
        }
    }
}
