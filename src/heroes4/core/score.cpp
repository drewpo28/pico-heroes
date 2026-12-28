/*
 * pico-heroes - see h4.h: how the players stand (the thieves' guild), what a won game is worth, and the table of the best (renown.cpp shows them).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "renown.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr int SIZES = 4, WEEK_ = 7;
        constexpr int32_t VALUE[MATERIALS] = { 1, 125, 125, 250, 250, 250, 250 }; /* in gold */
        int sizeOf( const int cells )
        {
            return cells <= 76 ? 0 : cells <= 152 ? 1 : cells <= 228 ? 2 : 3;
        }
        int upTo( const int32_t n, const int most )
        {
            return static_cast<int>( std::clamp<int32_t>( n, 0, most ) );
        }
    }

    /* ---- what is counted while one plays ---- */
    void World::acclaims( const int player, const int32_t mine, const int32_t theirs )
    {
        if ( player >= PLAYERS )
            return;
        /* only who was not much stronger gets points: the winner by thirds, halves.. of the loser */
        static constexpr uint8_t POINTS[SIZES][5] = { { 60, 40, 30, 20, 10 }, { 45, 30, 25, 15, 8 }, { 30, 20, 15, 10, 5 }, { 30, 20, 10, 8, 3 } };
        static constexpr uint8_t SIXTHS[5] = { 2, 3, 4, 6, 9 };
        Fame & f = fame[player];
        f.battles = static_cast<uint16_t>( std::min( f.battles + 1, 60000 ) );
        for ( int i = 0; i < 5 && theirs > 0; ++i )
            if ( int64_t{ mine } * 6 <= int64_t{ theirs } * SIXTHS[i] ) {
                f.points = static_cast<uint16_t>( std::min( f.points + POINTS[sizeOf( _map->size )][i], 60000 ) );
                break;
            }
    }

    uint32_t Fog::known() const
    {
        uint32_t n = 0;
        for ( uint32_t i = 0; _cell && i < _map->cells() * _map->levels; ++i )
            n += ( _cell[i] & 3 ) != DARK;
        return n;
    }

    /* ---- who has what ---- */
    template <class F> void World::troops( const int player, const F & does ) const
    {
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == player )
                does( _army[i].stack );
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == player )
                does( _town[i].stack );
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Thing & t = _map->thing[p.thing];
            if ( Force f; t.owner == player && t.kind != GONE && townOf( t ) < 0 && force( HELD | static_cast<int>( p.thing ), f ) )
                does( *f.stack );
        }
        for ( int i = 0; i < caravans(); ++i )
            if ( caravan( i ).owner == player )
                does( caravan( i ).stack );
    }

    void World::standing( Standing & s ) const
    {
        s = {};
        s.towns = _towns;
        for ( int i = 0; i < _towns; ++i )
            s.income += payOf( _town[i] );
        for ( uint32_t i = 0; i < _map->places; ++i )
            if ( const Place & p = _map->place[i]; KIND[p.kind].is == IS_MINE && _state[i].kind < MATERIALS )
                s.income += _state[i].many * VALUE[_state[i].kind];
        s.army = 6000; /* less is no high bar */
        for ( int p = 0; p < PLAYERS; ++p ) {
            if ( !( _map->playing >> p & 1 ) )
                continue;
            Standing::Of & o = s.of[p];
            o.plays = true;
            for ( int i = 0; i < _towns; ++i )
                o.towns += where( _town[i] ).owner == p;
            troops( p, [&]( const Stack ( &k )[STACKS] ) { o.army += strength( k ); } );
            int32_t from[SOURCES][MATERIALS];
            income( from, p );
            for ( const auto & f : from )
                for ( int k = 0; k < MATERIALS; ++k )
                    o.income += f[k] * VALUE[k];
            s.army = std::max( s.army, o.army );
            s.income = std::max( s.income, o.income );
        }
    }

    /* ---- what the game was worth: all of the person's side together ---- */
    void World::score( Score & s ) const
    {
        s = {};
        s.hero = -1;
        s.days = day;
        if ( eye >= PLAYERS )
            return;
        const int size = sizeOf( _map->size );
        int32_t towns_ = 0, artifacts = 0, army = 0, points = 0, purse[MATERIALS] = {};
        int best = -1, relics_ = 0, won = 0, quests = 0;
        bool ours[PLAYERS];
        for ( int p = 0; p < PLAYERS; ++p ) {
            ours[p] = ( _map->playing >> p & 1 ) && friends( p, eye );
            if ( !ours[p] )
                continue;
            troops( p, [&]( const Stack ( &k )[STACKS] ) {
                for ( const Stack & x : k )
                    if ( x.what == NONE )
                        continue;
                    else if ( !( x.what & HERO ) )
                        army = static_cast<int32_t>( std::min<int64_t>( army + int64_t{ x.many } * _creature[x.what].cost[GOLD], 1 << 30 ) );
                    else {
                        const int hero = x.what & ~HERO;
                        if ( const int level = _deeds[hero].level; !_deeds[hero].dead && level > best )
                            best = level, s.hero = hero;
                        /* a treasure, minor, major, a relic */
                        static constexpr uint8_t WORTH[SIZES][4] = { { 10, 20, 40, 76 }, { 5, 10, 20, 45 }, { 1, 5, 10, 45 }, { 0, 3, 8, 30 } };
                        for ( uint32_t i = 0; i < _gifts; ++i )
                            if ( _gift[i].of == ( OF_HERO | hero ) )
                                if ( const int l = _relic[_gift[i].relic].level; l >= 1 && l < 8 && WORTH[size][std::min( l, 4 ) - 1] )
                                    ++relics_, artifacts += WORTH[size][std::min( l, 4 ) - 1];
                    }
            } );
            for ( int i = 0; i < _towns; ++i )
                if ( where( _town[i] ).owner == p ) {
                    ++towns_;
                    if ( p == eye && s.town < 0 )
                        s.town = _town[i].type;
                }
            for ( int k = 0; k < MATERIALS; ++k )
                purse[k] += funds[p][k];
            won += fame[p].battles;
            points += fame[p].points;
            quests += fame[p].quests;
        }
        const auto put = [&]( const Score::Part part, const int32_t many, const int is ) {
            s.many[part] = many;
            s.points[part] = is;
        };
        static constexpr uint8_t TOWN_[SIZES] = { 30, 15, 10, 10 }, QUEST_[SIZES] = { 48, 24, 12, 8 };
        put( Score::TOWNS_, towns_, upTo( towns_ * TOWN_[size], 120 ) );
        put( Score::QUESTS, quests, upTo( quests * QUEST_[size], 96 ) );
        put( Score::ARTIFACTS, relics_, upTo( artifacts, 76 ) );
        put( Score::BATTLES, won, upTo( points, 72 ) );
        put( Score::ARMY, army, upTo( army / ( 1000 << size ), 24 ) );
        int64_t wealth = 0;
        for ( int k = 0; k < MATERIALS; ++k ) /* what one began with does not count, and materials count half */
            wealth += int64_t{ purse[k] - begunWith( setup.level, k ) } * VALUE[k] / ( k == GOLD ? 1 : 2 );
        const int32_t rich = static_cast<int32_t>( std::clamp<int64_t>( wealth, 0, 1 << 30 ) );
        put( Score::WEALTH, rich, upTo( rich / ( 500 << size ), 48 ) );
        {
            /* the first levels are nothing; a map of the largest size with two levels is larger than one with one */
            static constexpr uint8_t EACH[SIZES + 1] = { 10, 6, 5, 3, 2 };
            const int as = size + ( size == SIZES - 1 && _map->levels > 1 );
            put( Score::HERO_, best + 1, upTo( ( best - 3 - as ) * EACH[as], 76 ) );
        }
        const uint32_t all = _map->cells() * _map->levels, known = _fog.known();
        put( Score::EXPLORED, static_cast<int32_t>( uint64_t{ known } * 100 / std::max<uint32_t>( all, 1 ) ), static_cast<int>( uint64_t{ known } * 12 / std::max<uint32_t>( all, 1 ) ) );
        static constexpr uint16_t HARD[SIZES][5] = { { 50, 100, 200, 400, 750 }, { 75, 125, 225, 420, 700 }, { 90, 150, 250, 440, 650 }, { 100, 200, 300, 450, 600 } };
        const int level = std::min<int>( setup.level, 4 ), made = std::min<int>( _map->level, 4 );
        put( Score::DIFFICULTY, level, HARD[size][level] );
        put( Score::MAP, made, 50 + 25 * made );
        /* the sooner the better: by weeks on small maps, by six weeks on the largest */
        static constexpr uint8_t WEEKS[SIZES] = { 1, 2, 4, 6 };
        static constexpr uint8_t SOON[3] = { 250, 100, 50 };
        const int weeks = ( day - 1 ) / WEEK_, lap = weeks / WEEKS[size];
        int time = HARD[size][level];
        if ( lap < 3 )
            time += SOON[lap];
        else if ( lap >= 8 )
            time = time * std::max( 100 - ( lap - 7 ) * 5, 30 ) / 100;
        put( Score::TIME, weeks + 1, time * s.points[Score::MAP] / 100 );
        for ( int i = Score::TIME; i < Score::PARTS; ++i )
            s.all += s.points[i];
        if ( cheated ) {
            for ( int i = Score::TIME; i < Score::PARTS; ++i )
                s.points[i] = 0;
            s.all = 0;
        }
    }

    /* ---- the best ---- */
    void Annals::first( const World & w )
    {
        *this = {};
        sign = SIGN;
        for ( int kind = 0; kind < 2; ++kind )
            for ( int i = 0; i < LINES; ++i ) {
                Line & l = line[kind][i];
                char key[48];
                snprintf( key, sizeof key, kind ? "player_name_campaign_%d.high_score" : "player_name_%d.high_score", i + 1 );
                w.phrase( key, l.name, sizeof l.name );
                snprintf( key, sizeof key, kind ? "campaign_name_%d.high_score" : "map_name_%d.high_score", i + 1 );
                w.phrase( key, l.map, sizeof l.map );
                l.score = ( 300 - 20 * i ) * ( kind ? 5 : 1 );
                l.days = static_cast<uint16_t>( ( 14 + 4 * i ) * ( kind ? 4 : 1 ) );
            }
        sum = summed();
    }
    int Annals::put( const char * const map, const char * const name, const int score, const int days )
    {
        int at = 0;
        while ( at < LINES && score <= line[0][at].score )
            ++at;
        snprintf( last, sizeof last, "%s", name );
        if ( at < LINES ) {
            for ( int i = LINES - 1; i > at; --i )
                line[0][i] = line[0][i - 1];
            Line & l = line[0][at];
            l = {};
            snprintf( l.name, sizeof l.name, "%s", name );
            snprintf( l.map, sizeof l.map, "%s", map );
            l.score = score;
            l.days = static_cast<uint16_t>( std::min( days, 60000 ) );
        }
        sum = summed();
        return at < LINES ? at : -1;
    }
    uint32_t Annals::summed() const
    {
        uint32_t is = 2166136261u;
        const uint8_t * const p = reinterpret_cast<const uint8_t *>( last );
        for ( size_t i = 0; i < sizeof last + sizeof line; ++i )
            is = ( is ^ p[i] ) * 16777619u;
        return is;
    }
    bool Annals::good() const
    {
        if ( sign != SIGN || sum != summed() || last[sizeof last - 1] )
            return false;
        for ( const auto & k : line )
            for ( const Line & l : k )
                if ( l.name[sizeof l.name - 1] || l.map[sizeof l.map - 1] )
                    return false;
        return true;
    }
}
