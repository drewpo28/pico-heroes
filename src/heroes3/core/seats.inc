/*
 * pico-heroes3 - who plays whom: what is chosen before a game, and several persons who play by turns at one board: a part
 * of world.cpp. The one at the board is `person`; the others of them wait as the computer players do, in kept[] and seat[].
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    void worldSetup( const Setup * const s, const int first )
    {
        setup = s ? *s : Setup{};
        starts = static_cast<uint8_t>( s ? first : NO_PLAYER );
        planned = s != nullptr;
    }
    const Setup & worldSetup()
    {
        return setup;
    }
    Setup worldCame()
    {
        Setup to = setup;
        for ( int p = 0; p < 8 && planned; ++p ) {
            if ( to.town[p] >= TOWN_TYPES )
                to.town[p] = came.town[p];
            if ( to.hero[p] >= 156 && came.hero[p] < 156 )
                to.hero[p] = came.hero[p];
            if ( came.bonus[p] != BONUS_ANY )
                to.bonus[p] = came.bonus[p];
        }
        return to;
    }
    bool worldSeveral()
    {
        return several();
    }
    const char * worldPersonName( const int p )
    {
        return p >= 0 && p < 8 && setup.who[p] ? setup.name[( setup.who[p] - 1 ) & 7] : "";
    }
    bool worldHanded()
    {
        const bool was = handed;
        handed = false;
        return was;
    }
    bool worldMorning()
    {
        if ( !plays || turning || !( unheard >> person.player & 1 ) )
            return false;
        unheard &= static_cast<uint8_t>( ~( 1 << person.player ) );
        morning();
        return true;
    }
    bool worldLeaves()
    {
        return leaves && !queued && !place.tells && !place.kind;
    }

    Setup setupUsual( const Seats & s, const uint8_t persons, const Setup * const names )
    {
        Setup to = {};
        if ( names )
            memcpy( to.name, names->name, sizeof to.name );
        int n = 0;
        for ( int p = 0; p < 8; ++p ) {
            const Seat & a = s.of[p];
            to.town[p] = a.anyTown || !a.towns ? ANYONE : static_cast<uint8_t>( __builtin_ctz( a.towns ) );
            to.hero[p] = a.hero < 156 ? a.hero : ( a.newHero && a.mainTown ) || a.anyHero ? ANYONE : NO_ONE;
            to.bonus[p] = BONUS_ANY;
            if ( a.human && n < persons )
                to.who[p] = static_cast<uint8_t>( ++n );
        }
        return to;
    }
    void setupTake( Setup & to, const Seats & s, const int p )
    {
        int many = 0, from = -1;
        for ( int i = 0; i < 8; ++i )
            many = std::max<int>( many, to.who[i] );
        if ( !s.of[p].human || !many )
            return;
        const uint8_t next = static_cast<uint8_t>( to.who[p] % many + 1 );
        for ( int i = 0; i < 8; ++i )
            if ( to.who[i] == next )
                from = i;
        if ( from >= 0 && ( s.of[from].computer || to.who[p] ) )
            std::swap( to.who[p], to.who[from] );
    }
    static bool may( const Setup & now, const Seats & s, const int p, const int id )
    {
        if ( id / 16 != now.town[p] || !( s.heroes[id / 8] >> id % 8 & 1 ) || s.closed[id] >> p & 1 )
            return false;
        for ( int i = 0; i < 8; ++i )
            if ( i != p && now.hero[i] == id )
                return false;
        return true;
    }
    bool setupMay( const Setup & now, const Seats & s, const int p, const SetupPart part )
    {
        const Seat & a = s.of[p];
        return part == SETUP_BONUS || ( part == SETUP_TOWN ? a.anyTown && a.towns : a.hero > 155 && now.hero[p] != NO_ONE && now.town[p] != ANYONE );
    }
    void setupNext( Setup & to, const Seats & s, const int p, const SetupPart part, const int by )
    {
        if ( !setupMay( to, s, p, part ) )
            return;
        const auto turn = [by]( const int at, const int n ) { return ( at + by + n ) % n; };
        if ( part == SETUP_TOWN ) {
            int at = to.town[p] == ANYONE ? TOWN_TYPES : to.town[p];
            do
                at = turn( at, TOWN_TYPES + 1 );
            while ( at < TOWN_TYPES && !( s.of[p].towns >> at & 1 ) );
            to.town[p] = at == TOWN_TYPES ? ANYONE : static_cast<uint8_t>( at );
            if ( s.of[p].hero > 155 && to.hero[p] != NO_ONE )
                to.hero[p] = ANYONE;
        }
        else if ( part == SETUP_HERO ) {
            constexpr int ALL = 144;
            int at = to.hero[p] == ANYONE ? ALL : to.hero[p];
            do
                at = turn( at, ALL + 1 );
            while ( at < ALL && !may( to, s, p, at ) );
            to.hero[p] = at == ALL ? ANYONE : static_cast<uint8_t>( at );
        }
        const auto good = [&] { return !( to.bonus[p] == BONUS_ART && to.hero[p] == NO_ONE ) && !( to.bonus[p] == BONUS_GOODS && to.town[p] == ANYONE ); };
        if ( part == SETUP_BONUS )
            do
                to.bonus[p] = static_cast<uint8_t>( turn( to.bonus[p], BONUSES ) );
            while ( !good() );
        else if ( !good() )
            to.bonus[p] = BONUS_ANY;
    }
    int setupPersons( const Setup & s )
    {
        int n = 0;
        for ( const uint8_t w : s.who )
            n += w != 0;
        return n;
    }

    bool saveSetup( const uint8_t * const p, const uint32_t n, Setup & to, int & player )
    {
        Chunk c;
        State s = {};
        const uint8_t * const from = pieceOf( p, n, tag( "STAT" ), c );
        if ( !from || c.each > sizeof s )
            return false;
        memcpy( &s, from, c.each );
        to = s.setup;
        player = s.player;
        return setupPersons( to ) > 0 && player < 8;
    }
}
