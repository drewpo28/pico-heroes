/*
 * pico-heroes - see h4.h: who leaves an army before the battle and joins the one it met: by Charm for nothing, by Diplomacy for half the price.
 * Only an army that is three times as strong is listened to, and the same skills on the other side work against it.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"
#include "skills.h"

#include <algorithm>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr int STRONGER = 3;
        int byCharm( const int well ) /* per cent of each kind; Diplomacy: twice as many */
        {
            return well ? 10 + 5 * well : 0;
        }
    }

    bool World::sways( Sway & to ) const
    {
        for ( auto & side : to.who )
            std::fill( side, side + STACKS, Stack{ NONE, 0 } );
        to.hero[0] = to.hero[1] = -1;
        to.cost = 0;
        if ( _against != AN_ARMY || chosen < 0 || met < 0 )
            return false;
        const Army &a = _army[chosen], &b = _army[met];
        const auto worth = [this]( const Army & of ) {
            int64_t all = 0;
            for ( const Stack & s : of.stack )
                if ( s.what != NONE )
                    all += s.what & HERO ? _deeds[s.what & ~HERO].dead ? 0 : 100 * ( _deeds[s.what & ~HERO].level + 1 ) : static_cast<int64_t>( _creature[s.what].experience ) * s.many;
            return all;
        };
        if ( worth( a ) < worth( b ) * STRONGER )
            return false;
        int who[2] = { -1, -1 };
        int well[2] = { bestOf( a.stack, skill::CHARM, who ), bestOf( a.stack, skill::DIPLOMACY, who + 1 ) };
        for ( int how = 0; how < 2; ++how ) /* who has only the necklace or the medal */
            for ( int i = 0; i < STACKS && who[how] < 0; ++i )
                if ( const uint16_t h = a.stack[i].what; h != NONE && h & HERO && !_deeds[h & ~HERO].dead && trained( h & ~HERO, how ? "diplomacy" : "charm" ) )
                    who[how] = h & ~HERO;
        const int against_ = 2 * std::max( byCharm( bestOf( b.stack, skill::CHARM ) ), byCharm( bestOf( b.stack, skill::DIPLOMACY ) ) );
        for ( int how = 0; how < 2; ++how ) {
            const int power = byCharm( well[how] ) * ( how + 1 ) - against_ / ( 2 - how ) + ( who[how] < 0 ? 0 : trained( who[how], how ? "diplomacy" : "charm" ) );
            well[how] = std::max( well[how], 1 );
            if ( power <= 0 || who[how] < 0 )
                continue;
            to.hero[how] = static_cast<int16_t>( who[how] );
            int left = 60 * ( how + 1 ) * well[how];
            left += left * ( _deeds[who[how]].level - 1 ) / 10;
            Stack mine[STACKS];
            memcpy( mine, a.stack, sizeof mine );
            int n = 0;
            for ( const Stack & s : b.stack ) {
                if ( s.what == NONE || s.what & HERO )
                    continue;
                const Creature & c = _creature[s.what];
                const uint64_t is = abilities( c.word );
                bool no = !c.experience || !strcasecmp( c.word, "mermaid" ) || !strcasecmp( c.word, "sea monster" ) || ( !how && is & ( 1ull << UNDEAD | 1ull << MACHINE ) );
                for ( const Stack & k : a.stack ) /* nobody comes to those who are opposed to it */
                    if ( how && k.what != NONE ) {
                        const int by = k.what & HERO ? alignmentOf( k.what & ~HERO ) : _creature[k.what].alignment, far = ( by - c.alignment + 5 ) % 5;
                        no = no || ( by < 5 && c.alignment < 5 && ( far == 2 || far == 3 ) );
                    }
                const int many = no ? 0 : std::min( s.many * power / 100, left / c.experience );
                if ( !many || !into( mine, s.what, many ) )
                    continue;
                left -= many * c.experience;
                into( to.who[how], s.what, many );
                to.cost += how ? c.cost[GOLD] * many : 0;
                n += many;
            }
            if ( !n )
                to.hero[how] = -1;
        }
        to.cost /= 2;
        return to.any( 0 ) || to.any( 1 );
    }

    void World::remove( Army & a, const Stack ( &gone )[STACKS] )
    {
        for ( const Stack & g : gone ) {
            int n = g.what == NONE ? 0 : g.many;
            for ( Stack & s : a.stack )
                if ( n && s.what == g.what ) {
                    const int k = std::min<int>( n, s.many );
                    n -= k;
                    s.many = static_cast<uint16_t>( s.many - k );
                    if ( !s.many )
                        s = { NONE, 0 };
                }
        }
    }

    bool World::sway( const Sway & s, const int how )
    {
        if ( how < 0 || how > 1 || !s.any( how ) || _against != AN_ARMY || chosen < 0 || met < 0 || ( how && funds[me][GOLD] < s.cost ) )
            return false;
        Army &a = _army[chosen], &b = _army[met];
        if ( how )
            gain( me, GOLD, -s.cost );
        if ( b.owner == eye && eye < PLAYERS ) {
            Tiding t = { how ? Tiding::BRIBED : Tiding::CHARMED, static_cast<uint8_t>( how ? skill::DIPLOMACY : skill::CHARM ), static_cast<uint16_t>( s.hero[how] ), {} };
            std::copy( s.who[how], s.who[how] + STACKS, t.what );
            tide( t );
        }
        remove( b, s.who[how] );
        for ( const Stack & k : s.who[how] )
            if ( k.what != NONE )
                into( a.stack, k.what, k.many );
        if ( b.empty() ) { /* there is nobody left to fight */
            _against = PEACE;
            vanish( met, chosen );
        }
        else {
            reshape( met );
            stand( met );
        }
        reshape( chosen );
        stand( chosen );
        _fog.begin();
        watch();
        ++changes;
        ++owns;
        return true;
    }
}
