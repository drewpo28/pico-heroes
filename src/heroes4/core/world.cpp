/*
 * pico-heroes - see h4.h: the armies on the map, their ways and the days.
 *
 * What there is so far: armies stand, walk with the costs of the ground and stop where an object, a ship or another army is. Nobody
 * fights yet, and only one player moves. What stands on the map is in places.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "magic.h"
#include "numbers.h"
#include "skills.h"
#include "table.h"
#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace h4
{
    namespace
    {
        const char * const TOWN_WORD[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        /* what monsters of a level are worth together, 0: of any */
        const uint32_t worth[5] = { 1860, 310, 775, 1860, 4960 };
        const char * const COLOUR[PLAYERS] = { "red", "blue", "green", "orange", "purple", "teal" };
        /* whose town each class of heroes is of: a small letter for those who live by magic. Classes of no town look like the first of theirs */
        constexpr char TRADES[] = "LlOoDdCcNnMLLlllooooooDDDDdddcCcccccNNNNnLLLLLLo";
    }

    bool Army::empty() const
    {
        return std::all_of( stack, stack + STACKS, []( const Stack & s ) { return s.what == NONE; } );
    }

    uint32_t World::chance( const uint32_t below )
    {
        _chance ^= _chance << 13;
        _chance ^= _chance >> 17;
        _chance ^= _chance << 5;
        return below ? _chance % below : 0;
    }

    /* the creatures by their numbers in the maps: two rows are above them, and headings without a number stand between */
    bool World::tables( const Store & s )
    {
        Table t( s, "table.creatures" );
        if ( t.rows > 2 )
            _creature = static_cast<Creature *>( bigAlloc( ( t.rows - 2 ) * sizeof( Creature ) ) );
        if ( !_creature ) {
            lastError = t.rows > 2 ? "no memory for the creatures" : "no table of creatures";
            return false;
        }
        t.row();
        t.row();
        while ( t.row() ) {
            if ( !t.number( 5 ) )
                continue; /* a heading */
            Creature & c = _creature[_creatures++];
            c = {};
            copy( c.word, sizeof c.word, t.cell( 0 ) );
            copy( c.name, sizeof c.name, t.cell( 3 ) );
            copy( c.one, sizeof c.one, t.cell( 1 ) );
            c.health = static_cast<uint16_t>( t.number( 7 ) );
            c.least = static_cast<uint8_t>( std::min<uint32_t>( t.number( 8 ), 255 ) );
            c.most = static_cast<uint8_t>( std::min<uint32_t>( t.number( 9 ), 255 ) );
            c.attack = static_cast<uint8_t>( t.number( 10 ) );
            c.defence = static_cast<uint8_t>( t.number( 11 ) );
            c.speed = static_cast<uint8_t>( t.number( 13 ) );
            c.shots = static_cast<uint8_t>( t.number( 14 ) );
            c.points = static_cast<uint8_t>( std::min<uint32_t>( t.number( 15 ), 255 ) );
            c.mind = static_cast<uint8_t>( std::min<uint32_t>( t.number( 16 ), 255 ) );
            for ( int m = 0; m < MATERIALS; ++m )
                c.cost[m] = static_cast<uint16_t>( t.number( 18 + m ) );
            c.level = static_cast<uint8_t>( t.number( 5 ) );
            c.alignment = TOWNS;
            for ( int a = 0; a < TOWNS; ++a )
                if ( t.cell( 6 ).is( TOWN_WORD[a] ) )
                    c.alignment = static_cast<uint8_t>( a );
            c.move = static_cast<uint16_t>( t.number( 12 ) );
            c.growth = static_cast<uint8_t>( t.number( 17 ) );
            c.experience = static_cast<uint16_t>( t.number( 25 ) );
        }
        return spells( s ) && weights( s );
    }

    /* monsters by their level or their worth: of all that fit each has the same chance; a third of their worth is of another kind */
    void World::monsters( const Thing & t, Army & a )
    {
        const Band & b = _map->band[t.many];
        uint32_t least = worth[b.level] * 4 / 5, most = worth[b.level] * 6 / 5;
        if ( b.most ) {
            const uint32_t peasant = 4;
            least = b.least * peasant;
            most = b.most * peasant;
        }
        const Cell * const c = _map->cell( t.row, t.column, t.level );
        const bool water = c && ( c->ground & 31 ) == WATER;
        int value = static_cast<int>( least + chance( most - least + 1 ) );
        const auto lives = []( const Creature & k ) { return !strcasecmp( k.word, "mermaid" ) || !strcasecmp( k.word, "sea monster" ); };
        const auto pick = [&]( const int from, const int to, const int alignment, const int dearest, const int but ) {
            int is = -1;
            uint32_t n = 0;
            for ( int i = 0; i < _creatures; ++i ) {
                const Creature & k = _creature[i];
                if ( !k.experience || k.level < from || k.level > to || k.experience > dearest || i == but || ( alignment < TOWNS && k.alignment != alignment ) )
                    continue;
                if ( ( lives( k ) || !strcasecmp( k.word, "pirate" ) ) != water )
                    continue;
                if ( !chance( ++n ) )
                    is = i;
            }
            return is;
        };
        const int is = pick( b.level ? b.level : 1, b.level ? b.level : 4, b.linked, value, -1 );
        if ( is < 0 )
            return;
        const Creature & first = _creature[is];
        const bool swims = lives( first );
        const int n = std::max( 1, swims ? value / first.experience : ( 2 * value + 3 * first.experience - 1 ) / ( 3 * first.experience ) );
        a.stack[0] = { static_cast<uint16_t>( is ), static_cast<uint16_t>( n ) };
        if ( water && !swims )
            a.boat = b.linked < TOWNS ? b.linked : first.alignment;
        value -= n * first.experience;
        if ( value <= 0 || swims )
            return;
        const int other = pick( first.level - 1, first.level, first.alignment, std::min<int>( value, first.experience ), is );
        if ( other >= 0 && value / _creature[other].experience )
            a.stack[1] = { static_cast<uint16_t>( other ), static_cast<uint16_t>( value / _creature[other].experience ) };
    }

    bool World::open( Map & m, const Store & s, const uint32_t seed, const Setup & how )
    {
        close();
        _map = &m;
        setup = how;
        setup.level = std::min<uint8_t>( setup.level, 4 );
        me = 0;
        while ( me < PLAYERS - 1 && !( m.human >> me & 1 ) )
            ++me;
        if ( how.man < PLAYERS && m.playing & m.human & 1 << how.man )
            me = how.man;
        setup.persons = static_cast<uint8_t>( setup.persons & m.playing & m.human );
        if ( setup.persons ) /* the first of them begins */
            for ( me = 0; !( setup.persons >> me & 1 ); )
                ++me;
        if ( !( setup.persons & ( setup.persons - 1 ) ) )
            setup.persons = 0;
        setup.man = static_cast<uint8_t>( me );
        eye = me;
        _chance = seed * 2654435761u + 1;
        _chance = _chance ? _chance : 1;
        uint32_t most = 0;
        for ( uint32_t i = 0; i < m.things; ++i )
            most += m.thing[i].kind == ARMY || m.thing[i].kind == A_MONSTER;
        most += m.guests + SPARE;
        _room = static_cast<int>( most );
        _army = static_cast<Army *>( bigAlloc( most * sizeof( Army ) + 1 ) );
        _way = static_cast<Step *>( bigAlloc( WAY * sizeof( Step ) ) );
        _figure = static_cast<Figure *>( bigAlloc( FIGURES * sizeof( Figure ) ) );
        _march = static_cast<March *>( bigAlloc( most * sizeof( March ) + 1 ) );
        if ( _march )
            memset( static_cast<void *>( _march ), 0, most * sizeof( March ) );
        if ( !_army || !_way || !_figure || !_march || !tables( s ) ) {
            if ( _creature || !_army || !_way || !_figure || !_march )
                lastError = "no memory for the armies";
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
        /* whose towns are of what kind: the first creatures and the heroes nobody chose are of it */
        int kind[PLAYERS];
        for ( int p = 0; p < PLAYERS; ++p ) {
            kind[p] = -1;
            for ( uint32_t i = 0; i < m.things && kind[p] < 0; ++i )
                if ( const Thing & t = m.thing[i]; ( t.kind == A_TOWN || t.kind == ANY_TOWN ) && t.owner == p && t.many < TOWNS )
                    kind[p] = t.many;
            if ( kind[p] < 0 && how.kind[p] < TOWNS && m.kinds[p] >> how.kind[p] & 1 )
                kind[p] = how.kind[p];
            else
                for ( uint32_t n = 0, k = 0; k < TOWNS && kind[p] < TOWNS; ++k )
                    if ( ( kind[p] < 0 || n ) && m.kinds[p] >> k & 1 && !chance( ++n ) )
                        kind[p] = static_cast<int>( k );
        }
        towns( s, kind );
        if ( !settle( s ) ) {
            close();
            lastError = "no memory for what there is on the map, or a table is missing";
            return false;
        }
        boards();
        uint16_t * const who = static_cast<uint16_t *>( bigAlloc( m.things * sizeof( uint16_t ) + 1 ) ); /* the army each of them is now */
        if ( !who ) {
            close();
            lastError = "no memory for the armies";
            return false;
        }
        for ( uint32_t i = 0; i < m.things; ++i ) {
            Thing & t = m.thing[i];
            who[i] = NONE;
            if ( t.kind != ARMY && t.kind != A_MONSTER )
                continue;
            Army a = {};
            for ( Stack & k : a.stack )
                k = { NONE, 0 };
            a.at = { static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false };
            a.owner = t.owner < PLAYERS ? t.owner : static_cast<uint8_t>( NOBODY );
            a.boat = t.kind == ARMY && t.boat < TOWNS ? t.boat : 255;
            a.facing = static_cast<uint8_t>( chance( 2 ) ? 2 : 4 );
            a.there = true;
            a.figure = -1;
            March & will = _march[_armies];
            will.patrol = m.band[t.kind == A_MONSTER ? t.many : t.model].patrol;
            will.homeRow = a.at.row;
            will.homeColumn = a.at.column;
            if ( t.kind == A_MONSTER ) {
                monsters( t, a );
                if ( a.empty() )
                    continue; /* nobody fits: the map's picture of them stays */
                t.kind = GONE;
            }
            else {
                const Band & b = m.band[t.model];
                memcpy( a.stack, b.stack, sizeof a.stack );
                for ( uint32_t k = 0; k < m.loads; ++k )
                    if ( m.load[k].of == ( OF_BAND | t.model ) )
                        m.load[k].of = static_cast<uint16_t>( _armies );
                ready( a.stack, a.owner < PLAYERS ? kind[a.owner] : -1 );
                if ( b.more ) {
                    int of = a.owner < PLAYERS ? kind[a.owner] : -1;
                    if ( of < 0 && !a.empty() )
                        if ( const Stack & l = a.stack[leader( a )]; !( l.what & HERO ) )
                            of = _creature[l.what].alignment;
                    for ( int k = 0, n = 0; k < _creatures && of >= 0 && n < 2; ++k )
                        if ( _creature[k].level == 1 && _creature[k].alignment == of && strcasecmp( _creature[k].word, "pirate" ) )
                            if ( Stack * const free = std::find_if( a.stack, a.stack + STACKS, []( const Stack & x ) { return x.what == NONE; } ); free < a.stack + STACKS )
                                *free = { static_cast<uint16_t>( k ), std::max<uint16_t>( 1, _creature[k].growth ) }, ++n;
                }
                if ( a.empty() && a.boat == 255 )
                    continue;
            }
            who[i] = static_cast<uint16_t>( _armies );
            _army[_armies] = a;
            _army[_armies].left = mostOf( _army[_armies], a.boat != 255 );
            ++_armies;
        }
        const bool staged = stage( who );
        bigFree( who );
        const bool built = found( s, kind );
        christen( s ); /* whose class and sex are known by now */
        for ( uint32_t i = 0; i < m.heroes; ++i )
            if ( !guest( static_cast<int>( i ), false ) )
                taught( static_cast<int>( i ) );
        if ( !built || !staged ) {
            close();
            lastError = "no memory for the armies";
            return false;
        }
        if ( !laden() )
            return false;
        lands();
        bigFree( _aboard );
        _aboard = nullptr;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].empty() && _army[i].owner < PLAYERS )
                _march[i].sailor = static_cast<uint8_t>( _army[i].owner + 1 );
        hardens();
        return true;
    }
    /* there are more of those who belong to nobody, or fewer */
    void World::hardens()
    {
        const int by = setup.hard();
        const auto all = [by]( Stack ( &s )[STACKS] ) {
            for ( Stack & k : s )
                if ( k.what != NONE && !( k.what & HERO ) )
                    k.many = static_cast<uint16_t>( std::clamp<int32_t>( k.many * by / 100, 1, 65535 ) );
        };
        if ( by == 100 )
            return;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].owner >= PLAYERS )
                all( _army[i].stack );
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner >= PLAYERS )
                all( _town[i].stack );
        for ( uint32_t i = 0; i < _map->places; ++i ) /* a lair has grown by it */
            if ( const Place & p = _map->place[i]; p.guarded && p.band != NONE && KIND[p.kind].is != IS_LAIR && _map->thing[p.thing].owner >= PLAYERS )
                all( _map->band[p.band].stack );
    }

    /* what the map leaves open of an army or a garrison; kind: of whose heroes' classes, -1: any */
    void World::ready( Stack ( &s )[STACKS], const int kind )
    {
        for ( Stack & k : s )
            if ( k.what != NONE && !( k.what & HERO ) ) {
                if ( k.what >= _creatures )
                    k = { NONE, 0 };
                else if ( !k.many )
                    k.many = static_cast<uint16_t>( std::max<uint32_t>( 1, worth[std::min<int>( _creature[k.what].level, 4 )] / std::max<int>( 1, _creature[k.what].experience ) ) );
            }
            else if ( k.what != NONE ) {
                Hero & h = _map->hero[k.what & ~HERO];
                if ( h.trade >= sizeof TRADES - 1 ) {
                    const int of = kind >= 0 ? kind : static_cast<int>( chance( TOWNS ) );
                    h.trade = static_cast<uint8_t>( of == 5 ? 10 : of * 2 + static_cast<int>( chance( 2 ) ) );
                }
                if ( h.man > 1 )
                    h.man = h.who == NONE ? static_cast<uint8_t>( chance( 2 ) ) : 1;
            }
    }

    /* Who has a portrait by the map is that hero of the game: of its class and sex, and called so if the map has no name for it. The others get one of those
       of their class and sex, nobody's twice while there are others. */
    void World::christen( const Store & s )
    {
        static const char * const CLASS[] = { "knight", "priest", "lord", "mage", "death_knight", "necromancer", "thief", "sorcerer", "archer", "druid", "barbarian" };
        Table t( s, "table.heroes" );
        uint8_t * const used = _hired;
        const auto is = []( const Word & w, const uint32_t face ) { return w.n && Store::hash( w.s, w.n ) == face; };
        const auto take = [used]( const uint32_t row ) { used[row / 8] = static_cast<uint8_t>( used[row / 8] | 1 << row % 8 ); };
        for ( uint32_t i = 0; i < _map->heroes; ++i ) {
            Hero & h = _map->hero[i];
            const bool came = guest( static_cast<int>( i ), true ); /* from the map before: it looks as it did, but no other one gets its name */
            if ( !came && ( guest( static_cast<int>( i ), false ) || h.who >= sizeof PORTRAIT_FACE / sizeof *PORTRAIT_FACE ) )
                continue;
            if ( !came )
                h.face = PORTRAIT_FACE[h.who];
            t.again();
            for ( uint32_t row = 0; t.row() && row < HEROES * 8; ++row ) {
                if ( !is( t.cell( 0 ), h.face ) )
                    continue;
                take( row );
                if ( came )
                    break;
                for ( uint8_t k = 0; k < sizeof CLASS / sizeof *CLASS; ++k )
                    if ( t.cell( 3 ).is( CLASS[k] ) )
                        h.trade = k;
                h.man = t.cell( 2 ).is( "male" );
                if ( !h.name[0] )
                    copy( h.name, sizeof h.name, t.cell( 1 ) );
                break;
            }
        }
        for ( uint32_t i = 0; i < _map->heroes; ++i ) {
            Hero & h = _map->hero[i];
            if ( h.face || h.trade >= sizeof TRADES - 1 || guest( static_cast<int>( i ), false ) )
                continue;
            const char * const word = CLASS[strchr( TRADES, TRADES[h.trade] ) - TRADES]; /* the higher classes are called as the first of theirs */
            uint32_t n = 0, chosen_ = 0, row = 0;
            bool taken = true;
            for ( t.again(); t.row() && row < HEROES * 8; ++row ) {
                const bool has = used[row / 8] >> row % 8 & 1;
                if ( !t.cell( 3 ).is( word ) || !t.cell( 5 ).is( "x" ) || !t.cell( 2 ).is( h.man == 1 ? "male" : "female" ) || ( has && !taken ) )
                    continue;
                if ( taken && !has )
                    taken = false, n = 0;
                if ( chance( ++n ) )
                    continue;
                chosen_ = row;
                h.face = Store::hash( t.cell( 0 ).s, t.cell( 0 ).n );
                if ( !h.named )
                    copy( h.name, sizeof h.name, t.cell( 1 ) );
            }
            if ( n )
                take( chosen_ );
        }
    }

    /* the picture of a town is that of its walls */
    uint32_t World::walled( const Thing & t, const int walls )
    {
        static const char * const IS[TOWNS] = { "haven", "academy", "necropolis", "asylum", "preserve", "stronghold" };
        static const char * const WALLS[4] = { "village", "fort", "citadel", "castle" };
        char file[64];
        snprintf( file, sizeof file, "adv_object.castle.%s.%s%s.h4d", IS[t.many], WALLS[walls], t.boat & 4 ? " r" : "" );
        return Store::hash( file, static_cast<uint32_t>( strlen( file ) ) );
    }

    /* the towns the map leaves open: of their owner's kind, or of any. The map knows the pictures of the higher walls, too: they may be built */
    void World::towns( const Store & s, const int * const kind )
    {
        for ( uint32_t i = 0; i < _map->things; ++i ) {
            Thing & t = _map->thing[i];
            if ( t.kind != ANY_TOWN && t.kind != A_TOWN )
                continue;
            if ( t.many >= TOWNS )
                t.many = static_cast<uint16_t>( t.owner < PLAYERS && kind[t.owner] >= 0 ? kind[t.owner] : static_cast<int>( chance( TOWNS ) ) );
            for ( int walls = 3; walls >= ( t.boat & 3 ); --walls )
                if ( const uint32_t is = walled( t, walls ); s.find( is ) )
                    if ( const int k = _map->modelOf( is ); k >= 0 && walls == ( t.boat & 3 ) )
                        t.model = static_cast<uint16_t>( k );
        }
    }

    void World::close()
    {
        if ( _view ) {
            _view->rest(); /* its cache knows our pictures */
            _view->lends( nullptr, nullptr, nullptr, nullptr );
        }
        bigFree( _aboard );
        _aboard = nullptr;
        _view = nullptr;
        _ways.close();
        _fog.close();
        for ( int i = 0; _figure && i < _figures; ++i )
            for ( auto & doing : _figure[i].head )
                for ( Head * h : doing )
                    bigFree( h );
        for ( Head * h : _flag )
            bigFree( h );
        for ( auto & colour : _arrow )
            for ( Head * h : colour )
                bigFree( h );
        for ( Head *& h : _aura ) {
            bigFree( h );
            h = nullptr;
        }
        _shine = {};
        for ( void * p : { static_cast<void *>( _army ), static_cast<void *>( _creature ), static_cast<void *>( _figure ), static_cast<void *>( _way ), static_cast<void *>( _ring ), static_cast<void *>( say ),
                           static_cast<void *>( _state ), static_cast<void *>( _deeds ), static_cast<void *>( _march ), static_cast<void *>( _relic ), static_cast<void *>( _visit ), static_cast<void *>( _gift ), static_cast<void *>( _diploma ), static_cast<void *>( _word ), static_cast<void *>( _town ), static_cast<void *>( _cost ), static_cast<void *>( _hired ), static_cast<void *>( _been ), static_cast<void *>( _mind ) } )
            bigFree( p );
        pastClose();
        dismiss();
        unstage();
        _been = nullptr;
        _mind = nullptr;
        _phase = MINE;
        _kept = false;
        _outs = _sails = _held = 0;
        memset( _fallen, 0, sizeof _fallen );
        for ( Was & w : _was )
            w = { {}, -1, false };
        _sole = -1;
        ending = GOES_ON;
        tale = {};
        _army = nullptr;
        _creature = nullptr;
        _figure = nullptr;
        _way = nullptr;
        _ring = nullptr;
        say = nullptr;
        _state = nullptr;
        unsited();
        unyard();
        _deeds = nullptr;
        _march = nullptr;
        _relic = nullptr;
        _visit = nullptr;
        _gift = nullptr;
        _diploma = nullptr;
        _diplomas = 0;
        _word = nullptr;
        _visits = _gifts = 0;
        if ( _spell )
            bigFree( _spell );
        bigFree( _weight );
        _weight = nullptr;
        _tides = 0;
        _spell = nullptr;
        _spells = 0;
        _town = nullptr;
        _cost = nullptr;
        _hired = nullptr;
        _heroRoom = 0;
        _towns = _calls = _room = 0;
        _relics = 0;
        _at = -1;
        jumped = false;
        _against = PEACE;
        memset( _keys, 0, sizeof _keys );
        memset( _flag, 0, sizeof _flag );
        memset( _arrow, 0, sizeof _arrow );
        _armies = _creatures = _figures = _steps = _shown = 0;
        _walks = false;
        chosen = met = -1;
        day = 1;
        missing = 0;
        _lean = false;
    }

    /* ---- who they are ---- */
    int World::leader( const Army & a ) const
    {
        int is = 0;
        for ( int i = 1; i < STACKS; ++i ) {
            const uint16_t what = a.stack[i].what, was = a.stack[is].what;
            if ( what == NONE )
                continue;
            if ( was == NONE )
                is = i;
            else if ( what & HERO && _deeds && _deeds[what & ~HERO].dead )
                continue;
            else if ( was & HERO && _deeds && _deeds[was & ~HERO].dead )
                is = i;
            else if ( what & HERO )
                is = !( was & HERO ) || _map->hero[what & ~HERO].level > _map->hero[was & ~HERO].level ? i : is;
            else if ( !( was & HERO ) && _creature[what].experience > _creature[was].experience )
                is = i;
        }
        return is;
    }

    int World::figure( const char * const name )
    {
        char file[80];
        snprintf( file, sizeof file, "adv_actor.%s", name );
        const uint32_t hash = Store::hash( file, static_cast<uint32_t>( strlen( file ) ) );
        for ( int i = 0; i < _figures; ++i )
            if ( _figure[i].name == hash )
                return i;
        if ( _figures == FIGURES )
            return -1;
        uint32_t size = 0;
        uint8_t * const p = _pack->store().load( file, size );
        if ( !p )
            return -1;
        Figure & f = _figure[_figures];
        f = {};
        f.name = hash;
        Bytes b( p, size );
        const uint32_t version = b.u16();
        b.u8();
        f.length[0] = f.length[2] = 8;
        f.length[1] = 32;
        for ( int i = 0; i < 3 && version >= 2; ++i )
            f.length[i] = static_cast<uint16_t>( b.u16() );
        for ( uint32_t n = b.u16(); n-- && b.ok; ) {
            static const char * const DOING[4] = { "wait", "prewalk", "walk", "postwalk" };
            const Word is = word( b );
            const uint8_t fps = static_cast<uint8_t>( b.u8() );
            int k = 0;
            while ( k < 4 && !is.is( DOING[k] ) )
                ++k;
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                const Word w = word( b );
                if ( k < 4 && w.n )
                    f.sequence[k][d] = Store::hash( ".h4d", 4, Store::hash( w.s, w.n, Store::hash( "actor_sequence.", 15 ) ) );
            }
            if ( k < 4 )
                f.fps[k] = std::max<uint8_t>( fps, 1 );
        }
        if ( version >= 1 ) {
            f.x = static_cast<int16_t>( b.i32() );
            f.y = static_cast<int16_t>( b.i32() );
        }
        if ( version >= 3 ) {
            f.flagX = static_cast<int16_t>( b.i32() );
            f.flagY = static_cast<int16_t>( b.i32() );
        }
        const bool ok = b.ok;
        bigFree( p );
        return ok ? _figures++ : -1;
    }

    /* Its town and its looks are those of the class it began with; before that is known, of the first class of its kind */
    int World::basicOf( const int hero ) const
    {
        const Hero & h = _map->hero[hero];
        return h.first ? h.first - 1 : static_cast<int>( strchr( TRADES, TRADES[h.trade < sizeof TRADES - 1 ? h.trade : 0] ) - TRADES );
    }
    int World::alignmentOf( const int hero ) const
    {
        const char k = TRADES[basicOf( hero )];
        return static_cast<int>( strchr( "LODCNM", k >= 'a' ? k - 32 : k ) - "LODCNM" );
    }

    bool World::casts( const int hero ) const
    {
        return TRADES[basicOf( hero )] >= 'a';
    }

    int World::figure( const Army & a )
    {
        char name[48];
        const Stack & s = a.stack[leader( a )];
        if ( a.boat != 255 )
            snprintf( name, sizeof name, "ships.%s", TOWN_WORD[a.boat % TOWNS] );
        else if ( s.what & HERO ) {
            const Hero & h = _map->hero[s.what & ~HERO];
            snprintf( name, sizeof name, "hero.%s_%s_%s", TOWN_WORD[alignmentOf( s.what & ~HERO )], casts( s.what & ~HERO ) ? "magic" : "might", h.man ? "male" : "female" );
        }
        else
            snprintf( name, sizeof name, "%s", _creature[s.what].word );
        return figure( name );
    }

    Head * World::head( Figure & f, const Doing doing, const int direction )
    {
        const int k = static_cast<int>( doing );
        Head *& h = f.head[k][direction];
        if ( h || !f.sequence[k][direction] )
            return h;
        /* beside the largest maps the others' last turn is given up for it, and then some of the ground */
        while ( !( h = _pack->sequence( f.sequence[k][direction] ) ) && ( pastGives() || ( _view && _view->yield( 2 ) ) ) )
            ;
        if ( !h ) {
            ++missing;
            f.sequence[k][direction] = 0;
        }
        return h;
    }

    void World::nameOf( const Army & a, char * const to, const uint32_t room ) const
    {
        const Stack & s = a.stack[leader( a )];
        if ( s.what == NONE ) {
            if ( !phrase( "empty_ship_name.misc", to, room ) || !to[0] )
                snprintf( to, room, "a ship" );
        }
        else if ( s.what & HERO ) {
            const Hero & h = _map->hero[s.what & ~HERO];
            snprintf( to, room, "%s", h.name[0] ? h.name : "a hero" );
        }
        else
            snprintf( to, room, "%s", _creature[s.what].name );
    }

    /* an army is as fast as the slowest creatures; the heroes keep up with the fastest. All ships are as fast as one another, but for a seaman's; on land who finds the ways helps */
    int World::mostOf( const Army & a, const bool sea, const bool tomorrow ) const
    {
        static const uint16_t SAILS[] = { 1500, 1875, 2250, 3000, 3750, 4500 }, FINDS[] = { 100, 100, 100, 100, 125, 150 };
        const auto points = []( const int move ) { return std::min( 3000, move * 100 * 11 / 25 + 1200 ); };
        int slowest = 0;
        bool some = false;
        for ( const Stack & s : a.stack )
            if ( s.what != NONE && !( s.what & HERO ) ) {
                const int is = points( _creature[s.what].move );
                slowest = some ? std::min( slowest, is ) : is;
                some = true;
            }
        int is = some ? slowest : a.empty() ? 0 : points( 24 );
        if ( const int k = _deeds ? bestOf( a.stack, sea ? skill::SEAMANSHIP : skill::PATHFINDING ) : 0; is )
            is = sea ? SAILS[k] : is * FINDS[k] / 100;
        if ( is && _deeds && _gifts )
            is += is * boonOf( a.stack, sea ? B_SAILS : B_WALKS ) / 100;
        for ( uint32_t i = 0; is && sea && a.owner < PLAYERS && i < _map->places; ++i ) /* one light is enough */
            if ( const Place & p = _map->place[i]; KIND[p.kind].is == IS_LIGHT && _map->thing[p.thing].owner == a.owner ) {
                is += 1000;
                break;
            }
        for ( int i = 0; is && _march && i < 4; ++i ) /* and what the boosters give */
            if ( _march[&a - _army].left[i] > ( tomorrow ? 1 : 0 ) )
                is += FASTER[i];
        return is;
    }

    /* ---- where they stand ---- */
    Ways::Held World::heldBy( const Army & a ) const
    {
        return !a.there ? Ways::FREE : friends( a.owner, me ) ? ( a.empty() ? Ways::SHIP : Ways::OWN ) : a.empty() ? Ways::SHIP : Ways::ENEMY;
    }

    void World::point( const Spot & s, int & x, int & y ) const
    {
        x = _map->x( s.row, s.column );
        y = _map->y( s.row, s.column ) - _ways.height( s );
    }

    /* the places for Actors: the ring, the arrows, two for each army, the flags of what stands on the map */
    void World::place( const int army, const int x, const int y, const Doing doing, const int frame )
    {
        Pose p = poseOf( army );
        /* in the fog one does not see who is there, but for a ship that stands */
        p.seen = p.there && ( p.owner == eye || ( _fog.at( p.at.row, p.at.column, p.at.level ) == Fog::SEEN && ( _fog.lifted || !unseen( army, eye ) ) ) );
        picture( army, p, x, y, doing, frame );
    }
    void World::picture( const int army, const Pose & a, const int x, const int y, const Doing doing, const int frame )
    {
        const int slot = 1 + ARROWS + army * 2;
        Actor body = {}, flag = {}, ring = {};
        const int16_t depth = static_cast<int16_t>( -1 - a.at.row - a.at.column );
        if ( a.there && a.figure >= 0 && ( a.seen || ( a.empty && _fog.at( a.at.row, a.at.column, a.at.level ) >= Fog::KNOWN ) ) ) {
            Figure & f = _figure[a.figure];
            Head * h = head( f, doing, a.facing );
            if ( !h )
                h = head( f, Doing::STANDS, a.facing );
            body = { h, static_cast<int16_t>( x + f.x ), static_cast<int16_t>( y + f.y + 16 ), depth, static_cast<uint16_t>( frame ), a.at.level, static_cast<uint8_t>( doing == Doing::STANDS ? f.fps[0] : 0 ),
                     static_cast<uint16_t>( army ) };
            if ( a.owner < PLAYERS )
                flag = { _flag[a.owner], static_cast<int16_t>( x + f.flagX ), static_cast<int16_t>( y + f.flagY ), depth, 0, a.at.level, static_cast<uint8_t>( _flag[a.owner] ? _flag[a.owner]->fps : 0 ), NONE };
        }
        if ( army == chosen && a.there && me == eye ) {
            ring = { _ring, static_cast<int16_t>( x ), static_cast<int16_t>( y + 16 ), depth, 0, a.at.level, static_cast<uint8_t>( _ring ? _ring->fps : 0 ), NONE };
        }
        if ( army == chosen || chosen < 0 )
            _view->put( 0, ring );
        _view->put( slot, body );
        _view->put( slot + 1, flag );
    }
    void World::stand( const int army )
    {
        int x, y;
        notes( army );
        point( _army[army].at, x, y );
        place( army, x, y, Doing::STANDS, 0 );
    }
    Box World::boxOf( const int army ) const
    {
        const Actor & a = _view->actor( 1 + ARROWS + army * 2 );
        return a.head ? a.box() : Box{};
    }

    bool World::dress( Pack & p, View & v )
    {
        _pack = &p;
        _view = &v;
        /* the largest map left no memory for a window's picture of 1 MB or the words of its hints, with 837 KB for a search that no window needs */
        v.lends( []( void * const w ) { return static_cast<World *>( w )->_ways.spare(); }, []( void * const w ) { static_cast<World *>( w )->_ways.whole(); },
                 []( void * const w ) { return static_cast<World *>( w )->_ways.holds(); }, this );
        int flagged = 0, mines = 0; /* each has a place for its flag; a vein may have one later */
        for ( uint32_t i = 0; i < _map->places; ++i )
            mines += KIND[_map->place[i].kind].is == IS_VEIN;
        for ( uint32_t i = 0; i < _map->things; ++i )
            if ( const Head * const h = v.headOf( _map->thing[i] ) )
                flagged += h->flagged;
        if ( !_ways.open( *_map, v ) || !v.actors( 2 + ARROWS + _room * 2 + flagged + mines ) )
            return false;
        _shinePlace = 1 + ARROWS + _room * 2 + flagged;
        char name[64];
        for ( int i = 0; i < PLAYERS; ++i )
            if ( _map->playing >> i & 1 ) {
                snprintf( name, sizeof name, "animation.flags.%s", COLOUR[i] );
                missing += !( _flag[i] = p.moving( name ) );
            }
        missing += !( _ring = p.moving( "animation.highlight_ring" ) );
        static const char * const TO[DIRECTIONS] = { "ne", "e", "se", "s", "sw", "w", "nw", "n" };
        for ( int i = 0; i < 75; ++i ) {
            static const char * const TURN[3] = { "straight", "left", "right" };
            char file[80];
            static const char * const DYE[3] = { "green", "red", "yellow" };
            const char * const colour = DYE[i / 25];
            const int k = i % 25;
            if ( k == 24 )
                snprintf( file, sizeof file, "adv_object.internal.%s_arrow.dest.h4d", colour );
            else
                snprintf( file, sizeof file, "adv_object.internal.%s_arrow.%s.%s.h4d", colour, TURN[k / 8], TO[k % 8] );
            missing += !( _arrow[i / 25][k] = p.object( Store::hash( file, static_cast<uint32_t>( strlen( file ) ) ) ) );
        }
        for ( int i = 0; i < _armies; ++i ) {
            Army & a = _army[i];
            if ( _kept && !a.there )
                continue;
            if ( !_kept )
                a.at.up = _ways.ramp( a.at ) || ( _ways.bridge( a.at ) && _ways.blocked( a.at ) );
            a.figure = static_cast<int16_t>( figure( a ) );
            missing += a.figure < 0;
            if ( a.figure >= 0 && ( a.owner == me || a.empty() ) ) /* all it may need on its way, so that it does not wait for the card then */
                for ( int k = 0; k < 4; ++k )
                    for ( int d = 0; d < DIRECTIONS; ++d )
                        head( _figure[a.figure], static_cast<Doing>( k ), d );
            _ways.hold( a.at, heldBy( a ) );
            stand( i );
            h3::alive();
        }
        for ( int l = 0; l < _map->levels; ++l )
            _ways.guard( l );
        if ( ( !_kept && !_fog.open( *_map, setup.persons != 0 ) ) || !v.fog( &_fog ) )
            return false;
        _ways.fog = &_fog;
        if ( _kept ) {
            _kept = false;
            flags();
            return p.sync();
        }
        moor();
        flags();
        _fog.begin();
        watch();
        judged(); /* who has nothing from the beginning */
        _usual = _map->usual && !human( sole() ) && std::any_of( _town, _town + _towns, [this]( const Town & t ) { return where( t ).owner < PLAYERS; } );
        memset( _fallen, 0, sizeof _fallen );
        ending = GOES_ON;
        return p.sync();
    }

    void World::lean()
    {
        _ways.slim();
        for ( int i = 0; i < _figures; ++i )
            for ( auto & doing : _figure[i].head )
                for ( Head *& h : doing ) {
                    bigFree( h );
                    h = nullptr;
                }
        _lean = true;
    }
    void World::lean( const uint32_t wants )
    {
        constexpr uint32_t PIECE = 128 * 1024;
        void * piece[32] = {};
        const uint32_t n = std::min<uint32_t>( wants / PIECE, 32 );
        bool is = true;
        for ( uint32_t i = 0; i < n && is; ++i )
            is = ( piece[i] = bigAlloc( PIECE ) ) != nullptr;
        for ( void * const p : piece )
            bigFree( p );
        if ( !is )
            lean();
    }
    void World::dressed()
    {
        _ways.whole(); /* before the grounds take the rest */
        for ( int i = 0; _lean && i < _armies; ++i )
            stand( i );
        _lean = false;
    }

    void World::sees( const Army & a )
    {
        _fog.look( a.at.row, a.at.column, 1, 1, a.at.level, farthest( a ) );
    }

    /* after _fog.begin(), which may have been told of more: what the armies and the objects of the player see */
    void World::watch()
    {
        const int whose = me < PLAYERS ? me : eye; /* the armies that are nobody's have no fog of their own: it stays the person's */
        for ( int i = 0; i < _armies; ++i ) {
            const Army & a = _army[i];
            if ( a.there && friends( a.owner, whose ) && !a.empty() )
                sees( a );
        }
        for ( uint32_t i = 0; i < _map->things; ++i ) {
            const Thing & t = _map->thing[i];
            const Head * const h = t.kind < GONE && friends( t.owner, whose ) ? _view->headOf( t ) : nullptr;
            if ( h )
                _fog.look( t.row, t.column, h->rows, h->columns, t.level, std::max( h->rows, h->columns ) / 2 + 3 );
        }
        if ( _fog.end( *_view ) && ++changes )
            for ( int i = 0; i < _armies; ++i )
                if ( _army[i].owner != eye )
                    stand( i );
        for ( int i = 0; i < _armies; ++i ) /* they may be found, or lost, without a change of the fog */
            if ( const Army & a = _army[i]; a.there && a.owner != eye && !( _walks && i == chosen ) && !a.empty() && hides( a.stack ) )
                stand( i );
    }
    void World::lift( const bool is )
    {
        _fog.lifted = is;
        ++changes;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].owner != eye )
                stand( i );
    }

    /* ---- the player's orders ---- */
    void World::choose( const int army )
    {
        if ( _walks )
            return;
        const int was = chosen;
        chosen = army;
        _steps = 0;
        arrows();
        if ( was >= 0 && was != army )
            stand( was );
        if ( army >= 0 )
            stand( army );
        else
            _view->put( 0, {} );
    }
    int World::nextArmy( const int after ) const
    {
        for ( int turn = 0; turn < 2; ++turn )
            for ( int k = 1; k <= _armies; ++k ) {
                const int i = ( after + k + _armies ) % _armies;
                const Army & a = _army[i];
                if ( a.there && a.owner == me && !a.empty() && ( turn || a.left >= 100 ) )
                    return i;
            }
        return -1;
    }

    void World::arrows()
    {
        int n = 0;
        uint32_t near[ARROWS / 32 + 1] = {};
        if ( chosen >= 0 && me == eye && habits.path && _steps )
            menace( near );
        if ( chosen >= 0 && me == eye && habits.path )
            for ( int i = 0; i < _steps && n < ARROWS; ++i ) {
                const Step & s = _way[i];
                const Spot at{ s.row, s.column, _army[chosen].at.level, s.up != 0 };
                int k = 24;
                if ( i + 1 < _steps ) {
                    const int turn = ( _way[i + 1].direction - s.direction ) & 7;
                    /* a slight turn has a picture of its own, a sharp one shows where it goes on */
                    k = turn == 1 ? 16 + s.direction : turn == 7 ? 8 + s.direction : _way[i + 1].direction;
                }
                Head * const h = _arrow[static_cast<int>( s.cost ) > _army[chosen].left ? 1 : near[i / 32] >> ( i % 32 ) & 1 ? 2 : 0][k];
                int x, y;
                point( at, x, y );
                /* above what lies on the ground, below who stands there */
                _view->put( 1 + n++, { h, static_cast<int16_t>( x ), static_cast<int16_t>( y ), h && h->lies ? LIES : static_cast<int16_t>( -s.row - s.column ), 0, at.level, 0, NONE } );
            }
        for ( int i = n; i < _shown; ++i )
            _view->put( 1 + i, {} );
        _shown = n;
    }

    bool World::plan( const Spot & to )
    {
        if ( _walks || chosen < 0 )
            return false;
        Spot end;
        _steps = searches( to, end ) ? _ways.path( _army[chosen].at, end, _way, WAY ) : 0;
        _asked = to;
        arrows();
        return _steps > 0;
    }
    /* end: where the way ends, costTo() that */
    bool World::searches( const Spot & to, Spot & end )
    {
        const Army & a = _army[chosen];
        const int most[2] = { mostOf( a, false, true ), mostOf( a, true, true ) }, left[2] = { a.left, a.left };
        grounds( chosen );
        end = to;
        /* search() says only that it looked: has it come there? */
        const auto comes = [&]( const Spot & s ) { return _ways.search( a.at, a.boat != 255, left, most, &s ) && _ways.costTo( s ) != Ways::NEVER; };
        if ( comes( to ) )
            return true;
        /* somebody may keep the cells before it: then the way leads to that one, as the game has it. The search went everywhere */
        Spot keeper;
        uint32_t near = Ways::NEVER;
        const auto kept = [&]( const Spot & s ) {
            for ( int d = -1; d < DIRECTIONS; ++d ) {
                Spot c = s;
                if ( d >= 0 && !_ways.next( s, d, c ) )
                    continue;
                Spot n; /* the cell itself may be one that only the keeper comes to */
                for ( int i = 0, k; i < 3 && ( k = _ways.guarded( c ) ) >= 0 && _ways.next( c, k, n ); ++i )
                    if ( c = n; _ways.held( c ) == Ways::ENEMY ) {
                        if ( const uint32_t cost = _ways.costTo( c ); cost < near )
                            near = cost, keeper = c;
                        break;
                    }
            }
        };
        const Thing * const t = thingAt( to );
        if ( t || !( _ways.blocked( to ) || ( _ways.sea( to ) && a.boat == 255 && !_ways.calls ) ) ) /* not for a rock or the sea beside a keeper: the pointer is an arrow there */
            kept( to );
        if ( const Head * const h = t ? _view->headOf( *t ) : nullptr ) { /* that side of it cannot be come to: another one? */
            Spot best;
            uint32_t least = Ways::NEVER;
            for ( int i = 0; i < h->rows * h->columns; ++i ) {
                const Spot s{ static_cast<int16_t>( t->row + i / h->columns ), static_cast<int16_t>( t->column + i % h->columns ), t->level, false };
                if ( s.is( to ) || !Ways::enters( *t, *h, s ) )
                    continue;
                if ( !comes( s ) ) {
                    kept( s );
                    continue;
                }
                if ( const uint32_t c = _ways.costTo( s ); c < least )
                    least = c, best = s;
            }
            if ( least != Ways::NEVER ) {
                end = best;
                return comes( best );
            }
        }
        if ( near == Ways::NEVER )
            return false;
        end = keeper;
        return comes( keeper );
    }

    /* What a click there would do, as the game tells it by the pointer: whoever stands or lies there decides, then who guards the cell, then the ground */
    World::Points World::points( const int x, const int y, const int level, int & days )
    {
        days = 0;
        if ( _walks || chosen < 0 || me != eye || _army[chosen].at.level != level )
            return P_ARROW;
        const Army & a = _army[chosen];
        Spot to;
        const int most = mostOf( a, a.boat != 255, true );
        if ( most <= 0 || !aim( x, y, level, to ) || to.is( a.at ) )
            return P_ARROW;
        const Thing * const t = thingAt( to );
        int who = -1;
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & b = _army[i]; i != chosen && b.there && b.at.is( to ) && ( b.owner == eye || !unseen( i, eye ) ) )
                who = i;
        const bool sea = _ways.sea( to );
        if ( !t && who < 0 && ( _ways.blocked( to ) || ( sea && a.boat == 255 && !_ways.calls ) ) )
            return P_ARROW;
        /* the way: while nothing has changed, the one that was looked for last is asked */
        const uint32_t now = Store::hash( reinterpret_cast<const char *>( &a ), sizeof a, static_cast<uint32_t>( chosen * 31 + changes ) ) | 1;
        const bool known = now == _pointed && _asks == _ways.times; /* and nobody else has looked for a way */
        if ( !known || !to.is( _pointedAt ) ) {
            Spot end = to;
            /* it went everywhere and did not come there: what all the others cost is known, too */
            bool kept = false; /* then searches() may lead to who keeps it */
            for ( int d = -1; d < DIRECTIONS && !kept; ++d )
                if ( Spot c = to; d < 0 || _ways.next( to, d, c ) )
                    kept = _ways.guarded( c ) >= 0;
            if ( known && _pointedAll && !t && !kept )
                _pointedCost = _ways.costTo( to ), _pointedFights = false;
            else if ( searches( to, end ) ) {
                _pointedCost = _ways.costTo( end ), _pointedFights = !end.is( to );
                _pointedAll = false; /* that search stopped where it came to */
            }
            else {
                _pointedCost = Ways::NEVER;
                _pointedAll = !t; /* the others may have been looked for one after another */
            }
            _pointed = now;
            _pointedAt = to;
            _asks = _ways.times;
        }
        if ( _pointedCost == Ways::NEVER || !_pointedCost )
            return P_ARROW;
        const int cost = static_cast<int>( _pointedCost );
        days = cost <= a.left ? 0 : std::min<int>( 3, ( cost - a.left + most - 1 ) / most );
        const bool sails = a.boat != 255;
        if ( _pointedFights )
            return P_FIGHTS; /* the way ends at who guards it */
        if ( who >= 0 )
            return _army[who].empty() ? P_ACTS : friends( _army[who].owner, me ) ? P_MEETS : P_FIGHTS;
        if ( t ) {
            const bool town = t->kind == A_TOWN || t->kind == ANY_TOWN;
            return !friends( t->owner, me ) && ( town || heldAt( *t ) >= 0 ) ? P_FIGHTS : sails ? P_SAILS_IN : P_ACTS;
        }
        if ( _ways.guarded( to ) >= 0 )
            return P_FIGHTS;
        return !sails ? P_MOVES : sea ? P_SAILS : P_LANDS;
    }
    bool World::planned( const Spot & to ) const
    {
        const Step * const s = _steps ? &_way[_steps - 1] : nullptr;
        return s && chosen >= 0 && ( _asked.is( to ) || Spot{ s->row, s->column, _army[chosen].at.level, s->up != 0 }.is( to ) );
    }

    /* The way for today is shared among the setting off, some rounds of steps and the stopping; each is so many frames long */
    bool World::go( const uint32_t ms )
    {
        if ( _walks || chosen < 0 || !_steps )
            return false;
        Army & a = _army[chosen];
        _today = 0;
        _enters = false;
        while ( _today < _steps && a.left > 0 && static_cast<int>( _way[_today].cost ) <= a.left ) {
            const Step & s = _way[_today];
            if ( s.enters || ( s.sea != 0 ) != ( a.boat != 255 ) ) { /* that is not walked */
                _enters = true;
                break;
            }
            const Spot next{ s.row, s.column, a.at.level, s.up != 0 };
            if ( ambush( next, true ) >= 0 ) {
                _enters = true;
                break;
            }
            ++_today;
            if ( marked( next ) || ambush( next, false ) >= 0 )
                break;
        }
        if ( !_today && !_enters )
            return false;
        Figure & f = _figure[a.figure];
        _length = _done = _spent = 0;
        for ( int i = 0; i < _today; ++i )
            _length += _way[i].direction & 1 ? 48 : 32;
        const int d = _today ? _way[0].direction : a.facing;
        for ( int k = 0; k < 3; ++k ) {
            const Head * const h = _today ? head( f, static_cast<Doing>( 1 + k ), d ) : nullptr;
            _frames[k] = h ? h->frames : 0;
        }
        const int ends = ( _frames[0] ? f.length[0] : 0 ) + ( _frames[2] ? f.length[2] : 0 );
        const int round = std::max<int>( f.length[1], 1 ), rest = _length - ends;
        _rounds = _frames[1] ? std::max( 0, rest / round ) : 0;
        if ( _frames[1] && ( rest - _rounds * round > ends * 2 || ( !_rounds && !ends ) ) )
            ++_rounds;
        _since = ms;
        _from = a.at;
        _wasBoat = a.boat;
        _walks = true;
        strides( true );
        met = -1;
        return true;
    }

    World::Event World::walk( const uint32_t ms )
    {
        if ( !_walks )
            return NOTHING;
        Army & a = _army[chosen];
        const Figure & f = _figure[a.figure];
        const int all = _frames[0] + _frames[1] * _rounds + _frames[2];
        const int frame = static_cast<int>( ( ms - _since ) * f.fps[static_cast<int>( Doing::WALKS )] * 3 / 2000 );
        if ( _today && all && frame < all ) {
            /* how far it is, in the lengths the pictures are made for */
            const int l0 = _frames[0] ? f.length[0] : 0, l1 = f.length[1] * _rounds, l2 = _frames[2] ? f.length[2] : 0;
            Doing doing = Doing::STOPS;
            int at = frame - _frames[0] - _frames[1] * _rounds;
            int far;
            if ( frame < _frames[0] ) {
                doing = Doing::SETS_OFF;
                at = frame;
                far = l0 * ( frame + 1 ) / _frames[0];
            }
            else if ( frame < _frames[0] + _frames[1] * _rounds ) {
                doing = Doing::WALKS;
                at = ( frame - _frames[0] ) % _frames[1];
                far = l0 + l1 * ( frame - _frames[0] + 1 ) / ( _frames[1] * _rounds );
            }
            else
                far = l0 + l1 + l2 * ( at + 1 ) / _frames[2];
            int px = _length * far / std::max( 1, l0 + l1 + l2 ), i = 0;
            const auto step = [this]( const int k ) { return _way[k].direction & 1 ? 48 : 32; };
            while ( i < _today - 1 && px >= step( i ) )
                px -= step( i++ );
            const int whole = step( i );
            px = std::min( px, whole );
            /* from the middle of the step on it is in the next cell */
            const int inside = px * 2 >= whole ? i + 1 : i;
            while ( _done < inside )
                enter( _way[_done++] );
            a.facing = _way[i].direction;
            const Spot last{ _way[i].row, _way[i].column, a.at.level, _way[i].up != 0 };
            Spot first = last;
            if ( i )
                first = { _way[i - 1].row, _way[i - 1].column, a.at.level, _way[i - 1].up != 0 };
            else
                first = _from;
            int x0, y0, x1, y1;
            point( first, x0, y0 );
            point( last, x1, y1 );
            place( chosen, x0 + ( x1 - x0 ) * px / whole, y0 + ( y1 - y0 ) * px / whole, doing, at );
            return NOTHING;
        }
        while ( _done < _today )
            enter( _way[_done++] );
        _walks = false;
        strides( false );
        const bool moved = _today > 0;
        Event e = _today == _steps ? ARRIVED : TIRED;
        if ( _enters ) {
            const Step s = _way[_today];
            const Spot to{ s.row, s.column, a.at.level, s.up != 0 };
            a.facing = s.direction;
            int who = -1;
            for ( int i = 0; i < _armies; ++i )
                if ( i != chosen && _army[i].there && _army[i].at.is( to ) )
                    who = i;
            if ( s.sea && who < 0 && a.boat == 255 ) /* the ship is called */
                if ( const int hero = sailor( chosen ), ship = hero < 0 ? -1 : ferry( to ); ship >= 0 ) {
                    moves( ship, to, _army[ship].boat );
                    pays( hero, spellOf( *this, "summon boat" ) );
                    ++tale.ships;
                    who = ship;
                }
            if ( s.sea && who < 0 && a.boat == 255 ) { /* there is none now */
                _steps = 0;
                stand( chosen );
                arrows();
                return TIRED;
            }
            if ( s.sea && who >= 0 && _army[who].empty() && a.boat == 255 ) { /* on board: the ship is the army's now */
                Army & ship = _army[who];
                a.boat = ship.boat;
                ship.there = false;
                stand( who );
                enter( s );
            }
            else if ( !s.sea && a.boat != 255 && who < 0 ) { /* ashore: the ship stays */
                const int place = newArmy();
                const Spot was = a.at;
                const uint8_t boat = a.boat;
                a.boat = 255;
                enter( s );
                if ( place >= 0 ) {
                    Army * const gone = _army + place;
                    gone->at = was;
                    gone->owner = NOBODY;
                    gone->boat = boat;
                    _march[place].sailor = static_cast<uint8_t>( a.owner < PLAYERS ? a.owner + 1 : 0 );
                    gone->facing = a.facing;
                    gone->there = true;
                    gone->figure = static_cast<int16_t>( figure( *gone ) );
                    _ways.hold( was, Ways::SHIP );
                    stand( place );
                }
            }
            else {
                a.left -= std::min<int32_t>( a.left, static_cast<int>( s.cost ) - _spent );
                met = who;
                entered = to;
                e = who >= 0 ? MET : ENTERED;
            }
            a.figure = static_cast<int16_t>( figure( a ) );
            ++_today;
        }
        /* what is left of the way waits for tomorrow */
        const uint32_t before = _today ? _way[_today - 1].cost : 0;
        _steps = e == MET || e == ENTERED ? 0 : _steps - _today;
        for ( int i = 0; i < _steps; ++i ) {
            _way[i] = _way[i + _today];
            _way[i].cost -= before;
        }
        stand( chosen );
        arrows();
        if ( ( moved || a.boat != _wasBoat ) && e != MET && e != ENTERED )
            treads( _steps > 0 );
        if ( e != MET && e != ENTERED )
            slipped();
        return e;
    }

    /* the army is in the next cell of its way */
    void World::enter( const Step & s )
    {
        Army & a = _army[chosen];
        _ways.hold( a.at, Ways::FREE );
        a.at.row = s.row;
        a.at.column = s.column;
        a.at.up = s.up;
        a.facing = s.direction;
        a.left = std::max<int32_t>( 0, a.left - ( static_cast<int>( s.cost ) - _spent ) );
        _spent = static_cast<int>( s.cost );
        _ways.hold( a.at, heldBy( a ) );
        notes( chosen );
        slips();
        if ( me != eye ) {
            if ( me < PLAYERS )
                sees( a );
            return;
        }
        _fog.begin();
        watch();
    }

    void World::endDay()
    {
        if ( _walks )
            return;
        int32_t had[PLAYERS][MATERIALS];
        memcpy( had, funds, sizeof had );
        newDay();
        for ( int p = 0; p < PLAYERS && setup.level != 1; ++p ) /* what a computer's player gets in a day, but for the person's allies */
            for ( int k = 0; k < MATERIALS && !sided( p ); ++k ) {
                static constexpr uint8_t BY[5] = { 75, 100, 125, 150, 200 };
                if ( const int32_t got = funds[p][k] - had[p][k]; got > 0 )
                    funds[p][k] = had[p][k] + static_cast<int32_t>( static_cast<int64_t>( got ) * BY[setup.level] / 100 );
            }
        ++day;
        for ( int i = 0; i < _armies; ++i )
            _army[i].left = mostOf( _army[i], _army[i].boat != 255 );
        arrows();
    }

    /* ---- the pointer ---- */
    bool World::aim( const int x, const int y, const int level, Spot & to ) const
    {
        int actor = -1;
        const Thing * const t = _view->under( x, y, &actor );
        if ( actor >= 0 && _view->actor( actor ).about < _armies ) {
            to = _army[_view->actor( actor ).about].at;
            return _fog.at( to.row, to.column, level ) != Fog::DARK;
        }
        const bool on = cellAt( x, y, level, to );
        const auto lit = [&] { return on && _fog.at( to.row, to.column, level ) != Fog::DARK; };
        const Head * const h = t ? _view->headOf( *t ) : nullptr;
        if ( on && ( _ways.enters( to ) || ( h && h->lies ) || ( !h && !_ways.blocked( to ) ) ) )
            return lit();
        /* the entry that is the nearest to the army */
        const auto entry = [&]( const Thing & a, const Head & b ) {
            int least = -1;
            Spot best;
            for ( int i = 0; i < b.rows; ++i )
                for ( int j = 0; j < b.columns; ++j ) {
                    const Spot s{ static_cast<int16_t>( a.row + i ), static_cast<int16_t>( a.column + j ), a.level, false };
                    if ( !_ways.enters( s ) || _fog.at( s.row, s.column, s.level ) == Fog::DARK )
                        continue;
                    const int far = chosen < 0 ? 0 : std::max( std::abs( s.row - _army[chosen].at.row ), std::abs( s.column - _army[chosen].at.column ) );
                    if ( least < 0 || far < least ) {
                        least = far;
                        best = s;
                    }
                }
            if ( least >= 0 )
                to = best;
            return least >= 0;
        };
        if ( h && !h->lies && entry( *t, *h ) )
            return true;
        /* a gap in the picture of a place, or a tree before it: the ground there is still the place's */
        const Spot at = to;
        for ( uint32_t i = 0; on && _ways.blocked( at ) && i < _map->things; ++i ) {
            const Thing & a = _map->thing[i];
            const Head * const b = a.level == level ? _view->headOf( a ) : nullptr;
            if ( b && b->foot & TRIGGERS && !b->lies && at.row >= a.row && at.row < a.row + b->rows && at.column >= a.column && at.column < a.column + b->columns && entry( a, *b ) )
                return true;
        }
        return lit();
    }

    const Thing * World::thingAt( const Spot & s ) const
    {
        for ( uint32_t i = 0; _ways.enters( s ) && i < _map->things; ++i ) {
            const Thing & t = _map->thing[i];
            const Head * const h = t.level == s.level ? _view->headOf( t ) : nullptr;
            if ( h && Ways::enters( t, *h, s ) )
                return &t;
        }
        return nullptr;
    }

    bool World::cellAt( const int x, const int y, const int level, Spot & to ) const
    {
        const Map & m = *_map;
        /* the nearest cell whose rhombus, stretched between its corners, has the point */
        const int far = m.size - m.size / 2;
        const auto in = [&]( const Spot & s, const int h0, const int h1, const int h2, const int h3 ) {
            const int left = m.x( s.row, s.column ) - 32, top = m.y( s.row, s.column ), i = x - left, k = i & 31;
            if ( i < 0 || i > 63 )
                return false;
            const int a = i < 32 ? ( ( top + 16 - h1 ) * ( 32 - k ) + ( top - h0 ) * k ) / 32 : ( ( top - h0 ) * ( 32 - k ) + ( top + 16 - h2 ) * k ) / 32;
            const int b = i < 32 ? ( ( top + 16 - h1 ) * ( 32 - k ) + ( top + 32 - h3 ) * k ) / 32 : ( ( top + 32 - h3 ) * ( 32 - k ) + ( top + 16 - h2 ) * k ) / 32;
            return y >= a && y < b;
        };
        for ( int up = 1; up >= 0; --up )
            for ( int s = std::min( 2 * m.size - 2, ( ( y + 255 ) >> 4 ) + far ); s >= std::max( 0, ( ( y - 32 ) >> 4 ) + far ); --s ) {
                const int wide = ( m.size + s ) * 32 - m.size * 16 - 32;
                const int middle = ( wide - x + 32 ) >> 6;
                for ( int row = middle - 1; row <= middle + 1; ++row ) {
                    const Spot c{ static_cast<int16_t>( row ), static_cast<int16_t>( s - row ), static_cast<uint8_t>( level ), up != 0 };
                    if ( m.index( c.row, c.column ) < 0 || ( up && !_ways.bridge( c ) ) )
                        continue;
                    const int h = up ? _ways.height( c ) : 0;
                    if ( up ? in( c, h, h, h, h )
                            : in( c, m.height( c.row, c.column, level ), m.height( c.row + 1, c.column, level ), m.height( c.row, c.column + 1, level ), m.height( c.row + 1, c.column + 1, level ) ) ) {
                        to = c;
                        return true;
                    }
                }
            }
        return false;
    }
}
