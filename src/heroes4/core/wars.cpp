/*
 * pico-heroes - see h4.h: how a battle begins on the map and what it leaves there. An army that is met is fought at once, and so are a town
 * that is held and a garrison; the guards of a dwelling or of a mine are asked about first.
 * Not yet: an army at a town's gate that helps.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "h4.h"
#include "skills.h"

namespace h4
{
    namespace
    {
        const char * const SIZES[] = { "few", "several", "band", "dozens", "scores", "company", "hundreds", "host", "legion", "thousands" };
        const uint16_t FROM[] = { 0, 5, 10, 20, 50, 100, 250, 500, 1000, 2500 }; /* so many are called so */
        const char * const OUTLOOK[] = { "severe_loss.outcome", "loss.outcome", "even.outcome", "win.outcom" /* so it is in the table */, "easy_win.outcome" };
        constexpr int WEARY = 310; /* the most an army that fled can still go today */

        void none( Stack ( &s )[STACKS] )
        {
            for ( Stack & k : s )
                k = { NONE, 0 };
        }
    }

    /* the guards of an old mine the map says nothing about: one of the kinds that live in such places, as many as it is worth */
    void World::squat( Stack ( &s )[STACKS], const int material )
    {
        static const uint16_t WORTH[MATERIALS] = { 10000, 2000, 2500, 5000, 5000, 4500, 5000 };
        static const char * const WHO[3][4] = { { "troglodyte", "troll", "gargoyle", "skeleton" }, { "bandit", "wolf", "skeleton", nullptr }, { "imp", "orc", "skeleton", nullptr } };
        const auto & who = WHO[material == WOOD ? 1 : material == MERCURY ? 2 : 0];
        const char * const is = who[chance( who[3] ? 4 : 3 )];
        int worth = static_cast<int>( WORTH[material] * ( 90 + chance( 21 ) ) / 100 ), n = 0;
        const auto add = [&]( const char * const word, const int part ) {
            for ( int c = 0; c < _creatures; ++c )
                if ( !strcasecmp( _creature[c].word, word ) && _creature[c].experience ) {
                    s[n++] = { static_cast<uint16_t>( c ), static_cast<uint16_t>( std::max( 1, part / _creature[c].experience ) ) };
                    return;
                }
        };
        none( s );
        if ( !strcmp( is, "skeleton" ) ) { /* the ghosts are with them */
            worth = worth * 2 / 3;
            add( is, worth / 2 );
            add( "ghost", worth / 2 );
        }
        else
            add( is, worth );
    }

    /* "a band of imps, several trolls and Solmyr"; the: "the band of.." */
    void World::listOf( const Stack ( &s )[STACKS], const bool the, char * const to, const uint32_t room, const bool counted ) const
    {
        uint32_t at = 0;
        int n = 0, all = 0;
        to[0] = 0;
        for ( const Stack & k : s )
            all += k.what != NONE;
        for ( int i = 0; i < STACKS && at < room; ++i ) {
            if ( s[i].what == NONE )
                continue;
            const char * const between = !n ? "" : n + 1 < all ? ", " : " ";
            char size[40] = "";
            const char * name = "";
            if ( s[i].what & HERO )
                name = _map->hero[s[i].what & ~HERO].name;
            else {
                int k = sizeof FROM / sizeof *FROM;
                while ( --k && s[i].many < FROM[k] )
                    ;
                char key[32];
                snprintf( key, sizeof key, "%s.%s.creatures", SIZES[k], the ? "the" : "a" );
                phrase( key, size, sizeof size - 2 );
                if ( size[0] )
                    strcat( size, " " );
                name = _creature[s[i].what].name;
                if ( counted ) {
                    snprintf( size, sizeof size, the && s[i].many == 1 ? "the " : the ? "the %d " : "%d ", s[i].many );
                    if ( s[i].many == 1 && _creature[s[i].what].one[0] )
                        name = _creature[s[i].what].one;
                }
            }
            char last[32] = "";
            if ( n && n + 1 == all )
                snprintf( last, sizeof last, "%s ", wordAnd() );
            const int k = snprintf( to + at, room - at, "%s%s%s%s", between, last, size, name );
            at += static_cast<uint32_t>( std::max( k, 0 ) );
            ++n;
        }
    }

    /* ---- it begins ---- */
    bool World::challenge()
    {
        if ( chosen < 0 || met < 0 || !_army[met].there || friends( _army[met].owner, me ) || _army[met].empty() )
            return false;
        _against = AN_ARMY;
        _stands = _hasty = false;
        return true;
    }

    /* wild creatures run from an army that is worth five times as much, if it lets them; it learns nothing then */
    bool World::shies()
    {
        constexpr int STRONGER = 5;
        if ( _against != AN_ARMY || _stands || habits.quick || turning() || chosen < 0 || _army[met].owner != NOBODY || !human( _army[chosen].owner )
             || strength( _army[chosen].stack ) < static_cast<int64_t>( strength( _army[met].stack ) ) * STRONGER )
            return false;
        Say & s = *say;
        s.kind = Say::RUNS;
        s.icons = 0;
        s.rows = 3;
        s.poor = s.lives = false;
        s.tune = nullptr;
        s.title[0] = 0;
        phrase( "enemy_runs_question.misc", s.text, sizeof s.text );
        static const char * const WORD[3] = { "enemy_runs_run.misc", "enemy_runs_fight.misc", "enemy_runs_quick_combat.misc" };
        for ( int i = 0; i < 3; ++i ) {
            phrase( WORD[i], s.row[i], sizeof s.row[i] );
            s.of[i] = static_cast<int16_t>( i );
        }
        return true;
    }
    void World::shied( const int choice )
    {
        say->kind = Say::NOTHING;
        say->rows = 0;
        _stands = true;
        _hasty = choice == 3;
        if ( choice != 1 || _against != AN_ARMY )
            return;
        Outcome o = {};
        o.fled = -1;
        for ( auto & d : o.drunk )
            d.hero = NONE;
        for ( int k = 0; k < 2; ++k ) {
            const Stack( &s )[STACKS] = k ? defenders() : _army[chosen].stack;
            for ( int i = 0; i < STACKS; ++i ) {
                const bool hero = s[i].what != NONE && s[i].what & HERO;
                o.left[k][i] = s[i].what == NONE ? -1 : hero ? !_deeds[s[i].what & ~HERO].dead : s[i].many;
                o.hurt[k][i] = hero ? _deeds[s[i].what & ~HERO].hurt : 0;
                o.points[k][i] = -1;
                o.angel[k] = static_cast<uint8_t>( o.angel[k] | 1 << i );
            }
        }
        fought( o );
    }

    void World::numbered( char * const text, const uint32_t room, const Stack ( &s )[STACKS], const bool counted ) const
    {
        static const char * const WORD[4] = { "%creatures", "%Creatures", "%the_creatures", "%The_creatures" };
        char list[200];
        for ( int i = 0; i < 4; ++i )
            if ( strstr( text, WORD[i] ) ) {
                listOf( s, i > 1, list, sizeof list, counted );
                if ( i & 1 )
                    list[0] = static_cast<char>( toupper( static_cast<unsigned char>( list[0] ) ) );
                replaced( text, room, WORD[i], list );
            }
    }
    void World::foretold( char * const text, const uint32_t room, const Force & f )
    {
        const int is = outlook( f );
        const uint32_t n = static_cast<uint32_t>( strlen( text ) );
        if ( is < 0 || n + 80 > room )
            return;
        text[n] = text[n + 1] = ' ';
        phrase( OUTLOOK[is], text + n + 2, room - n - 2 );
        char name[40];
        nameOf( _army[chosen], name, sizeof name );
        for ( const char * const word : { "%hero_name", "%Hero_name" } )
            replaced( text, room, word, name );
    }
    void World::face( const int hero, const char * const caption )
    {
        icon( static_cast<Say::Set>( Say::FACE + schoolOf( hero ) % TOWNS ), _map->hero[hero].face, caption );
    }
    void World::faces( const Stack ( &s )[STACKS], const bool counted )
    {
        for ( const Stack & k : s ) {
            if ( k.what == NONE )
                continue;
            if ( k.what & HERO ) {
                face( k.what & ~HERO, nameless( k.what & ~HERO ) );
                continue;
            }
            char words_[24], key[24];
            if ( counted )
                snprintf( words_, sizeof words_, "%d", k.many );
            else {
                int i = sizeof FROM / sizeof *FROM;
                while ( --i && k.many < FROM[i] )
                    ;
                snprintf( key, sizeof key, "%s.creatures", SIZES[i] );
                phrase( key, words_, sizeof words_ );
                words_[0] = static_cast<char>( toupper( static_cast<unsigned char>( words_[0] ) ) );
            }
            icon( Say::CREATURE, Store::hash( _creature[k.what].word, static_cast<uint32_t>( strlen( _creature[k.what].word ) ) ), words_ );
        }
    }
    /* what is told of a place by the right button: more, when it is known */
    void World::useful( const Place & p, char * const to, const uint32_t room )
    {
        const Is is = KIND[p.kind].is;
        const State & s = _state[&p - _map->place];
        const Thing & t = _map->thing[p.thing];
        const auto says = [&]( const std::initializer_list<const char *> keys ) {
            for ( const char * const key : keys )
                if ( words( p, key, to, room ) )
                    return;
            words( p, "help", to, room );
        };
        const auto named = [&]() { /* some dwellings' words name who lives there */
            const char * const name = _creature[s.what[0] < _creatures ? s.what[0] : 0].name;
            for ( const char * const key : { "%creature_name", "%Creature_name" } )
                replaced( to, room, key, name );
        };
        if ( is == IS_SHRINE )
            return s.kind >> eye & 1 ? says( { "help_visited" } ) : says( {} );
        if ( is != IS_LAIR && is != IS_OLD_MINE && is != IS_DWELLING )
            return useOf( p ) ? says( { "help_empty", "help_visited", "help.empty", "help.after" } ) : says( {} );
        static const Stack NOBODY_[STACKS] = { { NONE, 0 }, { NONE, 0 }, { NONE, 0 }, { NONE, 0 }, { NONE, 0 }, { NONE, 0 }, { NONE, 0 } };
        const bool held = p.guarded && p.band != NONE;
        const Force f{ held ? &_map->band[p.band].stack : &NOBODY_, &t, { static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false }, t.owner, 0, false };
        const int knows = insight( f );
        if ( !knows && !( is == IS_LAIR && eye < PLAYERS && s.kind >> eye & 1 ) )
            return says( {} ), is == IS_DWELLING ? named() : void();
        if ( is == IS_DWELLING && !held ) {
            const Creature & c = _creature[s.what[0] < _creatures ? s.what[0] : 0];
            if ( t.owner != eye && friends( t.owner, eye ) )
                says( { "help_ally" } );
            else if ( !s.many )
                says( { "help_empty" } );
            else
                says( { "help_visited" } );
            char list[64];
            snprintf( list, sizeof list, "%d %s", s.many, s.many == 1 && c.one[0] ? c.one : c.name );
            replaced( to, room, "%creatures", list );
            return named();
        }
        if ( !held )
            return is == IS_OLD_MINE && t.owner == eye ? says( { "help.after" } ) : says( { "help_empty" } );
        if ( is == IS_DWELLING ) {
            const Creature & c = _creature[s.what[0] < _creatures ? s.what[0] : 0];
            char list[200];
            says( { "help_guarded" } );
            snprintf( list, sizeof list, "%d %s", s.many, s.many == 1 && c.one[0] ? c.one : c.name );
            replaced( to, room, "%creatures", list );
            listOf( *f.stack, false, list, sizeof list, knows > 1 );
            replaced( to, room, "%the_guards", list );
            named();
        }
        else {
            says( { "help_visited" } );
            numbered( to, room, *f.stack, knows > 1 );
        }
        if ( knows > 2 )
            foretold( to, room, f );
    }

    /* what stands there is guarded: the player is asked, then answer() begins it */
    void World::warns( const char * const key )
    {
        const Place & p = _map->place[_at];
        const Band & b = _map->band[p.band];
        /* who scouts well counts them, who is better still knows how it would end; of a mine nobody is told */
        const Thing & t = _map->thing[p.thing];
        const Force f{ &b.stack, &t, entered, t.owner, 0, _army[chosen].boat != 255 };
        const bool mine = KIND[p.kind].is == IS_MINE;
        const int knows = mine ? 0 : insight( f );
        tells( key );
        numbered( say->text, sizeof say->text, b.stack, knows > 1 );
        if ( knows > 2 )
            foretold( say->text, sizeof say->text, f );
        if ( _state[_at].what[0] != NONE )
            put( "%creature_name", _creature[_state[_at].what[0]].name );
        faces( b.stack, knows > 1 );
        say->kind = Say::ASKS;
    }

    Stack ( &World::defenders() )[STACKS]
    {
        return _against == A_GAME ? gladiators() : _against == A_SCRIPT ? foes() : _against == AN_ARMY ? _army[met].stack : _against == A_CASTLE ? _town[townOf( *thingAt( entered ) )].stack : _map->band[_map->place[_at].band].stack;
    }

    bool World::hosts( Host ( &h )[2], Spot & at, bool & sea )
    {
        if ( _against == PEACE || chosen < 0 )
            return false;
        const Army & a = _army[chosen];
        h[0] = {};
        h[1] = {};
        memcpy( h[0].stack, a.stack, sizeof a.stack );
        memcpy( h[1].stack, defenders(), sizeof a.stack );
        if ( _against == A_GAME )
            for ( Stack & s : h[0].stack )
                if ( s.what != ( HERO | champion() ) )
                    s = { NONE, 0 };
        h[0].luck = _march[chosen].luck;
        h[0].morale = _march[chosen].morale;
        h[0].form = _march[chosen].form;
        h[0].player = a.owner;
        h[1].player = NOBODY;
        at = entered;
        sea = false;
        if ( _against == AN_ARMY ) {
            const Army & b = _army[met];
            h[1].luck = _march[met].luck;
            h[1].morale = _march[met].morale;
            h[1].form = _march[met].form;
            h[1].player = b.owner;
            at = b.at;
            sea = _ways.sea( at );
        }
        else if ( _against == A_SCRIPT ) {
            at = a.at;
            sea = _ways.sea( at );
        }
        else if ( const Thing * const t = thingAt( entered ); t && t->owner < PLAYERS )
            h[1].player = t->owner;
        if ( const Thing * const t = _against == A_CASTLE ? thingAt( entered ) : nullptr ) {
            h[1].walls = t->boat & 3;
            h[1].kind = _town[townOf( *t )].type;
        }
        else if ( _against == A_PLACE && KIND[_map->place[_at].kind].is == IS_GARRISON ) {
            h[1].walls = 2;
            h[1].kind = TOWNS;
        }
        for ( Host & k : h ) /* the dead do not fight */
            for ( Stack & s : k.stack )
                if ( s.what != NONE && s.what & HERO && _deeds[s.what & ~HERO].dead )
                    s = { NONE, 0 };
        return true;
    }

    /* ---- it is over ---- */
    void World::vanish( const int army, const int heir )
    {
        Army & a = _army[army];
        orphans( army, false );
        for ( uint32_t i = 0; i < _gifts; )
            if ( _gift[i].of != army )
                ++i;
            else if ( heir >= 0 )
                _gift[i++].of = static_cast<uint16_t>( heir );
            else
                _gift[i] = _gift[--_gifts];
        a.there = false;
        none( a.stack );
        _march[army] = {};
        _ways.hold( a.at, Ways::FREE );
        _ways.guard( a.at.level );
        if ( chosen == army ) {
            chosen = -1;
            _steps = 0;
            arrows();
            _view->put( 0, {} );
        }
        stand( army );
    }

    int World::persuades( const Stack ( &s )[STACKS], int & skill ) const
    {
        int who[2] = { -1, -1 };
        const int charm = bestOf( s, skill::CHARM, who ), diplomacy = bestOf( s, skill::DIPLOMACY, who + 1 );
        skill = diplomacy ? skill::DIPLOMACY : skill::CHARM; /* a little of it is worth more than the most of the other, but for these */
        if ( charm && ( !diplomacy || 95 - 5 * charm < 90 - 10 * diplomacy ) )
            skill = skill::CHARM;
        return who[skill == skill::DIPLOMACY];
    }
    int32_t World::ransom( const Stack ( &s )[STACKS] ) const
    {
        int64_t all = 0;
        for ( const Stack & k : s )
            if ( k.what != NONE && k.many )
                all += k.what & HERO ? _deeds[k.what & ~HERO].dead ? 0 : 500 * ( _deeds[k.what & ~HERO].level + 1 ) : static_cast<int64_t>( _creature[k.what].cost[GOLD] ) * k.many;
        int by = 0, part = 100;
        if ( const int who = persuades( s, by ); who >= 0 )
            part = by == skill::CHARM ? 95 - 5 * _map->hero[who].skill[by] : 90 - 10 * _map->hero[who].skill[by];
        return static_cast<int32_t>( std::min<int64_t>( all * part / 100, 2000000000 ) );
    }

    /* the garrison that surrendered comes out beside another town */
    int World::leaves( const int town, const int to )
    {
        Stack( &in )[STACKS] = _town[town].stack;
        const Stack * const first = std::find_if( in, in + STACKS, []( const Stack & s ) { return s.what != NONE; } );
        const Thing & t = where( _town[to] );
        Spot at{};
        if ( first == in + STACKS || !exitOf( t, false, at ) )
            return -1;
        const int i = arises( *first, where( _town[town] ).owner, at );
        if ( i < 0 )
            return -1;
        memcpy( _army[i].stack, in, sizeof in );
        none( in );
        quarters( i, town );
        _army[i].left = std::min<int32_t>( _army[i].left, WEARY );
        reshape( i );
        stand( i );
        return i;
    }

    /* who is left of it goes to the town that is the nearest: before its gate, or inside when there is no room */
    bool World::flees( const int army, const int town, const bool keeps )
    {
        Army & a = _army[army];
        for ( Stack & s : a.stack )
            if ( !keeps && s.what != NONE && !( s.what & HERO ) )
                s = { NONE, 0 };
        if ( town < 0 || a.empty() )
            return false;
        const Thing & t = where( _town[town] );
        const uint8_t level = a.at.level;
        Spot to{};
        if ( !exitOf( t, false, to ) ) {
            Stack( &in )[STACKS] = _town[town].stack;
            for ( Stack & s : a.stack )
                if ( s.what != NONE )
                    if ( Stack * const free = std::find_if( in, in + STACKS, []( const Stack & x ) { return x.what == NONE; } ); free < in + STACKS ) {
                        *free = s;
                        s = { NONE, 0 };
                    }
            if ( !a.empty() )
                return false;
            quarters( army, town );
            vanish( army, -1 );
            return true;
        }
        _ways.hold( a.at, Ways::FREE );
        a.at = to;
        a.boat = 255;
        a.facing = 3;
        a.left = std::min<int32_t>( a.left, WEARY );
        _steps = army == chosen ? 0 : _steps;
        arrows();
        reshape( army );
        _ways.hold( to, heldBy( a ) );
        _ways.guard( level );
        _ways.guard( to.level );
        stand( army );
        return true;
    }

    /* another one leads it now */
    void World::reshape( const int army )
    {
        Army & a = _army[army];
        const int16_t is = static_cast<int16_t>( figure( a ) );
        if ( is == a.figure )
            return;
        a.figure = is;
        for ( int k = 0; k < 4 && is >= 0 && a.owner == eye; ++k )
            for ( int d = 0; d < DIRECTIONS; ++d )
                head( _figure[is], static_cast<Doing>( k ), d );
    }

    bool World::fought( const Outcome & o )
    {
        const Against was = _against;
        if ( was == PEACE || chosen < 0 )
            return false;
        Stack( *const side[2] )[STACKS] = { &_army[chosen].stack, &defenders() };
        const int who[2] = { chosen, was == AN_ARMY ? met : -1 }, town = refuge( me );
        const Thing * const gate_ = was == A_CASTLE ? thingAt( entered ) : nullptr;
        const int at_ = gate_ ? townOf( *gate_ ) : -1;
        _against = PEACE;
        _hasty = false;
        say->kind = Say::NOTHING;
        jumped = false;
        /* the losses, and what they teach */
        uint32_t worth[2] = {};
        const int32_t strong[2] = { strength( *side[0] ), strength( *side[1] ) };
        Stack lost[2][STACKS] = {};
        for ( auto & l : lost )
            none( l );
        if ( was == A_PLACE )
            listOf( _map->band[_map->place[_at].band].stack, true, _beaten, sizeof _beaten, KIND[_map->place[_at].kind].is == IS_MINE );
        for ( int k = 0; k < 2; ++k )
            for ( int i = 0; i < STACKS; ++i ) {
                Stack & s = ( *side[k] )[i];
                const int32_t left = o.left[k][i];
                if ( s.what == NONE || left < 0 )
                    continue;
                if ( s.what & HERO ) {
                    Deeds & d = _deeds[s.what & ~HERO];
                    d.spells = static_cast<uint8_t>( ( d.spells & SIGHT ) | ( o.angel[k] >> i & 1 && d.spells & ANGEL_ ? int( ANGEL_ ) : 0 ) );
                    d.dead = !left;
                    d.hurt = left ? o.hurt[k][i] : 0;
                    if ( o.points[k][i] >= 0 )
                        d.points = o.points[k][i];
                    worth[k] += left ? 0 : ( d.level + 1 ) * 100u;
                    continue;
                }
                const int32_t gone = std::max<int32_t>( s.many - left, 0 );
                worth[k] += static_cast<uint32_t>( gone ) * _creature[s.what].experience;
                if ( gone )
                    lost[k][i] = { s.what, static_cast<uint16_t>( gone ) };
                s.many = static_cast<uint16_t>( std::min<int32_t>( left, s.many ) );
                if ( !s.many )
                    s = { NONE, 0 };
            }
        for ( const auto & d : o.drunk )
            if ( d.hero != NONE )
                drink( d.hero, d.spell );
        for ( const int i : who )
            if ( i >= 0 && was != A_GAME )
                _march[i].blessed = 0, _march[i].luck = _march[i].morale = 0;
        if ( o.won >= 0 ) { /* shared by the heroes, the higher ones get more */
            const Thing * const at = o.won && who[1] < 0 && was != A_SCRIPT && was != A_GAME ? thingAt( entered ) : nullptr;
            const int winner = !o.won ? _army[chosen].owner : who[1] >= 0 ? _army[who[1]].owner : at ? at->owner : NOBODY;
            const bool ours = human( winner );
            if ( was != A_GAME )
                acclaims( winner, strong[o.won], strong[1 - o.won] );
            afterwards( *side[o.won], lost[o.won], lost[1 - o.won], winner );
            uint32_t all = 0;
            const auto share = [&]( const auto & does ) {
                for ( int i = 0; i < STACKS; ++i )
                    if ( const Stack & s = ( *side[o.won] )[i]; s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead )
                        does( s.what & ~HERO );
            };
            share( [&]( const int h ) { all += _deeds[h].level + 2u; } );
            const uint32_t sum = all;
            if ( ours ) /* the harder it is, the more creatures there are, and the less each teaches */
                worth[1 - o.won] = static_cast<uint32_t>( static_cast<uint64_t>( worth[1 - o.won] ) * 100 / static_cast<uint32_t>( setup.hard() ) );
            share( [&]( const int h ) { raise( h, static_cast<uint32_t>( static_cast<uint64_t>( worth[1 - o.won] ) * ( _deeds[h].level + 2u ) / sum ), ours ); } );
        }
        if ( was == A_GAME ) { /* the army only looked on */
            reshape( chosen );
            stand( chosen );
            played( o.won == 0 );
            return true;
        }
        if ( o.fled >= 0 && o.paid > 0 )
            for ( int k = 0; k < 2; ++k )
                if ( const int whose = who[k] >= 0 ? _army[who[k]].owner : at_ >= 0 ? where( _town[at_] ).owner : NOBODY; whose < PLAYERS )
                    gain( whose, GOLD, k == o.fled ? -o.paid : o.paid );
        /* who is beaten */
        const auto some = [this]( const int army ) { /* only a hero can take a town */
            uint16_t heroes[STACKS];
            return heroesOf( _army[army], heroes ) > 0;
        };
        for ( int k = 0; k < 2; ++k ) {
            if ( o.won == k )
                continue;
            const int heir = o.won >= 0 && who[o.won] >= 0 ? who[o.won] : -1;
            if ( who[k] < 0 ) {
                if ( const int to = o.fled == k && o.paid > 0 && at_ >= 0 ? refuge( where( _town[at_] ).owner ) : -1; to >= 0 && leaves( at_, to ) >= 0 )
                    continue;
                const int whose = at_ >= 0 ? where( _town[at_] ).owner : was == A_PLACE ? _map->thing[_map->place[_at].thing].owner : NOBODY;
                if ( heir >= 0 && o.fled != k )
                    jails( *side[k], whose, _army[heir].owner, at_ >= 0 && some( heir ) ? at_ : -1, _army[chosen].at );
                if ( heir >= 0 )
                    spoils( was == A_PLACE ? static_cast<uint16_t>( OF_BAND | _map->place[_at].band ) : at_ >= 0 ? static_cast<uint16_t>( OF_TOWN | at_ ) : static_cast<uint16_t>( NONE ), *side[k], heir );
                none( *side[k] );
            }
            else if ( o.fled != k || !flees( who[k], k ? refuge( _army[who[k]].owner ) : town, o.paid > 0 ) ) {
                spoils( static_cast<uint16_t>( who[k] ), _army[who[k]].stack, heir );
                if ( o.won >= 0 && o.fled != k && was != A_SCRIPT )
                    jails( _army[who[k]].stack, _army[who[k]].owner, heir >= 0 ? _army[heir].owner : at_ >= 0 ? where( _town[at_] ).owner : was == A_PLACE ? _map->thing[_map->place[_at].thing].owner : NOBODY, k ? -1 : at_, _army[who[k]].at );
                vanish( who[k], o.won >= 0 && who[o.won] >= 0 ? who[o.won] : -1 );
            }
        }
        if ( o.won >= 0 && who[o.won] >= 0 ) {
            reshape( who[o.won] );
            stand( who[o.won] );
        }
        _fog.begin();
        watch();
        ++changes;
        ++owns;
        settled( o.won, was == A_SCRIPT );
        /* what was guarded is the winner's */
        if ( o.won == 0 && ( was == A_PLACE || was == A_CASTLE ) ) {
            if ( was == A_PLACE )
                _map->place[_at].guarded = false;
            visit();
        }
        _beaten[0] = 0;
        return true;
    }
}
