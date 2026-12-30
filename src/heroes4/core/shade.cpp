/*
 * pico-heroes - see h4.h: Stealth, who is not seen. An army is as well hidden as the worst of it, and found by the best Scouting among
 * those who look: as far as they see at all, and one step better right beside them.
 * NOT hw-tested.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"
#include "skills.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace h4
{
    namespace
    {
        constexpr int BESIDE = 2, BY_VISIONS = 4, OF_BANDITS = 2, BEST = 5;
        constexpr uint16_t SLIPPED = 0x8000; /* | an army: in the list of who has visited what */
        int32_t square( const int32_t v )
        {
            return v * v;
        }
    }

    int World::hides( const Stack ( &s )[STACKS] ) const
    {
        int is = BEST + 1;
        for ( const Stack & k : s ) {
            if ( k.what == NONE || ( !( k.what & HERO ) && k.many <= 0 ) || ( k.what & HERO && _deeds[k.what & ~HERO].dead ) )
                continue;
            is = std::min<int>( is, k.what & HERO ? _map->hero[k.what & ~HERO].skill[skill::STEALTH] : strcasecmp( _creature[k.what].word, "bandit" ) ? 0 : OF_BANDITS );
            if ( !is )
                return 0;
        }
        return is > BEST ? 0 : is;
    }
    int World::spies( const Stack ( &s )[STACKS] ) const
    {
        int is = 0;
        for ( const Stack & k : s )
            if ( k.what != NONE && !( k.what & HERO && _deeds[k.what & ~HERO].dead ) )
                is = std::max<int>( is, !( k.what & HERO ) ? _creature[k.what].level - 2 : _deeds[k.what & ~HERO].spells & SIGHT ? std::max<int>( _map->hero[k.what & ~HERO].skill[skill::SCOUTING], BY_VISIONS ) : _map->hero[k.what & ~HERO].skill[skill::SCOUTING] );
        return is;
    }
    int World::farthest( const Army & a ) const
    {
        int range = a.boat != 255 ? 3 : 0;
        for ( const Stack & s : a.stack )
            if ( s.what != NONE && !( s.what & HERO && _deeds[s.what & ~HERO].dead ) )
                range = std::max( range, s.what & HERO ? 10 + _map->hero[s.what & ~HERO].skill[skill::SCOUTING] + boon( s.what & ~HERO, B_SEES ) : 9 );
        return range;
    }

    /* whether nobody of the player finds the army, were it in sight or not */
    bool World::unseen( const int army, const int player ) const
    {
        const Army & a = _army[army];
        const int is = friends( a.owner, player ) || a.empty() ? 0 : hides( a.stack );
        if ( !is )
            return false;
        for ( int i = 0; i < _armies; ++i ) {
            const Army & b = _army[i];
            if ( !b.there || !friends( b.owner, player ) || b.empty() || b.at.level != a.at.level )
                continue;
            const int r = std::abs( a.at.row - b.at.row ), c = std::abs( a.at.column - b.at.column );
            const bool beside = std::max( r, c ) <= BESIDE;
            if ( spies( b.stack ) + beside >= is && ( beside || square( r ) + square( c ) <= square( farthest( b ) ) ) )
                return false;
        }
        for ( int i = 0; i < _towns; ++i ) {
            const Thing & t = where( _town[i] );
            if ( friends( t.owner, player ) && t.level == a.at.level && square( a.at.row - t.row ) + square( a.at.column - t.column ) < square( 10 ) && spies( _town[i].stack ) >= is )
                return false;
        }
        return true;
    }

    /* The ways are those of this army now: who does not see it does not keep it, and whom its player does not see is not in its way */
    void World::shies( const int army )
    {
        const int sly = hides( _army[army].stack );
        uint32_t sum = static_cast<uint32_t>( me ) << 4 | static_cast<uint32_t>( sly );
        bool some = sly > 1;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner != me && unseen( i, me ) ) {
                sum = ( sum ^ static_cast<uint32_t>( i + 1 ) ) * 16777619u;
                some = true;
            }
        _sly = static_cast<uint8_t>( sly );
        _ways.with = this;
        _ways.minds = some ? +[]( const void * const w, const Spot & s, const bool keeps ) { return static_cast<const World *>( w )->minds( s, keeps ); } : nullptr;
        if ( sum == _shies )
            return;
        _shies = sum;
        for ( int l = 0; l < _map->levels; ++l )
            _ways.guard( l );
    }
    bool World::minds( const Spot & s, const bool keeps ) const
    {
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & a = _army[i]; a.there && a.at.is( s ) )
                return !( a.owner != me && unseen( i, me ) ) && ( !keeps || _sly < 2 || spies( a.stack ) + 1 >= _sly );
        return true;
    }
    /* somebody who was not seen when the way was chosen: he stands there, or keeps the cell */
    int World::ambush( const Spot & s, const bool there ) const
    {
        for ( int i = 0; _ways.minds && i < _armies; ++i ) {
            const Army & a = _army[i];
            if ( !a.there || friends( a.owner, me ) || a.empty() || a.at.level != s.level || std::abs( a.at.row - s.row ) > BESIDE || std::abs( a.at.column - s.column ) > BESIDE || !hides( a.stack ) )
                continue;
            if ( there ? a.at.is( s ) : unseen( i, me ) && ( a.owner >= PLAYERS || hides( a.stack ) == spies( _army[chosen].stack ) + 1 ) && _ways.reaches( a.at, s ) )
                return i;
        }
        return -1;
    }

    /* once for each hero and army it slips by: a quarter of what a victory would have taught */
    void World::slips()
    {
        const Army & a = _army[chosen];
        const int is = me < PLAYERS ? hides( a.stack ) : 0;
        for ( int i = 0; is > 1 && i < _armies; ++i ) {
            const Army & b = _army[i];
            if ( !b.there || b.owner < PLAYERS || b.empty() || b.at.level != a.at.level || std::abs( b.at.row - a.at.row ) > BESIDE || std::abs( b.at.column - a.at.column ) > BESIDE || spies( b.stack ) + 1 >= is )
                continue;
            uint32_t all = 0;
            for ( const Stack & s : b.stack )
                if ( s.what != NONE && !( s.what & HERO ) )
                    all += static_cast<uint32_t>( _creature[s.what].experience ) * static_cast<uint32_t>( std::max<int32_t>( s.many, 0 ) );
            if ( me == eye )
                all = all * 100 / static_cast<uint32_t>( setup.hard() );
            for ( int k = 0; k < STACKS; ++k ) {
                const int hero = a.stack[k].what != NONE && a.stack[k].what & HERO ? a.stack[k].what & ~HERO : -1;
                const Pair now{ static_cast<uint16_t>( SLIPPED | i ), static_cast<uint16_t>( hero ) };
                if ( hero < 0 || std::any_of( _visit, _visit + _visits, [&]( const Pair & p ) { return p.a == now.a && p.b == now.b; } ) )
                    continue;
                more( _visit, _visits, now );
                _slip[k] = { static_cast<uint16_t>( hero ), _slip[k].hero == hero ? _slip[k].experience + ( all + 2 ) / 4 : ( all + 2 ) / 4 };
            }
        }
    }
    /* where it stops they are told of it */
    void World::slipped()
    {
        int n = 0;
        char names[160] = "";
        uint32_t at = 0;
        for ( const Slip & s : _slip )
            n += s.experience > 0;
        if ( !n )
            return;
        say->kind = Say::TELLS;
        say->icons = say->rows = 0;
        say->title[0] = 0;
        say->tune = nullptr;
        int one = -1;
        for ( Slip & s : _slip ) {
            if ( s.experience ) {
                learn( s.hero, s.experience );
                one = s.hero;
                at += static_cast<uint32_t>( snprintf( names + at, sizeof names - at, "%s%s", at ? ", " : "", _map->hero[s.hero].name ) );
                at = std::min<uint32_t>( at, sizeof names - 1 );
            }
            s = {};
        }
        char text[200];
        phrase( n > 1 ? "stealth_use_plural.misc" : "stealth_use_singular.misc", text, sizeof text );
        char * to = say->text;
        const char * const end = to + sizeof say->text - sizeof names;
        for ( const char * p = text; *p && to < end; ) {
            const auto is = [&]( const char * const word ) { return !strncasecmp( p, word, strlen( word ) ); };
            if ( is( "%hero_names" ) || is( "%hero_name" ) ) {
                to += snprintf( to, sizeof names, "%s", names );
                p += is( "%hero_names" ) ? 11 : 10;
            }
            else if ( is( "%his" ) ) {
                char is_[24];
                to += snprintf( to, sizeof is_, "%s", spoken( "%his", _map->hero[one].man == 1, is_, sizeof is_ ) );
                p += 4;
            }
            else
                *to++ = *p++;
        }
        *to = 0;
        if ( me != eye )
            say->kind = Say::NOTHING, say->icons = 0;
    }

    /* Where an enemy who is seen can come to when it is his turn: the game shows no more than three cells around him, and less when he keeps
     * nearer to his place. */
    void World::menace( uint32_t * const steps ) const
    {
        constexpr int FAR = 3, SIDE = FAR * 2 + 1;
        for ( int i = 0; i < _armies; ++i ) {
            const Army & a = _army[i];
            if ( !a.there || a.empty() || friends( a.owner, me ) || a.at.level != _army[chosen].at.level )
                continue;
            const int patrol = _march[i].patrol, far = patrol && patrol != GUARDS && patrol != WANDERS ? std::min( patrol, FAR ) : FAR;
            const auto near = [&]( const int k ) { return std::max( std::abs( _way[k].row - a.at.row ), std::abs( _way[k].column - a.at.column ) ) <= far; };
            int k = 0;
            while ( k < _steps && k < ARROWS && !near( k ) )
                ++k;
            if ( k == _steps || k == ARROWS || ( !_fog.lifted && ( _fog.at( a.at.row, a.at.column, a.at.level ) != Fog::SEEN || unseen( i, me ) ) ) )
                continue;
            uint8_t been[SIDE * SIDE] = {};
            Spot next[SIDE * SIDE * 2];
            int from = 0, to = 0;
            const auto mark = [&]( const Spot & s ) -> uint8_t & { return been[( s.row - a.at.row + FAR ) * SIDE + s.column - a.at.column + FAR]; };
            next[to++] = a.at;
            mark( a.at ) = 1 << a.at.up;
            while ( from < to ) {
                const Spot s = next[from++];
                for ( int d = 0; d < DIRECTIONS; ++d ) {
                    Spot t;
                    if ( !_ways.next( s, d, t ) || std::max( std::abs( t.row - a.at.row ), std::abs( t.column - a.at.column ) ) > far || mark( t ) >> t.up & 1 || !_ways.there( t ) || _ways.wall( s, d ) || ( !t.up && _ways.sea( t ) != ( a.boat != 255 ) ) )
                        continue;
                    mark( t ) |= 1 << t.up;
                    next[to++] = t;
                }
            }
            for ( ; k < _steps && k < ARROWS; ++k )
                if ( near( k ) && been[( _way[k].row - a.at.row + FAR ) * SIDE + _way[k].column - a.at.column + FAR] >> ( _way[k].up != 0 ) & 1 )
                    steps[k / 32] |= 1u << ( k % 32 );
        }
    }
}
