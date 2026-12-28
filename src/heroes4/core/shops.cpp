/*
 * pico-heroes - see h4.h: what the smiths and the conservatories sell. A place of the map keeps only a number that its wares follow from.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "magic.h"
#include "table.h"
#include "window.h"

namespace h4
{
    namespace
    {
        const char * const ARMS[] = { "axe", "chainmail", "crossbow", "leather_armor", "plate_mail", "shield", "telescope" }, *const BLADES[] = { "greatsword", "longbow", "longsword", "mages_staff" };
        constexpr int POTION = 8; /* of Relic::level */
        const uint8_t LEVELS[5] = { 2, 2, 2, 2, 1 }; /* parchments of each */
        struct Dice /* the same numbers each time */
        {
            uint32_t s;
            int below( const int n )
            {
                s = s * 1103515245u + 12345u;
                return static_cast<int>( ( s >> 16 & 0x7FFF ) % static_cast<uint32_t>( n ) );
            }
        };
    }

    /* the first five are potions; NONE: nothing */
    void World::wares( const int place, uint16_t ( &to )[WARES] ) const
    {
        std::fill_n( to, int( WARES ), NONE );
        const Place & p = _map->place[place];
        Dice dice{ _state[place].what[0] * 2654435761u + static_cast<uint32_t>( place ) };
        int n = 0;
        if ( KIND[p.kind].is == IS_SHELF ) {
            const Shelf * const shelf = _map->shelfOf( p.thing );
            const auto bit = []( const uint8_t * const b, const int i ) { return i < 192 && b[i >> 3] >> ( i & 7 ) & 1; };
            for ( int level = 1; level <= 5; ++level ) {
                int left = LEVELS[level - 1];
                const auto among = [&]( const int i ) { return _spell[i].school == p.linked && _spell[i].level == level && _spell[i].is( TEACHABLE ) && ( !shelf || bit( shelf->may, i ) ); };
                const auto has = [&]( const int i ) { return std::find( to, to + n, A_PARCHMENT | i ) != to + n; };
                for ( int i = 0; shelf && i < _spells && left && n < WARES; ++i )
                    if ( among( i ) && bit( shelf->must, i ) )
                        to[n++] = static_cast<uint16_t>( A_PARCHMENT | i ), --left;
                while ( left-- && n < WARES ) {
                    int all = 0;
                    for ( int i = 0; i < _spells; ++i )
                        all += among( i ) && !has( i );
                    if ( !all )
                        break;
                    int one = dice.below( all );
                    for ( int i = 0; i < _spells; ++i )
                        if ( among( i ) && !has( i ) && !one-- ) {
                            to[n++] = static_cast<uint16_t>( A_PARCHMENT | i );
                            break;
                        }
                }
            }
            return;
        }
        const auto draws = [&]( const int at, const auto & fits ) {
            const auto free = [&]( const int i ) { return _relic[i].picture && fits( _relic[i] ) && std::find( to, to + WARES, i ) == to + WARES; };
            int all = 0;
            for ( int i = 0; i < _relics; ++i )
                all += free( i );
            int one = all ? dice.below( all ) : -1;
            for ( int i = 0; i < _relics && one >= 0; ++i )
                if ( free( i ) && !one-- )
                    to[at] = static_cast<uint16_t>( i );
        };
        const auto among = []( const char * const * const list, const int k ) {
            return [list, k]( const Relic & r ) { return std::any_of( list, list + k, [&]( const char * const s ) { return hashed( s ) == r.word; } ); };
        };
        for ( int i = 0; i < POTIONS; ++i )
            draws( i, []( const Relic & r ) { return ( r.level & POTION ) != 0; } );
        draws( POTIONS + 1, among( BLADES, 4 ) );
        for ( const int i : { 0, 2, 3 } )
            draws( POTIONS + i, among( ARMS, 7 ) );
    }
    int32_t World::costOf( const int relic ) const
    {
        if ( relic & ( A_SCROLL | A_PARCHMENT ) ) {
            const int level = _spell[relic & 0xFF].level;
            Table t( *_store, "table.spell_artifact_costs" );
            while ( t.row() )
                if ( t.cell( 0 ).is( relic & A_PARCHMENT ? "parchment" : "scroll" ) && static_cast<int>( t.number( 1 ) ) == level )
                    return static_cast<int32_t>( t.number( 2 ) );
            return 500 << std::max( level - 1, 0 );
        }
        Table t( *_store, "table.artifacts" );
        for ( int i = -2; t.row(); ++i )
            if ( i == relic )
                return static_cast<int32_t>( t.number( 5 ) );
        return 0;
    }

    /* who may buy: at a place the army that is there, in a town who is inside and who is at its gate */
    Stack World::customer( const int where_, const int row, const int slot ) const
    {
        if ( where_ & SITE )
            return row || chosen < 0 ? Stack{ NONE, 0 } : _army[chosen].stack[slot];
        return !row && guests( where_ ) ? Stack{ NONE, 0 } : stackOf( where_, row, slot );
    }
    /* a hero puts it on, if there is room; the creatures' things are the army's */
    bool World::buys( const int where_, const int row, const int slot, const int relic, const int32_t cost )
    {
        const Stack s = customer( where_, row, slot );
        if ( s.what == NONE || funds[me][GOLD] < cost )
            return false;
        const bool hero = s.what & HERO && !_deeds[s.what & ~HERO].dead;
        const int who = s.what & ~HERO;
        const uint16_t of = static_cast<uint16_t>( hero ? OF_HERO | who : where_ & SITE ? chosen : row ? gateOf( where_ ) : OF_TOWN | where_ );
        if ( !more( _gift, _gifts, Gift{ of, static_cast<uint16_t>( relic ), SACK, 0 } ) ) {
            lastError = "no memory for the artifacts";
            return false;
        }
        gain( me, GOLD, -cost );
        ++changes;
        uint8_t at, last;
        const bool read = relic & A_PARCHMENT && hero && ( _deeds[who].known[( relic & 0xFF ) >> 3] >> ( relic & 7 ) & 1 );
        for ( bool on = hero && !read && places( relic, at, last ); on && at <= last; ++at )
            if ( puts( _gifts - 1, of, at ) )
                break;
        return true;
    }
}
