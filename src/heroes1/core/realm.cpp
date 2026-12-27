/*
 * pico-heroes - see h1.h: the towns: what stands there and what it costs, who lives there, their garrisons, heroes for hire, weeks.
 *
 * The buildings, their prices and words, the growth, what neutral towns are defended by and how heroes come to the taverns are those of
 * the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026 OpenHeroes1
 * contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace h1
{
    const Trade TRADE[4 * TIERS] = { { 20, 0, 12 }, { 150, 0, 8 }, { 200, 0, 5 }, { 250, 0, 4 }, { 300, 0, 3 }, { 600, 0, 2 },              /* knight */
                                     { 40, 0, 10 }, { 140, 0, 8 }, { 200, 0, 5 }, { 300, 0, 4 }, { 600, 0, 3 }, { 750, CRYSTAL + 1, 2 },    /* barbarian */
                                     { 50, 0, 8 },  { 200, 0, 6 }, { 250, 0, 4 }, { 350, 0, 3 }, { 500, 0, 2 }, { 1500, MERCURY + 1, 1 },   /* sorceress */
                                     { 60, 0, 8 },  { 200, 0, 6 }, { 300, 0, 4 }, { 400, 0, 3 }, { 800, 0, 2 }, { 3000, SULFUR + 1, 1 } };  /* warlock */

    namespace
    {
        constexpr int EACH = 9, THE_WELL = 2, FULL = 30000, TOWN_SEES = 5, HERO_SEES = 4, WARLOCK_SEES = 6, TOWN_RECORD = 70, SECOND_HOUSE = 30, SECOND_HOME = 51;
        constexpr uint8_t FACES[ANY_SIDE] = { 0, 2, 1, 3 };
        constexpr uint16_t D0 = 1 << DWELLING, D1 = D0 << 1, D2 = D0 << 2, D3 = D0 << 3, D4 = D0 << 4;

        /* wood, mercury, ore, sulfur, crystal, gems, gold */
        const Plan COMMON[DWELLING] = {
            { "Mage Guild", "The Mage Guild allows heroes to learn and replenish spells.", 1, {}, 0 },
            { "Thieves' Guild",
              "The Thieves' Guild provides information on enemy players.  Thieves' Guilds can also provide scouting information on enemy towns.  Additional Guilds provide more information.",
              2,
              { 5, 0, 0, 0, 0, 0, 750 },
              0 },
            { "Tavern", "The Tavern increases morale for troops defending the castle.", 3, { 5, 0, 0, 0, 0, 0, 500 }, 0 },
            { "Shipyard", "The Shipyard allows ships to be built.", 4, { 20, 0, 0, 0, 0, 0, 2000 }, 0 },
            { "Well", "The Well increases the growth rate of all dwellings by 2 creatures per week.", 5, { 0, 0, 0, 0, 0, 0, 500 }, 0 } };
        const char CASTLE[] = "The Castle improves town defense and income.";
        const Plan OWN[ANY_SIDE][TIERS + 1] = {
            { { "Thatched Hut", "The Thatched Hut produces Peasants.", 8, { 0, 0, 0, 0, 0, 0, 200 }, 0 },
              { "Archery Range", "The Archery Range produces Archers.", 9, { 0, 0, 0, 0, 0, 0, 1000 }, D0 },
              { "Blacksmith", "The Blacksmith produces Pikemen.", 10, { 0, 0, 5, 0, 0, 0, 1000 }, 1 << WELL | D0 },
              { "Armory", "The Armory produces Swordsmen.", 11, { 10, 0, 10, 0, 0, 0, 2000 }, 1 << TAVERN | D0 },
              { "Jousting Arena", "The Jousting Arena produces Cavalry.", 12, { 20, 0, 0, 0, 0, 0, 3000 }, D2 | D3 },
              { "Cathedral", "The Cathedral produces Paladins.", 13, { 20, 0, 0, 0, 20, 0, 5000 }, D2 | D3 },
              { "Castle", CASTLE, 7, { 20, 0, 20, 0, 0, 0, 5000 }, 0 } },
            { { "Treehouse", "The Treehouse produces Sprites.", 15, { 5, 0, 0, 0, 0, 0, 500 }, 0 },
              { "Cottage", "The Cottage produces Dwarves.", 16, { 5, 0, 0, 0, 0, 0, 1000 }, 1 << TAVERN | D0 },
              { "Archery Range", "The Archery Range produces Elves.", 17, { 0, 0, 0, 0, 0, 0, 1500 }, D0 },
              { "Stonehenge", "Stonehenge produces Druids.", 18, { 0, 10, 10, 0, 0, 0, 2500 }, 1 << GUILD | D2 },
              { "Fenced Meadow", "The Fenced Meadow produces Unicorns.", 19, { 10, 0, 0, 0, 0, 10, 3000 }, D3 },
              { "Red Tower", "The Red Tower produces Phoenix.", 20, { 0, 20, 30, 0, 0, 0, 10000 }, D4 },
              { "Castle", CASTLE, 14, { 20, 0, 20, 0, 0, 0, 5000 }, 0 } },
            { { "Hut", "The Hut produces Goblins.", 22, { 0, 0, 0, 0, 0, 0, 300 }, 0 },
              { "Stick Hut", "The Stick Hut produces Orcs.", 23, { 5, 0, 0, 0, 0, 0, 800 }, D0 },
              { "Den", "The Den produces Wolves.", 24, { 0, 0, 0, 0, 0, 0, 1000 }, D0 },
              { "Adobe", "The Adobe produces Ogres.", 25, { 10, 0, 10, 0, 0, 0, 2000 }, D0 },
              { "Bridge", "The Bridge produces Trolls.", 26, { 0, 0, 20, 0, 0, 0, 4000 }, D3 },
              { "Pyramid", "The Pyramid produces Cyclopes.", 27, { 0, 0, 20, 0, 20, 0, 6000 }, D4 },
              { "Castle", CASTLE, 21, { 20, 0, 20, 0, 0, 0, 5000 }, 0 } },
            { { "Cave", "The Cave produces Centaurs.", 29, { 0, 0, 0, 0, 0, 0, 500 }, 0 },
              { "Crypt", "The Crypt produces Gargoyles.", 30, { 0, 0, 10, 0, 0, 0, 1000 }, D0 },
              { "Nest", "The Nest produces Griffins.", 31, { 0, 0, 0, 0, 0, 0, 2000 }, D0 },
              { "Maze", "The Maze produces Minotaurs.", 32, { 0, 0, 0, 0, 0, 10, 3000 }, D1 },
              { "Swamp", "The Swamp produces Hydras.", 33, { 0, 0, 0, 10, 0, 0, 4000 }, D2 },
              { "Black Tower", "The Black Tower produces Dragons.", 34, { 0, 0, 30, 20, 0, 0, 15000 }, D3 | D4 },
              { "Castle", CASTLE, 28, { 20, 0, 20, 0, 0, 0, 5000 }, 0 } } };
        const int16_t FLOOR[FLOORS][STUFFS] = { { 5, 0, 5, 0, 0, 0, 2000 }, { 5, 4, 5, 4, 4, 4, 1000 }, { 5, 6, 5, 6, 6, 6, 1000 }, { 5, 10, 5, 10, 10, 10, 1000 } };

        /* the first stack always, the second mostly */
        struct
        {
            uint8_t kind, least, most, other, least2, most2;
        } constexpr FIRST[ANY_SIDE] = { { 0, 30, 50, 1, 3, 5 }, { 12, 10, 20, 13, 2, 4 }, { 6, 15, 25, 7, 3, 5 }, { 18, 6, 10, 19, 2, 4 } };
    }

    const Plan & planOf( const int side, const int building )
    {
        return building < DWELLING ? COMMON[building] : OWN[side][building - DWELLING];
    }

    /* ---- heroes who look for work ---- */
    void World::recruit( Hero & h, const bool hired ) const
    {
        const auto & a = FIRST[h.side];
        const auto roll = [this, hired]( const int least, const int most ) {
            const int to = most * 10 + 9, from = hired ? ( least * 10 + to ) / 2 : least * 10;
            return static_cast<int16_t>( ( from + static_cast<int>( _map->chance( to - from + 1 ) ) ) / 10 );
        };
        if ( !hired )
            std::fill( h.army, h.army + STACKS, Stack{} );
        const bool one = _map->chance( 100 ) < ( hired ? 80 : 50 ), two = _map->chance( 100 ) >= ( hired ? 65 : 25 );
        h.army[0] = { a.kind, roll( a.least, a.most ) };
        if ( one || two )
            h.army[1] = { a.other, roll( a.least2, a.most2 ) };
    }
    void World::create( const int player, const int side, const int x, const int y, int id )
    {
        if ( _heroes >= MOST_HEROES )
            return;
        const auto here = [this]( const int k ) { return std::any_of( _hero, _hero + _heroes, [k]( const Hero & h ) { return h.id == k; } ); };
        if ( id < 0 || here( id ) )
            id = vacant( side );
        Hero & h = _hero[_heroes];
        h = _free[id];
        h.owner = static_cast<uint8_t>( player );
        h.x = static_cast<uint8_t>( x );
        h.y = static_cast<uint8_t>( y );
        h.dir = 2;
        h.left = static_cast<int16_t>( mostOf( h ) );
        ++_heroes;
    }
    int World::vacant( const int side ) const
    {
        int best[HEROES], n = 0;
        for ( int wish = 0; wish < 3 && !n; ++wish ) /* of this side; of any; at last one who waits in a tavern too */
            for ( int i = 0; i < HEROES; ++i ) {
                bool taken = wish < 1 && _free[i].side != side;
                for ( int k = 0; k < _heroes; ++k )
                    taken = taken || _hero[k].id == i;
                for ( int k = 0; k < PLAYERS * 2 && wish < 2; ++k )
                    taken = taken || _offer[k / 2][k % 2] == i;
                if ( !taken )
                    best[n++] = i;
            }
        return best[_map->chance( n )];
    }
    void World::offerNew( const int player, const int i, const int side )
    {
        _offer[player][i] = Hero::NOBODY;
        _offer[player][i] = static_cast<uint8_t>( vacant( side ) );
    }
    void World::retire( const Hero & h )
    {
        Hero & f = _free[h.id];
        f = h;
        f.blessed = 0;
        recruit( f, false );
    }
    int World::heroesOf( const int player ) const
    {
        return static_cast<int>( std::count_if( _hero, _hero + _heroes, [player]( const Hero & h ) { return h.owner == player; } ) );
    }
    int World::townsOf( const int player ) const
    {
        return static_cast<int>( std::count( _townOwner, _townOwner + _map->towns, static_cast<int8_t>( player ) ) );
    }

    /* ---- who is out of the game ---- */
    void World::banish( const int player )
    {
        for ( int i = _heroes - 1; i >= 0; --i )
            if ( _hero[i].owner == player )
                remove( i );
        if ( player == me )
            forget();
        std::replace( _mineOwner, _mineOwner + _map->mines, static_cast<int8_t>( player ), static_cast<int8_t>( -1 ) );
        Kingdom & k = _kingdom[player];
        k.plays = false;
        k.days = -1;
        flags();
        touch( { 0, 0, WHOLE, WHOLE } );
    }
    bool World::falls( const int player )
    {
        if ( !_kingdom[player].plays || heroesOf( player ) || townsOf( player ) )
            return false;
        banish( player );
        tale.say( false, "%s player has been vanquished!", COLOURS[player] );
        tale.show( Tale::SHIELD, player );
        return true;
    }
    bool World::begun( const int player )
    {
        Kingdom & k = _kingdom[player];
        if ( !k.plays || townsOf( player ) )
            k.days = -1;
        if ( k.days < 0 )
            return false;
        if ( !k.days ) {
            banish( player );
            if ( k.human )
                tale.say( false, "%s player, your heroes abandon you, and you are banished from this land.", COLOURS[player] );
            else
                tale.say( false, "%s player's Heroes have abandoned him, and he is banished from this land.", COLOURS[player] );
        }
        else if ( !k.human )
            return false;
        else if ( k.days == 1 )
            tale.say( false, "%s player, this is your last day to capture a town, or you will be banished from this land.", COLOURS[player] );
        else
            tale.say( false, "%s player, you only have %d days left to capture a town, or you will be banished from this land.", COLOURS[player], k.days );
        tale.show( Tale::SHIELD, player );
        return true;
    }
    void World::ended( const int player )
    {
        Kingdom & k = _kingdom[player];
        if ( !k.plays || townsOf( player ) )
            k.days = -1;
        else if ( k.days < 0 )
            k.days = DAYS_LEFT;
        else if ( k.days )
            --k.days;
    }

    World::Hiring World::mayHire( const int town ) const
    {
        const Town & t = _map->town[town];
        const int player = _townOwner[town];
        return _kingdom[player].funds[GOLD] < HERO_COSTS ? NO_GOLD : heroesOf( player ) >= OF_ONE ? TOO_MANY : heroAt( t.x, t.y ) >= 0 ? GATE_TAKEN : CAN_HIRE;
    }
    bool World::hireHero( const int town, const int i )
    {
        if ( _walking || mayHire( town ) != CAN_HIRE )
            return false;
        const Town & t = _map->town[town];
        const int player = _townOwner[town];
        const int before = _heroes;
        create( player, 0, t.x, t.y, _offer[player][i] );
        if ( _heroes == before )
            return false;
        _kingdom[player].funds[GOLD] -= HERO_COSTS;
        Hero & h = _hero[before];
        if ( !( _whole >> h.id & 1 ) )
            recruit( h, true );
        _whole &= ~( uint64_t( 1 ) << h.id );
        h.left = static_cast<int16_t>( mostOf( h ) );
        offerNew( player, i, ( offer( player, 1 - i ).side + 1 + static_cast<int>( _map->chance( 3 ) ) ) % ANY_SIDE );
        look( player, t.x, t.y, h.side == WARLOCK ? WARLOCK_SEES : HERO_SEES );
        teach( before, town );
        choose( before );
        return true;
    }
    World::Launching World::mayLaunch( const int town ) const
    {
        const Town & t = _map->town[town];
        const int32_t * const funds = _kingdom[_townOwner[town]].funds;
        if ( !_burg[town].has( DOCK ) || std::all_of( _ship, _ship + SHIPS, []( const Ship & s ) { return s.is; } ) || shipAt( t.x - 1, t.y + 1 ) >= 0 || heroAt( t.x - 1, t.y + 1 ) >= 0 )
            return NO_PLACE;
        return funds[GOLD] < SHIP_GOLD || funds[WOOD] < SHIP_WOOD ? NO_FUNDS : CAN_LAUNCH;
    }
    bool World::launch( const int town )
    {
        if ( mayLaunch( town ) != CAN_LAUNCH )
            return false;
        const Town & t = _map->town[town];
        const uint8_t player = static_cast<uint8_t>( _townOwner[town] );
        _kingdom[player].funds[GOLD] -= SHIP_GOLD;
        _kingdom[player].funds[WOOD] -= SHIP_WOOD;
        *std::find_if( _ship, _ship + SHIPS, []( const Ship & s ) { return !s.is; } ) = { static_cast<uint8_t>( t.x - 1 ), static_cast<uint8_t>( t.y + 1 ), 2, player, Hero::NOBODY, true, false };
        return true;
    }
    bool World::sellBook( const int hero )
    {
        Hero & h = _hero[hero];
        int32_t & gold = _kingdom[h.owner].funds[GOLD];
        if ( h.book || h.relics >= BAG || gold < BOOK_COSTS )
            return false;
        gold -= BOOK_COSTS;
        h.book = true;
        return true;
    }
    void World::teach( const int hero, const int town )
    {
        const Burg & b = _burg[town];
        for ( int i = 0; i < Burg::scrolls( b.floors ) && _hero[hero].book; ++i )
            _hero[hero].learn( b.scroll[i] );
    }

    /* ---- before the first day ---- */
    bool World::found()
    {
        static const uint8_t SKILLS[ANY_SIDE][4] = { { 1, 2, 1, 1 }, { 0, 0, 2, 3 }, { 2, 1, 1, 1 }, { 0, 0, 3, 2 } };
        _burg = static_cast<Burg *>( bigAlloc( TOWNS * sizeof( Burg ) ) );
        _free = static_cast<Hero *>( bigAlloc( HEROES * sizeof( Hero ) ) );
        if ( !_burg || !_free )
            return false;
        for ( int i = 0; i < HEROES; ++i ) {
            Hero & h = _free[i];
            h = {};
            h.id = static_cast<uint8_t>( i );
            h.side = static_cast<uint8_t>( std::find( FACES, FACES + ANY_SIDE, i / EACH ) - FACES );
            h.dir = 2;
            h.level = 1;
            h.experience = static_cast<int32_t>( 40 + _map->chance( 51 ) );
            memcpy( h.skill, SKILLS[h.side], sizeof h.skill );
            h.book = h.side == SORCERESS || h.side == WARLOCK;
            recruit( h, false );
        }
        memset( _offer, Hero::NOBODY, sizeof _offer );
        _whole = 0;

        for ( int i = 0; i < _map->towns; ++i ) {
            const Town & t = _map->town[i];
            Burg & b = _burg[i];
            b = {};
            b.guard.id = Hero::NOBODY;
            b.guard.side = t.side;
            const int owner = _townOwner[i];
            uint32_t size = 0;
            const uint8_t * const p = _map->at( t.x, t.y ).amount ? _map->note( _map->at( t.x, t.y ).amount, size ) : nullptr;
            if ( p && size == TOWN_RECORD && p[0] ) { /* as the author says */
                const uint32_t bits = le2( p + 2 );
                b.built = static_cast<uint16_t>( ( bits & 31 ) | ( bits >> 7 & 63 ) << DWELLING );
                b.floors = static_cast<uint8_t>( bits & 1 ? std::clamp( p[4] + 1, 1, FLOORS ) : 0 );
                for ( int k = 0; k < STACKS; ++k )
                    if ( const int many = static_cast<int16_t>( le2( p + 10 + k * 2 ) ); many > 0 )
                        b.guard.army[k] = { static_cast<uint8_t>( p[5 + k] % CREATURES ), static_cast<int16_t>( many ) };
            }
            else
                b.built = static_cast<uint16_t>( D0 | ( static_cast<int>( _map->chance( 100 ) ) < ( owner < 0 ? SECOND_HOUSE : SECOND_HOME ) ? D1 : 0 ) );
            if ( t.castle )
                b.built |= 1 << WALLS;
            for ( int k = 0; k < TIERS; ++k )
                if ( b.has( DWELLING + k ) )
                    b.many[k] = TRADE[breedOf( t.side, k )].growth;
            for ( int k = 0; k < STACKS - 1 && owner < 0; ++k )
                defend( b, t.side );

            /* the spells of all four floors, whether they are built or not: no one twice */
            uint32_t have = 0;
            for ( int k = 0; k < SCROLLS; ++k ) {
                const int level = k < 3 ? 1 : ( k - 3 ) / 2 + 2;
                int all = 0;
                for ( int s = 0; s < SPELLS; ++s )
                    all += SPELL[s].level == level && !( have >> s & 1 ) ? SPELL[s].weight : 0;
                int at = static_cast<int>( _map->chance( all ) ), s = 0;
                while ( SPELL[s].level != level || have >> s & 1 || ( at -= SPELL[s].weight ) >= 0 )
                    ++s;
                have |= 1u << s;
                b.scroll[k] = static_cast<uint8_t>( s );
            }
        }
        return true;
    }

    /* one more of those who hold a town that is nobody's */
    void World::defend( Burg & b, const int side )
    {
        static const uint8_t LEAST[4] = { 8, 5, 3, 1 }, MANY[4] = { 8, 3, 3, 3 };
        const int roll = static_cast<int>( _map->chance( 15 ) ), tier = roll < 5 ? 0 : roll < 10 ? 1 : roll < 13 ? 2 : 3;
        b.guard.joins( breedOf( side, tier ), LEAST[tier] + static_cast<int>( _map->chance( MANY[tier] ) ) );
    }

    /* ---- weeks ---- */
    int World::growthOf( const int town, const int tier ) const
    {
        return TRADE[breedOf( _map->town[town].side, tier )].growth + ( _burg[town].has( WELL ) ? THE_WELL : 0 );
    }
    void World::grow( const int town, const int more, const bool month )
    {
        Burg & b = _burg[town];
        const int side = _map->town[town].side;
        for ( int k = 0; k < TIERS; ++k ) {
            if ( !b.has( DWELLING + k ) )
                continue;
            const bool named = breedOf( side, k ) == more;
            static const uint8_t MORE[Setup::LEVELS] = { 100, 100, 100, 124, 136 }; /* percent, for the computer's levels */
            const int level = _townOwner[town] < 0 ? 0 : _kingdom[_townOwner[town]].level;
            int n = b.many[k] + ( growthOf( town, k ) + ( named && !month ? 5 : 0 ) ) * MORE[level % Setup::LEVELS] / 100;
            if ( month && named )
                n *= 2;
            if ( month && more == CREATURES ) /* the plague */
                n = b.many[k] / 2;
            b.many[k] = static_cast<int16_t>( std::min( n, FULL ) );
        }
        if ( _townOwner[town] < 0 )
            defend( b, side );
    }
    bool World::endDay()
    {
        if ( _walking )
            return false;
        const bool newWeek = day++ % 7 == 0;
        for ( Kingdom & k : _kingdom )
            k.sees = false;
        if ( newWeek ) {
            week();
            static const char * const WEEKS[15] = { "Squirrel", "Rabbit", "Gopher", "Badger", "Rat", "Eagle", "Weasel", "Raven", "Mongoose", "Dog", "Aardvark", "Lizard", "Tortoise", "Hedgehog", "Condor" };
            static const char * const MONTHS[10] = { "Grasshopper", "Ant", "Dragonfly", "Spider", "Butterfly", "Bumblebee", "Locust", "Earthworm", "Hornet", "Beetle" };
            static const uint8_t DOUBLED[12] = { 0, 6, 13, 14, 9, 15, 7, 8, 18, 19, 16, 20 };
            const bool month = day % 28 == 1;
            const int roll = static_cast<int>( _map->chance( month ? 300 : 480 ) );
            const int more = month ? ( roll < 150 ? -1 : roll < 270 ? DOUBLED[( roll - 150 ) / 10] : CREATURES ) : roll < 360 ? -1 : ( roll - 360 ) / 5;
            for ( int i = 0; i < _map->towns; ++i )
                grow( i, more, month );
            if ( month && more >= 0 && more < CREATURES ) /* they come to live on the map too */
                for ( int c = 0; c < SIZE * SIZE; ++c )
                    if ( !_map->chance( 128 ) && heroAt( c / SIZE, c % SIZE ) < 0 && _map->settles( c / SIZE, c % SIZE, more ) )
                        touchCell( c / SIZE, c % SIZE, 1 );
            const char * const cycle = month ? "month" : "week", * const all = "All dwellings increase population.";
            if ( more < 0 )
                tale.say( false, "Astrologers proclaim %s of the %s.\n\n%s", cycle, month ? MONTHS[roll / 15] : WEEKS[roll / 24], all );
            else if ( more == CREATURES )
                tale.say( false, "Astrologers proclaim month of the PLAGUE!\n\nAll populations are halved." );
            else {
                char name[20];
                snprintf( name, sizeof name, "%s", BREED[more].name );
                name[0] = static_cast<char>( name[0] - 'a' + 'A' );
                tale.say( false, "Astrologers proclaim %s of the %s.\n\n%s %s\n\n%s", cycle, BREED[more].name, name, month ? "population doubles!" : "growth +5.", all );
            }
            /* other heroes in all taverns, one side after another */
            memset( _offer, Hero::NOBODY, sizeof _offer );
            _whole = 0;
            for ( int i = 0, side = KNIGHT; i < PLAYERS * 2; ++i )
                offerNew( i / 2, i % 2, side = ( side + 1 + static_cast<int>( _map->chance( 3 ) ) ) % ANY_SIDE );
        }
        for ( int i = 0; i < _map->towns; ++i )
            _burg[i].busy = false;
        for ( int p = 0; p < PLAYERS; ++p ) {
            int32_t gain[STUFFS];
            incomeOf( p, gain );
            for ( int i = 0; i < STUFFS && _kingdom[p].plays; ++i )
                _kingdom[p].funds[i] += gain[i];
        }
        for ( int i = 0; i < _heroes; ++i )
            _hero[i].left = static_cast<int16_t>( mostOf( _hero[i] ) );
        if ( const Mission & g = missionOf( setup.mission ); setup.mission && g.x >= 0 ) /* who begins the day in the town all is about stays there */
            if ( const int at = heroAt( g.x, g.y ); at >= 0 )
                _hero[at].left = 0;
        if ( _steps ) /* the same goal, from the new day on */
            plan( _route[_steps - 1] / SIZE, _route[_steps - 1] % SIZE );
        return newWeek;
    }

    /* ---- what is built ---- */
    void World::costOf( const int town, const int building, int32_t to[STUFFS] ) const
    {
        const Burg & b = _burg[town];
        const int16_t * const cost = building != GUILD ? planOf( _map->town[town].side, building ).cost : FLOOR[std::min<int>( b.floors, FLOORS - 1 )];
        std::copy( cost, cost + STUFFS, to );
        if ( building == GUILD && b.floors >= FLOORS )
            std::fill( to, to + STUFFS, 0 );
    }
    World::May World::mayBuild( const int town, const int building ) const
    {
        const Burg & b = _burg[town];
        const Town & t = _map->town[town];
        if ( building == GUILD ? b.floors >= FLOORS : b.has( building ) )
            return IS_BUILT;
        if ( building != WALLS && !b.has( WALLS ) )
            return NO_WALLS;
        if ( b.busy )
            return NOT_TODAY;
        if ( const int needs = planOf( t.side, building ).needs; ( b.built & needs ) != needs )
            return NEEDS_MORE;
        if ( building == DOCK && !( Map::in( t.x - 1, t.y + 1 ) && _map->ground( t.x - 1, t.y + 1 ) == WATERY ) )
            return NO_SEA;
        int32_t cost[STUFFS];
        costOf( town, building, cost );
        for ( int i = 0; i < STUFFS; ++i )
            if ( _kingdom[_townOwner[town]].funds[i] < cost[i] )
                return POOR;
        return MAY;
    }
    bool World::build( const int town, const int building )
    {
        if ( mayBuild( town, building ) != MAY )
            return false;
        Burg & b = _burg[town];
        Town & t = _map->town[town];
        int32_t cost[STUFFS];
        costOf( town, building, cost );
        for ( int i = 0; i < STUFFS; ++i )
            _kingdom[_townOwner[town]].funds[i] -= cost[i];
        b.built = static_cast<uint16_t>( b.built | 1 << building );
        b.busy = true;
        if ( building == GUILD )
            ++b.floors;
        else if ( building == WALLS ) {
            t.castle = true;
            _map->paint( t );
            touchCell( t.x, t.y, 3 );
        }
        else if ( building >= DWELLING ) /* the first week's are there at once */
            b.many[building - DWELLING] = static_cast<int16_t>( b.many[building - DWELLING] + TRADE[breedOf( t.side, building - DWELLING )].growth );
        return true;
    }

    /* ---- creatures ---- */
    int World::mostToHire( const int town, const int tier ) const
    {
        const Burg & b = _burg[town];
        const int kind = breedOf( _map->town[town].side, tier );
        const Trade & t = TRADE[kind];
        const int32_t * const funds = _kingdom[_townOwner[town]].funds;
        if ( !b.guard.room( kind ) )
            return 0;
        int most = std::min<int>( b.many[tier], funds[GOLD] / t.gold );
        for ( const Stack & s : b.guard.army )
            if ( s.many > 0 && s.kind == kind )
                most = std::min( most, FULL - s.many );
        return std::max( t.rare ? std::min<int>( most, funds[t.rare - 1] ) : most, 0 );
    }
    bool World::hire( const int town, const int tier, const int many )
    {
        if ( many <= 0 || many > mostToHire( town, tier ) )
            return false;
        Burg & b = _burg[town];
        const int kind = breedOf( _map->town[town].side, tier );
        const Trade & t = TRADE[kind];
        int32_t * const funds = _kingdom[_townOwner[town]].funds;
        funds[GOLD] -= many * t.gold;
        if ( t.rare )
            funds[t.rare - 1] -= many;
        b.many[tier] = static_cast<int16_t>( b.many[tier] - many );
        b.guard.joins( kind, many );
        return true;
    }

    Keep World::keep( const int town ) const
    {
        const Burg & b = _burg[town];
        Keep k;
        k.town = true;
        k.walls = b.has( WALLS );
        k.tavern = k.walls && b.has( TAVERN );
        k.side = _map->town[town].side;
        k.floors = b.floors;
        for ( int i = 0; i < WALLS; ++i )
            k.power = static_cast<uint8_t>( k.power + ( !b.has( i ) ? 0 : i < DWELLING ? 1 : 4 ) );
        return k;
    }

    /* it is somebody else's from now on, and empty */
    void World::capture( const int town, const int player )
    {
        const Town & t = _map->town[town];
        const int was = _townOwner[town];
        _townOwner[town] = static_cast<int8_t>( player );
        std::fill( _burg[town].guard.army, _burg[town].guard.army + STACKS, Stack{} );
        const auto homeOf = [this]( const int p ) {
            const auto * const k = std::find( _townOwner, _townOwner + _map->towns, static_cast<int8_t>( p ) );
            return static_cast<int16_t>( k < _townOwner + _map->towns ? k - _townOwner : -1 );
        };
        if ( was >= 0 && _kingdom[was].home == town )
            _kingdom[was].home = homeOf( was );
        if ( _kingdom[player].home < 0 )
            _kingdom[player].home = static_cast<int16_t>( town );
        look( player, t.x, t.y, TOWN_SEES );
        flags();
        touchCell( t.x, t.y, 3 );
    }

    /* ---- the thieves' guild: how the kingdoms stand ---- */
    int64_t World::standing( const int player, const int row ) const
    {
        const int32_t * const f = _kingdom[player].funds;
        const auto towns = [&]( const bool castles ) {
            int n = 0;
            for ( int i = 0; i < _map->towns; ++i )
                n += _townOwner[i] == player && _map->town[i].castle == castles;
            return n;
        };
        switch ( row ) {
        case 0:
        case 1:
            return towns( row );
        case 2:
            return heroesOf( player );
        case 3:
            return f[GOLD];
        case 4:
            return f[WOOD] + f[CRYSTAL] + f[ORE];
        case 5:
            return f[GEMS] + f[SULFUR] + f[MERCURY];
        case 6: {
            int n = 0;
            for ( int i = 0; i < _sites; ++i )
                n += _site[i].kind == AN_OBELISK && _site[i].eyes >> player & 1;
            return n;
        }
        default: {
            int64_t sum = 0;
            const auto add = [&sum]( const Hero & h ) {
                int64_t army = 0;
                for ( const Stack & s : h.army )
                    army += s.many > 0 ? static_cast<int64_t>( s.many ) * worthOf( s.kind ) : 0;
                sum += army * ( 20 + ( h.id == Hero::NOBODY ? 0 : h.skillOf( 0 ) + h.skillOf( 1 ) ) ) / 20;
            };
            for ( int i = 0; i < _heroes; ++i )
                if ( _hero[i].owner == player )
                    add( _hero[i] );
            for ( int i = 0; i < _map->towns; ++i )
                if ( _townOwner[i] == player )
                    add( _burg[i].guard );
            return sum;
        }
        }
    }
}
