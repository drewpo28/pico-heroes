/*
 * pico-heroes - see h4.h: the spells that are cast on the map, and what is drunk there.
 *
 * The rules were learned from the reconstructed source of homm4-decomp and the game's own texts; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"
#include "magic.h"
#include "skills.h"
#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        enum On : uint8_t { NOTHING_, CURES, CURES_ALL, SHIP_COMES, HOME, MUD, PATHS, EYES, DRUNK, MANA_, TREADS };
        constexpr struct
        {
            const char * word;
            On on;
        } SPELLS_[] = { { "bind wound", CURES }, { "heal", CURES }, { "regeneration", CURES }, { "mass healing", CURES_ALL }, { "divine intervention", CURES_ALL }, { "summon boat", SHIP_COMES },
                        { "town gate", HOME },   { "mire", MUD },   { "pathfinding", PATHS }, { "visions", EYES }, { "simple healing", CURES },
                        { "mana", MANA_ }, { "endurance", TREADS }, { "strength", DRUNK }, { "speed", DRUNK }, { "health boost", DRUNK }, { "fortune", DRUNK }, { "spiritual fervor", DRUNK }, { "freeze", DRUNK }, { "immortality", DRUNK } };
        /* the bits of Deeds::spells for those that work in the next battle */
        uint8_t bitOf( const char * const word )
        {
            constexpr struct
            {
                const char * word;
                uint8_t bit;
            } BITS[] = { { "strength", 1 }, { "speed", 2 }, { "health boost", 4 }, { "fortune", LUCKY_ }, { "spiritual fervor", MERRY_ }, { "freeze", ICY_ }, { "immortality", ANGEL_ } };
            for ( const auto & b : BITS )
                if ( !strcmp( b.word, word ) )
                    return b.bit;
            return 0;
        }
        On onMap( const Spell & s )
        {
            for ( const auto & a : SPELLS_ )
                if ( !strcmp( a.word, s.word ) )
                    return a.on;
            return NOTHING_;
        }
        constexpr int MIRE_FAR = 15;                    /* cells */
        constexpr int32_t OTHER_LEVEL = 1 << 16;        /* what is above or below is farther than all that is here */
        int32_t square( const int a )
        {
            return a * a;
        }
        /* by 100, how much of a spell gets through to a stack that stands on the map */
        int through( const World & w, const Stack & s, const Spell & spell )
        {
            static const uint8_t WARDS[] = { 0, 30, 50, 70, 80, 100 };
            if ( s.what & HERO )
                return 100 - WARDS[w.hero( s.what & ~HERO ).skill[skill::RESISTANCE]];
            static const Can OF[5] = { LIFE_WARD, ORDER_WARD, DEATH_WARD, CHAOS_WARD, NATURE_WARD };
            const uint64_t can = abilities( w.creature( s.what ).word );
            const int is = can >> NO_MAGIC & 1 ? 0 : can >> MOST_MAGIC & 1 ? 25 : can >> HALF_MAGIC & 1 ? 50 : 100;
            return spell.school < 5 && can >> OF[spell.school] & 1 ? ( is + 1 ) / 2 : is;
        }
    }

    /* ---- what there is to know ---- */
    int World::healthOf( const int hero ) const
    {
        const Deeds & d = _deeds[hero];
        int is = std::max( 10, 100 + 10 * ( std::max<int>( d.level, 1 ) - 1 ) + d.body );
        is += is * boon( hero, B_HEALTH ) / 100;
        return d.spells & 4 ? is + ( is + 2 ) / 4 : is; /* VIGOR */
    }
    uint16_t World::barsOf( const int hero ) const
    {
        const Deeds & d = _deeds[hero];
        const auto part = []( const int is, const int all ) { return all > 0 ? std::clamp( ( is * HERO_BAR + all - 1 ) / all, 0, HERO_BAR ) : 0; };
        const int most = healthOf( hero );
        return static_cast<uint16_t>( part( d.dead ? 0 : most - d.hurt, most ) | part( d.points, mostPoints( hero ) ) << 8 );
    }
    bool World::castable( const int hero, const int spell, const int how ) const
    {
        if ( chosen < 0 || _walks || std::none_of( _army[chosen].stack, _army[chosen].stack + STACKS, [hero]( const Stack & s ) { return s.what == ( HERO | hero ); } ) )
            return false;
        const On on = onMap( _spell[spell] );
        if ( _deeds[hero].dead || _army[chosen].owner != me || on == NOTHING_ )
            return false;
        return ( how != 1 && bottles( hero, spell ) ) || ( how != 2 && on != DRUNK && knows( hero, spell ) && _deeds[hero].points >= asks( hero, spell ) );
    }
    int World::needy( uint16_t ( &who )[STACKS] ) const
    {
        int n = 0;
        for ( const Stack & s : _army[chosen].stack )
            if ( s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead && _deeds[s.what & ~HERO].hurt > 0 )
                who[n++] = static_cast<uint16_t>( s.what & ~HERO );
        return n;
    }
    int World::sailor( const int army ) const
    {
        const int spell = spellOf( *this, "summon boat" );
        int is = -1;
        for ( const Stack & s : _army[army].stack )
            if ( s.what != NONE && s.what & HERO && spell >= 0 )
                if ( const int hero = s.what & ~HERO; !_deeds[hero].dead && knows( hero, spell ) && _deeds[hero].points >= asks( hero, spell ) && ( is < 0 || _deeds[hero].points > _deeds[is].points ) )
                    is = hero;
        return is;
    }
    int World::ferry( const Spot & to ) const
    {
        int is = -1;
        int32_t least = 0;
        for ( int i = 0; i < _armies; ++i ) {
            const Army & a = _army[i];
            if ( !a.there || !a.empty() || a.boat == 255 || _march[i].sailor != me + 1 )
                continue;
            const int32_t far = square( a.at.row - to.row ) + square( a.at.column - to.column ) + ( a.at.level != to.level ? OTHER_LEVEL : 0 );
            if ( is < 0 || far < least )
                least = far, is = i;
        }
        return is;
    }
    void World::grounds( const int army, const bool calls )
    {
        const March & m = _march[army];
        gates( army );
        _ways.easy = m.finds & 1 ? 0xFFFFFFFFu : 0;
        for ( int i = 0; i < 5; ++i )
            _ways.easy |= m.left[4 + i] ? 1u << EASIER[i] : 0;
        _ways.easy |= boots( _army[army].stack );
        _ways.less = static_cast<uint32_t>( eases( _army[army].stack ) );
        _ways.hat = boonOf( _army[army].stack, B_HAT ) > 0;
        _ways.calls = calls && sailor( army ) >= 0 && ferry( _army[army].at ) >= 0;
        shies( army );
    }
    bool World::force( const int of, Force & f ) const
    {
        if ( of < 0 )
            return false;
        if ( !( of & HELD ) ) {
            const Army & a = _army[of];
            f = { &a.stack, nullptr, a.at, a.owner, 0, a.boat != 255 };
            return a.there;
        }
        const Thing & t = _map->thing[of & ( HELD - 1 )];
        f = { nullptr, &t, { static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false }, t.owner, 0, false };
        if ( const int town = townOf( t ); town >= 0 ) {
            f.stack = &_town[town].stack;
            f.walls = t.boat & 3;
            return true;
        }
        const Place * const p = _map->placeOf( t );
        const uint8_t is = p ? KIND[p->kind].is : IS_NOTHING;
        if ( !p || !p->guarded || p->band == NONE || ( is != IS_MINE && is != IS_GARRISON ) )
            return false;
        f.stack = &_map->band[p->band].stack;
        f.walls = is == IS_GARRISON ? 2 : 0;
        return true;
    }
    int World::heldAt( const Thing & t ) const
    {
        Force f;
        const int of = HELD | static_cast<int>( &t - _map->thing );
        return force( of, f ) ? of : -1;
    }
    int World::insight( const int of ) const
    {
        Force a;
        return force( of, a ) ? insight( a ) : 0;
    }
    int World::insight( const Force & a ) const
    {
        if ( friends( a.owner, eye ) )
            return 5;
        int is = 0;
        for ( int i = 0; i < _armies && _fog.at( a.at.row, a.at.column, a.at.level ) == Fog::SEEN; ++i ) {
            const Army & b = _army[i];
            if ( !b.there || b.owner != eye || b.at.level != a.at.level )
                continue;
            const int32_t far = square( a.at.row - b.at.row ) + square( a.at.column - b.at.column );
            for ( const Stack & s : b.stack )
                if ( s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead )
                    if ( const int knows = _map->hero[s.what & ~HERO].skill[skill::SCOUTING]; far <= square( 10 + knows ) )
                        is = std::max( { is, knows, _deeds[s.what & ~HERO].spells & SIGHT ? 4 : 0 } );
        }
        return is;
    }

    /* ---- they are cast ---- */
    void World::pays( const int hero, const int spell )
    {
        if ( me == eye )
            soundSpell( _spell[spell].word );
        const bool own = knows( hero, spell ) && _deeds[hero].points >= asks( hero, spell ) && !bitOf( _spell[spell].word );
        const bool drinks = bottles( hero, spell ) && ( !own || with == 2 );
        with = 0;
        if ( drinks )
            drink( hero, spell );
        else
            _deeds[hero].points = static_cast<int16_t>( _deeds[hero].points - asks( hero, spell ) );
        ++changes;
    }
    World::Cast World::refuses( const char * const key, const int spell )
    {
        say->kind = Say::TELLS;
        phrase( key, say->text, sizeof say->text );
        for ( const char * const word : { "%spell_name", "%Spell_name", "%Spell_Name" } )
            replaced( say->text, sizeof say->text, word, _spell[spell].name );
        return REFUSED;
    }
    /* an army or a ship is somewhere else at once */
    void World::moves( const int army, const Spot & to, const uint8_t boat )
    {
        Army & a = _army[army];
        const uint8_t was = a.at.level;
        _ways.hold( a.at, Ways::FREE );
        a.at = to;
        if ( a.boat != boat ) {
            a.boat = boat;
            a.figure = static_cast<int16_t>( figure( a ) );
            a.left = std::min<int32_t>( a.left, mostOf( a, boat != 255 ) );
        }
        _ways.hold( to, heldBy( a ) );
        _ways.guard( was );
        if ( to.level != was )
            _ways.guard( to.level );
        if ( !a.empty() ) {
            _fog.begin();
            watch();
        }
        stand( army );
        ++changes;
    }

    World::Cast World::cast( const int hero, const int spell, const int whom )
    {
        memset( static_cast<void *>( say ), 0, sizeof *say );
        jumped = false;
        gate = -1;
        const Spell & s = _spell[spell];
        if ( !castable( hero, spell ) )
            return REFUSED;
        Army & a = _army[chosen];
        int x, y;
        point( a.at, x, y );
        say->x = static_cast<int16_t>( x );
        say->y = static_cast<int16_t>( y - 40 );
        say->level = a.at.level;
        const auto works = [&]() {
            pays( hero, spell );
            say->kind = Say::RISES;
            snprintf( say->text, sizeof say->text, "%s", s.name );
            return WORKED;
        };
        uint16_t who[STACKS];
        switch ( onMap( s ) ) {
        case DRUNK: {
            Deeds & d = _deeds[hero];
            if ( d.spells & bitOf( s.word ) )
                return refuses( "no_spell_targets.misc", spell );
            d.spells = static_cast<uint8_t>( d.spells | bitOf( s.word ) );
            return works();
        }
        case MANA_:
            _deeds[hero].points = static_cast<int16_t>( std::min( _deeds[hero].points + powerOf( hero, spell ), 30000 ) );
            return works();
        case TREADS:
            if ( _march[chosen].finds & 2 ) /* once a day */
                return refuses( "no_spell_targets.misc", spell );
            _march[chosen].finds = static_cast<uint8_t>( _march[chosen].finds | 2 );
            a.left += 300;
            grounds( chosen );
            return works();
        case CURES: {
            const int n = needy( who );
            if ( !n )
                return refuses( "no_healing.misc", spell );
            const uint16_t * const is = n == 1 ? who : std::find( who, who + n, static_cast<uint16_t>( whom ) );
            if ( is == who + n )
                return WHOM;
            Deeds & d = _deeds[*is];
            d.hurt = static_cast<int16_t>( strcmp( s.word, "regeneration" ) ? std::max( 0, d.hurt - powerOf( hero, spell ) ) : 0 );
            return works();
        }
        case CURES_ALL: {
            const int n = needy( who ), power = powerOf( hero, spell );
            if ( !n )
                return refuses( "no_healing.misc", spell );
            for ( int i = 0; i < n; ++i )
                _deeds[who[i]].hurt = static_cast<int16_t>( std::max( 0, _deeds[who[i]].hurt - power ) );
            return works();
        }
        case SHIP_COMES: {
            const int ship = ferry( a.at );
            if ( ship < 0 )
                return refuses( "no_boats_available.misc", spell );
            Spot to{};
            bool is = false;
            for ( int round = 0; round < 2 && !is; ++round ) /* one that can be boarded, or any */
                for ( int d = 0; d < DIRECTIONS && !is; ++d )
                    is = _ways.next( a.at, d, to ) && !to.up && _ways.there( to ) && _ways.sea( to ) && _ways.held( to ) == Ways::FREE && !_ways.enters( to ) && ( round || !_ways.wall( a.at, d ) );
            if ( !is )
                return refuses( "not_adjacent_to_water.misc", spell );
            moves( ship, to, _army[ship].boat );
            _steps = 0;
            arrows();
            return works();
        }
        case HOME: {
            _ways.hold( a.at, Ways::FREE ); /* it is not in its own way */
            int best = -1;
            Spot to{};
            bool barred = false;
            for ( const bool brave : { false, true } ) { /* an enemy beside it only if there is no other */
                int32_t least = 0;
                for ( int i = 0; i < _towns && ( !brave || best < 0 ); ++i ) {
                    const Thing & t = where( _town[i] );
                    if ( t.owner != me )
                        continue;
                    const int32_t far = square( t.row - a.at.row ) + square( t.column - a.at.column ) + ( t.level != a.at.level ? OTHER_LEVEL : 0 );
                    if ( Spot out{}; !exitOf( t, false, out ) )
                        barred = true;
                    else if ( ( brave || _ways.guarded( out ) < 0 ) && ( best < 0 || far < least ) )
                        least = far, best = i, to = out;
                }
                if ( best >= 0 )
                    break;
            }
            _ways.hold( a.at, heldBy( a ) );
            if ( best < 0 )
                return refuses( barred ? "town_blocked.spells" : "no_town.spells", spell );
            _steps = 0;
            arrows();
            moves( chosen, to, 255 );
            pays( hero, spell );
            jumped = true;
            gate = best;
            return GATED;
        }
        case MUD:
            return WHERE; /* also when there is nobody near */
        case PATHS:
            if ( _march[chosen].finds & 1 )
                return refuses( "no_spell_targets.misc", spell );
            _march[chosen].finds |= 1;
            if ( _steps )
                plan( _asked );
            return works();
        case EYES:
            if ( _deeds[hero].spells & SIGHT ) /* the original takes the points once more for nothing */
                return refuses( "no_spell_targets.misc", spell );
            _deeds[hero].spells |= SIGHT;
            return works();
        default:
            return REFUSED;
        }
    }

    /* ---- Mire: an army not far away, that is not one's own ---- */
    bool World::mires( const int hero, const int army ) const
    {
        const int spell = spellOf( *this, "mire" );
        if ( spell < 0 || army < 0 || army >= _armies || !castable( hero, spell ) )
            return false;
        const Army &a = _army[chosen], &b = _army[army];
        if ( !b.there || b.empty() || friends( b.owner, me ) || b.at.level != a.at.level || square( a.at.row - b.at.row ) + square( a.at.column - b.at.column ) > square( MIRE_FAR ) || _fog.at( b.at.row, b.at.column, b.at.level ) == Fog::DARK )
            return false;
        for ( int i = 0; i < STACKS; ++i )
            if ( b.stack[i].what != NONE && !( _march[army].mired >> i & 1 ) && through( *this, b.stack[i], _spell[spell] ) )
                return true;
        return false;
    }
    bool World::mire( const int hero, const int army )
    {
        memset( static_cast<void *>( say ), 0, sizeof *say );
        if ( !mires( hero, army ) )
            return false;
        const int spell = spellOf( *this, "mire" );
        March & m = _march[army];
        const uint8_t was = m.mired;
        for ( int i = 0; i < STACKS; ++i )
            if ( const Stack & s = _army[army].stack[i]; s.what != NONE && !( m.mired >> i & 1 ) && static_cast<int>( chance( 100 ) ) < through( *this, s, _spell[spell] ) )
                m.mired = static_cast<uint8_t>( m.mired | 1 << i );
        pays( hero, spell );
        shine( m.mired == was, army );
        return m.mired != was;
    }
    /* each goes as far as the slowest of them, who in the mire does half of it */
    void World::begins( const int player )
    {
        const auto points = []( const int move ) { return std::min( 3000, move * 100 * 11 / 25 + 1200 ); };
        for ( int i = 0; i < _armies; ++i ) {
            Army & a = _army[i];
            const uint8_t mired = _march[i].mired;
            if ( !a.there || a.owner != player || !mired )
                continue;
            _march[i].mired = 0;
            int slow = 0, fast = 0;
            for ( const Stack & s : a.stack )
                if ( s.what != NONE && !( s.what & HERO ) ) {
                    const int is = points( _creature[s.what].move );
                    slow = slow ? std::min( slow, is ) : is;
                    fast = std::max( fast, is );
                }
            if ( !slow )
                slow = fast = points( 24 );
            int least = slow;
            for ( int k = 0; k < STACKS; ++k )
                if ( const Stack & s = a.stack[k]; s.what != NONE && mired >> k & 1 )
                    least = std::min( least, ( s.what & HERO ? fast : points( _creature[s.what].move ) ) / 2 );
            a.left = a.left * least / slow;
        }
    }

    /* ---- what is seen of it ---- */
    void World::shine( const int which, const int army )
    {
        if ( !_view )
            return;
        if ( !_aura[which] ) /* they stay: the view remembers their pictures */
            _aura[which] = _pack->moving( AURA[which] );
        const Head * const h = _aura[which];
        missing += !h;
        if ( !h )
            return;
        int x, y;
        point( _army[army].at, x, y );
        _shine = { _aura[which], static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( -_army[army].at.row - _army[army].at.column - 2 ), 0, _army[army].at.level, 0, NONE };
        _shineSince = 0;
        _view->put( _shinePlace, _shine );
    }
    bool World::shines( const uint32_t ms )
    {
        if ( !_shine.head )
            return false;
        _shineSince = _shineSince ? _shineSince : std::max<uint32_t>( ms, 1 );
        const uint32_t frame = ( ms - _shineSince ) * std::max<uint32_t>( _shine.head->fps, 1 ) / 1000;
        if ( frame >= _shine.head->frames )
            _shine = {};
        else
            _shine.frame = static_cast<uint16_t>( frame );
        _view->put( _shinePlace, _shine );
        return _shine.head != nullptr;
    }
}
