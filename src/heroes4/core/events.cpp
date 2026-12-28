/*
 * pico-heroes - see h4.h: what the map's own events, quests and their scripts do. script.h says how those lie in Map::code.
 *
 * Nothing waits here: what is to be done stands in a row of frames, and stir() goes on with it until something has to be shown (say), a
 * question answered (answer()) or a battle fought. When it is not the person's turn nothing is shown, and every question is answered with yes.
 *
 * Not as in the original, where it has mistakes: `combat` goes on with the branch of who won, `player` is the player's number, `/`, `%` and
 * `neg` count. Not yet: the bonus of a single hero's morale and luck is that of its army.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "magic.h"
#include "save.h"
#include "script.h"
#include "skills.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    using namespace script;

    namespace
    {
        constexpr uint16_t IN_TOWN = 0x4000, IN_BAND = 0x8000; /* whose stacks: an army of World's, a town's, a band's */
        constexpr uint32_t OF_ARMY = 0x80000000u, NOWHERE = 0xFFFFFFFEu; /* Event::of */
        enum : uint8_t { REMOVED = 1, ORPHAN = 2 /* who had it is gone */, TODAY_ = 4 };
        constexpr uint16_t DONE_ = 256; /* of State::many of a quest: a bit for each player who has been there; the same who has done it */
        constexpr uint8_t NO_VISIT = 1; /* of State::kind: what happens at each visit is removed */
        const char * const MARKS[3] = { "adv_object.editor.event trigger.h4d", "adv_object.editor.event trigger 2.h4d", "adv_object.editor.event trigger 3.h4d" };

        bool among( const Stack ( &s )[STACKS], const int hero )
        {
            return hero != NONE && std::any_of( s, s + STACKS, [hero]( const Stack & k ) { return k.what == ( HERO | hero ); } );
        }
    }

    struct Beat /* one step of what is played */
    {
        enum Do : uint8_t { ITEMS, LOOP, HAPPENS, SPEAKS, FIGHTS, ASKED } does; /* actions in a row; events that may happen; one that does; a text; a battle; a quest */
        uint8_t phase, kind;
        bool never;    /* ASKED: what happens at each visit is to be removed; HAPPENS: the event is */
        uint16_t left, hero;
        uint32_t at, i, name, of;
        Cue cue;
    };
    struct World::Play
    {
        static constexpr int FRAMES = 100;
        Beat frame[FRAMES];
        int frames;

        /* the rest is in the saved games */
        struct Memo
        {
            bool dawn, steady; /* the events of the morning, and those that happen again and again, are still to come */
            uint8_t none[2];
            int32_t dawned; /* the day of the last morning */
            uint32_t texts[PLAYERS][4]; /* what a player has to do, what not; what is told at the end; 0: the map's */
        } memo;
        struct Value
        {
            uint32_t name;
            int32_t is;
        } * value;
        uint32_t values;
        uint8_t * ran; /* of each event */

        bool waits, won, heralded, shown;
        uint32_t yes, no;
        struct Side /* of the battle that is to be */
        {
            Cue cue;
            uint32_t of;
            uint16_t hero[STACKS]; /* who live */
        } side[2];
        Stack foes[STACKS];
        struct Mark
        {
            int16_t row, column;
            uint8_t rows, columns, level;
            bool deletes;
            uint32_t name, thing;
        } * mark;
        uint32_t marks;
        int cut; /* the army that has stopped at a mark on its way */

        void push( const Beat & f )
        {
            if ( frames < FRAMES )
                frame[frames++] = f;
        }
        uint32_t u( const uint8_t * const code, uint32_t & at, const int bytes ) const
        {
            uint32_t v = 0;
            for ( int i = 0; i < bytes; ++i )
                v |= static_cast<uint32_t>( code[at++] ) << 8 * i;
            return v;
        }
        int32_t get( const uint32_t name_ ) const
        {
            for ( uint32_t i = 0; i < values; ++i )
                if ( value[i].name == name_ )
                    return value[i].is;
            return 0;
        }
        void set( const uint32_t name_, const int32_t is )
        {
            for ( uint32_t i = 0; i < values; ++i )
                if ( value[i].name == name_ ) {
                    value[i].is = is;
                    return;
                }
            more( value, values, Value{ name_, is } );
        }
    };

    /* ---- the beginning ---- */
    /* after the armies are there; who: for each of Map::thing its army, NONE */
    bool World::stage( const uint16_t * const who )
    {
        Map & m = *_map;
        _stage = static_cast<Play *>( bigAlloc( sizeof( Play ) ) );
        if ( !_stage )
            return false;
        memset( static_cast<void *>( _stage ), 0, sizeof( Play ) );
        _stage->cut = -1;
        _stage->ran = static_cast<uint8_t *>( bigAlloc( m.events + 1 ) );
        if ( !_stage->ran )
            return false;
        memset( _stage->ran, 0, m.events + 1 );
        for ( uint32_t i = 0; i < m.events; ++i ) {
            h4::Event & e = m.event[i];
            if ( e.of == h4::Event::ALL || ( m.thing[e.of].kind != ARMY && m.thing[e.of].kind != GONE ) )
                continue;
            if ( who[e.of] == NONE )
                _stage->ran[i] = REMOVED;
            else
                e.of = OF_ARMY | who[e.of];
        }
        for ( uint32_t i = 0; i < m.places; ++i ) {
            const Place & p = m.place[i];
            const Is is = KIND[p.kind].is;
            if ( is != IS_TRIGGER && is != IS_DELETER )
                continue;
            const Thing & t = m.thing[p.thing];
            const char * const s = m.text + p.text;
            int which = 0;
            while ( which < 3 && Store::hash( MARKS[which], static_cast<uint32_t>( strlen( MARKS[which] ) ) ) != m.model[t.model] )
                ++which;
            Play::Mark k = { static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), static_cast<uint8_t>( which == 1 ? 2 : 1 ), static_cast<uint8_t>( which == 2 ? 2 : 1 ), t.level, is == IS_DELETER,
                              p.text ? named( s, static_cast<uint32_t>( strlen( s ) ) ) : 0, p.thing };
            if ( p.text && !more( _stage->mark, _stage->marks, k ) )
                return false;
        }
        return true;
    }
    void World::unstage()
    {
        if ( _stage )
            for ( void * p : { static_cast<void *>( _stage->ran ), static_cast<void *>( _stage->value ), static_cast<void *>( _stage->mark ), static_cast<void *>( _stage ) } )
                bigFree( p );
        _stage = nullptr;
    }
    bool World::passStage( Ark & a )
    {
        uint32_t events = _map->events;
        a.one( _stage->memo );
        return a.all( tag( "RAN " ), _stage->ran, events ) && a.grown( tag( "VALU" ), _stage->value, _stage->values, 1u << 16 ) && a.ok;
    }

    /* ---- who is meant ---- */
    Stack * World::stacksOf( const uint16_t whose )
    {
        if ( whose == NONE )
            return nullptr;
        if ( whose & IN_BAND )
            return ( whose & ~IN_BAND ) < static_cast<int>( _map->bands ) ? _map->band[whose & ~IN_BAND].stack : nullptr;
        if ( whose & IN_TOWN )
            return ( whose & ~IN_TOWN ) < _towns ? _town[whose & ~IN_TOWN].stack : nullptr;
        return whose < _armies && _army[whose].there ? _army[whose].stack : nullptr;
    }
    uint16_t World::armyFor( const Cue & c, const int target ) /* 0 this one, 1 the garrison, 2 the opposing one */
    {
        return target == 0 ? c.inside ? c.other : c.own : target == 1 ? c.inside ? c.own : NONE : target == 2 ? c.other : NONE;
    }
    int World::heroFor( const Cue & c, const int target )
    {
        if ( !target )
            return c.hero == NONE ? -1 : c.hero;
        const Stack * const s = target < 10 ? stacksOf( armyFor( c, ( target - 1 ) % 3 ) ) : nullptr;
        int is = -1;
        uint32_t n = 0;
        for ( int i = 0; s && i < STACKS; ++i ) {
            if ( s[i].what == NONE || !( s[i].what & HERO ) || _deeds[s[i].what & ~HERO].dead )
                continue;
            const int h = s[i].what & ~HERO, how = ( target - 1 ) / 3;
            if ( is < 0 || ( !how ? !chance( ++n + 1 ) : how == 1 ? _deeds[h].experience > _deeds[is].experience : _deeds[h].experience < _deeds[is].experience ) )
                is = h;
        }
        return is;
    }
    int World::playerFor( const Cue & c, const int target ) const
    {
        return target == 0 ? c.player : target == 1 ? me : target == 2 ? c.foe : std::min<int>( target - 3, NOBODY );
    }
    int World::heroCalled( const uint32_t name ) const
    {
        for ( uint32_t i = 0; i < _map->heroes; ++i )
            if ( const char * const s = _map->hero[i].name; s[0] && named( s, static_cast<uint32_t>( strlen( s ) ) ) == name )
                return static_cast<int>( i );
        return -1;
    }
    int World::townCalled( const uint32_t name ) const
    {
        for ( int i = 0; i < _towns; ++i )
            if ( const char * const s = _town[i].name; named( s, static_cast<uint32_t>( strlen( s ) ) ) == name )
                return i;
        return -1;
    }
    int World::cellOf( const int hero ) const /* the place that is its prison, -1 */
    {
        for ( uint32_t i = 0; hero >= 0 && i < _map->places; ++i )
            if ( const Place & p = _map->place[i]; KIND[p.kind].is == IS_PRISON && p.text == static_cast<uint32_t>( hero ) && _map->thing[p.thing].kind != GONE )
                return static_cast<int>( i );
        return -1;
    }
    /* an event of an army, a town.. that is there: whom it is about */
    bool World::holder( const h4::Event & e, Cue & c )
    {
        c = { NONE, NONE, NONE, NOBODY, NOBODY, false, e.of };
        if ( e.hero != NONE ) {
            c.hero = e.hero;
            c.thing = NOWHERE;
            for ( int i = 0; i < _armies; ++i )
                if ( _army[i].there && among( _army[i].stack, e.hero ) ) {
                    c.own = static_cast<uint16_t>( i );
                    c.player = _army[i].owner;
                    return true;
                }
            for ( int i = 0; i < _towns; ++i )
                if ( among( _town[i].stack, e.hero ) ) {
                    c.own = static_cast<uint16_t>( IN_TOWN | i );
                    c.player = where( _town[i] ).owner;
                    return true;
                }
            return false;
        }
        if ( e.of & OF_ARMY ) {
            const int i = static_cast<int>( e.of & ~OF_ARMY );
            c.thing = NOWHERE;
            if ( i >= _armies || !_army[i].there )
                return false;
            c.own = static_cast<uint16_t>( i );
            c.player = _army[i].owner;
            return true;
        }
        const Thing & t = _map->thing[e.of];
        c.player = t.owner;
        c.inside = true;
        if ( const int i = townOf( t ); i >= 0 )
            c.own = static_cast<uint16_t>( IN_TOWN | i );
        else if ( const Place * const p = _map->placeOf( t ); p && p->band != NONE )
            c.own = static_cast<uint16_t>( IN_BAND | p->band );
        return t.kind != GONE;
    }

    /* ---- conditions and numbers ---- */
    int32_t World::numberOf( uint32_t & at, const Cue & c )
    {
        const uint8_t * const code = _map->code;
        const Play & s = *_stage;
        const auto two = [&]( int32_t & a, int32_t & b ) { a = numberOf( at, c ), b = numberOf( at, c ); };
        const auto count = [&]( const int target, const int creature ) { /* -1: all, -2: the heroes */
            const Stack * const k = stacksOf( armyFor( c, target ) );
            int32_t n = 0;
            for ( int i = 0; k && i < STACKS; ++i )
                if ( k[i].what != NONE )
                    n += k[i].what & HERO ? creature == -2 : creature == -1 || creature == k[i].what ? k[i].many : 0;
            return n;
        };
        int32_t a = 0, b = 0;
        switch ( const uint8_t is = code[at++]; is ) {
        case LITERAL:
            return static_cast<int32_t>( s.u( code, at, 4 ) );
        case VALUE:
            return s.get( s.u( code, at, 4 ) );
        case NEGATIVE:
            return static_cast<int32_t>( 0u - static_cast<uint32_t>( numberOf( at, c ) ) );
        case PLUS:
            two( a, b );
            return static_cast<int32_t>( static_cast<uint32_t>( a ) + static_cast<uint32_t>( b ) );
        case MINUS:
            two( a, b );
            return static_cast<int32_t>( static_cast<uint32_t>( a ) - static_cast<uint32_t>( b ) );
        case TIMES:
            two( a, b );
            return static_cast<int32_t>( static_cast<uint32_t>( a ) * static_cast<uint32_t>( b ) );
        case DIVIDED:
        case REST:
            two( a, b );
            return !b ? 0 : is == DIVIDED ? static_cast<int32_t>( static_cast<int64_t>( a ) / b ) : static_cast<int32_t>( static_cast<int64_t>( a ) % b );
        case RANDOM:
            a = static_cast<int32_t>( s.u( code, at, 4 ) );
            b = static_cast<int32_t>( s.u( code, at, 4 ) );
            return b <= a ? a : static_cast<int32_t>( a + static_cast<int64_t>( chance( static_cast<uint32_t>( b ) - static_cast<uint32_t>( a ) + 1 ) ) );
        case DAY_:
            return day;
        case DAY_OF_WEEK:
            return ( day - 1 ) % 7 + 1;
        case WEEK_:
            return ( day - 1 ) / 7 + 1;
        case WEEK_OF_MONTH:
            return ( day - 1 ) / 7 % 4 + 1;
        case MONTH_:
            return ( day - 1 ) / 28 + 1;
        case CREATURES_:
            a = code[at++];
            return count( a, static_cast<int>( s.u( code, at, 2 ) ) );
        case ALL_CREATURES:
            return count( code[at++], -1 );
        case ALL_HEROES:
            return count( code[at++], -2 );
        case LEVEL:
            a = heroFor( c, code[at++] );
            return a < 0 ? 0 : _deeds[a].level;
        case MASTERY:
            a = heroFor( c, code[at++] );
            b = code[at++];
            return a < 0 || b >= skill::SKILLS ? 0 : _map->hero[a].skill[b];
        case HAS_MATERIAL:
            a = playerFor( c, code[at++] );
            b = code[at++];
            return a >= PLAYERS || b >= MATERIALS ? 0 : funds[a][b];
        case PLAYER:
            return playerFor( c, code[at++] );
        default:
            return 0;
        }
    }

    bool World::holdsRelic( const uint16_t whose, const int relic ) const
    {
        if ( whose == NONE || whose & IN_BAND )
            return false;
        const uint16_t is = whose & IN_TOWN ? static_cast<uint16_t>( OF_TOWN | ( whose & ~IN_TOWN ) ) : whose;
        const Stack * const s = whose & IN_TOWN ? _town[whose & ~IN_TOWN].stack : _army[whose].stack;
        return std::any_of( _gift, _gift + _gifts, [&]( const Gift & g ) { return g.relic == relic && carries( is, s, g ); } );
    }

    bool World::conditionOf( uint32_t & at, const Cue & c )
    {
        const uint8_t * const code = _map->code;
        const Play & s = *_stage;
        switch ( const uint8_t is = code[at++]; is ) {
        case TRUE_:
            return true;
        case IS_SET:
            return s.get( s.u( code, at, 4 ) ) != 0;
        case NOT:
            return !conditionOf( at, c );
        case AND_:
        case OR_: {
            const bool a = conditionOf( at, c ), b = conditionOf( at, c );
            return is == AND_ ? a && b : a || b;
        }
        case EQUAL:
        case MORE:
        case NOT_LESS:
        case LESS:
        case NOT_MORE: {
            const int32_t a = numberOf( at, c ), b = numberOf( at, c );
            return is == EQUAL ? a == b : is == MORE ? a > b : is == NOT_LESS ? a >= b : is == LESS ? a < b : a <= b;
        }
        case HAS_ALIGNMENT: {
            const Stack * const k = stacksOf( armyFor( c, code[at++] ) );
            const int of = code[at++];
            for ( int i = 0; k && i < STACKS; ++i )
                if ( k[i].what != NONE && ( k[i].what & HERO ? alignmentOf( k[i].what & ~HERO ) : _creature[k[i].what].alignment ) == of )
                    return true;
            return false;
        }
        case HAS_HERO: {
            const Stack * const k = stacksOf( armyFor( c, code[at++] ) );
            const int hero = heroCalled( s.u( code, at, 4 ) );
            return k && hero >= 0 && std::any_of( k, k + STACKS, [hero]( const Stack & x ) { return x.what == ( HERO | hero ); } );
        }
        case GAVE_SKILL: { /* whether it could learn that */
            const int hero = heroFor( c, code[at++] ), what = code[at++], well = code[at++];
            if ( hero < 0 || what >= skill::SKILLS )
                return false;
            const uint8_t( &has )[skill::SKILLS] = _map->hero[hero].skill;
            uint8_t need, to;
            return has[what] < well && !skill::lacks( has, what, std::clamp( well, 1, skill::MOST ), need, to ) && ( has[skill::familyOf( what )] || skill::families( has ) < skill::MOST );
        }
        case HAS_ARTIFACT: {
            const bool ofPlayer = code[at++] != 0;
            const int target = code[at++], number = static_cast<int>( s.u( code, at, 2 ) ), spell_ = static_cast<int>( s.u( code, at, 2 ) ), what = relicNumbered( number, spell_ );
            if ( !ofPlayer ) /* what a hero has is its army's so far */
                return holdsRelic( target ? armyFor( c, target - 1 ) : c.own, what );
            const int player = playerFor( c, target );
            for ( int i = 0; i < _armies; ++i )
                if ( _army[i].there && _army[i].owner == player && player < PLAYERS && holdsRelic( static_cast<uint16_t>( i ), what ) )
                    return true;
            return false;
        }
        case IS_DEAD: {
            const int hero = heroCalled( s.u( code, at, 4 ) );
            return hero >= 0 && _deeds[hero].dead;
        }
        case IS_IMPRISONED:
        {
            const int hero = heroCalled( s.u( code, at, 4 ) );
            return cellOf( hero ) >= 0 || cellIn( hero ) >= 0;
        }
        case PLAYS_ALIGNMENT: {
            const int player = playerFor( c, code[at++] ), of = code[at++];
            return player < PLAYERS && std::any_of( _town, _town + _towns, [&]( const Town & t ) { return where( t ).owner == player && t.type == of; } );
        }
        case PLAYS_COLOUR: {
            const int player = playerFor( c, code[at++] );
            return player == code[at++];
        }
        case IS_COMPUTER:
        case IS_HUMAN: {
            const int player = playerFor( c, code[at++] );
            return player < PLAYERS && human( player ) == ( is == IS_HUMAN );
        }
        case IS_OUT: {
            const int player = playerFor( c, code[at++] );
            return player < PLAYERS && !plays( player );
        }
        case OWNS_HERO: {
            const int player = playerFor( c, code[at++] ), hero = heroCalled( s.u( code, at, 4 ) );
            return player < PLAYERS && hero >= 0 && playerOf( hero ) == player;
        }
        case OWNS_TOWN: {
            const int player = playerFor( c, code[at++] ), town_ = townCalled( s.u( code, at, 4 ) );
            return player < PLAYERS && town_ >= 0 && where( _town[town_] ).owner == player;
        }
        default:
            return false;
        }
    }

    /* ---- what the words do ---- */
    /* a text of the map in a window; false: it is empty, or nobody reads it */
    bool World::shows( const uint32_t text, const Say::Kind kind )
    {
        uint32_t at = text;
        const uint32_t n = text ? _stage->u( _map->code, at, 2 ) : 0;
        if ( !n || me != eye )
            return false;
        say->kind = kind;
        say->poor = false;
        say->rows = 0;
        say->title[0] = say->left[0] = say->right[0] = 0;
        snprintf( say->text, sizeof say->text, "%.*s", static_cast<int>( n ), reinterpret_cast<const char *>( _map->code + at ) );
        _stage->shown = true;
        return true;
    }

    /* an army of a player that was not there: beside the cell; -1 */
    int World::arises( const Stack & s, const int owner, const Spot & beside )
    {
        for ( int far = 1; far < 5; ++far )
            for ( int r = beside.row - far; r <= beside.row + far; ++r )
                for ( int k = beside.column - far; k <= beside.column + far; ++k ) {
                    const Spot to{ static_cast<int16_t>( r ), static_cast<int16_t>( k ), beside.level, false };
                    if ( std::max( std::abs( r - beside.row ), std::abs( k - beside.column ) ) < far || !_ways.there( to ) || _ways.sea( to ) || _ways.held( to ) != Ways::FREE || _ways.enters( to ) || _ways.blocked( to ) )
                        continue;
                    const int i = newArmy();
                    if ( i < 0 )
                        return -1;
                    Army & a = _army[i];
                    a.stack[0] = s;
                    a.at = to;
                    a.owner = static_cast<uint8_t>( owner );
                    a.facing = 3;
                    a.there = true;
                    a.left = mostOf( a, false );
                    a.figure = static_cast<int16_t>( figure( a ) );
                    _ways.hold( to, heldBy( a ) );
                    _ways.guard( to.level );
                    stand( i );
                    return i;
                }
        return -1;
    }

    /* after a change of who is there */
    void World::changed( const uint16_t whose )
    {
        if ( whose != NONE && whose < IN_TOWN && _army[whose].there ) {
            if ( _army[whose].empty() && _army[whose].boat == 255 )
                vanish( whose, -1 );
            else {
                reshape( whose );
                stand( whose );
            }
        }
        _fog.begin();
        watch();
        ++changes;
        ++owns;
    }

    void World::owned( const Thing & t )
    {
        flags();
        _fog.begin();
        watch();
        if ( !_stage )
            return;
        /* its events of today, if they have not been */
        Beat f = {};
        f.does = Beat::LOOP;
        f.kind = h4::Event::DAWN;
        f.of = static_cast<uint32_t>( &t - _map->thing );
        if ( std::any_of( _map->event, _map->event + _map->events, [&]( const h4::Event & e ) { return e.kind == h4::Event::DAWN && e.of == f.of; } ) )
            _stage->push( f );
    }

    /* the detonator: everything that stands on the cells of those marks */
    void World::detonates( const uint32_t name )
    {
        for ( uint32_t m = 0; m < _stage->marks; ++m ) {
            const Play::Mark & k = _stage->mark[m];
            if ( !k.deletes || k.name != name )
                continue;
            for ( uint32_t i = 0; i < _map->things; ++i ) {
                Thing & t = _map->thing[i];
                const Head * const h = t.level == k.level && t.kind != A_TOWN && t.kind != ANY_TOWN ? _view->headOf( t ) : nullptr;
                const int r = k.row - t.row, c = k.column - t.column;
                if ( !h || r < 0 || c < 0 || r >= h->rows || c >= h->columns )
                    continue;
                const auto has = [&]( const uint8_t * const bits, const int at ) { return bits[at >> 3] >> ( at & 7 ) & 1; };
                if ( has( h->flats(), c * h->rows + r ) || ( h->foot & TRIGGERS && ( has( h->steps(), c * h->rows + r ) || Ways::enters( t, *h, { k.row, k.column, k.level, false } ) ) ) || ( h->rows == 1 && h->columns == 1 ) )
                    take( t );
            }
        }
        ++changes;
    }

    /* the next action of a row; true: something is shown, or a battle is to be fought */
    bool World::acts( Beat & f )
    {
        Play & s = *_stage;
        const uint8_t * const code = _map->code;
        const Cue c = f.cue;
        uint32_t & at = f.at;
        const uint8_t is = code[at++];
        const auto u8 = [&] { return code[at++]; };
        const auto u16 = [&] { return static_cast<int>( s.u( code, at, 2 ) ); };
        const auto u32 = [&] { return s.u( code, at, 4 ); };
        const auto branch = [&] { /* where it is; then behind it */
            const uint32_t n = u32(), from = at;
            at += n;
            return from;
        };
        const auto goes = [&]( const uint32_t from, const int left ) {
            Beat g = {};
            g.does = Beat::ITEMS;
            g.at = from;
            g.left = static_cast<uint16_t>( left );
            g.cue = c;
            s.push( g );
        };
        const auto text = [&] {
            const uint32_t from = at, n = static_cast<uint32_t>( u16() );
            at += n + 1;
            return from;
        };
        const auto row = [&]( const uint32_t speaks, const bool has ) { /* the actions of a seq or a text, before that is shown */
            const uint32_t n = u32(), from = at;
            at += n;
            if ( has ) {
                Beat g = {};
                g.does = Beat::SPEAKS;
                g.at = speaks;
                g.cue = c;
                s.push( g );
                say->icons = 0;
            }
            uint32_t k = from;
            const uint32_t many = s.u( code, k, 2 );
            if ( many )
                goes( k, static_cast<int>( many ) );
        };
        const auto heroName = [this]( const int hero ) { return _map->hero[hero].name[0] ? _map->hero[hero].name : "a hero"; };
        /* a hero's bonus, for ever or till the next battle */
        const auto bonus = [&]( const int sign ) {
            const int hero = heroFor( c, u8() ), n = sign * u16();
            ++at;
            return hero < 0 ? std::pair<int, int>{ -1, 0 } : std::pair<int, int>{ hero, n };
        };
        switch ( is ) {
        case SEQ:
            row( 0, false );
            break;
        case IF: {
            const bool yes = conditionOf( at, c );
            const uint32_t a = branch(), b = branch();
            goes( yes ? a : b, 1 );
            break;
        }
        case TEXT: {
            const uint32_t t = text();
            row( t, true );
            break;
        }
        case ASK: {
            const uint32_t t = text();
            s.yes = branch();
            s.no = branch();
            say->icons = 0;
            if ( !shows( t, Say::ASKS ) ) {
                goes( s.yes, 1 );
                break;
            }
            s.waits = true;
            return true;
        }
        case SKIRMISH: {
            const uint16_t whose = armyFor( c, u8() );
            const int band = u16();
            const uint32_t yes = branch(), no = branch();
            Stack foes[STACKS];
            memcpy( foes, _map->band[band].stack, sizeof foes );
            if ( whose == NONE || whose >= IN_TOWN || !_army[whose].there || strength( _army[whose].stack ) <= 0 || strength( foes ) <= 0 || _walks ) {
                goes( strength( foes ) > 0 && whose != NONE && whose < IN_TOWN && !_army[whose].there ? no : yes, 1 );
                break;
            }
            memcpy( s.foes, foes, sizeof foes );
            Beat g = {};
            g.does = Beat::FIGHTS;
            g.at = yes;
            g.i = no;
            g.cue = c;
            s.push( g );
            if ( chosen != whose )
                choose( whose );
            _against = A_SCRIPT;
            s.heralded = s.won = false;
            s.shown = true;
            return true;
        }
        case NO_OP:
            break;
        case REM_EVENT:
            for ( int i = s.frames; i--; )
                if ( s.frame[i].does == Beat::HAPPENS || s.frame[i].does == Beat::ASKED ) {
                    s.frame[i].never = true;
                    break;
                }
            break;
        case REM_THIS:
            if ( c.thing != NOWHERE && c.thing != h4::Event::ALL ) {
                Thing & t = _map->thing[c.thing];
                if ( t.kind != GONE && townOf( t ) < 0 )
                    take( t );
            }
            else if ( c.own < IN_TOWN && _army[c.own].there )
                vanish( c.own, -1 ), changed( NONE );
            break;
        case DETONATE:
            detonates( u32() );
            break;
        case GOSUB: {
            Beat g = {};
            g.does = Beat::LOOP;
            g.kind = h4::Event::CALLED;
            g.name = u32();
            g.of = h4::Event::ALL;
            g.cue = c;
            s.push( g );
            break;
        }
        case SET_NUM: {
            const uint32_t name = u32();
            s.set( name, numberOf( at, c ) );
            break;
        }
        case SET_BOOL: {
            const uint32_t name = u32();
            s.set( name, conditionOf( at, c ) );
            break;
        }
        case WIN:
            if ( const int p = playerFor( c, u8() ); p < PLAYERS && eye < PLAYERS ) {
                if ( human( p ) )
                    looks( p );
                ending = human( p ) ? WON : LOST;
            }
            break;
        case LOSE:
            if ( const int p = playerFor( c, u8() ); p < PLAYERS && plays( p ) ) {
                falls( p );
                flags();
                ends();
            }
            break;
        case SWITCH_OFF:
        case SWITCH_ON:
            ++at;
            _usual = is == SWITCH_ON;
            break;
        case VC_TEXT:
        case LC_TEXT:
        case V_MSG:
        case L_MSG:
        case NO_VC_TEXT:
        case NO_LC_TEXT:
        case NO_V_MSG:
        case NO_L_MSG: {
            const int p = playerFor( c, u8() );
            const uint32_t t = is < NO_VC_TEXT ? text() : 0;
            if ( p < PLAYERS )
                s.memo.texts[p][( is - VC_TEXT ) & 3] = t;
            break;
        }
        case GIVE_CREATURE:
        case TAKE_CREATURE: {
            const uint16_t whose = armyFor( c, u8() );
            const int what = u16();
            int n = u16();
            Stack * const k = stacksOf( whose );
            if ( !k || what >= _creatures || !n )
                break;
            Stack( &all )[STACKS] = *reinterpret_cast<Stack( * )[STACKS]>( k );
            if ( is == GIVE_CREATURE ) {
                const Stack more_{ static_cast<uint16_t>( what ), static_cast<uint16_t>( n ) };
                if ( !into( all, more_.what, n ) ) { /* no room: they stand beside it */
                    if ( whose >= IN_TOWN || _army[whose].boat != 255 || !human( _army[whose].owner ) || arises( more_, _army[whose].owner, _army[whose].at ) < 0 )
                        break;
                }
            }
            else {
                const int all_ = n;
                for ( Stack & x : all )
                    if ( x.what == what && n ) {
                        const int gone = std::min<int>( x.many, n );
                        n -= gone;
                        x.many = static_cast<uint16_t>( x.many - gone );
                        if ( !x.many )
                            x = { NONE, 0 };
                    }
                if ( strength( all ) <= 0 && whose < IN_TOWN && n != all_ ) /* nobody loses an army like this: one stays */
                    into( all, static_cast<uint16_t>( what ), 1 ), ++n;
                n = n - all_;
                if ( !n )
                    break;
            }
            char words_[48];
            snprintf( words_, sizeof words_, "%s%d %s", n > 0 ? "" : "-", std::abs( n ), std::abs( n ) == 1 && _creature[what].one[0] ? _creature[what].one : _creature[what].name );
            icon( Say::CREATURE, Store::hash( _creature[what].word, static_cast<uint32_t>( strlen( _creature[what].word ) ) ), words_ );
            changed( whose );
            break;
        }
        case GIVE_MATERIAL:
        case TAKE_MATERIAL: {
            const int p = playerFor( c, u8() );
            for ( int m = 0; m < MATERIALS; ++m )
                if ( int32_t n = static_cast<int32_t>( u32() ); n && p < PLAYERS ) {
                    n = is == GIVE_MATERIAL ? n : -std::min( n, funds[p][m] );
                    gain( p, m, n );
                    if ( n )
                        iconOf( m, n );
                }
            break;
        }
        case GIVE_ARTIFACT:
        case TAKE_ARTIFACT: {
            const int target = u8();
            const uint16_t whose = target ? armyFor( c, target - 1 ) : c.own;
            for ( int n = u16(); n--; ) {
                const int number = u16(), what = relicNumbered( number, u16() );
                if ( whose == NONE || whose & IN_BAND || what < 0 || !stacksOf( whose ) )
                    continue;
                const uint16_t to = whose & IN_TOWN ? static_cast<uint16_t>( OF_TOWN | ( whose & ~IN_TOWN ) ) : whose;
                const Stack * const s = whose & IN_TOWN ? _town[whose & ~IN_TOWN].stack : _army[whose].stack;
                if ( is == GIVE_ARTIFACT )
                    give( what, to );
                else if ( Gift * const g = std::find_if( _gift, _gift + _gifts, [&]( const Gift & x ) { return x.relic == what && carries( to, s, x ); } ); g < _gift + _gifts ) {
                    const uint16_t had = g->of;
                    *g = _gift[--_gifts];
                    if ( ( had & OF_ALL ) == OF_HERO )
                        counts( had & OF_WHO );
                    char name[56];
                    nameOf( what, false, name, sizeof name );
                    pictureOf( what, name );
                }
            }
            break;
        }
        case CHANGE_OWNER: {
            const int to = std::min<int>( u8(), NOBODY );
            if ( c.thing != NOWHERE && c.thing != h4::Event::ALL ) {
                Thing & t = _map->thing[c.thing];
                if ( t.owner != to && t.kind != GONE ) {
                    t.owner = static_cast<uint8_t>( to );
                    passes();
                    owned( t );
                }
            }
            else if ( c.own < IN_TOWN && _army[c.own].there && _army[c.own].owner != to ) {
                Army & a = _army[c.own];
                a.owner = static_cast<uint8_t>( to );
                if ( chosen == c.own && to != me )
                    choose( -1 );
                _ways.hold( a.at, heldBy( a ) );
                _ways.guard( a.at.level );
                a.figure = -1;
                changed( c.own );
            }
            break;
        }
        case BUILD: {
            const int b = u8(), t = c.thing < _map->things ? townOf( _map->thing[c.thing] ) : -1;
            if ( t >= 0 && b < BUILDINGS && !( _town[t].built >> b & 1 ) && wordOf( _town[t].type, b ) )
                add( _town[t], b );
            break;
        }
        case MORE_MORALE:
        case LESS_MORALE:
        case MORE_LUCK:
        case LESS_LUCK: {
            const int target = u8(), n = is == MORE_MORALE || is == MORE_LUCK ? static_cast<int8_t>( u8() ) : -static_cast<int8_t>( u8() );
            const uint16_t whose = target ? armyFor( c, target - 1 ) : c.own;
            if ( whose < IN_TOWN && _army[whose].there ) {
                int8_t & to = is <= LESS_MORALE ? _march[whose].morale : _march[whose].luck;
                to = static_cast<int8_t>( std::clamp( to + n, -10, 10 ) );
                iconOf( is <= LESS_MORALE ? n < 0 ? "bad_morale" : "good_morale" : n < 0 ? "bad_luck" : "good_luck", n, is <= LESS_MORALE ? kept::MORALE : kept::LUCK );
            }
            break;
        }
        case GIVE_SKILL:
        case INC_SKILL: {
            const int hero = heroFor( c, u8() ), what = u8(), n = u8();
            if ( hero < 0 || what >= skill::SKILLS )
                break;
            uint8_t( &has )[skill::SKILLS] = _map->hero[hero].skill;
            const int to = std::min( is == GIVE_SKILL ? n : has[what] + n, skill::MOST );
            if ( !has[skill::familyOf( what )] && skill::families( has ) >= skill::MOST )
                break;
            for ( int guard = 0; has[what] < to && guard < 60; ++guard ) { /* what it needs for that comes first */
                int k = what, well = has[what] + 1;
                for ( uint8_t need, by; skill::lacks( has, k, well, need, by ) && guard < 60; ++guard )
                    k = need, well = has[need] + 1;
                learnSkill( hero, k, me == eye );
                char name[48], whose[60];
                nameOfSkill( k, name, sizeof name );
                snprintf( whose, sizeof whose, "%.20s: %.32s", heroName( hero ), name );
                icon( static_cast<Say::Set>( Say::SKILL + skill::familyOf( k ) ), Store::hash( skill::WORD[k], static_cast<uint32_t>( strlen( skill::WORD[k] ) ) ), whose );
            }
            break;
        }
        case GIVE_SPELL: {
            const int hero = heroFor( c, u8() ), what = u16();
            if ( hero < 0 || what >= _spells )
                break;
            uint8_t & to = _deeds[hero].known[what >> 3];
            to = static_cast<uint8_t>( to | 1 << ( what & 7 ) );
            const Told t = told( what );
            icon( static_cast<Say::Set>( Say::SPELL + t.school ), t.icon, t.name );
            break;
        }
        case INC_EXP:
        case INC_LEVEL: {
            const int hero = heroFor( c, u8() );
            const uint32_t n = is == INC_EXP ? u32() : u8();
            if ( hero < 0 )
                break;
            const uint32_t has = _deeds[hero].experience, to = is == INC_EXP ? has + n : h4::needs( std::min( earned( hero ) + static_cast<int>( n ), skill::LAST_LEVEL ) );
            if ( to > has )
                learn( hero, to - has );
            break;
        }
        case MORE_DAMAGE:
        case LESS_DAMAGE:
            if ( const auto [hero, n] = bonus( is == MORE_DAMAGE ? 1 : -1 ); hero >= 0 ) {
                _deeds[hero].attack = static_cast<int8_t>( std::clamp( _deeds[hero].attack + n, -120, 120 ) );
                iconOf( "damage", n, kept::DAMAGE, heroName( hero ) );
            }
            break;
        case MORE_HEALTH:
        case LESS_HEALTH:
            if ( const auto [hero, n] = bonus( is == MORE_HEALTH ? 1 : -1 ); hero >= 0 ) {
                _deeds[hero].body = static_cast<int16_t>( std::clamp( _deeds[hero].body + n, -90, 9999 ) );
                iconOf( "hit_points", n, kept::HEALTH, heroName( hero ) );
            }
            break;
        case MORE_POINTS:
        case LESS_POINTS:
            if ( const auto [hero, n] = bonus( is == MORE_POINTS ? 1 : -1 ); hero >= 0 ) {
                _deeds[hero].more = static_cast<int16_t>( std::clamp( _deeds[hero].more + n, -9999, 9999 ) );
                _deeds[hero].points = static_cast<int16_t>( std::max( 0, _deeds[hero].points + n ) );
                iconOf( "spell_points", n, kept::POINTS, heroName( hero ) );
            }
            break;
        case MORE_SPEED:
        case LESS_SPEED:
            if ( const auto [hero, n] = bonus( is == MORE_SPEED ? 1 : -1 ); hero >= 0 ) {
                _deeds[hero].speed = static_cast<int8_t>( std::clamp( _deeds[hero].speed + n, -20, 120 ) );
                iconOf( "speed", n, kept::QUICK, heroName( hero ) );
            }
            break;
        case FILL_POINTS:
        case DRAIN_POINTS: {
            const int hero = heroFor( c, u8() ), n = is == FILL_POINTS ? u16() : -u16();
            if ( hero < 0 )
                break;
            _deeds[hero].points = static_cast<int16_t>( std::clamp( _deeds[hero].points + n, 0, 30000 ) );
            iconOf( "spell_points", n, kept::POINTS, heroName( hero ) );
            break;
        }
        case INC_MOVE: {
            const uint16_t whose = armyFor( c, u8() );
            const int n = u8();
            if ( whose < IN_TOWN && _army[whose].there ) {
                _army[whose].left += n * 100;
                iconOf( "movement", n, kept::MOVEMENT );
            }
            break;
        }
        case MORE_PEOPLE:
        case LESS_PEOPLE: {
            const int d = u8(), n = u16(), t = c.thing < _map->things ? townOf( _map->thing[c.thing] ) : -1;
            if ( t >= 0 && d < DWELLINGS && _town[t].built >> ( DWELLING + d ) & 1 )
                _town[t].pool[d] = is == MORE_PEOPLE ? _town[t].pool[d] + 700u * static_cast<uint32_t>( n ) : _town[t].pool[d] - std::min( _town[t].pool[d], 700u * static_cast<uint32_t>( n ) );
            break;
        }
        default:
            s.frames = 0; /* there is no such word */
            ++tale.circles;
        }
        return false;
    }

    /* ---- when it happens ---- */
    bool World::allows( const h4::Event & e, const int owner ) const
    {
        return e.players >> std::min<int>( owner, NOBODY ) & 1 && ( owner >= PLAYERS || e.who & ( human( owner ) ? 1 : 2 ) );
    }
    bool World::happens( const uint32_t i, const Beat & f, Cue & c )
    {
        const h4::Event & e = _map->event[i];
        const uint8_t ran = _stage->ran[i];
        if ( e.kind != f.kind || ran & REMOVED || ( ran & ORPHAN && e.kind != h4::Event::LOSES ) )
            return false;
        c = f.cue;
        if ( e.kind >= h4::Event::BEGINS )
            return e.of == f.of && e.hero == f.hero && allows( e, c.player );
        if ( ( e.kind == h4::Event::CALLED || e.kind == h4::Event::PLACED ) && e.name != f.name )
            return false;
        if ( e.kind == h4::Event::PLACED )
            return allows( e, me );
        if ( e.kind == h4::Event::DAWN && day != e.first && ( day < e.first || !e.every || ( day - e.first ) % e.every ) )
            return false;
        if ( e.of == h4::Event::ALL )
            return e.kind != h4::Event::DAWN || ( f.of == h4::Event::ALL && allows( e, me ) );
        if ( ( f.of != h4::Event::ALL && e.of != f.of ) || ( e.kind == h4::Event::DAWN && ran & TODAY_ ) || !holder( e, c ) )
            return false;
        if ( ( e.kind == h4::Event::DAWN || ( e.kind == h4::Event::STEADY && e.turn ) ) && c.player != me && c.player < PLAYERS )
            return false;
        return allows( e, c.player );
    }

    bool World::busy() const
    {
        const Play * const s = _stage;
        if ( !s )
            return false;
        if ( _against != PEACE )
            return s->frames && s->frame[s->frames - 1].does != Beat::FIGHTS;
        return s->frames || s->memo.dawn || s->memo.steady;
    }
    bool World::acting() const
    {
        return _stage && _stage->frames;
    }

    bool World::stir()
    {
        if ( !_stage )
            return false;
        Play & s = *_stage;
        say->kind = Say::NOTHING;
        s.waits = false;
        if ( me != eye )
            say->icons = 0;
        for ( int guard = 0; guard < 20000; ++guard ) {
            if ( ending != GOES_ON ) {
                s.frames = 0;
                s.memo.dawn = s.memo.steady = false;
                return false;
            }
            if ( !( guard & 255 ) )
                h3::alive();
            if ( !s.frames ) {
                if ( _against != PEACE || ( !s.memo.dawn && !s.memo.steady ) )
                    return false;
                Beat f = {};
                f.does = Beat::LOOP;
                f.of = h4::Event::ALL;
                f.cue = { NONE, NONE, NONE, NOBODY, NOBODY, false, NOWHERE };
                if ( s.memo.dawn ) { /* then those that happen again and again */
                    s.memo.dawn = false;
                    s.memo.steady = true;
                    f.kind = h4::Event::DAWN;
                }
                else {
                    s.memo.steady = false;
                    f.kind = h4::Event::STEADY;
                }
                s.push( f );
                continue;
            }
            Beat & f = s.frame[s.frames - 1];
            switch ( f.does ) {
            case Beat::LOOP: {
                Cue c;
                while ( f.i < _map->events && !happens( f.i, f, c ) )
                    ++f.i;
                if ( f.i >= _map->events ) {
                    --s.frames;
                    break;
                }
                Beat g = {};
                g.does = Beat::HAPPENS;
                g.i = f.i++;
                g.kind = f.kind;
                g.cue = c;
                s.ran[g.i] = static_cast<uint8_t>( s.ran[g.i] | TODAY_ );
                s.push( g );
                break;
            }
            case Beat::HAPPENS: {
                const h4::Event & e = _map->event[f.i];
                if ( f.phase == 0 ) {
                    f.phase = 1;
                    ++tale.events;
                    if ( e.head ) {
                        uint32_t at = e.head;
                        at += s.u( _map->code, at, 2 ) + 1;
                        say->icons = 0;
                        for ( int m = 0; m < MATERIALS; ++m )
                            if ( const int32_t n = static_cast<int32_t>( s.u( _map->code, at, 4 ) ); n && me < PLAYERS ) {
                                gain( me, m, n );
                                iconOf( m, n );
                            }
                        if ( shows( e.head, Say::TELLS ) )
                            return true;
                    }
                }
                else if ( f.phase == 1 ) {
                    f.phase = 2;
                    if ( e.at ) {
                        Beat g = {};
                        g.does = Beat::ITEMS;
                        g.at = e.at;
                        g.left = 1;
                        g.cue = f.cue;
                        s.push( g );
                    }
                }
                else {
                    if ( f.never )
                        s.ran[f.i] = static_cast<uint8_t>( s.ran[f.i] | REMOVED );
                    if ( e.kind != h4::Event::STEADY && e.kind != h4::Event::CALLED )
                        s.memo.steady = true;
                    --s.frames;
                }
                break;
            }
            case Beat::ITEMS:
                if ( !f.left ) {
                    --s.frames;
                    break;
                }
                --f.left;
                if ( acts( f ) )
                    return true;
                break;
            case Beat::SPEAKS: {
                const uint32_t text = f.at;
                --s.frames;
                if ( shows( text, Say::TELLS ) )
                    return true;
                say->icons = 0;
                break;
            }
            case Beat::FIGHTS:
                if ( _against != PEACE )
                    return true;
                f.does = Beat::ITEMS;
                f.at = s.won ? f.at : f.i;
                f.left = 1;
                break;
            case Beat::ASKED:
                if ( quest( f ) )
                    return true;
                break;
            }
        }
        s.frames = 0; /* it runs in a circle */
        ++tale.circles;
        return false;
    }
    /* what answer() is told while a script asks; false: none does */
    bool World::replies( const int choice )
    {
        if ( !_stage || !_stage->waits )
            return false;
        Play & s = *_stage;
        s.waits = false;
        say->kind = Say::NOTHING;
        Beat & f = s.frame[s.frames - 1];
        if ( f.does == Beat::ASKED ) {
            f.phase = choice > 0 ? 4 : 6;
            return true;
        }
        Beat g = {};
        g.does = Beat::ITEMS;
        g.at = choice > 0 ? s.yes : s.no;
        g.left = 1;
        g.cue = f.cue;
        s.push( g );
        return true;
    }

    /* the morning of a player */
    void World::dawns()
    {
        if ( !_stage )
            return;
        for ( uint32_t i = 0; i < _map->events; ++i )
            if ( !( _map->event[i].of == h4::Event::ALL ) && day != _stage->memo.dawned )
                _stage->ran[i] = static_cast<uint8_t>( _stage->ran[i] & ~TODAY_ );
        _stage->memo.dawned = day;
        _stage->memo.dawn = _map->events != 0;
    }
    /* those that happen again and again do now */
    void World::settlesDown()
    {
        if ( _stage && _map->events )
            _stage->memo.steady = true;
    }

    /* who has events there, before a battle, after it or at a visit */
    void World::calls( const uint8_t kind, const uint32_t of, const uint16_t hero, const Cue & c )
    {
        const auto has = [&]( const h4::Event & e ) { return e.kind == kind && e.hero == hero && ( hero != NONE || e.of == of ); };
        const h4::Event * const e = std::find_if( _map->event, _map->event + _map->events, has );
        if ( !_stage || e == _map->event + _map->events )
            return;
        Beat f = {};
        f.does = Beat::LOOP;
        f.kind = kind;
        f.of = e->of;
        f.hero = hero;
        f.cue = c;
        f.cue.hero = hero;
        _stage->push( f );
    }
    /* the chosen army is at a place of its player: */
    void World::comes( const Thing & t )
    {
        const uint32_t of = static_cast<uint32_t>( &t - _map->thing );
        h4::Event e = {};
        e.of = of;
        e.hero = NONE;
        Cue c;
        if ( !_map->events || !holder( e, c ) )
            return;
        c.other = static_cast<uint16_t>( chosen );
        c.foe = static_cast<uint8_t>( me );
        calls( h4::Event::ENTERS, of, NONE, c );
        settlesDown();
    }

    bool World::heralds()
    {
        if ( _against == PEACE || !_stage )
            return false;
        Play & s = *_stage;
        if ( s.heralded ) { /* one of them may be gone by its own script */
            if ( chosen < 0 || ( _against == AN_ARMY && ( met < 0 || !_army[met].there || _army[met].empty() ) ) ) {
                spare();
                return true;
            }
            return busy();
        }
        s.heralded = true;
        h4::Event e = {};
        e.hero = NONE;
        e.of = OF_ARMY | static_cast<uint32_t>( chosen );
        s.side[0] = s.side[1] = { { NONE, NONE, NONE, NOBODY, NOBODY, false, NOWHERE }, NOWHERE, {} };
        holder( e, s.side[0].cue );
        s.side[0].of = e.of;
        if ( _against == AN_ARMY )
            e.of = OF_ARMY | static_cast<uint32_t>( met );
        else if ( const Thing * const t = _against == A_SCRIPT ? nullptr : thingAt( entered ) )
            e.of = static_cast<uint32_t>( t - _map->thing );
        if ( _against != A_SCRIPT ) {
            holder( e, s.side[1].cue );
            s.side[1].of = e.of;
        }
        for ( int k = 0; k < 2; ++k ) {
            Play::Side & a = s.side[k];
            a.cue.other = s.side[1 - k].cue.own;
            a.cue.foe = s.side[1 - k].cue.player;
            const Stack * const is = stacksOf( a.cue.own );
            for ( int i = 0; i < STACKS; ++i )
                a.hero[i] = is && is[i].what != NONE && is[i].what & HERO && !_deeds[is[i].what & ~HERO].dead ? static_cast<uint16_t>( is[i].what & ~HERO ) : static_cast<uint16_t>( NONE );
        }
        if ( _map->events )
            for ( int k = 2; k--; ) {
                for ( const uint16_t h : s.side[k].hero )
                    if ( h != NONE )
                        calls( h4::Event::BEGINS, NOWHERE, h, s.side[k].cue );
                if ( s.side[k].of != NOWHERE )
                    calls( h4::Event::BEGINS, s.side[k].of, NONE, s.side[k].cue );
            }
        return busy();
    }
    /* the battle that was heralded is over; -1: nobody has won */
    void World::settled( const int won, const bool script )
    {
        if ( !_stage )
            return;
        Play & s = *_stage;
        if ( s.heralded && _map->events )
            for ( int k = 2; k--; ) {
                const uint8_t kind = won == k ? h4::Event::WINS : h4::Event::LOSES;
                for ( const uint16_t h : s.side[k].hero )
                    if ( h != NONE && ( won == k ) == !_deeds[h].dead )
                        calls( kind, NOWHERE, h, s.side[k].cue );
                if ( s.side[k].of != NOWHERE )
                    calls( kind, s.side[k].of, NONE, s.side[k].cue );
            }
        s.heralded = false;
        if ( script )
            s.won = won == 0;
        settlesDown();
    }
    void World::spare()
    {
        _against = PEACE;
        if ( _stage )
            _stage->heralded = false;
    }
    /* that army is no more; forever: and there is another one in its place */
    void World::orphans( const int army, const bool forever )
    {
        for ( uint32_t i = 0; _stage && i < _map->events; ++i )
            if ( _map->event[i].of == ( OF_ARMY | static_cast<uint32_t>( army ) ) && _map->event[i].hero == NONE )
                _stage->ran[i] = static_cast<uint8_t>( _stage->ran[i] | ( forever ? REMOVED : ORPHAN ) );
    }
    Stack ( &World::foes() )[STACKS]
    {
        return _stage->foes;
    }

    void World::rouse( const uint32_t i )
    {
        const h4::Event & e = _map->event[i];
        Beat f = {};
        f.does = Beat::HAPPENS;
        f.i = i;
        f.kind = e.kind;
        f.cue = { static_cast<uint16_t>( chosen ), NONE, NONE, static_cast<uint8_t>( me ), NOBODY, false, NOWHERE };
        if ( e.of != h4::Event::ALL && !holder( e, f.cue ) )
            return;
        if ( e.of != h4::Event::ALL && chosen >= 0 )
            f.cue.other = static_cast<uint16_t>( chosen ), f.cue.foe = static_cast<uint8_t>( me );
        _stage->push( f );
    }
    /* what is told at the end; false: the map says nothing */
    bool World::farewell( char * const to, const uint32_t room ) const
    {
        const uint32_t text = _stage && eye < PLAYERS && ending != GOES_ON ? _stage->memo.texts[eye][ending == WON ? 2 : 3] : 0;
        uint32_t at = text;
        const uint32_t n = text ? _stage->u( _map->code, at, 2 ) : 0;
        if ( n )
            snprintf( to, room, "%.*s", static_cast<int>( n ), reinterpret_cast<const char *>( _map->code + at ) );
        return n != 0;
    }

    bool World::goal( const bool loses, char * const to, const uint32_t room ) const
    {
        uint32_t at = _stage && eye < PLAYERS ? _stage->memo.texts[eye][loses] : 0;
        const uint32_t n = at ? _stage->u( _map->code, at, 2 ) : 0;
        if ( n )
            snprintf( to, room, "%.*s", static_cast<int>( n ), reinterpret_cast<const char *>( _map->code + at ) );
        return n != 0;
    }

    /* ---- marks on the ground ---- */
    bool World::marked( const Spot & at, uint32_t * const which ) const
    {
        for ( uint32_t i = 0; _stage && i < _stage->marks; ++i ) {
            const Play::Mark & m = _stage->mark[i];
            if ( m.deletes || m.level != at.level || at.row < m.row || at.column < m.column || at.row >= m.row + m.rows || at.column >= m.column + m.columns || _map->thing[m.thing].kind == GONE )
                continue;
            for ( uint32_t k = 0; k < _map->events; ++k )
                if ( const h4::Event & e = _map->event[k]; e.kind == h4::Event::PLACED && e.name == m.name && !( _stage->ran[k] & REMOVED ) && allows( e, me ) ) {
                    if ( which )
                        *which = i;
                    return true;
                }
        }
        return false;
    }
    /* the chosen army has stopped there; goesOn: it wanted to go further */
    void World::treads( const bool goesOn )
    {
        uint32_t i = 0;
        if ( !_stage || chosen < 0 )
            return;
        _stage->cut = -1;
        if ( me >= PLAYERS || !marked( _army[chosen].at, &i ) )
            return;
        placed( _stage->mark[i].name, _stage->mark[i].thing );
        _stage->shown = false;
        if ( goesOn )
            _stage->cut = chosen;
    }
    void World::placed( const uint32_t name, const uint32_t thing )
    {
        Beat f = {};
        f.does = Beat::LOOP;
        f.kind = h4::Event::PLACED;
        f.name = name;
        f.of = h4::Event::ALL;
        f.cue = { static_cast<uint16_t>( chosen ), NONE, NONE, static_cast<uint8_t>( me ), NOBODY, false, thing };
        _stage->push( f );
    }
    /* it goes on by itself when nothing was to be seen */
    bool World::resumes( const uint32_t ms )
    {
        if ( !_stage || _stage->cut < 0 )
            return false;
        const int army = _stage->cut;
        _stage->cut = -1;
        return !_stage->shown && army == chosen && _army[army].there && _against == PEACE && ending == GOES_ON && go( ms );
    }

    /* ---- quests ---- */
    const Quest * World::questOf( const uint32_t thing ) const
    {
        const Quest * const q = std::find_if( _map->quest, _map->quest + _map->quests, [thing]( const Quest & x ) { return x.of == thing; } );
        return q < _map->quest + _map->quests ? q : nullptr;
    }
    /* whether the army has what is asked for there */
    bool World::meets( const Quest & q, const int army )
    {
        uint32_t at = q.asks;
        const Cue c = { static_cast<uint16_t>( army ), NONE, NONE, _army[army].owner, NOBODY, false, q.of };
        return _army[army].owner < PLAYERS && conditionOf( at, c );
    }
    /* the gates that let the army through stand open to it */
    void World::gates( const int army )
    {
        for ( uint32_t i = 0; i < _map->quests; ++i ) {
            Thing & t = _map->thing[_map->quest[i].of];
            const Place * const p = _map->placeOf( t );
            if ( !p || KIND[p->kind].is != IS_QUEST_GATE || t.kind == GONE )
                continue;
            opens( t, _state[p - _map->place], meets( _map->quest[i], army ) );
        }
    }
    void World::opens( Thing & t, State & s, const bool open )
    {
        if ( t.kind == GONE || open == ( t.kind == A_WAY ) )
            return;
        if ( open )
            s.left = t.kind;
        t.kind = open ? A_WAY : s.left;
        ++owns; /* the small map shows where one can go */
        const Head * const h = _view->headOf( t );
        if ( h )
            _ways.renew( t, *h, *_view );
    }
    void World::questVisit()
    {
        Beat f = {};
        f.does = Beat::ASKED;
        f.of = _map->place[_at].thing;
        f.i = static_cast<uint32_t>( _at );
        f.cue = { static_cast<uint16_t>( chosen ), NONE, NONE, static_cast<uint8_t>( me ), NOBODY, false, f.of };
        _stage->push( f );
        _at = -1; /* what is answered is not for the place */
    }
    /* the next step of a visit; true: something is shown */
    bool World::quest( Beat & f )
    {
        Play & s = *_stage;
        const Quest * const q = questOf( f.of );
        State & is = _state[f.i];
        const Is kind = KIND[_map->place[f.i].kind].is;
        const uint16_t been = static_cast<uint16_t>( 1 << me ), done = static_cast<uint16_t>( DONE_ << me );
        const auto runs = [&]( const uint32_t at ) {
            Beat g = {};
            g.does = Beat::ITEMS;
            g.at = at;
            g.left = 1;
            g.cue = f.cue;
            if ( at )
                s.push( g );
        };
        const auto tells_ = [&]( const uint32_t text, const Say::Kind how ) {
            say->icons = 0;
            if ( !shows( text, how ) )
                return false;
            uint32_t at = q->name;
            const uint32_t n = at ? s.u( _map->code, at, 2 ) : 0;
            snprintf( say->title, sizeof say->title, "%.*s", static_cast<int>( n ), n ? reinterpret_cast<const char *>( _map->code + at ) : "" );
            return true;
        };
        if ( !q || chosen < 0 || f.cue.own != chosen ) {
            --s.frames;
            return false;
        }
        switch ( f.phase ) {
        case 0:
            f.phase = 1;
            if ( !( is.kind & NO_VISIT ) )
                runs( q->visit );
            return false;
        case 1:
            if ( f.never )
                is.kind = static_cast<uint8_t>( is.kind | NO_VISIT );
            f.never = false;
            f.phase = 2;
            if ( !( is.many & been ) ) {
                is.many = static_cast<uint16_t>( is.many | been );
                f.left = 1; /* nothing is said when it is not done yet */
                return tells_( q->offer, Say::TELLS );
            }
            if ( is.many & done ) {
                f.phase = 6;
                return tells_( q->over, Say::TELLS );
            }
            return false;
        case 2:
            f.phase = 3;
            if ( meets( *q, chosen ) )
                return false;
            f.phase = 6;
            return !f.left && tells_( q->still, Say::TELLS );
        case 3:
            f.phase = 4;
            if ( tells_( q->question, Say::ASKS ) ) {
                s.waits = true;
                return true;
            }
            return false;
        case 4:
            f.phase = 5;
            runs( q->done );
            return false;
        case 5: {
            f.phase = 6;
            is.many = static_cast<uint16_t>( is.many | done );
            ++tale.quests;
            if ( me < PLAYERS )
                ++fame[me].quests;
            if ( kind == IS_QUEST_GUARD )
                unchain( static_cast<int>( f.i ) );
            return false;
        }
        default:
            --s.frames;
            settlesDown();
            return false;
        }
    }
    bool World::questDone( const uint32_t place ) const
    {
        return _state[place].many >> 8 >> me & 1;
    }

    /* who was in a prison: with the army, or beside it */
    void World::frees( const int place )
    {
        const Place & p = _map->place[place];
        const int hero = static_cast<int>( p.text );
        const uint16_t is = static_cast<uint16_t>( HERO | hero );
        tells( "Initial" );
        put( "%hero_name", _map->hero[hero].name[0] ? _map->hero[hero].name : "a hero" );
        const Spot at = _army[chosen].at;
        if ( !into( _army[chosen].stack, is, 1 ) && arises( { is, 1 }, me, at ) < 0 )
            return tells( "Denied" );
        take( _map->thing[p.thing] );
        changed( static_cast<uint16_t>( chosen ) );
    }
}
