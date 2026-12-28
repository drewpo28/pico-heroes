/*
 * pico-heroes - see h4.h: the armies that belong to nobody have a turn, too, after all the players. A map says of each whether it guards its
 * place or wanders, and how far. Those that wander go a little every day, and attack who is near and less than twice as strong; those that
 * guard do so only when the game was begun that way (Setup::roams), and then go back to their place.
 * With a hero among them they take from the players what is near and not too well guarded, too: mines, dwellings, towns.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdlib>

#include "h4.h"

namespace h4
{
    namespace
    {
        constexpr int STEP = 6; /* so far a wanderer looks for its next place */
        constexpr int BEATS = 2;
        bool ownable( const Is is ) /* it belongs to somebody, and is taken by walking in */
        {
            return is == IS_MINE || is == IS_OLD_MINE || is == IS_DWELLING || is == IS_ANY_DWELLING || is == IS_WINDMILL || is == IS_WEEKLY || is == IS_ANY_WEEKLY || is == IS_GARRISON || is == IS_LIGHT || is == IS_YARD;
        }
        int directionTo( const int r, const int c ) /* the nearest of the eight */
        {
            int best = 0;
            double most = -2;
            for ( int d = 0; d < DIRECTIONS; ++d )
                if ( const double is = ( r * ROW_BY[d] + c * COLUMN_BY[d] ) / ( ROW_BY[d] && COLUMN_BY[d] ? 1.4142 : 1. ); is > most )
                    most = is, best = d;
            return best;
        }
    }

    bool World::prowls( const int army ) const
    {
        const Army & a = _army[army];
        return a.there && a.owner >= PLAYERS && !a.empty() && ( _march[army].patrol || setup.roams );
    }

    /* the way of the chosen army; again: after it has gone and maybe fought. false: it stays */
    bool World::prowl( const bool again )
    {
        const Army & a = _army[chosen];
        March & m = _march[chosen];
        const bool afloat = a.boat != 255, guard = m.patrol == GUARDS;
        if ( !m.homeRow && !m.homeColumn )
            m.homeRow = a.at.row, m.homeColumn = a.at.column;
        const Spot home{ m.homeRow, m.homeColumn, a.at.level, false };
        const int all = mostOf( a, afloat ), most[2] = { all, all }, left[2] = { a.left, a.left };
        const auto within = [&]( const Spot & s ) {
            const int r = s.row - home.row, c = s.column - home.column;
            return m.patrol == GUARDS || m.patrol == WANDERS || r * r + c * c <= m.patrol * m.patrol;
        };
        const auto near = [&]( const Spot & s ) {
            const int r = s.row - a.at.row, c = s.column - a.at.column;
            return r * r + c * c <= STEP * STEP;
        };
        grounds( chosen );
        if ( !_ways.search( a.at, afloat, left, most, nullptr, static_cast<uint32_t>( std::min<int32_t>( a.left, all / 2 ) ) ) )
            return false;
        /* somebody to attack: the nearest */
        const int32_t mine = strength( a.stack );
        const int sharp = spies( a.stack );
        int prey = -1;
        Spot to_{};
        uint32_t least = Ways::NEVER;
        for ( int i = 0; i < _armies && !( guard && again ); ++i ) {
            const Army & b = _army[i];
            if ( !b.there || b.owner >= PLAYERS || b.empty() || b.at.level != a.at.level || ( b.boat != 255 ) != afloat || ( !guard && ( !near( b.at ) || !within( b.at ) ) ) )
                continue;
            const uint32_t cost = _ways.costTo( b.at );
            if ( cost < least && mine * BEATS > strength( b.stack ) && hides( b.stack ) <= sharp )
                least = cost, prey = i, to_ = b.at;
        }
        /* or something to take */
        uint16_t who[STACKS];
        const bool takes = !afloat && !( guard && again ) && heroesOf( a, who );
        const auto takes_ = [&]( const Thing & t, const Stack ( *const in )[STACKS], const int is ) {
            Spot s{};
            if ( t.owner >= PLAYERS || t.kind == GONE || t.level != a.at.level )
                return;
            const uint32_t cost = entryOf( t, s );
            if ( cost < least && ( guard ? _ways.guarded( s ) < 0 : near( s ) && within( s ) ) && ( !in || mine * BEATS > strength( *in ) ) )
                least = cost, prey = is, to_ = s;
        };
        for ( uint32_t i = 0; takes && i < _map->places; ++i )
            if ( const Place & p = _map->place[i]; ownable( KIND[p.kind].is ) )
                takes_( _map->thing[p.thing], p.guarded && p.band != NONE ? &_map->band[p.band].stack : nullptr, _armies );
        for ( int i = 0; takes && i < _towns; ++i )
            takes_( where( _town[i] ), &_town[i].stack, _armies );
        if ( prey >= 0 ) {
            _steps = _ways.path( a.at, to_, _way, WAY );
            tale.hunts += _steps > 0 && prey < _armies;
            tale.seizes += _steps > 0 && prey == _armies;
            return _steps > 0;
        }
        if ( guard ) {
            if ( a.at.row == home.row && a.at.column == home.column )
                return false;
            _steps = _ways.find( a.at, afloat, left, most, home, _way, WAY );
            return _steps > 0;
        }
        if ( again )
            return false;
        /* somewhere else: it keeps its direction, but now and then goes anywhere; without any room there it turns */
        for ( int tries = 0; tries < 3; ++tries ) {
            const bool any = !chance( 4 );
            Spot to{}, there[DIRECTIONS] = {};
            uint32_t n = 0, room[DIRECTIONS] = {}, free[DIRECTIONS] = {};
            for ( int r = a.at.row - STEP; r <= a.at.row + STEP; ++r )
                for ( int c = a.at.column - STEP; c <= a.at.column + STEP; ++c ) {
                    const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), a.at.level, false };
                    if ( s.is( a.at ) || _map->index( r, c ) < 0 || !near( s ) || !within( s ) || _ways.costTo( s ) == Ways::NEVER )
                        continue;
                    const int by = directionTo( r - a.at.row, c - a.at.column );
                    ++room[by];
                    if ( _ways.enters( s ) || _ways.held( s ) != Ways::FREE || _ways.guarded( s ) >= 0 || _ways.sea( s ) != afloat || ( _ways.blocked( s ) && !_ways.bridge( s ) ) )
                        continue;
                    if ( !chance( ++free[by] ) )
                        there[by] = s;
                    if ( ( any || ( m.heading && ( r - a.at.row ) * ROW_BY[m.heading - 1] + ( c - a.at.column ) * COLUMN_BY[m.heading - 1] > 0 ) ) && !chance( ++n ) )
                        to = s;
                }
            const uint32_t widest = *std::max_element( room, room + DIRECTIONS );
            int turn = 0;
            uint32_t k = 0;
            for ( int d = 0; d < DIRECTIONS; ++d )
                if ( room[d] + 4 >= widest && !chance( ++k ) )
                    turn = d;
            if ( !n && !m.heading && !any && free[turn] )
                to = there[turn], n = 1;
            if ( !n ) {
                m.heading = static_cast<uint8_t>( turn + 1 );
                continue;
            }
            if ( any || !m.heading )
                m.heading = static_cast<uint8_t>( directionTo( to.row - a.at.row, to.column - a.at.column ) + 1 );
            if ( !chance( m.patrol == WANDERS ? 4 : 3 ) )
                return false;
            _steps = _ways.path( a.at, to, _way, WAY );
            return _steps > 0;
        }
        return false;
    }

    /* one thing of their turn after another, as turns() */
    World::Turn World::wild( const uint32_t ms )
    {
        while ( _which < _armies && ( _beat >= BEATS || !prowls( _which ) ) ) {
            ++_which;
            _beat = 0;
        }
        if ( _which >= _armies ) {
            _phase = NEXT;
            return THINKS;
        }
        choose( _which );
        if ( !prowl( _beat++ > 0 ) || !go( ms ) )
            _beat = BEATS;
        else {
            ++tale.prowls;
            _phase = GOES;
            _seen = visible();
        }
        return THINKS;
    }
}
