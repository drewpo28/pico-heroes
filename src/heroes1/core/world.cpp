/*
 * pico-heroes - see h1.h: the rules of the map: who begins where, ways, movement, days, what is seen.
 *
 * The steps, their prices, the order in which ways are looked for, what a day brings, the first armies and the names are those of the
 * original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026 OpenHeroes1 contributors,
 * MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace h1
{
    const char * const HERO_NAMES[HEROES] = { "Kilburn", "Haart",   "Gallant", "Arturius", "Tyro",  "Maximus", "Ector",  "Dimitri", "Ambrose", "Thundax", "Ergon",   "Kelzen",
                                              "Tsabu",   "Crag",    "Jojosh",  "Atlas",    "Yog",   "Antoine", "Ariel",  "Vatawna", "Carlawn", "Rebecca", "Luna",    "Astra",
                                              "Natasha", "Gem",     "Troyan",  "Agar",     "Crodo", "Falagar", "Barok",  "Arie",    "Kastore", "Sandro",  "Wrath",   "Vesper" };
    const char * const SIDE_NAMES[ANY_SIDE] = { "Knight", "Sorceress", "Barbarian", "Warlock" };
    const char * const World::COLOURS[PLAYERS] = { "Blue", "Green", "Red", "Yellow" };
    constexpr int World::DX[8], World::DY[8];

    namespace
    {
        constexpr uint8_t FACES[ANY_SIDE] = { 0, 2, 1, 3 }; /* the heroes' pictures go knight, barbarian, sorceress, warlock */
        constexpr int32_t PURSE[4][STUFFS] = { { 30, 10, 30, 10, 10, 10, 10000 }, { 20, 5, 20, 5, 5, 5, 7500 }, { 10, 0, 10, 0, 0, 0, 5000 }, {} }; /* for each difficulty */
        constexpr int32_t RICH[STUFFS] = { 30, 10, 30, 10, 10, 10, 10000 }; /* the computer's */
        constexpr int32_t YIELD[STUFFS] = { 2, 1, 2, 1, 1, 1, 1000 };
        constexpr int CASTLE_PAYS = 1000, TOWN_PAYS = 250;
        constexpr int HERO_SEES = 4, WARLOCK_SEES = 6, TOWN_SEES = 5;
        constexpr int HERO_RECORD = 75, EACH = 9;
        constexpr int32_t FAR = 1 << 30;

        /* and those one may step on from above */
        bool flatKind( const uint8_t k )
        {
            static const uint8_t is[] = { 0x1a, 0x1d, 6, 8, 0xb, 0x30, 2, 3, 4, 9, 0x1b, 0x24, 0x2c, 0x2b };
            return k >= 128 && std::find( std::begin( is ), std::end( is ), k - 128 ) != std::end( is );
        }
        bool stands( const Cell & c )
        {
            return c.sprite1 != NO_SPRITE && !( c.flags & FLAT );
        }
        bool gate( const uint8_t k )
        {
            return k == A_TOWN || k == A_CASTLE || k == A_TOWN_GATE;
        }
        Box cellBox( const int x, const int y )
        {
            return { x * TILE, y * TILE, x * TILE + TILE, y * TILE + TILE };
        }
    }

    /* kinds over 128 that are only looked at */
    bool scenery( const uint8_t k )
    {
        return k < 128 || k == 158 || k == 159 || k == 165 || k == 166 || k == 174 || k == 175 || ( k >= 177 && k <= 186 );
    }
    /* what a hero takes or looks at from the cell beside it */
    bool lies( const uint8_t k )
    {
        static const uint8_t is[] = { A_RESOURCE, A_CHEST, A_CAMPFIRE, AN_ARTIFACT, A_MONSTER, A_SIGN, A_BUOY, A_SKELETON, A_FOUNTAIN, A_LAMP, AN_OBELISK, AN_OASIS, A_STATUE };
        return std::find( std::begin( is ), std::end( is ), k ) != std::end( is );
    }

    /* ---- experience ---- */
    static const int32_t FROM[] = { 1000,  2000,  3200,  4500,  6000,  7700,   9000,   11000,  13200,  15500,  18500,  22100,  26420,  31604,  37824,  45288,  54244,
                                    64991, 77887, 93362, 111932, 134216, 160956, 193044, 231549, 277755, 333202, 399738, 479581, 575392, 690365, 828332, 993892, 1192564 };
    int levelOf( const int32_t experience )
    {
        return 1 + static_cast<int>( std::upper_bound( std::begin( FROM ), std::end( FROM ), experience ) - FROM );
    }
    int32_t nextLevelAt( const int32_t experience )
    {
        return FROM[std::min<int>( levelOf( experience ), std::size( FROM ) ) - 1];
    }

    void World::grow( Hero & h )
    {
        static const uint8_t WEIGHTS[ANY_SIDE][9][4] = {
            { { 20, 60, 10, 10 }, { 60, 20, 10, 10 }, { 20, 60, 10, 10 }, { 25, 25, 25, 25 }, { 20, 60, 10, 10 }, { 60, 20, 10, 10 }, { 20, 60, 10, 10 }, { 20, 60, 10, 10 }, { 25, 25, 25, 25 } },
            { { 5, 5, 20, 70 }, { 5, 5, 70, 20 }, { 5, 5, 20, 70 }, { 10, 10, 40, 40 }, { 10, 10, 30, 50 }, { 10, 10, 50, 30 }, { 10, 10, 30, 50 }, { 10, 10, 30, 50 }, { 20, 20, 30, 30 } },
            { { 70, 20, 5, 5 }, { 20, 70, 5, 5 }, { 70, 20, 5, 5 }, { 40, 40, 10, 10 }, { 70, 20, 5, 5 }, { 20, 70, 5, 5 }, { 70, 20, 5, 5 }, { 70, 20, 5, 5 }, { 40, 40, 10, 10 } },
            { { 5, 5, 70, 20 }, { 5, 5, 20, 70 }, { 5, 5, 70, 20 }, { 10, 10, 40, 40 }, { 10, 10, 50, 30 }, { 10, 10, 30, 50 }, { 10, 10, 50, 30 }, { 10, 10, 50, 30 }, { 20, 20, 30, 30 } } };
        for ( const int to = levelOf( h.experience ); h.level < to; ) {
            const uint8_t * const w = WEIGHTS[h.side][std::min( h.level++ - 1, 8 )];
            int roll = static_cast<int>( _map->chance( 100 ) ), k = 0;
            while ( k < 3 && roll >= w[k] )
                roll -= w[k++];
            ++h.skill[k];
            ++more[k];
            ++levels;
        }
    }

    /* ---- the beginning ---- */
    int Setup::computers() const
    {
        int n = 0;
        for ( const uint8_t l : level )
            n += l != NO_ONE;
        return std::min( n, PLAYERS - humans );
    }
    int Setup::rating( const Map & m ) const
    {
        static const int8_t FOR[LEVELS] = { -10, 5, 10, 15, 20 };
        int sum = ( m.difficulty + 2 + m.size + difficulty ) * 10;
        for ( int i = 0; i < PLAYERS - 1; ++i )
            sum += i < humans - 1 ? other[i] * 10 : FOR[level[i - humans + 1] % LEVELS];
        return sum + ( !hill ? 0 : computers() >= 3 ? 10 : computers() == 2 ? 5 : 0 );
    }

    bool World::open( Map & m, const Setup & setup_ )
    {
        close();
        setup = setup_;
        _map = &m;
        _seen = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
        _flag = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
        _route = static_cast<uint16_t *>( bigAlloc( SIZE * SIZE * sizeof( uint16_t ) ) );
        _arrow = static_cast<Arrow *>( bigAlloc( SIZE * SIZE * sizeof( Arrow ) ) );
        _far = static_cast<uint16_t *>( bigAlloc( SIZE * SIZE * sizeof( uint16_t ) ) ); /* without it there are no pointers */
        if ( !_seen || !_flag || !_route || !_arrow ) {
            close();
            lastError = "no memory for the game";
            return false;
        }
        memset( _seen, 0, SIZE * SIZE );
        memset( _flag, 0, SIZE * SIZE );
        memset( _mineOwner, -1, sizeof _mineOwner );
        memset( _townOwner, -1, sizeof _townOwner );
        day = setup.mission ? setup.since : 1;
        lifted = false;

        /* the first human has the colour he has chosen, the others any; the computers come after the humans */
        const int humans = std::clamp<int>( setup.humans, 1, PLAYERS );
        players = std::min( humans + setup.computers(), PLAYERS );
        for ( int i = 0; i < PLAYERS; ++i )
            order[i] = static_cast<uint8_t>( i );
        std::swap( order[0], order[setup.colour % PLAYERS] );
        for ( int i = 1; i < PLAYERS; ++i )
            std::swap( order[i], order[i + static_cast<int>( m.chance( PLAYERS - i ) )] );
        uint8_t seat[PLAYERS]; /* the colour of the author's players */
        for ( int i = 0; i < PLAYERS; ++i )
            seat[i] = order[std::min( i, players - 1 )];
        if ( setup.mission )
            enlist( m, seat );
        me = order[0];

        /* whose the towns are: as the author says, or each player gets one of the four castles to start in */
        bool said = false;
        for ( int i = 0; i < m.towns; ++i )
            if ( const uint8_t * const p = m.deed( m.town[i] ) ) {
                said = true;
                if ( const int o = static_cast<int8_t>( p[1] ); o >= 0 )
                    _townOwner[i] = static_cast<int8_t>( seat[std::min( o, PLAYERS - 1 )] );
            }
        if ( !said && !setup.mission ) {
            int castles[PLAYERS], n = 0;
            for ( int i = 0; i < m.towns && n < PLAYERS; ++i )
                if ( m.town[i].start )
                    castles[n++] = i;
            for ( int p = 0; n && p < players; ++p ) {
                const int k = static_cast<int>( m.chance( n ) );
                _townOwner[castles[k]] = static_cast<int8_t>( order[p] );
                castles[k] = castles[--n];
            }
        }
        for ( int p = 0; p < PLAYERS; ++p ) {
            Kingdom & k = _kingdom[p];
            k = {};
            const int turn = static_cast<int>( std::find( order, order + PLAYERS, p ) - order );
            k.human = turn < humans;
            k.level = k.human || turn >= players ? 0 : [&] {
                int left = turn - humans;
                for ( const uint8_t l : setup.level )
                    if ( l && !left-- )
                        return l;
                return uint8_t{};
            }();
            k.team = static_cast<uint8_t>( ( setup.hill || setup.mission == THE_CITY ) && !k.human ? PLAYERS : p );
            memcpy( k.funds, k.human || setup.mission ? PURSE[( turn && !setup.mission ? setup.other[turn - 1] : setup.difficulty ) % 4] : RICH, sizeof k.funds );
            k.home = -1;
            k.days = -1;
            for ( int i = 0; i < m.towns; ++i )
                if ( _townOwner[i] == p ) {
                    if ( k.home < 0 )
                        k.home = static_cast<int16_t>( i );
                    look( p, m.town[i].x, m.town[i].y, TOWN_SEES );
                }
            k.plays = k.home >= 0;
        }

        if ( !found() ) {
            close();
            lastError = "no memory for the towns";
            return false;
        }

        /* heroes the author has placed; the others stand in their castles */
        bool has[PLAYERS] = {};
        for ( int i = 0; i < SIZE * SIZE; ++i ) {
            const int x = i / SIZE, y = i % SIZE;
            const Cell & c = m.at( x, y );
            if ( c.kind != A_HERO )
                continue;
            uint32_t size = 0;
            const uint8_t * const p = m.note( c.amount, size );
            m.take( x, y );
            if ( !p || size != HERO_RECORD || p[0] >= PLAYERS || p[16] >= HEROES )
                continue;
            const int owner = seat[p[0]];
            const int before = _heroes, side = std::find( FACES, FACES + ANY_SIDE, p[16] / EACH ) - FACES;
            create( owner, side, x, y && gate( m.at( x, y - 1 ).kind ) ? y - 1 : y, p[16] );
            if ( _heroes == before )
                continue;
            Hero & h = _hero[before];
            h.experience = static_cast<int32_t>( le4( p + 21 ) );
            grow( h );
            bool any = false;
            for ( int k = 0; k < STACKS; ++k )
                any = any || static_cast<int16_t>( le2( p + 6 + k * 2 ) ) > 0;
            for ( int k = 0; k < STACKS && any; ++k ) {
                const int many = static_cast<int16_t>( le2( p + 6 + k * 2 ) );
                h.army[k] = { static_cast<uint8_t>( p[1 + k] % CREATURES ), static_cast<int16_t>( std::max( many, 0 ) ) };
            }
            h.left = static_cast<int16_t>( mostOf( h ) );
            has[owner] = _kingdom[owner].plays = true;
        }
        for ( int p = 0; p < PLAYERS; ++p )
            if ( _kingdom[p].home >= 0 && !has[p] ) {
                const Town & t = m.town[_kingdom[p].home];
                create( p, t.side, t.x, t.y );
            }
        for ( int i = 0; i < _heroes; ++i )
            look( _hero[i].owner, _hero[i].x, _hero[i].y, _hero[i].side == WARLOCK ? WARLOCK_SEES : HERO_SEES );
        if ( !settle() ) {
            close();
            lastError = "no memory for the places";
            return false;
        }
        bury();
        for ( int p = 0; p < PLAYERS; ++p ) {
            const int side = setup.mission && _kingdom[p].home >= 0 ? m.town[_kingdom[p].home].side : static_cast<int>( m.chance( ANY_SIDE ) );
            offerNew( p, 0, side );
            offerNew( p, 1, ( side + 1 + static_cast<int>( m.chance( 3 ) ) ) % ANY_SIDE );
        }
        flags();
        choose( nextHero( -1 ) );
        touch( { 0, 0, WHOLE, WHOLE } );
        return true;
    }
    void World::close()
    {
        for ( void * const p : { static_cast<void *>( _seen ), static_cast<void *>( _flag ), static_cast<void *>( _route ), static_cast<void *>( _far ), static_cast<void *>( _arrow ), static_cast<void *>( _site ), static_cast<void *>( _burg ), static_cast<void *>( _free ) } )
            bigFree( p );
        _seen = _flag = nullptr;
        _route = _far = nullptr;
        unaim();
        _arrow = nullptr;
        _map = nullptr;
        _heroes = _steps = _at = _dirts = _progress = 0;
        _walking = _halt = _west = _arrives = false;
        _site = _here = nullptr;
        _burg = nullptr;
        _free = nullptr;
        _siege = -1;
        std::fill( _ship, _ship + SHIPS, Ship{} );
        _sites = levels = 0;
        _buried = -1;
        _lies = false;
        _finder = -1;
        unearthed = puzzled = -1;
        advised = false;
        _question = NO_QUESTION;
        _jumped = _told = _grown = _hires = _dies = _guarded = _fighting = false;
        chosen = chosenTown = -1;
    }

    /* ---- days ---- */
    int World::mostOf( const Hero & h ) const
    {
        int slowest = 3;
        if ( h.sails() ) {
            constexpr int SAILS_FAR = 60, LIGHT = 20;
            int lights = 0;
            for ( int i = 0; i < _map->mines; ++i )
                lights += _map->mine[i].kind == THE_LIGHTHOUSE && _mineOwner[i] == static_cast<int8_t>( h.owner );
            return ( SAILS_FAR + LIGHT * lights ) * ( h.side == SORCERESS ? 2 : 1 ) + h.gives( SAILS ) + h.gives( TRAVELS );
        }
        for ( const Stack & s : h.army )
            if ( s.many > 0 )
                slowest = std::min<int>( slowest, BREED[s.kind % CREATURES].speed );
        return 30 + slowest * 10 + h.gives( WALKS ) + h.gives( TRAVELS ) + ( h.owner < PLAYERS && _kingdom[h.owner].level >= Setup::SMART ? 3 : 0 );
    }
    void World::incomeOf( const int player, int32_t to[STUFFS] ) const
    {
        std::fill( to, to + STUFFS, 0 );
        for ( int i = 0; i < _map->towns; ++i )
            if ( _townOwner[i] == player )
                to[GOLD] += _map->town[i].castle ? CASTLE_PAYS : TOWN_PAYS;
        for ( int i = 0; i < _map->mines; ++i )
            if ( _mineOwner[i] == player && _map->mine[i].kind < STUFFS )
                to[_map->mine[i].kind] += YIELD[_map->mine[i].kind];
            else if ( _mineOwner[i] == player && _map->mine[i].kind == THE_DRAGONS )
                to[GOLD] += YIELD[GOLD];
        for ( int i = 0; i < _heroes; ++i )
            if ( _hero[i].owner == player )
                to[GOLD] += _hero[i].gives( PAYS );
        static const uint8_t PERCENT[Setup::LEVELS] = { 100, 75, 100, 129, 145 }; /* the clever ones are given more */
        const int level = _kingdom[player].level % Setup::LEVELS, today = ( day + 5 ) % 7; /* the day that has just ended */
        to[GOLD] = to[GOLD] * PERCENT[level] / 100;
        to[WOOD] += level >= Setup::SMART;
        to[ORE] += level >= Setup::SMART;
        static const uint8_t EACH_DAY[6] = { WOOD, MERCURY, ORE, SULFUR, CRYSTAL, GEMS };
        if ( level == Setup::GENIUS && today < 6 )
            ++to[EACH_DAY[today]];
    }
    void World::choose( const int hero )
    {
        if ( _walking )
            return;
        chosenTown = -1;
        if ( hero == chosen )
            return;
        forget();
        chosen = hero;
    }
    void World::chooseTown( const int town )
    {
        if ( _walking )
            return;
        choose( -1 );
        chosenTown = town;
    }
    /* the shut cells right above the gate; the towers behind and the lower walls are walked over */
    int World::wallsOf( const int x, const int y ) const
    {
        if ( !Map::in( x, y ) )
            return -1;
        const Cell & c = _map->at( x, y );
        if ( !( c.second & BLOCKED ) || c.group1 % 16 != TOWNS_ )
            return -1;
        for ( int i = 0; i < _map->towns; ++i )
            if ( _map->town[i].y == y + 1 && x >= _map->town[i].x - 2 && x <= _map->town[i].x + 1 )
                return i;
        return -1;
    }
    int World::nextHero( const int after ) const
    {
        for ( int k = 1; k <= _heroes; ++k ) {
            const int i = ( after + k + _heroes ) % _heroes;
            if ( _hero[i].owner == me && canGo( _hero[i] ) )
                return i;
        }
        return -1;
    }
    int World::heroAt( const int x, const int y ) const
    {
        for ( int i = 0; i < _heroes; ++i )
            if ( _hero[i].x == x && _hero[i].y == y )
                return i;
        return -1;
    }
    int World::shipAt( const int x, const int y ) const
    {
        for ( int i = 0; i < SHIPS; ++i )
            if ( const Ship & s = _ship[i]; s.is && !s.aboard && s.x == x && s.y == y )
                return i;
        return -1;
    }

    /* ---- steps ---- */
    bool World::open( const int x, const int y, const int dir, const bool ship ) const
    {
        const int tx = x + DX[dir], ty = y + DY[dir];
        if ( !Map::in( x, y ) || !Map::in( tx, ty ) )
            return false;
        const Cell & from = _map->at( x, y ), & to = _map->at( tx, ty );
        if ( to.second & BLOCKED )
            return false;
        if ( DY[dir] < 0 && stands( from ) )
            return false;
        if ( DY[dir] > 0 && stands( to ) && !flatKind( to.kind ) )
            return false;
        const bool sea = _map->ground( tx, ty ) == WATERY;
        if ( ship )
            return sea ? to.kind != A_WRECK && shipAt( tx, ty ) < 0 : scenery( to.kind ) && heroAt( tx, ty ) < 0;
        if ( !sea || to.kind == A_WRECK || shipAt( tx, ty ) >= 0 ) /* a wreck is searched from the shore */
            return true;
        const int who_ = heroAt( tx, ty );
        return who_ >= 0 && _hero[who_].sails();
    }
    bool World::moors( const Hero & h, const int x, const int y ) const
    {
        return h.sails() ? _map->ground( x, y ) != WATERY : _map->ground( x, y ) == WATERY && shipAt( x, y ) >= 0;
    }

    /* of two monsters the one further west, then north */
    int World::guard( const int x, const int y ) const
    {
        for ( int mx = x - 1; mx <= x + 1; ++mx )
            for ( int my = y - 1; my <= y + 1; ++my ) {
                if ( !Map::in( mx, my ) || ( mx == x && my == y ) || _map->at( mx, my ).kind != A_MONSTER )
                    continue;
                if ( y > my && stands( _map->at( x, y ) ) )
                    continue;
                if ( ( _map->ground( x, y ) == WATERY ) == ( _map->ground( mx, my ) == WATERY ) )
                    return mx * SIZE + my;
            }
        return -1;
    }
    bool World::stops( const int x, const int y, const int foe ) const
    {
        const int g = guard( x, y );
        return !scenery( _map->at( x, y ).kind ) || heroAt( x, y ) >= 0 || ( g >= 0 && g != foe ) || shipAt( x, y ) >= 0;
    }

    int World::straight( const Hero & h, const int x, const int y ) const
    {
        const int g = _map->ground( x, y );
        return h.sails() || h.side == BARBARIAN ? 4 : g == SNOW || g == SWAMP ? 6 : g == DESERT ? 8 : 4;
    }
    /* the last step of a day may be an aslant one for the price of a straight one */
    int World::price( const Hero & h, const int x, const int y, const int dir, const int left ) const
    {
        if ( moors( h, x + DX[dir], y + DY[dir] ) )
            return 0;
        const int cost = straight( h, x, y ), aslant = cost + cost / 2;
        return !( dir & 1 ) || ( left >= cost && left < aslant ) ? cost : aslant;
    }

    /* the cheapest first, and of the same price the one found first; so the way is the original's among equals */
    bool World::ways( const int goal, int32_t * const cost, uint8_t * const from )
    {
        const Hero & h = _hero[chosen];
        const int start = h.x * SIZE + h.y;
        constexpr int LABELS = 8192, COSTS = 13; /* a step costs 12 at most */
        struct Label
        {
            int32_t cost;
            uint16_t cell;
            int16_t next;
        };
        Label * const label = static_cast<Label *>( bigAlloc( LABELS * sizeof( Label ) ) );
        bool found = false;
        looked = 0;
        if ( label ) {
            std::fill( cost, cost + SIZE * SIZE, FAR );
            int16_t first[COSTS], last[COSTS], unused = -1;
            std::fill( first, first + COSTS, -1 );
            std::fill( last, last + COSTS, -1 );
            int labels = 0, waiting = 0;
            const auto put = [&]( const int cell, const int c ) {
                const int i = unused >= 0 ? unused : labels < LABELS ? labels++ : -1;
                if ( i < 0 )
                    return;
                if ( unused >= 0 )
                    unused = label[i].next;
                label[i] = { c, static_cast<uint16_t>( cell ), -1 };
                const int b = c % COSTS;
                ( first[b] < 0 ? first[b] : label[last[b]].next ) = static_cast<int16_t>( i );
                last[b] = static_cast<int16_t>( i );
                ++waiting;
            };
            cost[start] = 0;
            put( start, 0 );
            const uint8_t eyes = lifted ? 0 : static_cast<uint8_t>( 1 << h.owner );
            for ( int now = 0; waiting; ++now )
                while ( first[now % COSTS] >= 0 ) {
                    const int16_t i = first[now % COSTS];
                    const int cell = label[i].cell, x = cell / SIZE, y = cell % SIZE;
                    first[now % COSTS] = label[i].next;
                    label[i].next = unused;
                    unused = i;
                    --waiting;
                    if ( cell == goal ) {
                        found = true;
                        waiting = 0;
                        break;
                    }
                    if ( cell != start && ( stops( x, y, goal ) || ( h.sails() && _map->ground( x, y ) != WATERY ) ) )
                        continue;
                    ++looked;
                    for ( int d = 0; d < 8; ++d ) {
                        if ( !open( x, y, d, h.sails() ) )
                            continue;
                        const int next = cell + DX[d] * SIZE + DY[d], c = now + price( h, x, y, d, h.left - now );
                        if ( ( eyes && !( _seen[next] & eyes ) ) || c >= cost[next] )
                            continue;
                        cost[next] = c;
                        from[next] = static_cast<uint8_t>( d );
                        put( next, c );
                    }
                }
        }
        bigFree( label );
        return found || ( goal >= 0 && cost[goal] < FAR );
    }
    bool World::plan( const int tx, const int ty )
    {
        if ( _walking || chosen < 0 )
            return false;
        forget();
        const Hero & h = _hero[chosen];
        const int start = h.x * SIZE + h.y, goal = tx * SIZE + ty;
        if ( !Map::in( tx, ty ) || goal == start || _map->at( tx, ty ).second & BLOCKED )
            return false;
        int32_t * const cost = static_cast<int32_t *>( bigAlloc( SIZE * SIZE * sizeof( int32_t ) ) );
        uint8_t * const from = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
        const bool found = cost && from && ways( goal, cost, from );
        if ( found ) {
            for ( int c = goal; c != start && _steps < SIZE * SIZE; c -= DX[from[c]] * SIZE + DY[from[c]] )
                _route[_steps++] = static_cast<uint16_t>( c );
            std::reverse( _route, _route + _steps );
        }
        bigFree( cost );
        bigFree( from );
        if ( found )
            arrows();
        return found;
    }

    /* how far it is for the chosen one, in points; -1: there is no way. All of them are looked for at once, when somebody asks first */
    int World::farTo( const int x, const int y )
    {
        const Hero & h = _hero[chosen];
        const int goal = x * SIZE + y;
        const bool foe = _map->at( x, y ).kind == A_MONSTER; /* the cells he holds are free for who goes for him */
        const Far now = { static_cast<int16_t>( chosen ), static_cast<int16_t>( h.x * SIZE + h.y ), h.left, static_cast<int16_t>( day ) };
        const bool known_ = !memcmp( &now, &_farOf, sizeof now );
        if ( _map->at( x, y ).second & BLOCKED || !_far )
            return -1;
        if ( !known_ || ( foe && _foeAt != goal ) ) {
            int32_t * const cost = static_cast<int32_t *>( bigAlloc( SIZE * SIZE * sizeof( int32_t ) ) );
            uint8_t * const from = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
            if ( cost && from && !known_ ) {
                ways( -1, cost, from );
                for ( int i = 0; i < SIZE * SIZE; ++i )
                    _far[i] = static_cast<uint16_t>( std::min<int32_t>( cost[i], NO_WAY ) );
                _farOf = now;
                _foeAt = -1;
            }
            if ( cost && from && foe ) {
                _foeFar = static_cast<uint16_t>( ways( goal, cost, from ) ? cost[goal] : NO_WAY );
                _foeAt = goal;
            }
            const bool ok = cost && from;
            bigFree( cost );
            bigFree( from );
            if ( !ok )
                return -1;
        }
        const int far = foe ? _foeFar : _far[goal];
        return far == NO_WAY ? -1 : far;
    }
    /* the picture of advmice.icn for the pointer over a cell; the rules are the original's as OpenHeroes1 found them */
    int World::pointer( const int x, const int y )
    {
        enum { ARROW = 0, HELMET = 2, CASTLE, HORSE, SWORD, SHIP, ANCHOR, MEETING, VISIT, DAYS = 6, RED_SHIP = 28 };
        if ( !Map::in( x, y ) || _walking || !( lifted || _seen[x * SIZE + y] >> me & 1 ) )
            return ARROW;
        const int who_ = heroAt( x, y );
        const bool mine = who_ >= 0 && _hero[who_].owner == me;
        int town = -1;
        for ( int i = 0; i < _map->towns; ++i )
            if ( _map->town[i].x == x && _map->town[i].y == y )
                town = i;
        if ( mine && ( chosen < 0 || who_ == chosen ) )
            return HELMET;
        if ( const int walls = wallsOf( x, y ); walls >= 0 && _townOwner[walls] == me )
            return CASTLE;
        if ( chosen < 0 )
            return town >= 0 && _townOwner[town] == me ? CASTLE : ARROW;
        const Hero & h = _hero[chosen];
        const int far = farTo( x, y ), days = far <= h.left ? 0 : std::min( 3, ( far - h.left ) / std::max( mostOf( h ), 1 ) + 1 ), more_ = days * DAYS;
        const bool sea = _map->ground( x, y ) == WATERY;
        const uint8_t kind = _map->at( x, y ).kind;
        if ( mine )
            return MEETING + more_;
        if ( who_ >= 0 && ( sea || !h.sails() ) )
            return SWORD + more_;
        if ( far < 0 )
            return ARROW;
        if ( h.sails() )
            return !sea ? ANCHOR + more_ : kind == A_BUOY || kind == A_WHIRLPOOL ? RED_SHIP + days : SHIP + more_;
        if ( moors( h, x, y ) )
            return SHIP + more_;
        if ( kind == A_MONSTER || ( town >= 0 && _townOwner[town] != me ) )
            return SWORD + more_;
        const bool taken = kind == A_SKELETON || kind == A_CHEST || kind == A_CAMPFIRE || kind == A_LAMP || kind == A_RESOURCE || kind == AN_ARTIFACT;
        return ( !taken && guard( x, y ) >= 0 ? SWORD : scenery( kind ) ? HORSE : VISIT ) + more_;
    }

    void World::forget()
    {
        for ( int i = _at; i < _steps; ++i )
            touchCell( _arrow[i].x, _arrow[i].y );
        _steps = _at = 0;
    }

    /* the arrows of route.icn: 14 red ones, then the green of what is reached today */
    void World::arrows()
    {
        struct Look
        {
            uint8_t frame;
            bool mirror;
        };
        static const Look STRAIGHT[8] = { { 0, false }, { 1, false }, { 2, false }, { 3, false }, { 4, false }, { 3, true }, { 2, true }, { 1, true } };
        static const int8_t BEND[8][8] = { /* [in][out]: the frame, + 20 mirrored; -1: a straight one */
                                           { -1, 11, 8, -1, -1, -1, 28, 31 },
                                           { 5, -1, 8, 9, -1, -1, -1, 31 },
                                           { 5, 6, -1, 9, 10, -1, -1, -1 },
                                           { -1, 6, 7, -1, 10, 32, -1, -1 },
                                           { -1, -1, 7, 12, -1, 32, 27, -1 },
                                           { -1, -1, -1, 12, 30, -1, 27, 26 },
                                           { 25, -1, -1, -1, 30, 29, -1, 26 },
                                           { 25, 11, -1, -1, -1, 29, 28, -1 } };
        constexpr int GREEN = 14, THERE = 13;
        const Hero & h = _hero[chosen];
        int x = h.x, y = h.y, left = h.left;
        const auto dirOf = []( const int a, const int b ) {
            for ( int d = 0; d < 8; ++d )
                if ( b - a == DX[d] * SIZE + DY[d] )
                    return d;
            return 0;
        };
        for ( int i = 0; i < _steps; ++i ) {
            const int c = _route[i], in = dirOf( x * SIZE + y, c ), cost = price( h, x, y, in, left );
            const bool today = left && left >= cost;
            left = today ? left - cost : 0;
            x = c / SIZE;
            y = c % SIZE;
            if ( left < straight( h, x, y ) )
                left = 0;
            Look l = { THERE, false };
            if ( i + 1 < _steps ) {
                const int out = dirOf( c, _route[i + 1] ), b = BEND[in][out];
                l = b < 0 ? STRAIGHT[out] : Look{ static_cast<uint8_t>( b % 20 ), b >= 20 };
            }
            _arrow[i] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), static_cast<uint8_t>( l.frame + ( today ? GREEN : 0 ) ), l.mirror };
            touchCell( x, y );
        }
    }

    /* ---- walking ---- */
    bool World::mayGo() const
    {
        if ( chosen < 0 || _at >= _steps )
            return false;
        const Hero & h = _hero[chosen];
        const int d = _route[_at] - ( h.x * SIZE + h.y );
        int dir = 0;
        while ( dir < 7 && d != DX[dir] * SIZE + DY[dir] )
            ++dir;
        const int friend_ = heroAt( _route[_at] / SIZE, _route[_at] % SIZE ); /* who stands beside him he meets without a step */
        if ( ( !h.left || h.left < price( h, h.x, h.y, dir, h.left ) ) && ( friend_ < 0 || _hero[friend_].owner != h.owner ) )
            return false;
        return true;
    }
    bool World::go( const uint32_t ms )
    {
        if ( _walking || !mayGo() )
            return false;
        _walking = true;
        _halt = false;
        _since = ms;
        _progress = -1; /* the first step is not begun */
        return true;
    }

    World::Event World::walk( const uint32_t ms )
    {
        if ( !_walking )
            return NOTHING;
        Hero & h = _hero[chosen];
        what = much = 0;
        who = -1;
        const auto stop = [&]( const Event e ) {
            _walking = false;
            _progress = 0;
            touch( View::boxOf( _actor[chosen] ) );
            if ( _at >= _steps )
                _steps = _at = 0;
            else if ( _at ) { /* the way goes on from here */
                std::copy( _route + _at, _route + _steps, _route );
                std::copy( _arrow + _at, _arrow + _steps, _arrow );
                _steps -= _at;
                _at = 0;
            }
            return e;
        };
        if ( _progress < 0 ) { /* a step begins: there he looks, and there he goes, if nothing lies there */
            const int c = _route[_at], x = c / SIZE, y = c % SIZE;
            for ( int d = 0; d < 8; ++d )
                if ( h.x + DX[d] == x && h.y + DY[d] == y )
                    h.dir = static_cast<uint8_t>( d );
            const int cost = price( h, h.x, h.y, h.dir, h.left );
            const int other = heroAt( x, y );
            if ( _halt || ( ( !h.left || h.left < cost ) && ( other < 0 || _hero[other].owner != h.owner ) ) )
                return stop( STOPPED );
            if ( lies( _map->at( x, y ).kind ) || other >= 0 ) {
                forget();
                who = other;
                _arrives = false;
                if ( other < 0 || _hero[other].owner != h.owner ) {
                    h.left = static_cast<int16_t>( h.left - cost );
                    if ( h.left < straight( h, x, y ) )
                        h.left = 0;
                }
                if ( other < 0 )
                    return stop( visit( h, x, y ) );
                if ( _hero[other].owner != h.owner )
                    man( other );
                return stop( MET_HERO );
            }
            if ( moors( h, x, y ) ) {
                const bool lands = h.sails();
                forget();
                embark( h, x, y );
                if ( const int m = lands ? guard( x, y ) : -1; m >= 0 ) {
                    met( h, m );
                    return stop( MET_MONSTER );
                }
                return stop( MOVED );
            }
            _progress = 0;
        }
        const uint32_t gone = ms - _since;
        if ( gone < static_cast<uint32_t>( stepMs ) ) {
            constexpr int LIFTED = 85; /* the third of nine pictures */
            const int was = _progress;
            _progress = static_cast<int>( gone * 256 / stepMs );
            if ( const int x = h.x + DX[h.dir], y = h.y + DY[h.dir]; was < LIFTED && _progress >= LIFTED && heard( x, y ) ) {
                static const uint8_t STEP[7] = { 0, 1, 5, 3, 4, 5, 6 }; /* a Ground's; the snow has none of its own */
                soundOf( "wsnd", ( stepMs > 1000 ? 0 : 20 ) + STEP[std::min( _map->ground( x, y ), 6 )], 50 );
            }
            return NOTHING;
        }
        _since += gone < 2u * stepMs ? static_cast<uint32_t>( stepMs ) : gone; /* a long picture between does not make him run */
        const int cost = price( h, h.x, h.y, h.dir, h.left );
        h.x = static_cast<uint8_t>( h.x + DX[h.dir] );
        h.y = static_cast<uint8_t>( h.y + DY[h.dir] );
        h.left = static_cast<int16_t>( h.left - cost );
        if ( h.left < straight( h, h.x, h.y ) )
            h.left = 0;
        touchCell( h.x, h.y ); /* the arrow */
        ++_at;
        _progress = -1;
        look( h.owner, h.x, h.y, h.side == WARLOCK ? WARLOCK_SEES : HERO_SEES );
        /* who stands beside the way attacks first; what is in the cell waits until he is beaten */
        _arrives = !scenery( _map->at( h.x, h.y ).kind );
        if ( const int m = guard( h.x, h.y ); m >= 0 ) {
            forget();
            met( h, m );
            return stop( MET_MONSTER );
        }
        if ( _arrives ) {
            forget();
            return stop( arrive( h ) );
        }
        return _at >= _steps ? stop( STOPPED ) : STEPPED;
    }

    /* he does not ride there: he is gone here and is there. A ship that is left looks where he has gone */
    void World::embark( Hero & h, const int x, const int y )
    {
        _arrives = false;
        if ( h.sails() ) {
            _ship[h.boat - 1] = { h.x, h.y, h.dir, h.owner, h.id, true, false };
            h.boat = 0;
        }
        else {
            const int i = shipAt( x, y );
            _ship[i].aboard = true;
            h.boat = static_cast<uint8_t>( i + 1 );
            h.dir = _ship[i].dir;
        }
        h.x = static_cast<uint8_t>( x );
        h.y = static_cast<uint8_t>( y );
        h.left = 0;
        if ( heard( x, y ) )
            sound( "killfade.82m" );
        look( h.owner, x, y, h.side == WARLOCK ? WARLOCK_SEES : HERO_SEES );
    }

    /* a hero in the gate of his town defends it, and its garrison goes to him, the most valuable first, as many as have room */
    void World::man( const int who_ )
    {
        Hero & h = _hero[who_];
        _siege = -1;
        for ( int i = 0; i < _map->towns; ++i )
            if ( _map->town[i].x == h.x && _map->town[i].y == h.y && _townOwner[i] == static_cast<int8_t>( h.owner ) )
                _siege = i;
        if ( _siege < 0 )
            return;
        for ( uint32_t left = ( 1u << STACKS ) - 1; left; ) {
            int best = -1;
            int64_t most = -1;
            for ( int i = 0; i < STACKS; ++i )
                if ( const Stack & s = _burg[_siege].guard.army[i]; left >> i & 1 && static_cast<int64_t>( s.many ) * worthOf( s.kind ) > most ) {
                    best = i;
                    most = static_cast<int64_t>( s.many ) * worthOf( s.kind );
                }
            if ( best < 0 )
                break;
            left &= ~( 1u << best );
            if ( Stack & s = _burg[_siege].guard.army[best]; s.many > 0 && h.room( s.kind ) ) {
                h.joins( s.kind, s.many );
                s = {};
            }
        }
    }

    /* what the one before the board can hear: what he does himself, and what he sees */
    bool World::heard( const int x, const int y ) const
    {
        return ( chosen >= 0 && _hero[chosen].owner == me ) || lifted || ( _seen && Map::in( x, y ) && _seen[x * SIZE + y] >> me & 1 );
    }
    int World::around( Around * const to, const int most ) const
    {
        static const uint8_t PERCENT[] = { 50, 38, 25, 13, 8 }; /* so many cells away */
        constexpr int FAR = 4;
        int n = 0;
        if ( chosen < 0 )
            return 0;
        const Hero & h = _hero[chosen];
        for ( int d = 0; d <= FAR; ++d ) /* the nearest first */
            for ( int x = h.x - d; x <= h.x + d; ++x )
                for ( int y = h.y - d; y <= h.y + d; ++y ) {
                    const int l = std::max( std::abs( x - h.x ), std::abs( y - h.y ) ) == d ? _map->loopAt( x, y ) : -1;
                    if ( l >= 0 && n < most && std::none_of( to, to + n, [l]( const Around & a ) { return a.loop == l; } ) )
                        to[n++] = { static_cast<uint8_t>( l ), PERCENT[d] };
                }
        return n;
    }
    int World::song() const
    {
        return chosen < 0 ? -1 : std::min( _map->ground( _hero[chosen].x, _hero[chosen].y ), 6 );
    }
    World::Event World::arrive( Hero & h )
    {
        const bool is = _arrives;
        _arrives = false;
        return is ? visit( h, h.x, h.y ) : STOPPED;
    }

    /* ---- monsters and battles ---- */
    void World::met( Hero & h, const int cell )
    {
        foeX = cell / SIZE;
        foeY = cell % SIZE;
        what = _map->at( foeX, foeY ).sprite1 % CREATURES;
        much = std::max( _map->at( foeX, foeY ).amount & ~JOINS, 1 );
        for ( int d = 0; d < 8; ++d ) /* he looks at them */
            if ( h.x + DX[d] == foeX && h.y + DY[d] == foeY )
                h.dir = static_cast<uint8_t>( d );
    }
    bool World::offers() const
    {
        constexpr int GHOST = 26;
        if ( chosen < 0 || _fighting || !( _map->at( foeX, foeY ).amount & JOINS ) || what == GHOST )
            return false;
        int64_t army = 0;
        for ( const Stack & s : _hero[chosen].army )
            army += s.many > 0 ? static_cast<int64_t>( s.many ) * worthOf( s.kind ) : 0;
        return _hero[chosen].room( what ) && army * 4 > static_cast<int64_t>( much ) * worthOf( what ) * 7; /* 1.75 times as strong */
    }
    void World::join()
    {
        _hero[chosen].joins( what, much );
        vanish( foeX, foeY );
    }
    void World::remove( const int i )
    {
        touch( View::boxOf( _actor[i] ) );
        if ( _hero[i].sails() ) /* his ship goes with him */
            _ship[_hero[i].boat - 1] = {};
        _hero[i].boat = 0;
        retire( _hero[i] );
        for ( int k = i; k + 1 < _heroes; ++k ) {
            _hero[k] = _hero[k + 1];
            _actor[k] = _actor[k + 1];
        }
        --_heroes;
        chosen = chosen == i ? -1 : chosen - ( chosen > i );
    }
    bool World::mayDismiss( const int i ) const
    {
        int left = 0;
        for ( int k = 0; k < _heroes; ++k )
            left += k != i && _hero[k].owner == _hero[i].owner;
        for ( int k = 0; k < _map->towns; ++k )
            left += _townOwner[k] == static_cast<int8_t>( _hero[i].owner );
        return left;
    }
    void World::dismiss( const int i )
    {
        if ( i == chosen )
            forget();
        remove( i );
        if ( chosen < 0 )
            chosen = nextHero( -1 );
    }
    void World::fought( const bool won, const Stack left[STACKS], const Stack theirs[STACKS], const int32_t gain, const bool fled, const int32_t ransom )
    {
        forget();
        levels = 0;
        std::fill( more, more + 4, 0 );
        const bool guards = _fighting;
        const int town = _siege;
        const auto away = [this, ransom]( const int player, const int id, const int to, const Stack * const army ) { /* he can be hired again */
            uint8_t & o = _offer[player][_map->chance( 2 )];
            if ( o < HEROES )
                _whole &= ~( uint64_t( 1 ) << o );
            o = static_cast<uint8_t>( id );
            if ( !ransom )
                return;
            std::copy( army, army + STACKS, _free[id].army );
            _whole |= uint64_t( 1 ) << id;
            _kingdom[player].funds[GOLD] -= ransom;
            _kingdom[to].funds[GOLD] += ransom;
        };
        _fighting = false;
        _siege = -1;
        if ( chosen < 0 )
            return;
        if ( !won ) {
            if ( std::none_of( theirs, theirs + STACKS, []( const Stack & s ) { return s.many > 0; } ) ) { /* a spell has killed them all: the others are gone too */
                if ( who >= 0 )
                    remove( who );
                else if ( town >= 0 )
                    std::copy( theirs, theirs + STACKS, _burg[town].guard.army );
                else if ( !guards )
                    vanish( foeX, foeY );
                who = -1;
            }
            else if ( who >= 0 ) {
                std::copy( theirs, theirs + STACKS, _hero[who].army );
                if ( !fled )
                    rob( _hero[chosen], _hero[who] );
                _hero[who].blessed = 0;
                _hero[who].experience += gain;
                grow( _hero[who] );
            }
            else if ( town >= 0 )
                std::copy( theirs, theirs + STACKS, _burg[town].guard.army );
            else if ( !guards )
                _map->at( foeX, foeY ).amount = static_cast<uint8_t>( std::clamp<int>( theirs[0].many, 1, JOINS - 1 ) );
            _arrives = false;
            const int id = _hero[chosen].id, player = _hero[chosen].owner, to = who >= 0 ? _hero[who].owner : player;
            remove( chosen );
            if ( fled )
                away( player, id, to, left );
            chosen = nextHero( -1 );
            return;
        }
        std::copy( left, left + STACKS, _hero[chosen].army );
        if ( who >= 0 ) {
            const int id = _hero[who].id, player = _hero[who].owner;
            if ( !fled )
                rob( _hero[who], _hero[chosen] );
            const int to = _hero[chosen].owner;
            remove( who );
            if ( fled )
                away( player, id, to, theirs );
            who = -1;
            if ( town >= 0 ) /* it falls with him; who has won stands before it still */
                capture( town, _hero[chosen].owner );
        }
        else if ( town >= 0 ) {
            capture( town, _hero[chosen].owner );
            _arrives = true; /* and he goes in */
        }
        else if ( !guards )
            vanish( foeX, foeY );
        Hero & h = _hero[chosen];
        h.blessed = 0;
        learn( h, gain );
        if ( guards )
            loot( h, *_here );
    }

    World::Event World::visit( Hero & h, const int x, const int y )
    {
        Cell & c = _map->at( x, y );
        what = c.kind;
        if ( h.owner == me && _kingdom[me].human )
            musicOnce( songFor( c.kind ) );
        if ( c.kind == A_RESOURCE ) {
            what = std::clamp( c.sprite1 - PILE, 0, STUFFS - 1 );
            much = what == GOLD ? 500 + 100 * static_cast<int>( _map->chance( 6 ) ) : what == WOOD || what == ORE ? 8 + static_cast<int>( _map->chance( 9 ) ) : 3 + static_cast<int>( _map->chance( 5 ) );
            _kingdom[h.owner].funds[what] += much;
            vanish( x, y );
            return TOOK;
        }
        if ( c.kind == A_MONSTER ) {
            _arrives = false; /* he stays where he is */
            met( h, x * SIZE + y );
            return MET_MONSTER;
        }
        for ( int i = 0; i < _map->mines; ++i )
            if ( Mine & m = _map->mine[i]; m.x == x && m.y == y && m.kind != THE_DRAGONS ) {
                if ( allies( _mineOwner[i], h.owner ) )
                    return STOPPED;
                _mineOwner[i] = static_cast<int8_t>( h.owner );
                flags();
                touchCell( x, y, 3 );
                what = m.kind;
                static const char * const TEXT[STUFFS] = { "Sawmill\n\nYou gain control of a sawmill. It will provide you with two units of wood per day.",
                                                           "Alchemist\n\nYou have taken control of the local Alchemist shop. It will provide you with one unit of Mercury per day.",
                                                           "Ore Mine\n\nYou gain control of an ore mine. It will provide you with two units of ore per day.",
                                                           "Sulfur Mine\n\nYou gain control of a sulfur mine. It will provide you with one unit of sulfur per day.",
                                                           "Crystal Mine\n\nYou gain control of a crystal mine. It will provide you with one unit of crystal per day.",
                                                           "Gem Mine\n\nYou gain control of a gem mine. It will provide you with one unit of gems per day.",
                                                           "Gold Mine\n\nYou gain control of a gold mine. It will provide you with 1000 gold per day." };
                tale.say( false, "%s", m.kind < STUFFS ? TEXT[m.kind] : "The lighthouse is now under your control, and all of your ships will now move further each turn." );
                if ( m.kind < STUFFS )
                    tale.show( m.kind, -YIELD[m.kind] );
                return OWNED;
            }
        for ( int i = 0; i < _map->towns; ++i )
            if ( _map->town[i].x == x && _map->town[i].y == y ) {
                what = i;
                if ( !allies( _townOwner[i], h.owner ) ) {
                    if ( _burg[i].guard.stacks() ) {
                        _siege = i;
                        who = -1;
                        return MET_TOWN;
                    }
                    capture( i, h.owner );
                }
                if ( _townOwner[i] == static_cast<int8_t>( h.owner ) )
                    teach( chosen, i );
                return CAME;
            }
        return place( h, x, y );
    }

    /* ---- what is seen ---- */
    void World::look( const int player, const int x, const int y, const int far )
    {
        const int limit = far < 6 ? ( far + 1 ) * ( far + 1 ) - far : far == 7 ? 66 : far == 8 ? 90 : ( far + 1 ) * ( far + 1 );
        const uint8_t eye = static_cast<uint8_t>( 1 << player );
        bool more = false;
        for ( int i = std::max( x - far, 0 ); i <= std::min( x + far, SIZE - 1 ); ++i )
            for ( int j = std::max( y - far, 0 ); j <= std::min( y + far, SIZE - 1 ); ++j )
                if ( ( i - x ) * ( i - x ) + ( j - y ) * ( j - y ) < limit && !( _seen[i * SIZE + j] & eye ) ) {
                    _seen[i * SIZE + j] |= eye;
                    more = true;
                }
        if ( more && player == me )
            touchCell( x, y, far + 1 );
    }

    void World::flags()
    {
        memset( _flag, 0, SIZE * SIZE );
        const auto put = [this]( const int x, const int y, const int frame ) {
            if ( Map::in( x, y ) )
                _flag[x * SIZE + y] = static_cast<uint8_t>( frame + 1 );
        };
        for ( int i = 0; i < _map->towns; ++i )
            if ( const int o = _townOwner[i]; o >= 0 ) {
                put( _map->town[i].x - 1, _map->town[i].y, o * 2 );
                put( _map->town[i].x + 1, _map->town[i].y, o * 2 + 1 );
            }
        for ( int i = 0; i < _map->mines; ++i )
            if ( const int o = _mineOwner[i]; o >= 0 ) {
                const Mine & m = _map->mine[i];
                if ( m.kind == THE_DRAGONS )
                    put( m.x - 1, m.y - 3, 20 + o );
                else if ( m.kind == THE_LIGHTHOUSE )
                    put( m.x - 2, m.y, 24 + o );
                else
                    put( m.x, m.y - ( m.kind == MERCURY ? 2 : 1 ), ( m.kind == WOOD ? 16 : m.kind == MERCURY ? 12 : 8 ) + o );
            }
    }

    void World::touch( const Box & b )
    {
        for ( int i = 0; i < _dirts; ++i )
            if ( const Box c = b.cut( _dirt[i] ); c.x0 == b.x0 && c.y0 == b.y0 && c.x1 == b.x1 && c.y1 == b.y1 )
                return;
        if ( _dirts == PIECES ) { /* too many: one around them all */
            for ( int i = 1; i < _dirts; ++i )
                _dirt[0] = { std::min( _dirt[0].x0, _dirt[i].x0 ), std::min( _dirt[0].y0, _dirt[i].y0 ), std::max( _dirt[0].x1, _dirt[i].x1 ), std::max( _dirt[0].y1, _dirt[i].y1 ) };
            _dirts = 1;
        }
        _dirt[_dirts++] = b;
    }
    void World::touchCell( const int x, const int y, const int around )
    {
        const Box a = cellBox( x - around, y - around ), b = cellBox( x + around, y + around );
        touch( { a.x0, a.y0, b.x1, b.y1 } );
    }

    static const struct
    {
        uint8_t first;
        bool mirror;
    } ROW[8] = { { 0, false }, { 9, false }, { 18, false }, { 27, false }, { 36, false }, { 27, true }, { 18, true }, { 9, true } };
    void World::place( const Ship & s, Actor & a )
    {
        a = { static_cast<int16_t>( s.x * TILE ), static_cast<int16_t>( s.y * TILE ), s.x, s.y, Actor::SHIP, Actor::NO_COLOUR, ROW[s.dir].first, ROW[s.dir].mirror };
    }
    void World::place( const int i, Actor & a ) const
    {
        const Hero & h = _hero[i];
        const int p = i == chosen && _walking && _progress > 0 ? _progress : 0;
        a.x = static_cast<int16_t>( h.x * TILE + DX[h.dir] * p * TILE / 256 );
        a.y = static_cast<int16_t>( h.y * TILE + DY[h.dir] * p * TILE / 256 );
        const bool there = p >= 128 && DY[h.dir]; /* from the half on he is of the next cell; along a row he stays */
        a.cx = static_cast<uint8_t>( h.x + ( there ? DX[h.dir] : 0 ) );
        a.cy = static_cast<uint8_t>( h.y + ( there ? DY[h.dir] : 0 ) );
        a.look = h.sails() ? static_cast<uint8_t>( Actor::SHIP ) : h.side;
        a.colour = h.owner;
        a.frame = static_cast<uint8_t>( ROW[h.dir].first + p * 9 / 256 );
        a.mirror = ROW[h.dir].mirror;
    }

    void World::tell( Scene & s )
    {
        int all = _heroes;
        for ( const Ship & s : _ship )
            all += s.is && !s.aboard;
        for ( int i = 0, next = 0; i < all; ++i ) {
            Actor a = {};
            if ( i < _heroes )
                place( i, a );
            else {
                while ( !_ship[next].is || _ship[next].aboard )
                    ++next;
                place( _ship[next++], a );
            }
            Actor & was = _actor[i];
            if ( a.x == was.x && a.y == was.y && a.frame == was.frame && a.mirror == was.mirror && a.cx == was.cx && a.cy == was.cy && a.look == was.look && a.colour == was.colour && s.actors )
                continue;
            if ( s.actors )
                touch( View::boxOf( was ) );
            touch( View::boxOf( a ) );
            was = a;
        }
        for ( int i = all; i < s.actors; ++i ) /* one less */
            touch( View::boxOf( _actor[i] ) );
        const bool mine = chosen >= 0 && _hero[chosen].owner == me, west = mine && _hero[chosen].dir > 4;
        const uint8_t eyes = static_cast<uint8_t>( 1 << me );
        const uint8_t * const seen = lifted ? nullptr : _seen;
        if ( west != s.west || eyes != s.eyes || seen != s.seen )
            touch( { 0, 0, WHOLE, WHOLE } );
        s = { _actor, _arrow + _at, all, mine ? _steps - _at : 0, _flag, seen, eyes, west };
    }
    bool World::dirty( Box & b )
    {
        if ( !_dirts )
            return false;
        b = _dirt[--_dirts];
        return true;
    }
}
