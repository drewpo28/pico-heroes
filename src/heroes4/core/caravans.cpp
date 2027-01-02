/*
 * pico-heroes - see h4.h: the caravans, which bring creatures and heroes from town to town, or from a dwelling, and who governs a town.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr int A_DAY = 3000; /* movement */
        void none( Stack ( &s )[STACKS] )
        {
            for ( Stack & k : s )
                k = { NONE, 0 };
        }
        bool nobody( const Stack ( &s )[STACKS] )
        {
            return std::all_of( s, s + STACKS, []( const Stack & k ) { return k.what == NONE; } );
        }
        /* the names of some towns: "one, two and three" */
        struct Names
        {
            char list[160] = "";
            int many = 0, last = -1;
            void add( const char * const name, const int town )
            {
                if ( town == last )
                    return;
                last = town;
                const size_t n = strlen( list );
                snprintf( list + n, sizeof list - n, "%s%s", many ? ", " : "", name );
                ++many;
            }
        };
    }

    bool World::yard()
    {
        if ( _convoys )
            return true;
        _convoys = static_cast<Convoys *>( bigAlloc( sizeof( Convoys ) ) );
        if ( !_convoys )
            return false;
        memset( static_cast<void *>( _convoys ), 0, sizeof *_convoys );
        none( _convoys->load );
        _convoys->town = -1;
        return true;
    }
    void World::unyard()
    {
        if ( _convoys ) {
            bigFree( _convoys->list );
            bigFree( _convoys->cell );
        }
        bigFree( _convoys );
        _convoys = nullptr;
    }

    /* ---- where they go ---- */
    /* the places at the other end for that town, one after another: dwellings only send */
    int World::stations( const int town, const bool from, uint32_t * const to, const int most ) const
    {
        const bool guest = guests( town ); /* they only send, to a town of their own */
        const int owner = guest ? me : where( _town[town] ).owner;
        if ( guest && from )
            return 0;
        int n = 0;
        const auto put = [&]( const uint32_t thing ) {
            if ( n < most )
                to[n++] = thing;
        };
        for ( int kind = 0; kind < TOWNS; ++kind )
            for ( int i = 0; i < _towns; ++i )
                if ( i != town && _town[i].type == kind && _town[i].built >> CARAVAN & 1 && where( _town[i] ).owner == owner )
                    put( _town[i].thing );
        const int towns = n;
        for ( uint32_t i = 0; i < _map->places && from; ++i )
            if ( const Place & p = _map->place[i]; KIND[p.kind].is == IS_DWELLING && _map->thing[p.thing].owner == owner && _state[i].what[0] != NONE )
                put( p.thing );
        std::sort( to + towns, to + n, [this]( const uint32_t a, const uint32_t b ) {
            const auto key = [this]( const uint32_t thing ) {
                const int c = _state[_map->placeOf( _map->thing[thing] ) - _map->place].what[0];
                return ( static_cast<uint32_t>( _creature[c].alignment ) << 28 ) + ( static_cast<uint32_t>( _creature[c].level ) << 24 ) + _creature[c].experience;
            };
            const uint32_t x = key( a ), y = key( b );
            return x != y ? x < y : a < b;
        } );
        return n;
    }
    /* on land, through what is known; no army is in its way, but it does not pass before an enemy */
    World::Road World::road( const uint32_t from, const int town, int & days )
    {
        const Thing &a = _map->thing[from], &b = where( _town[town] );
        const Head * const h = _view->headOf( b );
        days = 0;
        Spot start{};
        if ( !h || a.level != b.level || !exitOf( a, false, start, true ) )
            return NO_ROAD;
        static constexpr int LEFT[2] = { A_DAY, A_DAY };
        Road is = NO_ROAD;
        const bool calls = _ways.calls;
        _ways.calls = false;
        for ( const Ways::Ghost as : { Ways::PASSES, Ways::GOES_THROUGH } ) {
            _ways.ghost = as;
            uint32_t best = Ways::NEVER;
            if ( _ways.search( start, false, LEFT, LEFT, nullptr ) )
                for ( int i = 0; i < h->rows; ++i )
                    for ( int k = 0; k < h->columns; ++k )
                        if ( const Spot s{ static_cast<int16_t>( b.row + i ), static_cast<int16_t>( b.column + k ), b.level, false }; Ways::enters( b, *h, s ) )
                            best = std::min( best, _ways.costTo( s ) );
            if ( best == Ways::NEVER )
                continue;
            is = as == Ways::PASSES ? OPEN : HELD_UP;
            days = std::max( 1, static_cast<int>( ( best + A_DAY - 1 ) / A_DAY ) );
            break;
        }
        _ways.ghost = Ways::STANDS_THERE;
        _ways.calls = calls;
        return is;
    }

    /* ---- who goes ---- */
    bool World::gated( const int town ) const
    {
        if ( guests( town ) )
            return false;
        if ( gateOf( town ) >= 0 )
            return true;
        int mine = 0;
        for ( int i = 0; i < _armies; ++i )
            mine += _army[i].there && _army[i].owner == me && !_army[i].empty();
        Spot to{};
        return mine < 8 && exitOf( where( _town[town] ), false, to );
    }
    bool World::loaded() const
    {
        return _convoys && !nobody( _convoys->load );
    }
    void World::hires( const int town )
    {
        if ( yard() )
            _convoys->town = town;
    }
    bool World::moveRow( const int town, const int from, const int to )
    {
        bool some = false;
        for ( int turn = 0; turn < 2; ++turn ) /* first to their like, then to the free places */
            for ( int i = 0; i < STACKS; ++i ) {
                const Stack s = stackOf( town, from, i );
                int place = -1;
                for ( int k = STACKS; k-- && s.what != NONE; )
                    if ( const Stack is = stackOf( town, to, k ); turn ? is.what == NONE : is.what == s.what && !( s.what & HERO ) )
                        place = k;
                some = ( place >= 0 && move( town, from, i, to, place ) ) || some;
            }
        return some;
    }
    bool World::unload( const int town )
    {
        for ( const int row : { 0, 1 } )
            if ( loaded() )
                moveRow( town, 2, row );
        if ( loaded() ) { /* those of a kind come together, then there is room */
            Stack( &s )[STACKS] = _town[town].stack;
            for ( int i = 0; i < STACKS; ++i )
                for ( int k = i + 1; k < STACKS; ++k )
                    if ( s[k].what != NONE && s[k].what == s[i].what && !( s[k].what & HERO ) )
                        move( town, 0, k, 0, i );
            moveRow( town, 2, 0 );
        }
        return !loaded();
    }
    bool World::send( const uint32_t from, const int town, const int days )
    {
        if ( !loaded() )
            return false;
        Caravan c = {};
        memcpy( c.stack, _convoys->load, sizeof c.stack );
        c.day = day + days;
        c.from = from;
        c.town = static_cast<uint8_t>( town );
        c.owner = static_cast<uint8_t>( me );
        if ( !more( _convoys->list, _convoys->many, c ) )
            return false;
        none( _convoys->load );
        ++changes;
        ++owns;
        return true;
    }
    int World::caravans() const
    {
        return _convoys ? static_cast<int>( _convoys->many ) : 0;
    }
    const Caravan & World::caravan( const int i ) const
    {
        return _convoys->list[i];
    }
    bool World::arrived( const Caravan & c ) const
    {
        return c.day < day || ( c.day == day && c.owner <= me );
    }
    void World::unlist( const int i )
    {
        Convoys & v = *_convoys;
        std::copy( v.list + i + 1, v.list + v.many, v.list + i );
        --v.many;
    }

    /* ---- they come ---- */
    /* into the others, as far as there is room; true: all of them */
    bool World::joins( Stack ( &from )[STACKS], Stack ( &to )[STACKS] ) const
    {
        for ( int turn = 0; turn < 2 && !nobody( from ); ++turn ) {
            for ( Stack & s : from )
                if ( s.what != NONE && into( to, s.what, s.many ) )
                    s = { NONE, 0 };
            for ( int i = 0; i < STACKS && !turn; ++i )
                for ( int k = i + 1; k < STACKS; ++k )
                    if ( to[k].what != NONE && to[k].what == to[i].what && !( to[k].what & HERO ) && to[i].many + to[k].many <= 65535 ) {
                        to[i].many = static_cast<uint16_t>( to[i].many + to[k].many );
                        to[k] = { NONE, 0 };
                    }
        }
        return nobody( from );
    }
    /* they camp beside the town, as an army */
    int World::camps( Stack ( &s )[STACKS], const int town, const int player )
    {
        const Thing & t = where( _town[town] );
        int mine = 0;
        for ( int i = 0; i < _armies; ++i )
            mine += _army[i].there && _army[i].owner == player && !_army[i].empty();
        Spot to{};
        if ( ( t.owner == player && mine >= 8 ) || !exitOf( t, false, to ) )
            return -1;
        const int i = newArmy();
        if ( i < 0 )
            return -1;
        Army & a = _army[i];
        memcpy( a.stack, s, sizeof a.stack );
        none( s );
        a.at = to;
        a.owner = static_cast<uint8_t>( player );
        a.there = true;
        a.facing = 3;
        a.left = mostOf( a, false );
        a.figure = static_cast<int16_t>( figure( a ) );
        _ways.hold( to, heldBy( a ) );
        _ways.guard( to.level );
        stand( i );
        return i;
    }
    void World::arrives( const int player )
    {
        if ( !_convoys || !_convoys->many )
            return;
        Convoys & v = *_convoys;
        const auto here = [&]( const Caravan & c ) { return c.owner == player && arrived( c ); };
        bool some = false;
        for ( uint32_t i = 0; i < v.many; ) {
            Caravan & c = v.list[i];
            const int town = c.town;
            if ( here( c ) && where( _town[town] ).owner == player && joins( c.stack, _town[town].stack ) ) {
                unlist( static_cast<int>( i ) );
                arrive( town );
                some = true;
            }
            else
                ++i;
        }
        /* outside: 0 before a town that is not theirs any more, 1 before a full one; 2, 3 those who found no place there either */
        Names names[4];
        int many[4] = {};
        for ( int town = 0; town < _towns; ++town ) {
            int army = -1;
            for ( uint32_t i = 0; v.many && i < v.many; ) {
                Caravan & c = v.list[i];
                if ( !here( c ) || c.town != town ) {
                    ++i;
                    continue;
                }
                const int own = where( _town[town] ).owner == player;
                bool out = false;
                if ( army < 0 )
                    out = ( army = camps( c.stack, town, player ) ) >= 0;
                else {
                    out = joins( c.stack, _army[army].stack );
                    _army[army].left = mostOf( _army[army], false );
                    reshape( army );
                    stand( army );
                }
                names[out ? own : 2 + own].add( _town[town].name, town );
                ++many[out ? own : 2 + own];
                some = some || out;
                if ( out )
                    unlist( static_cast<int>( i ) );
                else
                    ++i;
            }
        }
        if ( some ) {
            _fog.begin();
            watch();
            ++changes;
            ++owns;
        }
        if ( !human( player ) )
            return;
        const Aloud aloud( _mute );
        static const char * const KEY[4] = { "caravan.arrived_occupied", "caravan.arrived_full_dropped", "caravan.failed_occupied", "caravan.arrived_full" };
        for ( const int k : { 0, 2, 1, 3 } ) {
            if ( !many[k] )
                continue;
            char key[56], text[400], n[8];
            snprintf( key, sizeof key, "%s_%s", KEY[k], many[k] == 1 ? "singular" : names[k].many == 1 ? "plural_1_town" : "plural_multiple_towns" );
            phrase( key, text, sizeof text );
            replaced( text, sizeof text, "%town_list", names[k].list );
            snprintf( n, sizeof n, "%d", many[k] );
            for ( const char * const word : { "%Count", "%count" } )
                replaced( text, sizeof text, word, n );
            hears( text, player );
        }
    }
    /* who takes the town finds those who camp outside; those on the way are announced */
    void World::raids( const int town, const int player )
    {
        if ( !_convoys )
            return;
        Convoys & v = *_convoys;
        bool heroes = false, others = false;
        int loser = NOBODY, coming = 0, soon = 0;
        char list[120] = "";
        for ( uint32_t i = 0; i < v.many; ) {
            const Caravan & c = v.list[i];
            if ( c.town != town || c.owner == player ) {
                ++i;
                continue;
            }
            if ( !arrived( c ) ) {
                soon = coming++ ? std::min<int32_t>( soon, c.day - day ) : c.day - day;
                ++i;
                continue;
            }
            loser = c.owner;
            for ( const Stack & s : c.stack ) {
                if ( s.what == NONE )
                    continue;
                if ( !( s.what & HERO ) ) {
                    others = true;
                    continue;
                }
                const int hero = s.what & ~HERO;
                _deeds[hero].dead = true;
                const size_t n = strlen( list );
                snprintf( list + n, sizeof list - n, "%s%s", heroes ? ", " : "", _map->hero[hero].name[0] ? _map->hero[hero].name : "a hero" );
                heroes = true;
            }
            unlist( static_cast<int>( i ) );
        }
        char key[64], text[400], n[12];
        const bool mute = _mute;
        _mute = mute && !human( loser ) && !human( player ); /* a person is told, though it is another one's turn */
        for ( const int p : { player, loser } ) {
            if ( loser == NOBODY || !human( p ) )
                continue;
            snprintf( key, sizeof key, "caravan_arrived.killed_%s_%s", heroes && others ? "both" : heroes ? "heroes" : "creatures", p == player ? "victor" : "loser" );
            phrase( key, text, sizeof text );
            replaced( text, sizeof text, "%town", _town[town].name );
            replaced( text, sizeof text, "%hero_names", list );
            hears( text, p );
        }
        if ( coming && human( player ) ) {
            snprintf( key, sizeof key, "caravan.incoming_warning_%s_%s", coming == 1 ? "singular" : "plural", !soon ? "today" : soon == 1 ? "tomorrow" : "future" );
            phrase( key, text, sizeof text );
            replaced( text, sizeof text, "%town", _town[town].name );
            snprintf( n, sizeof n, "%d", soon );
            replaced( text, sizeof text, "%days", n );
            snprintf( n, sizeof n, "%d", coming );
            replaced( text, sizeof text, "%count", n );
            hears( text, player );
        }
        _mute = mute;
    }
    void World::hears( const char * const text, const int player )
    {
        if ( !human( player ) || !yard() )
            return;
        char * const to = _convoys->news[player];
        const size_t n = strlen( to );
        snprintf( to + n, sizeof *_convoys->news - n, "%s%s", n ? "\n\n" : "", text );
    }
    bool World::unheard( Say & s )
    {
        if ( !_convoys || eye >= PLAYERS || !_convoys->news[eye][0] )
            return false;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        snprintf( s.text, sizeof s.text, "%s", _convoys->news[eye] );
        _convoys->news[eye][0] = 0;
        return true;
    }
    /* one that waits before the town: into the garrison, or to the army at the gate */
    bool World::admits( const int i, const int row )
    {
        Caravan & c = _convoys->list[i];
        const int town = c.town, gate = gateOf( town );
        if ( !arrived( c ) || c.owner != me || where( _town[town] ).owner != me || ( row && gate < 0 ) )
            return false;
        const bool all = joins( c.stack, row ? _army[gate].stack : _town[town].stack );
        if ( all )
            unlist( i );
        if ( row )
            settled( town );
        arrive( town );
        ++changes;
        ++owns;
        return all;
    }

    /* ---- who governs ---- */
    /* heroes who are there and know something of it: the best first, then who does it already */
    int World::nobles( const int town, uint16_t ( &to )[2 * STACKS] ) const
    {
        int n = 0;
        for ( int i = 0; i < 2 * STACKS; ++i )
            if ( const Stack s = stackOf( town, i / STACKS, i % STACKS ); s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead && _map->hero[s.what & ~HERO].skill[skill::NOBILITY] )
                to[n++] = static_cast<uint16_t>( s.what & ~HERO );
        const int now = governor( town );
        std::stable_sort( to, to + n, [&]( const int a, const int b ) {
            const int x = _map->hero[a].skill[skill::NOBILITY], y = _map->hero[b].skill[skill::NOBILITY];
            return x != y ? x > y : a == now && b != now;
        } );
        return n;
    }
    /* true: it does now. Who is refused stays where it was */
    bool World::appoints( const int town, const int hero )
    {
        const int now = governor( town );
        const uint8_t was = _map->hero[hero].town;
        const int well = _map->hero[hero].skill[skill::NOBILITY];
        if ( now >= 0 && now != hero && _map->hero[now].skill[skill::NOBILITY] > well )
            return false;
        _map->hero[hero].town = static_cast<uint8_t>( town + 1 );
        uint8_t lead = 0;
        for ( uint32_t i = 0; i < _map->heroes; ++i )
            if ( _map->hero[i].town == town + 1 && static_cast<int>( i ) != hero )
                lead = std::max( lead, _deeds[i].leads );
        if ( lead == 255 ) { /* they are all as they were, but behind */
            for ( uint32_t i = 0; i < _map->heroes; ++i )
                _deeds[i].leads = static_cast<uint8_t>( _deeds[i].leads / 2 );
            lead = 127;
        }
        _deeds[hero].leads = static_cast<uint8_t>( lead + 1 );
        changes += was != town + 1;
        return true;
    }
}
