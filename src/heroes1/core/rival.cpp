/*
 * pico-heroes - see h1.h: the computer's turn. First it buys, then its heroes go one after another: whoever can go farthest looks over all
 * he can reach, rates it by what it is worth, by what lies around it and by how long the way is, and goes some steps towards the best.
 *
 * What everything is worth, how a battle is reckoned, what is bought and how the ways are rated is the original's as OpenHeroes1
 * (github.com/sonchau-dev/openheroes1) found and wrote it down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence,
 * ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace h1
{
    namespace
    {
        constexpr int CELLS = SIZE * SIZE, BUCKETS = 16, LABELS = 8192;
        constexpr int32_t FAR = 1 << 30, UNKNOWN = INT32_MIN;
        constexpr int ARCHER = 1, GOBLIN = 6, CYCLOPS = 11, SPRITE = 12, PHOENIX = 17, GRIFFIN = 20, DRAGON = 23, ROGUE = 24, GHOST = 26;
        constexpr int THE_DRAGONS = 22, THE_LIGHTHOUSE = 23, DAY = 60;
        enum Mark : uint8_t { THING = 1, WILD_ONES = 2, SHIP_ = 4, HERO_ = 8, BEATEN = 32 };
        constexpr float BEATS = .6f; /* a way leads past monsters only if they are weaker than that */
        constexpr int32_t BASE[STUFFS] = { 250, 250, 200, 250, 250, 250, 1 };

        constexpr int32_t RELIC_WORTH[RELICS] = { 9000, 22000, 18000, 14000, 6000, 4000, 4000, 5600, 1200, 1200, 1200, 1200, -1200, 2000, 1800, 1800, 2000, 1000, 3600,
                                                  5600, 4000,  5040,  2700,  3900, 4950, 5850, 7000, 6000, 4000, 4500, 2250, 1200,  1200, 1200, 1200, 3500, 1500 };
        /* spells of battle; the door only when it is to be learnt */
        constexpr int16_t SPELL_WORTH[SPELLS] = { 300, 400, 350, 250, 150, 0, 0, 100, 400, 350, 500, 0, 900, 0, 0, 1000, 500, 700, 300, 700, 0, 0, 0, 2000, 550, 1700, 0, 0, 0 };
        bool byPower( const int spell )
        {
            return spell == FIREBALL || spell == LIGHTNING || spell == RESURRECT || spell == ARMAGEDDON || spell == STORM || spell == METEORS;
        }
        constexpr float SKILL[41] = { .63f, .63f, .63f, .63f, .63f, .63f, .64f, .65f, .67f, .68f,  .7f,   .72f,  .74f,  .76f,  .78f,  .81f,  .84f,  .87f,  .91f,  .95f, 1.f,
                                      1.05f, 1.1f, 1.15f, 1.22f, 1.28f, 1.36f, 1.44f, 1.53f, 1.63f, 1.74f, 1.86f, 1.99f, 2.14f, 2.3f, 2.48f, 2.67f, 2.86f, 2.86f, 2.86f, 2.86f };
        constexpr float POWER[21] = { 1.f, 1.1f, 1.21f, 1.33f, 1.46f, 1.61f, 1.77f, 1.95f, 2.14f, 2.36f, 2.59f, 2.85f, 3.14f, 3.45f, 3.8f, 4.18f, 4.59f, 5.f, 5.f, 5.f, 5.f };
        constexpr float TIMES[21] = { 0.f, 1.f, 1.7f, 2.2f, 2.6f, 2.95f, 3.27f, 3.56f, 3.81f, 4.04f, 4.25f, 4.45f, 4.64f, 4.83f, 5.01f, 5.19f, 5.36f, 5.53f, 5.68f, 5.82f, 5.96f };
        constexpr uint8_t RANK[CREATURES] = { 9, 17, 20, 31, 42, 60, 14, 17, 24, 30, 44, 57, 15, 19, 23, 29, 37, 64, 16, 19, 25, 31, 43, 139, 22, 27, 59, 43 };
        constexpr int32_t HOUSES[4][TIERS] = { { 858, 2225, 2816, 7385, 13754, 29785 }, { 1684, 2256, 3736, 7213, 15181, 27684 }, { 1802, 2615, 3414, 6967, 12212, 38141 }, { 1956, 2607, 3869, 7510, 16002, 111967 } };
        constexpr int32_t GUILDS[FLOORS] = { 4000, 6500, 8500, 10500 };

        bool gate( const int kind )
        {
            return kind == A_TOWN || kind == A_CASTLE || kind == A_TOWN_GATE;
        }
        bool jumps( const int kind )
        {
            return kind == LITHS || kind == A_WHIRLPOOL;
        }
        int32_t plain( const Stack * const army )
        {
            int64_t sum = 0;
            for ( int i = 0; army && i < STACKS; ++i )
                sum += army[i].many > 0 ? static_cast<int64_t>( army[i].many ) * worthOf( army[i].kind ) : 0;
            return static_cast<int32_t>( std::min<int64_t>( sum, INT32_MAX / 4 ) );
        }
        int32_t healthOf( const Stack * const army )
        {
            int64_t sum = 0;
            for ( int i = 0; i < STACKS; ++i )
                sum += army[i].many > 0 ? static_cast<int64_t>( army[i].many ) * BREED[army[i].kind].health : 0;
            return static_cast<int32_t>( std::min<int64_t>( sum, INT32_MAX / 4 ) );
        }
        void five( const int kind, const int many, Stack to[STACKS] )
        {
            for ( int i = 0; i < STACKS; ++i )
                to[i] = { static_cast<uint8_t>( kind ), static_cast<int16_t>( many / STACKS + ( i < many % STACKS ) ) };
        }
        int32_t relicsOf( const Hero & h )
        {
            int32_t sum = 0;
            for ( int i = 0; i < h.relics; ++i )
                sum += relicWorth( h.bag[i] );
            return sum;
        }
        int away( const int x, const int y, const int cell )
        {
            return std::abs( cell / SIZE - x ) + std::abs( cell % SIZE - y );
        }
    }

    int32_t relicWorth( const int relic )
    {
        return RELIC_WORTH[relic % RELICS];
    }
    int32_t forceOf( const Stack army[STACKS], const Hero * const h, const Keep * const keep )
    {
        static const struct
        {
            uint8_t above;
            float more;
        } ROWS_[] = { { 180, 1.7f }, { 140, 1.3f }, { 100, 1.1f }, { 75, .95f }, { 50, .81f }, { 35, .57f }, { 23, .37f }, { 16, .25f }, { 11, .13f }, { 8, .06f }, { 5, 0.f }, { 3, -.05f }, { 2, -.1f } };
        float sum = 0;
        for ( int i = 0; i < STACKS; ++i ) {
            const Stack & s = army[i];
            if ( s.many <= 0 )
                continue;
            float more = -.14f;
            for ( const auto & r : ROWS_ )
                if ( s.many > r.above ) {
                    more = r.more;
                    break;
                }
            more *= BREED[s.kind].shots || s.kind == SPRITE || s.kind == ROGUE ? .7f : s.kind == GRIFFIN ? 1.2f : 1.f;
            sum += static_cast<float>( s.many ) * static_cast<float>( worthOf( s.kind ) ) * ( 1 + more );
        }
        const float skill = h ? SKILL[std::clamp( h->skillOf( STRIKES ) + h->skillOf( SHIELDS ) + 20, 0, 40 )] : 1.f;
        if ( h && sum > 0 ) {
            sum *= skill;
            const int morale = std::clamp( h->mixed() + h->morale(), -3, 3 );
            sum *= morale > 0 ? static_cast<float>( morale + 48 ) / 48 : static_cast<float>( morale + 24 ) / 24;
            sum *= static_cast<float>( h->luck() + 16 ) / 16;
            float magic = 0, best = 0;
            const int power = std::clamp( h->skillOf( CASTS ), 0, 20 );
            for ( int i = 0; i < h->spells && h->book; ++i ) {
                const int s = h->page[i].spell;
                const float v = SPELL_WORTH[s] * ( !byPower( s ) ? 1.f : power == 1 ? .25f : power == 2 ? .5f : POWER[power] ) * TIMES[std::min<int>( h->page[i].times, 20 )];
                magic += v;
                best = std::max( best, v );
            }
            magic = std::min( magic, 3.5f * best );
            sum += magic > 2 * sum ? 1.25f * sum : magic > 1.5f * sum ? sum : magic > sum ? .75f * sum : magic;
        }
        if ( keep && keep->walls && sum > 0 ) {
            const float tower = 120.f * keep->power * skill;
            sum += tower > 2 * sum ? 1.5f * sum : tower > 1.5f * sum ? 1.25f * sum : tower > sum ? .9f * sum : tower;
        }
        return static_cast<int32_t>( std::min( sum, 5e8f ) );
    }

    /* ---- the beginning and the end ---- */
    bool Rival::open( World & w, Map & m )
    {
        close();
        _w = &w;
        _m = &m;
        _marks = static_cast<uint8_t *>( bigAlloc( CELLS ) );
        _from = static_cast<uint8_t *>( bigAlloc( CELLS ) );
        _guard = static_cast<uint16_t *>( bigAlloc( CELLS * sizeof( uint16_t ) ) );
        _pass = static_cast<uint16_t *>( bigAlloc( CELLS * sizeof( uint16_t ) ) );
        _found = static_cast<uint16_t *>( bigAlloc( CELLS * sizeof( uint16_t ) ) );
        _candidate = static_cast<uint16_t *>( bigAlloc( CANDIDATES * sizeof( uint16_t ) ) );
        _candidateCost = static_cast<uint16_t *>( bigAlloc( CANDIDATES * sizeof( uint16_t ) ) );
        _cost = static_cast<int32_t *>( bigAlloc( CELLS * sizeof( int32_t ) ) );
        _pots = static_cast<int32_t *>( bigAlloc( CELLS * sizeof( int32_t ) ) );
        _sure = static_cast<int8_t *>( bigAlloc( CELLS ) );
        _label = static_cast<Label *>( bigAlloc( LABELS * sizeof( Label ) ) );
        if ( !_marks || !_from || !_guard || !_pass || !_found || !_candidate || !_candidateCost || !_cost || !_pots || !_sure || !_label ) {
            close();
            lastError = "no memory for the other players";
            return false;
        }
        std::fill( _cost, _cost + CELLS, FAR );
        std::fill( _goal, _goal + HEROES, NOWHERE );
        std::fill( _wish, _wish + PLAYERS, 0 );
        _founds = 0;
        count = {};
        dragons = ultimate = false;
        return true;
    }
    void Rival::close()
    {
        for ( void * const p : { static_cast<void *>( _marks ), static_cast<void *>( _from ), static_cast<void *>( _guard ), static_cast<void *>( _pass ), static_cast<void *>( _found ), static_cast<void *>( _candidate ),
                                 static_cast<void *>( _candidateCost ), static_cast<void *>( _cost ), static_cast<void *>( _pots ), static_cast<void *>( _sure ), static_cast<void *>( _label ) } )
            bigFree( p );
        _marks = _from = nullptr;
        _guard = _pass = _found = _candidate = _candidateCost = nullptr;
        _cost = _pots = nullptr;
        _sure = nullptr;
        _label = nullptr;
        _state = IDLE;
    }
    int Rival::roll( const int least, const int most )
    {
        return least + static_cast<int>( _m->chance( most - least + 1 ) );
    }
    void Rival::begin( const int player )
    {
        _me = player;
        _hired = _again = false;
        std::fill( _done, _done + HEROES, 0 );
        _state = _marks && _w->_kingdom[player].plays ? BUYS : IDLE;
    }
    Hero * Rival::him()
    {
        const int i = _w->chosen;
        return i >= 0 && _w->_hero[i].id == _id && _w->_hero[i].owner == _me ? &_w->_hero[i] : nullptr;
    }

    /* ---- what everything is worth to this player today ---- */
    void Rival::reckon()
    {
        const int day = _w->day;
        _e.ad = .4f;
        _e.b1 = .3f;
        _e.b5 = .3f * ( day < 5 ? 1.6f : day < 10 ? 1.4f : day < 20 ? 1.2f : day < 30 ? 1.f : .8f );
        _w->incomeOf( _me, _e.income );
        const int32_t * const funds = _w->_kingdom[_me].funds;
        float have[STUFFS], sum = 0;
        for ( int i = 0; i < STUFFS; ++i )
            sum += have[i] = ( static_cast<float>( funds[i] ) + 3.5f * static_cast<float>( _e.income[i] ) ) * static_cast<float>( BASE[i] );
        const float mean = std::max( sum / STUFFS, 1.f );
        _e.mean = 0;
        for ( int i = 0; i < STUFFS; ++i ) {
            _e.worth[i] = static_cast<float>( BASE[i] ) / ( .5f * have[i] / mean + .5f );
            _e.mean += i == GOLD ? 0 : _e.worth[i] / GOLD;
        }
        float armies = 1000;
        for ( int i = 0; i < _w->_heroes; ++i )
            armies += _w->_hero[i].owner == _me ? static_cast<float>( plain( _w->_hero[i].army ) ) : 0;
        for ( int i = 0; i < _m->towns; ++i )
            armies += _w->_townOwner[i] == _me ? static_cast<float>( plain( _w->_burg[i].guard.army ) ) : 0;
        _e.f9 = static_cast<float>( funds[GOLD] + _e.income[GOLD] ) / armies + _e.b1;
    }
    bool Rival::pays( const int32_t cost[STUFFS] ) const
    {
        for ( int i = 0; i < STUFFS; ++i )
            if ( cost[i] && _w->_kingdom[_me].funds[i] - _holds[i] < cost[i] )
                return false;
        return true;
    }
    float Rival::waits( const int32_t cost[STUFFS] ) const
    {
        int most = 0;
        for ( int i = 0; i < STUFFS; ++i )
            if ( const int32_t less = cost[i] - ( _w->_kingdom[_me].funds[i] - _holds[i] ); cost[i] && less > 0 )
                most = std::max<int>( most, _e.income[i] ? less / _e.income[i] + 1 : 99 );
        return std::max( 0.f, 1 - .15f * static_cast<float>( most ) );
    }
    float Rival::dearness( const int32_t cost[STUFFS] ) const
    {
        float sum = 0;
        for ( int i = 0; i < STUFFS; ++i )
            sum += static_cast<float>( cost[i] ) * _e.worth[i];
        return std::max( sum, 1.f );
    }

    /* ---- what is bought ---- */
    float Rival::houseWorth( const int town, const int building ) const
    {
        const Burg & b = _w->_burg[town];
        const int side = _m->town[town].side;
        int dwellings = 0, top = -1;
        for ( int k = 0; k < TIERS; ++k )
            if ( b.has( DWELLING + k ) ) {
                ++dwellings;
                top = k;
            }
        const float n = static_cast<float>( dwellings ), lives = ( _e.ad + .66f ) * ( 2 * _e.b1 + .33f ), rests = 2 * _e.ad + .33f;
        switch ( building ) {
        case GUILD:
            return b.floors >= FLOORS ? 0 : static_cast<float>( GUILDS[b.floors] - ( b.floors ? GUILDS[b.floors - 1] : 0 ) ) * rests * 1.33f;
        case THIEVES:
            return 1500;
        case TAVERN:
            return 500.f * static_cast<float>( plain( b.guard.army ) ) / 3000;
        case DOCK:
            return 0;
        case WELL:
            return 3000 * lives * ( .66f + .33f * n );
        case WALLS:
            return 12000 * rests * ( 1.6f - .2f * n );
        default:
            break;
        }
        const int tier = building - DWELLING;
        const uint8_t rank = RANK[breedOf( side, tier )];
        int same = 0;
        for ( int k = 0; k < TIERS; ++k )
            if ( b.has( DWELLING + k ) && b.many[k] > 0 && RANK[breedOf( side, k )] * 6 > rank * 5 )
                return 0;
        for ( int i = 0; i < _m->towns; ++i )
            same += i != town && _w->_townOwner[i] == _me && _m->town[i].side == side && _w->_burg[i].has( building );
        return static_cast<float>( HOUSES[side][tier] ) * lives * ( 1 - .05f * static_cast<float>( same ) ) * ( tier < top ? std::max( 1.66f - .33f * n, .1f ) : 1.f ) * ( b.has( WELL ) ? 1.1f : 1.f );
    }
    int32_t Rival::bricks( const int town ) const /* what a town is worth by its buildings */
    {
        const Burg & b = _w->_burg[town];
        int32_t sum = b.floors ? GUILDS[b.floors - 1] : 0;
        for ( int k = 0; k < TIERS; ++k )
            sum += b.has( DWELLING + k ) ? HOUSES[_m->town[town].side][k] : 0;
        return sum + ( b.has( THIEVES ) ? 1500 : 0 ) + ( b.has( TAVERN ) ? 500 : 0 ) + ( b.has( DOCK ) ? 2000 : 0 ) + ( b.has( WELL ) ? 3000 : 0 ) + ( b.has( WALLS ) ? 12000 : 0 );
    }
    int Rival::heroesMost() const
    {
        int plays = 0;
        for ( const Kingdom & k : _w->_kingdom )
            plays += k.plays;
        const int towns = _w->townsOf( _me );
        return 3 + ( plays == 2 || plays == 3 ) + ( towns >= 5 ) + ( towns >= 10 );
    }

    void Rival::offer( Deal & best, const Deal::What what, const int town, const int which, const int many, const int32_t cost[STUFFS], const float raw, const float noisy )
    {
        if ( raw <= 0 || noisy <= best.score )
            return;
        best.what = what;
        best.town = static_cast<int8_t>( town );
        best.which = static_cast<int8_t>( which );
        best.many = static_cast<int16_t>( many );
        best.score = noisy;
        std::copy( cost, cost + STUFFS, best.cost );
    }

    void Rival::buy()
    {
        World & w = *_w;
        int32_t * const funds = w._kingdom[_me].funds;
        std::fill( _holds, _holds + STUFFS, 0 );
        reckon();
        sail();
        for ( int round = 0; round < 64; ++round ) {
            if ( funds[GOLD] - _holds[GOLD] < 200 || !w.townsOf( _me ) )
                return;
            reckon();
            Deal best;
            int32_t cost[STUFFS];
            /* each garrison ought to have its share */
            float all = 0, weights = 0;
            for ( int i = 0; i < _m->towns; ++i )
                if ( w._townOwner[i] == _me ) {
                    all += static_cast<float>( plain( w._burg[i].guard.army ) + 400 );
                    weights += _m->town[i].castle ? 10 : 7;
                }
            for ( int i = 0; i < _m->towns; ++i ) {
                if ( w._townOwner[i] != _me )
                    continue;
                const Town & t = _m->town[i];
                const Burg & b = w._burg[i];
                const int at = w.heroAt( t.x, t.y );
                const Hero * const guest = at >= 0 && w._hero[at].owner == _me ? &w._hero[at] : nullptr;
                const auto last = [this] { return static_cast<float>( 100 - roll( 0, 10 ) ) / 100; };
                for ( int k = 0; k < BUILDINGS; ++k ) {
                    const World::May may = w.mayBuild( i, k );
                    if ( may != World::MAY && may != World::POOR )
                        continue;
                    w.costOf( i, k, cost );
                    const float raw = houseWorth( i, k ) * .73f * waits( cost ) / dearness( cost );
                    offer( best, Deal::HOUSE, i, k, 1, cost, raw, raw * static_cast<float>( 95 + roll( 1, 5 ) ) / 100 * last() );
                }
                const float share = ( ( t.castle ? 10.f : 7.f ) * all / weights + 400 ) / static_cast<float>( plain( b.guard.army ) + 400 ) / 3 + .66f;
                for ( int k = 0; k < TIERS; ++k ) {
                    const int kind = breedOf( t.side, k );
                    const Trade & d = TRADE[kind];
                    if ( !b.has( DWELLING + k ) || !b.guard.room( kind ) )
                        continue;
                    int n = ( funds[GOLD] - _holds[GOLD] ) / d.gold;
                    n = std::min<int>( n > 1 ? n / 2 : n, b.many[k] );
                    if ( n < 2 && !( n == 1 && worthOf( kind ) > 5000 ) )
                        continue;
                    std::fill( cost, cost + STUFFS, 0 );
                    cost[GOLD] = n * d.gold;
                    if ( d.rare ) {
                        const int have = std::max<int>( funds[d.rare - 1] - _holds[d.rare - 1], 0 );
                        n = std::min( n, std::max( have, 1 ) );
                        cost[GOLD] = n * d.gold;
                        cost[d.rare - 1] = n;
                    }
                    float v = static_cast<float>( n ) * static_cast<float>( worthOf( kind ) ) * _e.f9;
                    if ( guest )
                        v *= 1.1f * ( guest->side == t.side ? 1.1f : 1.f );
                    v *= _e.b1 + .66f;
                    if ( kind == CYCLOPS || kind == PHOENIX || kind == DRAGON ) {
                        int heavy = 0;
                        for ( int s = 0; s < STACKS; ++s ) {
                            const auto is = []( const Stack & a ) { return a.many > 0 && ( a.kind == CYCLOPS || a.kind == PHOENIX || a.kind == DRAGON ); };
                            heavy += is( b.guard.army[s] ) + ( guest && is( guest->army[s] ) );
                        }
                        v *= 1.18f - .06f * static_cast<float>( heavy );
                    }
                    const float raw = v * 1.157625f * waits( cost ) * share / dearness( cost );
                    offer( best, Deal::TROOP, i, k, n, cost, raw, raw * static_cast<float>( 90 + roll( 1, 10 ) ) / 100 * last() );
                }
                const int have = w.heroesOf( _me ), most = std::min( heroesMost(), OF_ONE );
                if ( t.castle && !_hired && have < most && at < 0 ) {
                    static const uint8_t PAIRS[4] = { KNIGHT, BARBARIAN, SORCERESS, WARLOCK };
                    std::fill( cost, cost + STUFFS, 0 );
                    cost[GOLD] = World::HERO_COSTS;
                    for ( int k = 0; k < 2; ++k ) {
                        const Hero & h = w.offer( _me, k );
                        float v = static_cast<float>( 2000 + h.experience + h.experience / 2 + relicsOf( h ) ) * ( 1 + _e.b5 - _e.b1 );
                        v *= h.side == PAIRS[t.side] ? 1.1f : 1.f;
                        v -= 200 + ( w.day == 1 && _me ? 1215 : 0 );
                        if ( !have )
                            v += 500 + 2000; /* nobody goes for him */
                        else if ( w.day > 5 && v > 0 ) {
                            if ( _e.income[GOLD] >= 1250 && have < most - 2 )
                                v += 500;
                            else if ( _e.income[GOLD] >= 1500 && have < most - 1 )
                                v *= 1.3f;
                        }
                        const float raw = v * waits( cost ) / dearness( cost );
                        offer( best, Deal::HERO, i, k, 1, cost, raw, raw * static_cast<float>( 90 + roll( 1, 10 ) ) / 100 * last() );
                    }
                }
            }
            if ( best.what == Deal::NOTHING || best.score < .02f || !pays( best.cost ) ) /* it saves for that */
                return;
            if ( best.what == Deal::HOUSE ) {
                if ( !w.build( best.town, best.which ) )
                    return;
                ++count.built;
            }
            else if ( best.what == Deal::TROOP ) {
                if ( !w.hire( best.town, best.which, std::min<int>( best.many, w.mostToHire( best.town, best.which ) ) ) )
                    return;
                count.hired += best.many;
            }
            else {
                if ( !w.hireHero( best.town, best.which ) )
                    return;
                _hired = true;
                _goal[w._hero[w.chosen].id] = NOWHERE;
                _done[w._hero[w.chosen].id] = 0;
                ++count.heroes;
            }
        }
    }

    /* nothing is left on this shore: a ship, or first a dock for it. The wish is forgotten after some days */
    void Rival::sail()
    {
        World & w = *_w;
        if ( _wish[_me] && w.day - _wishDay[_me] > 8 )
            _wish[_me] = 0;
        if ( !_wish[_me] )
            return;
        bool dock = false;
        for ( int i = 0; i < _m->towns && !dock; ++i )
            if ( w._townOwner[i] == _me && w._burg[i].has( DOCK ) ) {
                const World::Launching can = w.mayLaunch( i );
                if ( can == World::CAN_LAUNCH && w.launch( i ) ) {
                    _wish[_me] = 0;
                    ++count.ships;
                    return;
                }
                dock = can == World::NO_FUNDS;
            }
        if ( dock ) {
            _holds[GOLD] = World::SHIP_GOLD;
            _holds[WOOD] = World::SHIP_WOOD;
            return;
        }
        for ( int i = 0; i < _m->towns; ++i )
            if ( w._townOwner[i] == _me ) {
                const World::May may = w.mayBuild( i, DOCK );
                if ( may == World::MAY ) {
                    count.built += w.build( i, DOCK );
                    return;
                }
                if ( may == World::POOR ) {
                    w.costOf( i, DOCK, _holds );
                    return;
                }
            }
    }

    /* ---- a hero in a town of his ---- */
    float Rival::apart( const Hero & h, const int town, float & gap ) const /* how much of both the garrison ought to have; gap: what it has more */
    {
        const float mine = static_cast<float>( plain( h.army ) ), theirs = static_cast<float>( plain( _w->_burg[town].guard.army ) );
        const int k = std::min( h.skillOf( STRIKES ) + h.skillOf( SHIELDS ), 10 );
        const float ought = _m->town[town].castle ? .54f - .02f * static_cast<float>( k ) : .33f - .01f * static_cast<float>( k );
        gap = mine + theirs > 0 ? theirs / ( mine + theirs ) - ought : 0;
        return ought;
    }
    void Rival::home( const int hero, const int town )
    {
        Hero &h = _w->_hero[hero], &g = _w->_burg[town].guard;
        float gap = 0;
        const float ought = apart( h, town, gap );
        if ( std::fabs( gap ) >= .15f * ought ) {
            const bool takes = gap > 0;
            Hero &from = takes ? g : h, &to = takes ? h : g;
            float left = ( std::fabs( gap ) + ( takes ? .04f : 0 ) ) * static_cast<float>( plain( h.army ) + plain( g.army ) );
            for ( int guard = 0; guard < STACKS; ++guard ) {
                int pick = -1, all = 0;
                float best = 0;
                for ( int i = 0; i < STACKS; ++i ) {
                    const Stack & s = from.army[i];
                    if ( s.many <= 0 )
                        continue;
                    all += s.many;
                    if ( !to.room( s.kind ) )
                        continue;
                    /* of a kind the other has, else the fastest to him, the slowest to the walls */
                    const bool same = std::any_of( to.army, to.army + STACKS, [&s]( const Stack & o ) { return o.many > 0 && o.kind == s.kind; } );
                    const int speed = BREED[s.kind].speed;
                    const float v = ( same ? 1e4f : 0 ) + 100.f * static_cast<float>( takes ? speed : 5 - speed ) + std::min( static_cast<float>( s.many ) * static_cast<float>( worthOf( s.kind ) ) * 1e-4f, 99.f );
                    if ( pick < 0 || v > best ) {
                        pick = i;
                        best = v;
                    }
                }
                if ( pick < 0 )
                    break;
                Stack & s = from.army[pick];
                const float worth = static_cast<float>( worthOf( s.kind ) );
                int n = static_cast<int>( std::min( left / worth + .5f, 32000.f ) );
                if ( n <= 0 )
                    break;
                bool more = true;
                if ( s.many < n || n * 20 >= s.many * 13 )
                    n = s.many;
                if ( !takes && n >= all ) { /* somebody stays with him */
                    n = all - 1;
                    more = false;
                }
                if ( n <= 0 )
                    break;
                const int kind = s.kind;
                for ( const Stack & o : to.army )
                    if ( o.many > 0 && o.kind == kind )
                        n = std::min( n, 32000 - o.many );
                s.many = static_cast<int16_t>( s.many - n );
                to.joins( kind, n );
                const float gone = static_cast<float>( n ) * worth;
                if ( !more || left < gone * 1.2f )
                    break;
                left -= gone;
            }
        }
        if ( _w->_burg[town].floors ) {
            if ( !h.book && h.skillOf( KNOWS ) > 0 && _w->_kingdom[_me].funds[GOLD] >= World::BOOK_COSTS )
                _w->sellBook( hero );
            _w->teach( hero, town );
        }
    }

    /* ---- a battle, before it is fought ---- */
    Rival::Fight Rival::fight( const Hero & h, const Stack * const army, const Hero * const hero, const int player, const Keep * const keep, const Stack * const more ) const
    {
        const float a0 = static_cast<float>( plain( h.army ) ), d0 = static_cast<float>( plain( army ) + plain( more ) );
        float am = static_cast<float>( forceOf( h.army, &h ) ), dm = static_cast<float>( forceOf( army, hero, keep ) + ( more ? forceOf( more, nullptr ) : 0 ) );
        dm *= keep ? 1.11f : 1.f;
        const int level = _w->_kingdom[_me].level ? _w->_kingdom[_me].level : static_cast<int>( Setup::AVERAGE );
        const bool human = player >= 0 && _w->_kingdom[player].human;
        am *= player < 0 ? .7f + .15f * static_cast<float>( level ) : human && level == Setup::DUMB ? 1.5f : 1.f;
        dm *= human ? 1.14f : 1.f;
        am = std::max( am, 1.f );
        dm = std::max( dm, 1.f );
        const float r = powf( dm / am, am > 1e6f || dm > 1e6f ? 2.f : 2.75f );
        float p = 1 / ( 1 + r );
        p = p < .08f ? 0 : p < .12f ? p - .07f : p < .2f ? p - .05f : p < .3f ? p - .04f : p < .4f ? p - .02f : p;
        const float own = a0 * ( 1 - p ) * ( 1 + p ), enemy = d0 * p + d0 * p * ( 1 - p );
        float v = -own * ( 1.33f - _e.b1 ) * ( 1.33f - _e.b1 );
        if ( player >= 0 )
            v += enemy * scale( player ) * ( _e.b1 + .66f ) * ( _e.b1 + .66f );
        v *= _e.f9;
        v -= static_cast<float>( relicsOf( h ) + 1400 ) * ( 1 - p );
        v += static_cast<float>( healthOf( army ) + ( hero ? 500 : 0 ) ) * .8f * p * _weight;
        if ( hero )
            v += static_cast<float>( relicsOf( *hero ) + 1250 ) * scale( player ) * p;
        return { p, static_cast<int32_t>( std::clamp( v, -1e8f, 1e8f ) ) };
    }
    float Rival::scale( const int owner ) const
    {
        const int level = _w->_kingdom[_me].level;
        const bool human = owner >= 0 && _w->_kingdom[owner].human;
        return owner < 0 || level == Setup::AVERAGE || level == Setup::NO_ONE ? 1.f : level == Setup::DUMB ? ( human ? .6f : 1.3f ) : human ? 1 + .07f * static_cast<float>( level ) : 1.1f - .12f * static_cast<float>( level );
    }
    Rival::Fight Rival::wild( const Hero & h, const int kind, const int many ) const
    {
        Stack a[STACKS];
        five( kind, many, a );
        return fight( h, a, nullptr, -1, nullptr );
    }

    /* ---- what a cell is worth ---- */
    float Rival::mineDays( const int x, const int y ) const
    {
        float days = 7;
        for ( int i = 0; i < _w->_heroes; ++i )
            if ( const Hero & h = _w->_hero[i]; h.owner != _me && std::abs( h.x - x ) <= 10 && std::abs( h.y - y ) <= 10 )
                days = std::min( days, static_cast<float>( std::abs( std::abs( h.x - x ) + std::abs( h.y - y ) - 4 ) / 4 ) );
        return days;
    }
    float Rival::charms( const Hero & h, const int spell ) const
    {
        const int knows = std::clamp( h.skillOf( KNOWS ), 0, 20 ), has = std::min( h.timesOf( spell ), 20 );
        if ( knows <= has )
            return 0;
        const float worth = spell == DIMENSION_DOOR ? 1200.f : SPELL_WORTH[spell % SPELLS];
        return worth * ( TIMES[knows] - TIMES[has] ) * ( byPower( spell ) ? SKILL[std::min( knows + 20, 40 )] : 1.f );
    }
    float Rival::stackWorth( const Hero & h, const int kind, const int many, const int32_t cost[STUFFS], int & n ) const
    {
        n = many;
        for ( int i = 0; i < STUFFS && cost; ++i )
            if ( cost[i] )
                n = std::min<int>( n, _w->_kingdom[_me].funds[i] / cost[i] );
        if ( n <= 0 || !h.room( kind ) )
            return 0;
        return std::max( static_cast<float>( n ) * ( static_cast<float>( worthOf( kind ) ) * _e.f9 - ( cost ? dearness( cost ) : 0 ) ), 0.f );
    }

    /* raw: for the hero who thinks of going there; else what lies around counts, and what monsters guard does not */
    float Rival::valueOf( const int cell, float & sure, const bool raw )
    {
        World & w = *_w;
        const int x = cell / SIZE, y = cell % SIZE;
        const Hero & h = w._hero[w.chosen];
        const Cell & c = _m->at( x, y );
        const float gold = _e.worth[GOLD];
        sure = 1;
        int town = -1;
        if ( gate( c.kind ) )
            for ( int i = 0; i < _m->towns; ++i )
                if ( _m->town[i].x == x && _m->town[i].y == y )
                    town = i;
        const auto townWorth = [&]( const int i ) {
            const float base = static_cast<float>( bricks( i ) ) + gold * 1875 + 750;
            int plays = 0;
            for ( const Kingdom & k : w._kingdom )
                plays += k.plays;
            return w._townOwner[i] < 0 ? base : base * scale( w._townOwner[i] ) * ( .9f + .25f * static_cast<float>( 5 - plays ) );
        };
        if ( _marks[cell] & HERO_ ) {
            const int i = w.heroAt( x, y );
            if ( i < 0 )
                return 0;
            const Hero & o = w._hero[i];
            if ( w.allies( o.owner, _me ) )
                return raw ? -5000 : 0;
            const bool in = town >= 0 && w._townOwner[town] == static_cast<int8_t>( o.owner );
            const Keep k = in ? w.keep( town ) : Keep{};
            const Fight f = fight( h, o.army, &o, o.owner, in ? &k : nullptr, in ? w._burg[town].guard.army : nullptr );
            sure = f.p;
            float v = static_cast<float>( f.value ) + ( in ? townWorth( town ) * f.p : 0 );
            if ( raw )
                v *= w._kingdom[o.owner].human && v > 200 ? 1.5f : 1.f;
            else if ( f.p < .4f )
                v *= ( 3 - 2 * f.p ) * ( f.p < .2f ? 2 - 2 * f.p : 1.f );
            return raw ? v : std::clamp( v, -32000.f, 32000.f );
        }
        if ( _marks[cell] & SHIP_ )
            return !raw && _guard[cell] != NOWHERE ? 0 : 100;
        if ( !( _marks[cell] & THING ) )
            return 0;
        if ( !raw && !( _marks[cell] & WILD_ONES ) && _guard[cell] != NOWHERE && !lies( c.kind ) )
            return 0;
        if ( town >= 0 ) {
            const Burg & b = w._burg[town];
            if ( w._townOwner[town] == _me ) {
                float v = 0, gap = 0;
                for ( int i = 0; i < Burg::scrolls( b.floors ) && h.skillOf( KNOWS ) > 0; ++i )
                    v += charms( h, b.scroll[i] );
                const float ought = apart( h, town, gap ), g = 1 + std::fabs( gap ) - .22f;
                const int32_t mine = plain( h.army ), theirs = plain( b.guard.army );
                if ( std::fabs( gap ) >= .15f * ought && g > 1 )
                    v += ( g * g - 1 ) * _e.f9 * static_cast<float>( mine + theirs ) * ( mine < theirs ? .25f : .13f );
                return v;
            }
            if ( w.allies( w._townOwner[town], _me ) )
                return 0;
            const Keep k = w.keep( town );
            if ( !b.guard.stacks() )
                return townWorth( town );
            const Fight f = fight( h, b.guard.army, nullptr, w._townOwner[town], &k );
            sure = f.p;
            return townWorth( town ) * f.p + static_cast<float>( f.value );
        }
        for ( int i = 0; i < _m->mines; ++i )
            if ( const Mine & m = _m->mine[i]; m.x == x && m.y == y && m.kind != THE_DRAGONS ) {
                if ( w.allies( w._mineOwner[i], _me ) )
                    return 0;
                static const uint8_t YIELD[STUFFS] = { 2, 1, 2, 1, 1, 1, 0 };
                return m.kind == THE_LIGHTHOUSE ? 1000 : ( m.kind == GOLD ? 1000 * gold : YIELD[m.kind] * _e.worth[m.kind] ) * mineDays( x, y ) * scale( w._mineOwner[i] );
            }
        const auto site = [&w, x, y] { return w.siteAt( x, y ); };
        const World::Site * const s = lies( c.kind ) && c.kind != AN_ARTIFACT && c.kind != A_SKELETON && c.kind != AN_OBELISK && c.kind != A_LAMP ? nullptr : site();
        static constexpr float ANY_RELIC = 3000; /* one of those that lie about, on an average */
        const auto blesses = [&]( const int blessing, const float v ) { return h.blessed & blessing ? 0 : v * _weight; };
        switch ( c.kind ) {
        case A_RESOURCE: {
            const int what = std::clamp( c.sprite1 - PILE, 0, STUFFS - 1 );
            return _e.worth[what] * ( what == GOLD ? 750 : what == WOOD || what == ORE ? 12 : 5 );
        }
        case A_CHEST:
            return 1500 * std::max( gold, _weight );
        case A_CAMPFIRE:
            return 5 * _e.mean + 500 * gold;
        case A_SKELETON:
            return s && !s->spent ? .1f * ANY_RELIC : 0;
        case A_BUOY:
            return blesses( BY_BUOY, 200 );
        case A_RING:
            return blesses( BY_RING, 200 );
        case A_FOUNTAIN:
            return blesses( BY_FOUNTAIN, 200 );
        case AN_OASIS:
            return blesses( BY_OASIS, 200 );
        case A_STATUE:
            return blesses( BY_STATUE, 400 );
        case A_GAZEBO:
            return s && !( s->heroes >> h.id & 1 ) ? 1000 * _weight : 0;
        case A_WINDMILL:
            return s && s->week < ( w.day - 1 ) / 7 ? 2 * _e.mean : 0;
        case A_WATERMILL:
            return s && s->week < ( w.day - 1 ) / 7 ? ( w.day > 7 ? 1000 : 500 ) * gold : 0;
        case AN_OBELISK:
            if ( !s || s->eyes >> _me & 1 || !w._lies )
                return 0;
            else { /* most of all when about two thirds of the map are known */
                const int all = w.obelisks(), pieces = w.piecesOf( _me );
                const float v = static_cast<float>( relicWorth( w._ultimate ) / 110 * World::PUZZLE / all );
                return v * ( 1.5f - std::fabs( static_cast<float>( 32 - pieces ) ) / World::PUZZLE ) * ( _e.b5 + .66f );
            }
        case A_SHRINE:
            return s && h.book && h.skillOf( KNOWS ) > 0 ? charms( h, s->what ) : 0;
        case A_DEMON:
            return !s || s->spent ? 0 : w._kingdom[_me].funds[GOLD] < 2500 ? -100 : ( 700 * _weight + ANY_RELIC / 4 + 1750 * gold ) / 4;
        case A_GRAVEYARD:
        case A_WRECK: { /* nobody knows how many wait there */
            if ( !s || s->spent )
                return 0;
            float v = 0, p = 0;
            static const uint8_t GHOSTS[4] = { 10, 15, 25, 50 };
            static const int16_t PAYS_[4] = { 1000, 2000, 5000, 2000 };
            for ( int i = 0; i < 4; ++i ) {
                const Fight f = wild( h, GHOST, c.kind == A_WRECK ? 50 : GHOSTS[i] );
                v += ( static_cast<float>( PAYS_[i] ) * gold + ( i == 3 ? ANY_RELIC : 0 ) ) * f.p + static_cast<float>( f.value );
                p += f.p / 4;
            }
            sure = p;
            return v / 4;
        }
        case DRAGON_CITY: {
            for ( int i = 0; i < _m->mines; ++i )
                if ( _m->mine[i].kind == THE_DRAGONS && w.allies( w._mineOwner[i], _me ) )
                    return 0;
            const Fight f = wild( h, DRAGON, 5 );
            sure = f.p;
            return 1500 * gold * mineDays( x, y ) * f.p + static_cast<float>( f.value );
        }
        case AN_ARTIFACT: { /* free, guarded by rogues, or for sale */
            if ( !s || h.relics >= h.space() )
                return 0;
            const float a = static_cast<float>( relicWorth( s->what ) );
            const Fight f = wild( h, ROGUE, 50 );
            return .6f * a + .2f * ( a * f.p + static_cast<float>( f.value ) ) + .2f * std::max( a - 2000 * gold, 0.f );
        }
        case A_MONSTER: {
            const int kind = c.sprite1 % CREATURES, many = std::max( c.amount & ~JOINS, 1 );
            const Fight f = wild( h, kind, many );
            sure = f.p;
            const float v = static_cast<float>( f.value );
            int n = 0;
            if ( c.amount & JOINS && kind != GHOST && static_cast<float>( plain( h.army ) ) > 1.75f * static_cast<float>( many ) * static_cast<float>( worthOf( kind ) ) )
                return .6f * stackWorth( h, kind, many, nullptr, n ) + .4f * v;
            return v;
        }
        case A_HUT:
        case A_HOUSE:
        case A_CABIN:
        case A_LOG_CABIN:
        case A_SNOW_CABIN: {
            int n = 0;
            return s ? stackWorth( h, s->what, s->many, nullptr, n ) : 0;
        }
        case A_LAMP:
        case A_TENT:
        case A_WAGON: {
            int32_t cost[STUFFS];
            int n = 0;
            if ( !s )
                return 0;
            w.costOf( s->what, cost );
            return stackWorth( h, s->what, s->many, cost, n );
        }
        case LITHS: { /* where it leads to is as good as what lies there */
            if ( !raw )
                return 0;
            float best = 0;
            int unsure = 0;
            for ( int i = 0; i < CELLS; ++i )
                if ( _m->at( i / SIZE, i % SIZE ).kind == LITHS && away( x, y, i ) > 4 )
                    best = std::max( best, static_cast<float>( potential( i, unsure ) ) * .85f );
            const float here = static_cast<float>( potential( h.x * SIZE + h.y, unsure ) );
            return best > here + 200 ? best - here - 200 : -200;
        }
        default:
            return 0;
        }
    }

    /* ---- the ground, as this hero sees it ---- */
    void Rival::mark()
    {
        World & w = *_w;
        const Hero & h = w._hero[w.chosen];
        std::fill( _guard, _guard + CELLS, NOWHERE );
        for ( int i = 0; i < CELLS; ++i ) {
            const uint8_t kind = _m->at( i / SIZE, i % SIZE ).kind;
            _marks[i] = scenery( kind ) ? 0 : kind == A_MONSTER ? THING | WILD_ONES : THING;
        }
        for ( int i = 0; i < CELLS; ++i )
            if ( _marks[i] & WILD_ONES ) {
                const int x = i / SIZE, y = i % SIZE;
                const Cell & c = _m->at( x, y );
                if ( wild( h, c.sprite1 % CREATURES, std::max( c.amount & ~JOINS, 1 ) ).p >= BEATS )
                    _marks[i] |= BEATEN;
                for ( int d = 0; d < 8; ++d )
                    if ( const int nx = x + World::DX[d], ny = y + World::DY[d]; Map::in( nx, ny ) && _guard[nx * SIZE + ny] == NOWHERE )
                        if ( const int g = w.guard( nx, ny ); g >= 0 )
                            _guard[nx * SIZE + ny] = static_cast<uint16_t>( g );
            }
        for ( int i = 0; i < w._heroes; ++i )
            _marks[w._hero[i].x * SIZE + w._hero[i].y] |= HERO_;
        for ( const Ship & s : w._ship )
            if ( s.is && !s.aboard )
                _marks[s.x * SIZE + s.y] |= SHIP_;
    }

    void Rival::label( const int cell, const int32_t cost )
    {
        const int i = _unused >= 0 ? _unused : _labels < LABELS ? _labels++ : -1;
        if ( i < 0 )
            return;
        if ( _unused >= 0 )
            _unused = _label[i].next;
        _label[i] = { cost, static_cast<uint16_t>( cell ), -1 };
        const int b = cost % BUCKETS;
        ( _first[b] < 0 ? _first[b] : _label[_last[b]].next ) = static_cast<int16_t>( i );
        _last[b] = static_cast<int16_t>( i );
        ++_waiting;
    }

    /* all that can be reached from a cell for so much. passes: past the monsters of one cell, if they are weak enough, and through places;
       else every thing and every monster is an end. The cells are in _found, in the order in which they were reached */
    void Rival::flood( const int start, const int limit, const bool passes, const bool sea )
    {
        World & w = *_w;
        const Hero & h = w._hero[w.chosen];
        for ( int i = 0; i < _founds; ++i )
            _cost[_found[i]] = FAR;
        _founds = 0;
        std::fill( _first, _first + BUCKETS, -1 );
        std::fill( _last, _last + BUCKETS, -1 );
        _unused = -1;
        _labels = _waiting = 0;
        _cost[start] = 0;
        _pass[start] = NOWHERE;
        _found[_founds++] = static_cast<uint16_t>( start );
        label( start, 0 );
        for ( int now = 0; _waiting && now <= limit; ++now )
            while ( _first[now % BUCKETS] >= 0 ) {
                const int16_t i = _first[now % BUCKETS];
                const int cell = _label[i].cell, x = cell / SIZE, y = cell % SIZE;
                const bool stale = _label[i].cost != _cost[cell];
                _first[now % BUCKETS] = _label[i].next;
                _label[i].next = _unused;
                _unused = i;
                --_waiting;
                if ( stale )
                    continue;
                const uint8_t m = _marks[cell];
                if ( cell != start ) {
                    if ( m & ( HERO_ | SHIP_ ) )
                        continue;
                    if ( m & THING ) {
                        const uint8_t kind = _m->at( x, y ).kind;
                        if ( !passes || lies( kind ) || jumps( kind ) )
                            continue;
                        if ( gate( kind ) ) {
                            bool mine = false;
                            for ( int t = 0; t < _m->towns; ++t )
                                mine = mine || ( _m->town[t].x == x && _m->town[t].y == y && w._townOwner[t] == _me );
                            if ( !mine )
                                continue;
                        }
                    }
                    if ( sea && _m->ground( x, y ) != WATERY )
                        continue;
                    if ( !passes && _guard[cell] != NOWHERE )
                        continue;
                }
                ++count.looked;
                const int straight = w.straight( h, x, y );
                for ( int d = 0; d < 8; ++d ) {
                    if ( !w.open( x, y, d, sea ) )
                        continue;
                    const int next = cell + World::DX[d] * SIZE + World::DY[d];
                    const uint8_t to = _marks[next];
                    int32_t c = now + ( d & 1 ? straight + straight / 2 : straight );
                    uint16_t pass = _pass[cell];
                    const bool ashore = sea && _m->ground( next / SIZE, next % SIZE ) != WATERY;
                    if ( ( ashore || ( !sea && to & SHIP_ ) ) && !( to & HERO_ ) ) {
                        if ( !passes )
                            continue;
                        c = now + 12; /* the day is over then: rate() knows that */
                    }
                    if ( c >= _cost[next] || c > limit )
                        continue;
                    if ( const uint16_t g = _guard[next]; passes && g != NOWHERE && g != pass && !( to & HERO_ ) && !( to & THING && lies( _m->at( next / SIZE, next % SIZE ).kind ) ) ) {
                        if ( pass != NOWHERE || !( _marks[g] & BEATEN ) )
                            continue;
                        pass = g;
                    }
                    if ( _cost[next] == FAR )
                        _found[_founds++] = static_cast<uint16_t>( next );
                    _cost[next] = c;
                    _from[next] = static_cast<uint8_t>( d );
                    _pass[next] = pass;
                    label( next, c );
                }
            }
    }

    /* what lies around a cell, the nearer the better; others of mine keep away from each other. sure: of 100 */
    int32_t Rival::potential( const int cell, int & sure )
    {
        if ( _pots[cell] != UNKNOWN ) {
            sure = _sure[cell];
            return _pots[cell];
        }
        World & w = *_w;
        const bool sea = _m->ground( cell / SIZE, cell % SIZE ) == WATERY;
        const int here = w.chosen;
        flood( cell, 36, false, sea );
        float sum = 0, conf = 100;
        for ( int i = 1; i < _founds; ++i ) {
            const int c = _found[i];
            const uint8_t m = _marks[c];
            if ( !( m & ( THING | HERO_ | SHIP_ ) ) )
                continue;
            const int32_t cost = _cost[c];
            if ( m & HERO_ ) {
                const int o = w.heroAt( c / SIZE, c % SIZE );
                if ( o == here )
                    continue;
                if ( w.allies( w._hero[o].owner, _me ) ) {
                    if ( cost < 32 )
                        sum -= static_cast<float>( ( 32 - cost ) * 1250 / 32 );
                    continue;
                }
                float p = 1;
                sum += valueOf( c, p, false ) / static_cast<float>( cost + 2 );
                const int wants = p > .75f ? 100 : std::min( static_cast<int>( p * 100 ), 100 ); /* who is to be feared */
                const int move = std::max( w.mostOf( w._hero[o] ), 1 );
                conf *= wants >= 100 ? 1.f : cost > move ? 1 - static_cast<float>( 100 - wants ) * .002f : 1 - static_cast<float>( ( 100 - wants ) * ( move + 20 - cost ) ) / static_cast<float>( ( move + 20 ) * 100 );
                continue;
            }
            float p = 1;
            sum += std::clamp( valueOf( c, p, false ), -32000.f, 32000.f ) / static_cast<float>( cost + 2 );
        }
        for ( int i = 0; i < w._heroes; ++i )
            if ( const Hero & o = w._hero[i]; i != here && o.owner == _me && _goal[o.id] != NOWHERE )
                if ( const int d = away( cell / SIZE, cell % SIZE, _goal[o.id] ); d < 9 && ( _m->ground( _goal[o.id] / SIZE, _goal[o.id] % SIZE ) == WATERY ) == sea )
                    sum -= static_cast<float>( ( 9 - d ) * 1250 / 9 );
        _pots[cell] = static_cast<int32_t>( std::clamp( sum * 1.25f, -1e8f, 32000.f ) );
        _sure[cell] = static_cast<int8_t>( std::clamp( conf, 0.f, 100.f ) );
        sure = _sure[cell];
        return _pots[cell];
    }

    /* how good it is to go to this cell; before() has left the way's monsters in _pass, kept by the candidate */
    float Rival::rate( const int cell, const int32_t cost )
    {
        World & w = *_w;
        const Hero & h = w._hero[w.chosen];
        const int x = cell / SIZE, y = cell % SIZE;
        const bool sea = h.sails(), lands = sea && _m->ground( x, y ) != WATERY, boards = !sea && _marks[cell] & SHIP_ && !( _marks[cell] & HERO_ );
        float p = 1, t = 0, way = 0, sureWay = 1;
        if ( const uint16_t g = _candidateCost[_next] & 0x8000 ? _guard[cell] : NOWHERE; g != NOWHERE && g != cell ) {
            way = valueOf( g, sureWay, true );
            way = std::min( way, 0.f );
        }
        const bool thing = _marks[cell] & ( THING | HERO_ | SHIP_ );
        if ( thing )
            t = valueOf( cell, p, true );
        else if ( digsAt( h, cell ) )
            t = static_cast<float>( ( w._trust[_me] - TRUSTS ) * DIG_WORTH / 100 );
        if ( _marks[cell] & SHIP_ && !( _marks[cell] & HERO_ ) )
            _shipSeen = true;
        int conf = 100;
        float pot = static_cast<float>( potential( cell, conf ) );
        if ( pot < 0 && boards )
            pot = 0;
        const float sure = static_cast<float>( conf ) / 100;
        pot *= p * sure;
        t *= sure;
        float v = way;
        if ( sureWay < 1 )
            v += ( t + pot ) * sureWay;
        else
            v += t;
        float f = ( static_cast<float>( cost ) + ( lands || boards ? DAY : 0 ) ) / static_cast<float>( std::max( w.mostOf( h ), 1 ) );
        f = sea ? .5f + .5f * f : f * ( f > 5 ? 3.f : f > 4 ? 2.5f : f > 3 ? 2.f : f > 2 ? 1.7f : f > 1.5f ? 1.4f : f > 1 ? 1.2f : 1.f );
        float r = v / ( f + .2f ) + 2 * pot / ( f + 1 ) + ( lands ? 40 : 0 );
        r = r * static_cast<float>( 75 + roll( 1, 50 ) ) / 100;
        if ( cell == _goal[h.id] )
            r = r * 1.5f + ( away( h.x, h.y, cell ) > 3 ? 1 : 0 );
        /* who has no town goes for one */
        if ( w._kingdom[_me].days >= 0 || !w.townsOf( _me ) )
            for ( int i = 0; i < _m->towns; ++i )
                if ( _m->town[i].x == x && _m->town[i].y == y )
                    r = 1e8f / ( f + 1 ) * ( .1f + p );
        return r;
    }

    void Rival::search()
    {
        World & w = *_w;
        const Hero & h = w._hero[w.chosen];
        ++count.plans;
        mark();
        const int ground = _m->ground( h.x, h.y ), most = w.mostOf( h );
        _weight = std::min( .4f + 4e-5f * static_cast<float>( plain( h.army ) ), 20.f );
        const bool lost = !w.townsOf( _me );
        _budget = static_cast<int>( static_cast<float>( most + 42 ) * .86f );
        if ( !h.sails() )
            _budget = ground == SNOW || ground == SWAMP ? _budget * 5 / 4 : ground == DESERT ? _budget * 3 / 2 : _budget;
        _grid = std::max( most / 6 - ( ground == DESERT ? 2 : ground == SNOW || ground == SWAMP ), 3 );
        flood( h.x * SIZE + h.y, lost ? 60000 : 2 * _budget, true, h.sails() );
        _candidates = _next = 0;
        _best = -1;
        _bestRate = INT32_MIN;
        _shipSeen = false;
        for ( int i = 1; i < _founds && _candidates < CANDIDATES; ++i ) {
            const int c = _found[i], x = c / SIZE, y = c % SIZE;
            const uint8_t m = _marks[c];
            const bool ashore = h.sails() && _m->ground( x, y ) != WATERY;
            const bool far = _cost[c] > _budget, digs = digsAt( h, c ), big = digs || m & ( HERO_ | SHIP_ ) || ( m & THING && gate( _m->at( x, y ).kind ) );
            if ( far ? !big : !( m & ( THING | HERO_ | SHIP_ ) || ashore || ( x % _grid == 0 && y % _grid == 0 ) || digs ) )
                continue;
            _candidate[_candidates] = static_cast<uint16_t>( c );
            _candidateCost[_candidates++] = static_cast<uint16_t>( std::min<int32_t>( _cost[c], 0x7FFF ) | ( _pass[c] != NOWHERE ? 0x8000 : 0 ) );
            if ( _pass[c] != NOWHERE ) /* whom he passes on the way */
                _guard[c] = _pass[c];
        }
        _state = SCORES;
    }
    /* some of them at a time: true when all are rated */
    bool Rival::score( const uint32_t since )
    {
        for ( int n = 0; _next < _candidates; ++_next ) {
            if ( n++ && static_cast<uint32_t>( h3::nowUs() / 1000 ) - since > 8 )
                return false;
            const int cell = _candidate[_next];
            const int32_t r = static_cast<int32_t>( std::clamp( rate( cell, _candidateCost[_next] & 0x7FFF ), -1e9f, 1e9f ) );
            if ( r > _bestRate ) {
                _bestRate = r;
                _best = cell;
            }
        }
        return true;
    }

    /* it believes that the ultimate artifact lies there */
    bool Rival::digsAt( const Hero & h, const int cell ) const
    {
        return cell == _w->_guess[_me] && _w->_trust[_me] > TRUSTS && h.relics < h.space();
    }

    /* the first steps of the way to this cell */
    void Rival::set( const int cell )
    {
        const Hero & h = _w->_hero[_w->chosen];
        const int start = h.x * SIZE + h.y;
        flood( start, _w->townsOf( _me ) ? 2 * _budget : 60000, true, h.sails() );
        _ways = _at = 0;
        if ( _cost[cell] == FAR )
            return;
        int length = 0;
        for ( int c = cell; c != start; c -= World::DX[_from[c]] * SIZE + World::DY[_from[c]] )
            ++length;
        const int steps = h.sails() ? 22 : 7, most = std::min( std::min( length, steps ), WAY );
        int k = length;
        for ( int c = cell; c != start; c -= World::DX[_from[c]] * SIZE + World::DY[_from[c]] )
            if ( --k < most )
                _wayTo[k] = static_cast<uint16_t>( c );
        _ways = most;
        /* he does not stop on a step before the end where he would be in the way: a gate is as good as any */
    }

    /* what lies beside him is taken on the way */
    bool Rival::grab()
    {
        World & w = *_w;
        const Hero & h = w._hero[w.chosen];
        int best = -1;
        float most = 100;
        for ( int d = 0; d < 8; ++d ) {
            const int x = h.x + World::DX[d], y = h.y + World::DY[d], c = x * SIZE + y;
            if ( !w.open( h.x, h.y, d, h.sails() ) || ( h.sails() && _m->ground( x, y ) != WATERY ) )
                continue;
            const uint8_t kind = _m->at( x, y ).kind;
            const int o = w.heroAt( x, y ), g = w.guard( x, y );
            if ( ( scenery( kind ) && o < 0 ) || jumps( kind ) || ( o >= 0 && w.allies( w._hero[o].owner, _me ) ) || ( g >= 0 && !lies( kind ) && o < 0 ) )
                continue;
            _marks[c] = static_cast<uint8_t>( ( scenery( kind ) ? 0 : kind == A_MONSTER ? THING | WILD_ONES : THING ) | ( o >= 0 ? HERO_ : 0 ) );
            float sure = 1;
            const float v = valueOf( c, sure, true );
            if ( sure > .8f && v > most ) {
                most = v;
                best = c;
            }
        }
        if ( best < 0 )
            return false;
        _wayTo[0] = static_cast<uint16_t>( best );
        _ways = 1;
        _at = 0;
        return true;
    }
    void Rival::forgetNear( const int x, const int y )
    {
        for ( int i = std::max( x - 10, 0 ); i <= std::min( x + 10, SIZE - 1 ); ++i )
            for ( int j = std::max( y - 10, 0 ); j <= std::min( y + 10, SIZE - 1 ); ++j )
                _pots[i * SIZE + j] = UNKNOWN;
    }

    /* ---- a battle that nobody sees ---- */
    void Rival::reckonBattle( const World::Event e )
    {
        World & w = *_w;
        Hero & h = w._hero[w.chosen];
        const int town = w._siege, other = w.who;
        const bool crowd = other < 0 && town < 0;
        Stack army[STACKS], left[STACKS];
        std::copy( h.army, h.army + STACKS, left );
        if ( crowd )
            five( w.what, w.much, army );
        else {
            const Stack * const a = other >= 0 ? w._hero[other].army : w._burg[town].guard.army;
            std::copy( a, a + STACKS, army );
        }
        const Keep k = town >= 0 ? w.keep( town ) : Keep{};
        const int player = other >= 0 ? w._hero[other].owner : town >= 0 ? w._townOwner[town] : -1;
        const float p = fight( h, army, other >= 0 ? &w._hero[other] : nullptr, player, town >= 0 ? &k : nullptr ).p;
        const float drawn = static_cast<float>( roll( 0, 100 ) ) / 100;
        const bool won = drawn < p;
        const float chance = won ? p : 1 - p, margin = std::fabs( drawn - p ), spread = won && p > .6f ? ( p + .65f ) * margin : margin;
        float loss = ( spread - 1 ) * ( spread - 1 );
        if ( chance > .8f && loss > .2f )
            loss *= loss;
        if ( chance > .96f )
            loss = std::min( loss, ( 1 - chance ) * .5f );
        if ( !won )
            loss *= spread;
        const int32_t gain = healthOf( army ) + ( other >= 0 || town >= 0 ? 500 : 0 );
        const auto falls = [this, loss]( Stack * const a ) {
            const int of100 = static_cast<int>( loss * 100 );
            bool first = true;
            for ( int i = 0; i < STACKS; ++i ) {
                if ( a[i].many <= 0 )
                    continue;
                int dead = 0;
                for ( int n = a[i].many; n > 0; --n )
                    dead += roll( 0, 100 ) < of100;
                dead -= first && dead == a[i].many;
                first = false;
                a[i].many = static_cast<int16_t>( a[i].many - dead );
            }
        };
        Stack theirs[STACKS] = {};
        if ( won )
            falls( left );
        else {
            falls( army );
            if ( crowd ) {
                int n = 0;
                for ( const Stack & s : army )
                    n += s.many;
                theirs[0] = { static_cast<uint8_t>( w.what ), static_cast<int16_t>( n ) };
            }
            else
                std::copy( army, army + STACKS, theirs );
        }
        ++count.battles;
        count.won += won;
        static_cast<void>( e );
        w.fought( won, left, theirs, gain );
    }

    /* ---- what his step has led to ---- */
    bool Rival::settle( World::Event e )
    {
        World & w = *_w;
        int was = -1;
        for ( int i = 0; i < _m->mines; ++i )
            if ( _m->mine[i].kind == THE_DRAGONS )
                was = std::max<int>( was, w._mineOwner[i] );
        for ( int things = 0; e != World::STOPPED && e != World::NOTHING && things < 24; ++things, e = w.next() ) {
            Hero * const h = him();
            if ( !h )
                break;
            forgetNear( h->x, h->y );
            const int cell = h->x * SIZE + h->y;
            switch ( e ) {
            case World::OWNED:
            case World::TOLD: {
                const World::Question q = w._question;
                const World::Site * const s = w._here;
                bool yes = true;
                float sure = 1;
                if ( q == World::KEEP_GOLD )
                    yes = static_cast<float>( w.tale.value[0] ) * _e.worth[GOLD] > static_cast<float>( w.tale.value[1] ) * _weight;
                else if ( q == World::BUY )
                    yes = w._kingdom[_me].funds[GOLD] >= 2000 && static_cast<float>( relicWorth( s->what ) ) > 2000 * _e.worth[GOLD];
                else if ( q == World::ENTER ) {
                    _marks[cell] = THING;
                    yes = valueOf( s->x * SIZE + s->y, sure, true ) > 0 && !( s->spent && s->kind != A_DEMON );
                }
                else if ( q == World::HIRE_THEM ) {
                    int32_t cost[STUFFS];
                    int n = 0;
                    w.costOf( s->what, cost );
                    yes = stackWorth( *h, s->what, s->many, cost, n ) > 0;
                }
                w.answer( yes );
                break;
            }
            case World::HIRE:
                w.hire( w.mostToHire() );
                break;
            case World::MET_MONSTER:
                if ( w.offers() )
                    w.join();
                else
                    reckonBattle( e );
                break;
            case World::MET_GUARD:
                reckonBattle( e );
                break;
            case World::MET_HERO:
            case World::MET_TOWN: {
                const int owner = e == World::MET_HERO ? w._hero[w.who].owner : w._townOwner[w._siege];
                if ( w.allies( owner, _me ) ) {
                    w._siege = -1;
                    break;
                }
                if ( owner >= 0 && w._kingdom[owner].human )
                    return false;
                reckonBattle( e );
                break;
            }
            case World::CAME:
                if ( w._townOwner[w.what] == _me )
                    home( w.chosen, w.what );
                break;
            default:
                break;
            }
        }
        for ( int i = 0; i < _m->mines; ++i )
            if ( _m->mine[i].kind == THE_DRAGONS && w._mineOwner[i] == _me && was >= 0 && was != _me && w._kingdom[was].human )
                dragons = true;
        return true;
    }

    /* ---- the turn ---- */
    Rival::Doing Rival::step( const uint32_t ms )
    {
        World & w = *_w;
        const uint32_t since = static_cast<uint32_t>( h3::nowUs() / 1000 );
        if ( w._heroes && _state != IDLE && _state != BUYS && _state != PICKS && !him() && _state != SETTLES ) /* he has fallen */
            _state = PICKS;
        switch ( _state ) {
        case BUYS: {
            const auto homes = [&] {
                for ( int i = 0; i < _m->towns; ++i )
                    if ( const int at = w._townOwner[i] == _me ? w.heroAt( _m->town[i].x, _m->town[i].y ) : -1; at >= 0 && w._hero[at].owner == _me )
                        home( at, i );
            };
            reckon();
            homes();
            buy();
            homes();
            _state = PICKS;
            return WORKS;
        }
        case PICKS: {
            int best = -1;
            for ( int i = 0; i < w._heroes; ++i )
                if ( const Hero & h = w._hero[i]; h.owner == _me && !_done[h.id] && w.canGo( h ) && ( best < 0 || h.left > w._hero[best].left ) )
                    best = i;
            if ( best < 0 ) {
                _state = IDLE;
                return DONE;
            }
            w.choose( best );
            w.forget();
            _id = w._hero[best].id;
            _fromsN = _turns = 0;
            reckon();
            std::fill( _pots, _pots + CELLS, UNKNOWN );
            _state = SEARCHES;
            return WORKS;
        }
        case SEARCHES: {
            const Hero & h = *him();
            if ( ++_turns > FROMS || !w.canGo( h ) ) {
                _done[_id] = 1;
                for ( int i = 0; i < _m->towns; ++i ) /* where he spends the night something may be bought */
                    if ( w._townOwner[i] == _me && _m->town[i].x == h.x && _m->town[i].y == h.y ) {
                        const int at = w.chosen;
                        buy();
                        home( at, i );
                        break;
                    }
                _state = PICKS;
                return WORKS;
            }
            if ( digsAt( h, h.x * SIZE + h.y ) ) {
                if ( h.left < w.mostOf( h ) ) /* he waits there for the next day */
                    w._hero[w.chosen].left = 0;
                else if ( w.dig() ) {
                    ++count.digs;
                    ultimate = ultimate || w.unearthed >= 0;
                }
                else
                    w._guess[_me] = -1;
                return WORKS;
            }
            _froms[_fromsN++] = static_cast<uint16_t>( h.x * SIZE + h.y );
            search();
            return WORKS;
        }
        case SCORES: {
            if ( !score( since ) )
                return WORKS;
            const Hero & h = *him();
            if ( w.day > 3 && !_shipSeen && !h.sails() && _bestRate < 75 && !_wish[_me] ) {
                _wish[_me] = 1;
                _wishDay[_me] = static_cast<int16_t>( w.day );
            }
            const bool back = _best >= 0 && !( _marks[_best] & THING ) && std::find( _froms, _froms + _fromsN, _best ) != _froms + _fromsN;
            if ( _best < 0 || _bestRate <= 0 || back ) {
                w._hero[w.chosen].left = 0; /* there is nothing for him today */
                _state = SEARCHES;
                return WORKS;
            }
            _goal[_id] = static_cast<uint16_t>( _best );
            set( _best );
            if ( !_ways )
                w._hero[w.chosen].left = 0;
            _state = _ways ? GOES : SEARCHES;
            return WORKS;
        }
        case GOES: {
            if ( !w._walking ) {
                if ( _at >= _ways ) {
                    _state = SEARCHES;
                    return WORKS;
                }
                grab();
                w.forget();
                w._route[0] = _wayTo[_at];
                w._arrow[0] = { static_cast<uint8_t>( _wayTo[_at] / SIZE ), static_cast<uint8_t>( _wayTo[_at] % SIZE ), 0, false };
                w._steps = 1;
                w._at = 0;
                if ( !w.go( ms ) ) {
                    w.forget();
                    w._hero[w.chosen].left = 0;
                    _state = SEARCHES;
                    return WORKS;
                }
            }
            const Hero & h = *him();
            const uint8_t eye = static_cast<uint8_t>( 1 << w.me );
            const bool seen = shows && w._kingdom[w.me].human && ( w.lifted || ( w._seen[h.x * SIZE + h.y] | w._seen[_wayTo[_at]] ) & eye );
            _event = w.walk( ms );
            if ( _event == World::NOTHING && !seen )
                _event = w.walk( ms + w.stepMs );
            if ( _event == World::NOTHING )
                return WALKS;
            ++_at;
            ++count.steps;
            if ( _event == World::STEPPED || _event == World::STOPPED )
                return seen ? WALKS : WORKS;
            _at = _ways; /* he thinks anew */
            if ( !settle( _event ) ) {
                _state = SETTLES;
                return FIGHTS;
            }
            _state = him() ? GOES : PICKS;
            return WORKS;
        }
        case SETTLES: /* the battle with a human is over */
            if ( him() && !settle( w.next() ) )
                return FIGHTS;
            _state = him() ? SEARCHES : PICKS;
            return WORKS;
        default:
            return DONE;
        }
    }
}
