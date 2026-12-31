/*
 * pico-heroes - see arena.h: a battle as it is seen. Battle does what is asked at once and tells it as a list of Acts; here they are played
 * one after another, and what has changed on the screen is drawn anew.
 *
 * How the game's files hold the figures and what stands in the field was learned from the reconstructed source of homm4-decomp; no code is
 * taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "arena.h"
#include "curtain.h"
#include "front.h"
#include "hint.h"
#include "sound.h"
#include "table.h"
#include "window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <new>
#include <strings.h>

namespace h4
{
    namespace
    {
        const char *const BAR = "layers.combat.0800", *const LABELS = "layers.icons.combat_labels", *const HEALTH = "layers.icons.combat_labels.health", *const TOLD = "layers.icons.combat_messages",
                          *const FACES = "layers.icons.creatures.52", *const BUTTON = "layers.button.combat";
        const char * const COLOUR[PLAYERS + 1] = { "red", "blue", "green", "orange", "purple", "teal", "gray" };
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        const char * const DOING[] = { "base_frame", "wait", "fidget", "prewalk", "walk", "postwalk", "melee", "ranged", "flinch", "die", "block", "cast_spell" };
        const char * const PLACE[] = { "cast_spell", "defend", "wait", "melee", "auto_attack", "combat_options", "retreat", "surrender" };
        const char * const KIND_[] = { "cast_spell", "defend", "wait", "melee", "auto", "options", "retreat", "surrender" };
        /* what flies from whom */
        const struct
        {
            const char *who, *what;
        } SHOTS[] = { { "ballista", "heavy_bolt" }, { "beholder", "beam" }, { "centaur", "spear" }, { "crossbowman", "arrow" }, { "elf", "arrow" }, { "cyclops", "boulder" }, { "gargantuan", "boulder" },
                      { "venom spawn", "spittle" }, { "fire elemental", "fire_bolt" }, { "halfling", "pebble" }, { "monk", "magic" }, { "orc", "axe" }, { "titan", "lightning" }, { "waspwort", "thorn" },
                      { "catapult", "fireball" }, { "medusa", "arrow" } };
        /* the pointers: a hand, on foot and through the air by the turns it takes, a shot by what it is divided by, then the blows by where they go to */
        const char * const POINTER[] = { "normal", "walk", "walk", "walk", "walk", "fly", "fly", "fly", "fly", "shoot", "shoot", "shoot", "shoot" };
        const char * const POINTER_LAYER[] = { "Layer 1", "1", "2", "3", "4", "1", "2", "3", "4", "1", "2", "4", "8" };
        const char * const WINDS[16] = { "north", "north_northeast", "northeast", "east_northeast", "east", "east_southeast", "southeast", "south_southeast",
                                         "south", "south_southwest", "southwest", "west_southwest", "west", "west_northwest", "northwest", "north_northwest" };
        enum { P_NORMAL, P_WALK, P_FLY = 5, P_SHOOT = 9, P_STRIKE = 13, P_CAST = 29, P_NO_CAST, P_TELEPORT, P_DISPLACE, P_SACRIFICE, P_SECOND, P_MARTYR, P_CLIENT, POINTERS };
        const char * const CASTS_[] = { "cast_spell", "no_cast", "teleport", "displacement", "sacrifice", "sacrifice_client", "martyr", "martyr_client" };
        constexpr int PANEL_X = 531; /* its edge lies over the field */
        constexpr int LAND_W = Arena::LAND_WIDE, LAND_H = 480;
        constexpr int LABEL_UP = 52, RISES_MS = 1400, RISES_BY = 30;
        constexpr uint16_t VOICE[] = { 0xF800, 0x21FF, 0x67E6, 0xFD04, 0xF93F, 0x06DF, 0xFFFF }; /* the numbers over each player's creatures */

        int fifths( const int v ) /* of 800 x 600 */
        {
            return v * 4 / 5;
        }
        float depthOf( const float row, const float column, const int rows, const int columns )
        {
            return row + column + static_cast<float>( rows + columns ) * 0.5f;
        }
        /* words are the same but for the lines between them and the last s */
        bool alike( const Word & a, const Word & b )
        {
            uint32_t n = a.n, m = b.n;
            n -= n && a.s[n - 1] == 's';
            m -= m && b.s[m - 1] == 's';
            if ( n != m )
                return false;
            for ( uint32_t i = 0; i < n; ++i )
                if ( a.s[i] != b.s[i] && !( ( a.s[i] == ' ' || a.s[i] == '_' ) && ( b.s[i] == ' ' || b.s[i] == '_' ) ) )
                    return false;
            return true;
        }
    }

    /* ---- what is read ---- */
    bool Arena::prepare( Pack & p )
    {
        bool ok = true;
        char name[64];
        const auto group = [&]( const char * const g ) {
            Head * const h = p.group( g, 4, 5 );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        };
        ok = Detail::prepare( p );
        for ( const char * const g : { BAR, HEALTH, TOLD, FACES, "layers.dialog.combat_results", "layers.icons.creatures.82", "layers.button.ok", "layers.icons.creature_rings" } )
            group( g );
        for ( const char * const c : COLOUR ) {
            snprintf( name, sizeof name, "%s.%s", LABELS, c );
            group( name );
        }
        for ( const char * const b : KIND_ ) {
            snprintf( name, sizeof name, "%s.%s", BUTTON, b );
            group( name );
        }
        snprintf( name, sizeof name, "%s.shoot", BUTTON );
        group( name );
        for ( const char * const s : SCHOOL )
            for ( const int size : { 52, 82 } ) {
                snprintf( name, sizeof name, "layers.icons.hero.%s.%d", s, size );
                group( name );
            }
        return p.sync() && ok;
    }

    const Part * Arena::part( const char * const group, const uint32_t name )
    {
        const uint32_t id = hashed( group ) * 31 + name;
        int i = 0;
        while ( i < PARTS && _r->id[i] && _r->id[i] != id )
            ++i;
        if ( i == PARTS )
            return nullptr;
        Part & to = _r->part[i];
        if ( _r->id[i] )
            return &to;
        Head * h = nullptr;
        const auto fetch = [&]() {
            h = _pack->group( group, 4, 5 );
            if ( h && partRead( *_pack, to, h, name ) )
                return true;
            bigFree( h );
            bigFree( to.data );
            h = nullptr;
            to = {};
            return false;
        };
        bool ok = fetch();
        if ( !ok ) { /* no room for it: that of the pictures, which are read again, or of the sounds */
            const bool had = _ring.size();
            _ring.close();
            if ( !( ok = fetch() ) ) {
                soundLend( _lent = true );
                ok = fetch();
                soundLend( false );
            }
            if ( had )
                ringOpen();
        }
        missing += !ok;
        bigFree( h );
        _r->id[i] = id;
        return &to;
    }
    const Part * Arena::part( const char * const group, const char * const name )
    {
        return part( group, hashed( name ) );
    }

    int Arena::model( const char * const name )
    {
        char file[80];
        snprintf( file, sizeof file, "combat_actor.%s", name );
        const uint32_t hash = hashed( file );
        for ( int i = 0; i < _models; ++i )
            if ( _r->model[i].name == hash )
                return i;
        if ( _models == MODELS + SHOT_KINDS )
            return -1;
        uint32_t size = 0;
        uint8_t * const p = _own->store().load( file, size );
        if ( !p )
            return -1;
        Model & m = _r->model[_models];
        memset( static_cast<void *>( &m ), 0, sizeof m );
        m.name = hash;
        Bytes b( p, size );
        const uint32_t version = b.u16();
        m.foot = static_cast<uint8_t>( b.u8() );
        m.high = static_cast<int16_t>( version >= 2 ? b.u8() : 80 );
        for ( uint16_t & l : m.length )
            l = static_cast<uint16_t>( version >= 3 ? b.u16() : 16 );
        for ( auto & d : m.from )
            for ( int16_t & v : d )
                v = static_cast<int16_t>( version >= 6 ? b.i32() : 0 );
        for ( uint32_t n = b.u16(); n-- && b.ok; ) {
            const Word is = word( b );
            const uint8_t fps = static_cast<uint8_t>( b.u8() ), key = static_cast<uint8_t>( version >= 5 ? b.u8() : 0 );
            int k = 0;
            while ( k < DOINGS && !is.is( DOING[k] ) )
                ++k;
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                const Word w = word( b );
                if ( k < DOINGS && w.n )
                    m.sequence[k][d] = Store::hash( ".h4d", 4, Store::hash( w.s, w.n, hashed( "actor_sequence." ) ) );
                if ( k == CONJURES && !_own->store().find( m.sequence[k][d] ) )
                    m.sequence[k][d] = 0; /* the behemoth names some that the game has not */
            }
            if ( k < DOINGS ) {
                m.fps[k] = std::max<uint8_t>( fps, 1 );
                m.key[k] = key;
            }
        }
        if ( version >= 4 ) {
            m.x = static_cast<int16_t>( b.i32() );
            m.y = static_cast<int16_t>( b.i32() );
        }
        const bool ok = b.ok;
        bigFree( p );
        return ok ? _models++ : -1;
    }

    bool Arena::ringOpen()
    {
        for ( uint32_t room = RING_; room >= RING_ / 4; room -= RING_ / 8 ) {
            const bool is = _ring.open( room );
            void * const left = is ? bigAlloc( 192 * 1024 ) : nullptr; /* for a figure that comes later */
            bigFree( left );
            if ( left )
                return true;
        }
        return _ring.open( RING_ / 4 );
    }
    Head * Arena::figure( const uint32_t hash, const uint32_t before )
    {
        Head * h = _own->sequence( hash, NUM, DEN, before );
        if ( !h && _ring.size() && _own->store().find( hash ) ) { /* no room to unpack it: that of the pictures, which are read again */
            _ring.close();
            h = _own->sequence( hash, NUM, DEN, before );
            if ( !h ) {
                soundLend( _lent = true );
                h = _own->sequence( hash, NUM, DEN, before );
                soundLend( false );
            }
            ringOpen();
        }
        return h;
    }
    Head * Arena::head( Model & m, const int doing, const int facing )
    {
        Head *& h = m.head[doing][facing];
        uint32_t & hash = m.sequence[doing][facing];
        if ( !h && hash ) {
            for ( int d = 0; d < DIRECTIONS; ++d ) /* two directions may have the same pictures */
                if ( d != facing && m.head[doing][d] && m.sequence[doing][d] == hash )
                    return m.head[doing][d];
            h = figure( hash );
            if ( !h ) {
                ++( _own->store().find( hash ) ? cramped : missing );
                hash = 0;
            }
        }
        return h;
    }
    uint32_t Arena::lasts( Model & m, const int doing, const int facing )
    {
        const Head * const h = head( m, doing, facing );
        return h ? std::max<uint32_t>( h->frames, 1 ) * 1000 / m.fps[doing] * 2 / 3 : 0;
    }

    void Arena::ready( Model & m, const int doing, const int facing, uint32_t & room )
    {
        Head * const h = head( m, doing, facing );
        for ( int i = 0; h && i < h->refs; ++i )
            if ( Ref & r = h->ref()[i]; !r.cached && r.bytes ) {
                if ( r.bytes > room )
                    return;
                room -= r.bytes;
                _ring.get( *_own, r );
                h3::alive();
            }
    }
    /* what those who stand there may do next lies in the file already when it is asked for. Nothing of it stays in the memory */
    void Arena::readies()
    {
        static const struct
        {
            uint8_t doing;
            int8_t turned;
        } NEXT[] = { { SETS_OFF, 1 }, { SETS_OFF, 7 }, { WALKS, 1 }, { WALKS, 7 }, { STOPS, 1 }, { STOPS, 7 }, { MELEE, 0 }, { RANGED, 0 }, { FLINCH, 0 } };
        constexpr int MANY = sizeof NEXT / sizeof *NEXT;
        if ( _readied >= _battle.fighters() * MANY )
            return;
        void * const room = bigAlloc( 400 * 1024 ); /* the unpacking takes it; without it nothing else has to give way */
        bigFree( room );
        if ( !room ) {
            _readied = FIELD * MANY;
            return;
        }
        const auto & next = NEXT[_readied % MANY];
        const Look & l = _r->look[_readied++ / MANY];
        if ( !l.there || l.dead )
            return;
        const Model & m = _r->model[l.model];
        const int d = ( l.facing + next.turned ) % DIRECTIONS;
        if ( m.sequence[next.doing][d] && !m.head[next.doing][d] )
            bigFree( _own->sequence( m.sequence[next.doing][d], NUM, DEN ) );
    }

    /* the cell's upper corner on the screen */
    void Arena::place( const float row, const float column, const float up, int & x, int & y ) const
    {
        x = static_cast<int>( floorf( ( ( column - row ) * 16 + 590 ) * NUM / DEN + 0.5f ) );
        y = static_cast<int>( floorf( ( ( column + row ) * 8 - 304 - up ) * NUM / DEN + 0.5f ) );
    }

    /* a figure's pictures are drawn around the middle of its feet */
    Arena::Seen Arena::seenAt( const Model & m, Head * const h, const float row, const float column, const float up, const int frame ) const
    {
        int x, y;
        place( row, column, up - static_cast<float>( m.foot * 8 + m.y ), x, y );
        return { h, static_cast<int16_t>( x + m.x * NUM / DEN ), static_cast<int16_t>( y ), static_cast<int16_t>( frame ) };
    }

    int Arena::nameOf( char * const to, const size_t room, const uint16_t what ) const
    {
        return _world->called( to, room, what );
    }
    int Arena::comes( const uint16_t what )
    {
        char name[64];
        nameOf( name, sizeof name, what );
        const int is = model( name );
        if ( is < 0 )
            return 0;
        const int foot = _r->model[is].foot;
        char file[60];
        for ( int k = 0; k < 2; ++k )
            if ( foot < 8 && !_r->mark[k][foot] ) {
                snprintf( file, sizeof file, "combat_object.%s_shadow.%d.h4d", k ? "target" : "active", foot );
                _r->mark[k][foot] = figure( hashed( file ), 14 );
            }
        return foot;
    }
    bool Arena::figures()
    {
        for ( int i = 0; i < _battle.fighters(); ++i ) {
            const Fighter & f = _battle.fighter( i );
            char name[64];
            nameOf( name, sizeof name, f.what );
            const int is = model( name );
            if ( is < 0 ) {
                lastError = "a figure for the battle is missing";
                return false;
            }
            _battle.feet( i, _r->model[is].foot );
            Look & l = _r->look[i];
            l.model = static_cast<int8_t>( is );
            l.there = true;
            if ( !head( _r->model[is], IDLE, f.facing ) && !head( _r->model[is], STAND, f.facing ) )
                return false;
            for ( const int k : { SETS_OFF, WALKS, STOPS } )
                head( _r->model[is], k, f.facing );
            h3::alive();
        }
        char name[64];
        for ( int k = 0; k < 2; ++k ) {
            snprintf( name, sizeof name, "%s.%s", LABELS, COLOUR[std::min<int>( _foe[k].player, NOBODY )] );
            _r->label[k] = _pack->group( name, 4, 5 );
            if ( !_r->label[k] )
                return false;
        }
        return true;
    }

    /* What stands in the field: the game's table says how likely each kind is on a ground and beside the others */
    bool Arena::scatter( const Map & map, const Spot & at )
    {
        constexpr int KINDS = 40, NEAR_ = 5;
        struct Kind
        {
            Word word;
            uint16_t first, n;
        };
        struct Model_
        {
            Word name;
            uint8_t rows, columns, fps, kind;
            bool lies, blocks, slows, hides;
        };
        struct Work
        {
            int8_t on[CAVE + 1][KINDS];
            int16_t beside[KINDS][KINDS];
            uint8_t taken[Battle::SIZE * Battle::SIZE]; /* 1: nothing may stand there; 2: something does */
            Kind kind[KINDS];
            Bush bush[Battle::BUSHES];
            uint8_t is[Battle::BUSHES];
        };
        uint32_t size = 0;
        uint8_t * const file = _own->store().load( "combat_header_table_cache.combat_header", size );
        Work * const w = static_cast<Work *>( bigAlloc( sizeof( Work ) ) );
        Bytes b( file, file ? size : 0 );
        b.take( 20 );
        const uint32_t models = file ? b.u32() : 0;
        Model_ * const list = static_cast<Model_ *>( bigAlloc( ( models + 1 ) * sizeof( Model_ ) ) );
        if ( !file || !w || !list ) {
            for ( void * p : { static_cast<void *>( file ), static_cast<void *>( w ), static_cast<void *>( list ) } )
                bigFree( p );
            lastError = "no memory for what stands in the field";
            return false;
        }
        memset( static_cast<void *>( w ), 0, sizeof *w );
        Table t( _own->store(), "table.combat_obstacles" );
        t.row();
        int kinds = 0;
        for ( uint32_t i = 2; i < t.cells() && kinds < KINDS; ++i )
            if ( const Word c = t.cell( i ); c.n )
                w->kind[kinds++].word = c;
        const auto often = [&]( const Word & c ) { return c.is( "rare" ) ? 1 : c.is( "seldom" ) ? 2 : c.is( "common" ) ? 3 : c.is( "usually" ) ? 4 : 0; };
        for ( int part = 0, row = 0; t.row() && part < 3; ++row ) {
            if ( t.cell( 0 ).n && row ) {
                ++part;
                row = 0;
            }
            static const char * const GROUND_[CAVE + 1] = { "water", "grass", "rough", "swamp", "volcanic", "snow", "sand", "dirt", "subterranean" };
            for ( int g = 0; g <= CAVE && part == 0; ++g )
                if ( t.cell( 1 ).is( GROUND_[g] ) )
                    for ( int k = 0; k < kinds; ++k )
                        w->on[g][k] = static_cast<int8_t>( std::min( often( t.cell( k + 2 ) ) * 10 - ( often( t.cell( k + 2 ) ) == 1 ? 5 : often( t.cell( k + 2 ) ) == 4 ? 10 : often( t.cell( k + 2 ) ) == 3 ? 10 : 10 ), 30 ) );
            static const int16_t BESIDE[5] = { -5000, 0, 10, 30, 100 };
            if ( part == 1 && row < kinds )
                for ( int k = 0; k < kinds; ++k )
                    w->beside[row][k] = BESIDE[often( t.cell( k + 2 ) )];
        }
        uint32_t n = 0;
        for ( uint32_t i = 0; i < models && b.ok; ++i ) {
            Model_ & m = list[n];
            m = {};
            m.name = Word{ nullptr, b.u32() };
            m.name.s = reinterpret_cast<const char *>( b.take( m.name.n ) );
            b.u16();
            m.rows = static_cast<uint8_t>( b.u8() );
            m.columns = static_cast<uint8_t>( b.u8() );
            b.u8();
            m.fps = static_cast<uint8_t>( b.u8() );
            m.lies = b.u8();
            m.blocks = b.u8();
            b.u8();
            b.u8();
            m.slows = b.u8();
            m.hides = b.u8();
            b.u16();
            const Word kind = word( b );
            int k = 0;
            while ( k < kinds && !alike( kind, w->kind[k].word ) )
                ++k;
            if ( !b.ok || k == kinds )
                continue;
            m.kind = static_cast<uint8_t>( k );
            ++w->kind[k].n;
            ++n;
        }
        const auto chance = [this]( const int below ) {
            _chance = _chance * 1103515245u + 12345u;
            return static_cast<int>( ( _chance >> 16 & 32767 ) % static_cast<uint32_t>( std::max( below, 1 ) ) );
        };
        /* the armies have room, and there are ways from one to the other */
        const auto clear = [&]( const float row, const float column, const float radius ) {
            for ( int r = static_cast<int>( row - radius ); r <= static_cast<int>( row + radius ); ++r )
                for ( int c = static_cast<int>( column - radius ); c <= static_cast<int>( column + radius ); ++c )
                    if ( Battle::there( r, c ) )
                        w->taken[r * Battle::SIZE + c] = 1;
        };
        const int front = _r->fort.level ? std::max( _r->fort.front(), _r->fort.moat() + 4 ) : 0;
        for ( int r = 0; r < front; ++r )
            memset( w->taken + r * Battle::SIZE, 1, Battle::SIZE );
        if ( front ) /* and room before the gate */
            clear( static_cast<float>( front + 3 ), static_cast<float>( _battle.gate().column + _battle.gate().columns / 2 ), 7 );
        int from[2][2] = { { 999, 999 }, { 999, 999 } }, to[2][2] = {};
        for ( int i = 0; i < _battle.fighters(); ++i ) { /* before begin() these are the middles */
            const Fighter & f = _battle.fighter( i );
            clear( f.row, f.column, static_cast<float>( f.foot ) * 0.5f + 3 );
            from[f.side][0] = std::min<int>( from[f.side][0], f.row );
            from[f.side][1] = std::min<int>( from[f.side][1], f.column );
            to[f.side][0] = std::max<int>( to[f.side][0], f.row );
            to[f.side][1] = std::max<int>( to[f.side][1], f.column );
        }
        for ( int i = 0; i < 3; ++i ) {
            const int r0 = from[0][0], r1 = to[1][0], c0 = from[0][1] + chance( to[0][1] - from[0][1] + 1 ), c1 = from[1][1] + chance( to[1][1] - from[1][1] + 1 );
            for ( int k = 0; k <= 60; ++k )
                clear( static_cast<float>( r0 ) + static_cast<float>( ( r1 - r0 ) * k ) / 60, static_cast<float>( c0 ) + static_cast<float>( ( c1 - c0 ) * k ) / 60, i ? 2.5f : 4.5f );
        }
        const auto groundAt = [&]( const int row, const int column ) {
            const Cell * const c = map.cell( at.row + ( row - 51 + 200 ) / 2 - 100, at.column + ( column - 51 + 200 ) / 2 - 100, at.level );
            return !c || c->over >> 2 & 3 ? static_cast<int>( _battle.ground() ) : c->over & 3 ? -1 : c->ground & 31;
        };
        bool ok = true;
        int bushes = 0;
        const int cells = Battle::SIZE * Battle::SIZE, start = chance( cells );
        for ( int i = 0; i < cells && bushes < Battle::BUSHES * 2 / 3 && _things < THINGS; ++i ) {
            const int is = static_cast<int>( ( start + static_cast<int64_t>( i ) * 4801 ) % cells ), row = is / Battle::SIZE, column = is % Battle::SIZE;
            if ( !Battle::there( row, column ) || w->taken[is] )
                continue;
            const int g = groundAt( row, column );
            if ( g < 0 || g > CAVE )
                continue;
            int weight[KINDS], all = 0;
            bool beside = false;
            for ( int k = 0; k < kinds; ++k )
                weight[k] = w->on[g][k];
            for ( int j = 0; j < bushes; ++j )
                if ( abs( w->bush[j].row - row ) <= NEAR_ && abs( w->bush[j].column - column ) <= NEAR_ ) {
                    beside = true;
                    for ( int k = 0; k < kinds; ++k )
                        weight[k] += w->beside[w->is[j]][k];
                }
            if ( chance( 1000 ) >= ( beside ? 60 : 20 ) )
                continue;
            for ( int k = 0; k < kinds; ++k ) {
                weight[k] = !w->on[g][k] || !w->kind[k].n ? 0 : std::max( weight[k], 0 );
                all += weight[k];
            }
            if ( !all )
                continue;
            int kind = 0;
            for ( int k = chance( all ); k >= weight[kind]; ++kind )
                k -= weight[kind];
            int number = chance( w->kind[kind].n );
            const Model_ * m = list;
            while ( m->kind != kind || number-- )
                ++m;
            Bush bush{ static_cast<uint16_t>( m - list ), static_cast<int16_t>( row ), static_cast<int16_t>( column ), m->rows, m->columns, m->blocks, m->slows, m->hides };
            bool free = true;
            for ( int r = 0; r < m->rows && free; ++r )
                for ( int c = 0; c < m->columns && free; ++c )
                    free = Battle::there( row + r, column + c ) && !w->taken[( row + r ) * Battle::SIZE + column + c];
            if ( !free || !_battle.put( bush ) )
                continue;
            for ( int r = 0; r < m->rows; ++r )
                for ( int c = 0; c < m->columns; ++c )
                    w->taken[( row + r ) * Battle::SIZE + column + c] = 2;
            w->is[bushes] = static_cast<uint8_t>( kind );
            w->bush[bushes++] = bush;
            Head * const h = figure( Store::hash( ".h4d", 4, Store::hash( m->name.s, m->name.n, hashed( "combat_object." ) ) ), 14 );
            if ( !h ) {
                ++missing;
                continue;
            }
            int x, y;
            place( static_cast<float>( row ), static_cast<float>( column ), 0, x, y );
            const Seen seen{ h, static_cast<int16_t>( x ), static_cast<int16_t>( y ), 0 };
            const Canvas land_{ _land, 0, 0, LAND_W, LAND_H };
            show( land_, land_.box(), seen, SHADOW );
            if ( m->lies ) {
                show( land_, land_.box(), seen, PICTURE );
                _ring.close(); /* it knows of this head */
                bigFree( h );
                ok = ok && ringOpen();
            }
            else
                _r->thing[_things++] = { h, seen.x, seen.y, static_cast<int16_t>( depthOf( static_cast<float>( row ), static_cast<float>( column ), m->rows, m->columns ) * 4 ), -32000, 32000, false, 0, -1 };
            h3::alive();
        }
        bigFree( list );
        bigFree( w );
        bigFree( file );
        return ok;
    }

    /* The ground of the map around the place, as far as it is seen: pieces of 160 x 32 become 75 x 15 */
    bool Arena::land( View & view, const Spot & at )
    {
        _land = static_cast<uint16_t *>( bigAlloc( LAND_W * LAND_H * sizeof( uint16_t ) ) );
        if ( !_land ) {
            lastError = "no memory for a battlefield";
            return false;
        }
        constexpr int W = 160, H = 32, TO_W = W * NUM / DEN, TO_H = H * NUM / DEN;
        static_assert( W * H <= CANVAS && LAND_H % TO_H == 0 && LAND_W % TO_W == 0 );
        /* which pixels, and how much of them by fifteenths, make one */
        struct Mean
        {
            uint8_t from, n, part[4];
        } mean[TO_W];
        for ( int i = 0; i < TO_W; ++i ) {
            const int a = i * DEN, e = a + DEN;
            mean[i] = { static_cast<uint8_t>( a / NUM ), 0, {} };
            for ( int k = a / NUM; k * NUM < e; ++k )
                mean[i].part[mean[i].n++] = static_cast<uint8_t>( std::min( e, ( k + 1 ) * NUM ) - std::max( a, k * NUM ) );
        }
        const int moat = _r->fort.level ? _r->fort.moat() : 0;
        /* 0, 0 of land() is a cell of the map; the battle's middle cell is there */
        for ( int j = 0; j < LAND_H / TO_H; ++j )
            for ( int i = 0; i < LAND_W / TO_W; ++i ) {
                const Canvas c{ _canvas, i * W - 590, j * H + 304 - ( moat ? 832 : 816 ), W, H }; /* the edges of the map's cells are at even rows then */
                if ( moat )
                    view.land( c, at, moat / 2 - 26 );
                else
                    view.land( c, at );
                for ( int y = 0; y < TO_H; ++y )
                    for ( int x = 0; x < TO_W; ++x ) {
                        const Mean &v = mean[y], &h = mean[x];
                        uint32_t r = 0, g = 0, b = 0;
                        for ( int k = 0; k < v.n; ++k )
                            for ( int l = 0; l < h.n; ++l ) {
                                const uint32_t p = _canvas[( v.from + k ) * W + h.from + l], m = static_cast<uint32_t>( v.part[k] * h.part[l] );
                                r += ( p >> 11 ) * m;
                                g += ( p >> 5 & 63 ) * m;
                                b += ( p & 31 ) * m;
                            }
                        constexpr uint32_t ALL = DEN * DEN, HALF = ALL / 2;
                        _land[( j * TO_H + y ) * LAND_W + i * TO_W + x] = static_cast<uint16_t>( ( r + HALF ) / ALL << 11 | ( g + HALF ) / ALL << 5 | ( b + HALF ) / ALL );
                    }
                h3::alive();
            }
        return true;
    }

    /* the castle: its floor and its shadows are painted into the land, what stands there comes among the figures */
    bool Arena::walls()
    {
        const Fort & f = _r->fort;
        const Canvas land_{ _land, 0, 0, LAND_W, LAND_H };
        const auto seen = [&]( Head * const h, const Fort::Piece & p ) {
            int x, y;
            place( static_cast<float>( p.row ) / 16, static_cast<float>( p.column ) / 16, 0, x, y );
            return Seen{ h, static_cast<int16_t>( x ), static_cast<int16_t>( y ), 0 };
        };
        const auto drop = [&]( Head *& h ) {
            _ring.close(); /* it knows of this head */
            bigFree( h );
            h = nullptr;
            return ringOpen();
        };
        Head * floor = nullptr;
        uint32_t is = 0;
        for ( int i = 0; i < f.n; ++i ) {
            const Fort::Piece & p = f.piece[i];
            if ( p.kind != Fort::FLOOR )
                continue;
            if ( p.name != is ) {
                if ( floor && !drop( floor ) )
                    return false;
                is = p.name;
                floor = figure( is, 14 );
                missing += !floor;
            }
            show( land_, land_.box(), seen( floor, p ), SHADOW );
            show( land_, land_.box(), seen( floor, p ), PICTURE );
            h3::alive();
        }
        if ( floor && !drop( floor ) )
            return false;
        for ( int i = 0, towers = 0; i < f.n; ++i ) {
            const Fort::Piece & p = f.piece[i];
            if ( p.kind == Fort::FLOOR )
                continue;
            Head * h = nullptr;
            bool same = false;
            if ( p.kind == Fort::GATE ) {
                Door & d = _r->door;
                for ( int k = 0; k < 4; ++k )
                    if ( !d.head[k] && !( d.head[k] = figure( f.gate[k], 14 ) ) )
                        ++missing;
                h = d.head[3];
                same = true;
                d.thing = static_cast<int16_t>( _things );
                d.fps = p.fps;
                d.left = _battle.gate().left;
            }
            else {
                for ( int k = 0; k < i && !h; ++k )
                    if ( f.piece[k].name == p.name )
                        for ( int t = 0; t < _things && !h; ++t )
                            if ( _r->thing[t].tower == -2 - k )
                                h = _r->thing[t].head, same = true;
                if ( !h && !( h = figure( p.name, 14 ) ) )
                    ++missing;
            }
            if ( !h )
                continue;
            const Seen s = seen( h, p );
            show( land_, land_.box(), s, SHADOW );
            const float row = static_cast<float>( p.row ) / 16, column = static_cast<float>( p.column ) / 16;
            const bool along = p.columns * 2 >= p.rows * 3, down = p.rows * 2 >= p.columns * 3;
            const int strips = p.kind == Fort::WALL && ( along || down ) ? ( std::max( p.rows, p.columns ) + 1 ) / 2 : 1;
            for ( int k = 0; k < strips && _things < THINGS; ++k ) {
                Thing_ & t = _r->thing[_things++];
                t = { h, s.x, s.y, 0, -32000, 32000, same || k, static_cast<uint8_t>( p.kind + 1 ), static_cast<int8_t>( -2 - i ) };
                const float at = static_cast<float>( 2 * k );
                t.depth = static_cast<int16_t>( ( strips == 1 ? depthOf( row, column, p.rows, p.columns ) : along ? depthOf( row, column + at, p.rows, 2 ) : depthOf( row + at, column, 2, p.columns ) ) * 4 );
                if ( strips > 1 ) { /* cut along the wall's middle */
                    int a, b, y;
                    if ( along ) {
                        place( row + static_cast<float>( p.rows ) * 0.5f, column + at, 0, a, y );
                        place( row + static_cast<float>( p.rows ) * 0.5f, column + at + 2, 0, b, y );
                    }
                    else {
                        place( row + at + 2, column + static_cast<float>( p.columns ) * 0.5f, 0, a, y );
                        place( row + at, column + static_cast<float>( p.columns ) * 0.5f, 0, b, y );
                    }
                    if ( along ? k > 0 : k < strips - 1 )
                        t.x0 = static_cast<int16_t>( a );
                    if ( along ? k < strips - 1 : k > 0 )
                        t.x1 = static_cast<int16_t>( b );
                }
                if ( p.kind == Fort::TOWER && towers < _battle.towers() )
                    t.tower = static_cast<int8_t>( towers++ );
            }
            h3::alive();
        }
        return true;
    }
    int Arena::upAt( const int foot, const float row, const float column ) const
    {
        const int t = _battle.towers() ? _battle.towerAt( foot, static_cast<int>( row ), static_cast<int>( column ) ) : -1;
        return t < 0 ? 0 : _battle.tower( t ).high - 16;
    }

    /* ---- the gate ---- */
    uint32_t Arena::doorLasts() const
    {
        const Head * const h = _r->door.head[3];
        return h ? std::max<uint32_t>( h->frames, 1 ) * 1000 / std::max<int>( _r->door.fps, 1 ) * 2 / 3 : 0;
    }
    Arena::Seen Arena::doorAt( const uint32_t ms ) const
    {
        const Door & d = _r->door;
        const Thing_ & t = _r->thing[d.thing];
        const int most = std::max<int>( _battle.gate().most, 1 );
        Head * const h = d.head[std::clamp( ( d.left * 3 + most - 1 ) / most, 0, 3 )];
        const int last = h ? std::max<int>( h->frames, 1 ) - 1 : 0;
        const int at = d.moves ? std::min<int>( static_cast<int>( ( ms - d.since ) * d.fps * 3 / 2000 ), last ) : last;
        return { h, t.x, t.y, static_cast<int16_t>( d.left <= 0 ? 0 : d.moves == 2 ? last - at : d.moves || d.open ? at : 0 ) };
    }

    bool Arena::open( Pack & own, Pack & p, View & view, const Map & map, World & world, const Foe & first, const Foe & second, const Spot & place_, const bool sea, const uint32_t seed, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _own = &own;
        _pack = &p;
        _world = &world;
        _screen = screen;
        _canvas = canvas;
        _foe[0] = first;
        _foe[1] = second;
        _chance = seed;
        view.calm();
        void * const room = bigAlloc( sizeof( Room ) );
        if ( !room )
            lastError = "no memory for a battle";
        else {
            memset( room, 0, sizeof( Room ) );
            _r = new ( room ) Room;
        }
        const Cell * const c = map.cell( place_.row, place_.column, place_.level );
        const int ground = c ? c->ground & 31 : GRASS;
        /* beside the map's edge the field is moved into the map */
        const auto within = []( const int v, const int from, const int to ) { return from > to ? ( from + to ) / 2 : std::clamp( v, from, to ); };
        const int x = within( place_.column - place_.row, 21 - map.size / 2, map.size - map.size / 2 - 21 ), y = within( place_.column + place_.row - map.size, 35 - map.size / 2, map.size - map.size / 2 - 36 ) + map.size;
        const Spot at{ static_cast<int16_t>( ( y - x ) / 2 ), static_cast<int16_t>( ( y - x ) / 2 + x ), place_.level, false };
        bool ok = room && ( !second.walls || sea || _r->fort.read( own.store(), second.kind, second.walls ) ) && land( view, at );
        view.rest();
        ok = ok && _battle.open( world, first.army, second.army, static_cast<Ground>( sea ? WATER : ground <= CAVE ? ground : GRASS ), sea, seed, _r->fort.level ? &_r->fort : nullptr );
        _battle.dull = static_cast<uint8_t>( world.setup.level ? 0 : ( first.mine ? 0 : 1 ) | ( second.mine ? 0 : 2 ) );
        ok = ok && ringOpen() && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.10" ) && _large.open( p.store(), "font.prose_antique.18" );
        ok = ok && figures() && walls() && scatter( map, at );
        char name[60];
        for ( int foot = 2; foot < 8 && ok; ++foot )
            for ( int k = 0; k < 2; ++k ) {
                bool used = false;
                for ( int i = 0; i < _battle.fighters(); ++i )
                    used = used || _battle.fighter( i ).foot == foot;
                snprintf( name, sizeof name, "combat_object.%s_shadow.%d.h4d", k ? "target" : "active", foot );
                if ( used && !( _r->mark[k][foot] = figure( hashed( name ), 14 ) ) )
                    ++missing;
            }
        if ( ok ) {
            _battle.asks( []( void * const a, const uint16_t what ) { return static_cast<Arena *>( a )->comes( what ); }, this );
            for ( int i = _battle.fighters(); i < FIELD; ++i )
                _r->look[i].dead = true;
            _battle.begin();
            for ( int i = 0; i < _battle.fighters(); ++i ) {
                const Fighter & f = _battle.fighter( i );
                Look & l = _r->look[i];
                l.row = f.row;
                l.column = f.column;
                l.facing = f.facing;
                l.many = f.many;
                l.hits = f.hits();
                start( i, IDLE, static_cast<uint32_t>( i * 377 ), false );
                move( l, 0 );
            }
            ok = own.sync() && p.sync();
        }
        if ( !ok ) {
            const char * const why = lastError;
            close();
            lastError = why;
        }
        return ok;
    }

    void Arena::close()
    {
        _ring.close(); /* before the heads, for it knows of them */
        if ( _r ) {
            for ( Model & m : _r->model )
                for ( auto & d : m.head )
                    for ( Head * h : d )
                        bigFree( h );
            for ( Thing_ & t : _r->thing )
                if ( !t.same )
                    bigFree( t.head );
            for ( Head * h : _r->door.head )
                bigFree( h );
            for ( auto & k : _r->mark )
                for ( Head * h : k )
                    bigFree( h );
            for ( Head * h : _r->label )
                bigFree( h );
            for ( Head * h : _r->light )
                bigFree( h );
            for ( Part & p : _r->part )
                bigFree( p.data );
            _r->notice.close();
            _r->detail.close();
            _r->reel.close();
            _r->~Room();
            bigFree( _r );
        }
        bigFree( _land );
        _battle.close();
        _font.close();
        _small.close();
        _large.close();
        if ( _lent ) { /* to where it was: what is free stays in one piece */
            soundLend( true );
            soundLend( false );
        }
        *this = {};
    }

    /* ---- how it is drawn ---- */
    void Arena::show( const Canvas & c, const Box & clip, const Seen & s, const What what )
    {
        if ( !s.head || Box{ s.head->x0, s.head->y0, s.head->x1, s.head->y1 }.moved( s.x, s.y ).cut( clip ).empty() )
            return;
        Ref * const ref = s.head->ref();
        for ( int i = 0; i < s.head->refs; ++i ) {
            Ref & r = ref[i];
            if ( r.what != what || ( r.frame && r.frame != s.frame + 1 ) || r.box().moved( s.x, s.y ).cut( clip ).empty() )
                continue;
            if ( const uint8_t * const data = _ring.get( *_own, r ) )
                skinDraw( c, clip, r, data, true, s.x, s.y );
            else
                ++missing;
        }
    }
    void Arena::put( const Canvas & c, const Part * const p, const int x, const int y, const Box * const clip ) const
    {
        if ( p && p->data )
            skinDraw( c, clip ? *clip : c.box(), p->ref, p->data, true, x, y );
    }
    void Arena::middle( const Canvas & c, const Font & f, const Box & in, const char * const s, const uint16_t colour ) const
    {
        f.draw( c, ( in.x0 + in.x1 - f.width( s ) ) / 2, ( in.y0 + in.y1 - f.height() ) / 2, s, colour, colour == 0xFFFF ? 0 : 0xCE59 );
    }

    /* the land, and in blue where the acting one can go */
    void H3_FAST( Arena::ground )( const Canvas & c ) const
    {
        const int w = std::min( c.w, FIELD_W - c.x );
        const uint8_t * const reach_ = _r->reach;
        const bool grid = habits.grid, shade = habits.shade && _shade;
        for ( int j = 0; j < c.h; ++j ) {
            uint16_t * out = c.px + j * c.w;
            const uint16_t * from = _land + ( c.y + j ) * LAND_W + c.x;
            if ( w > 0 )
                memcpy( out, from, w * sizeof *out );
            if ( w < c.w )
                memset( out + std::max( w, 0 ), 0, ( c.w - std::max( w, 0 ) ) * sizeof *out );
            if ( !shade && !grid )
                continue;
            /* a pixel is 32/15 of the game's, a cell 32 and 16 of those; the middle of the pixel */
const int x = c.x * 2 + 1 - 553, y = ( ( c.y + j ) * 2 + 1 ) * 2 + 570; /* 590 * 30 / 32, 304 * 30 / 16 */
            int column = y + x, row = y - x; /* by 30ths */
            for ( int i = 0; i < w; ++i, ++out, column += 2, row -= 2 ) {
                const int at = row / 30 * Battle::SIZE + column / 30;
                if ( shade && reach_[at >> 3] >> ( at & 7 ) & 1 )
                    *out = mix( *out, 0x3199, 5 );
                if ( grid && ( row % 30 < 2 || column % 30 < 2 ) && Battle::there( row / 30, column / 30 ) )
                    *out = mix( *out, 0, 6 );
            }
        }
    }

    Box Arena::floatAt( const Float & f ) const
    {
        const int w = ( f.icon ? f.icon->ref.x1 + 2 : 0 ) + _large.width( f.s ) + 2, x = std::clamp( f.x - f.up, 0, std::max( 0, PANEL_X - w ) ), y = f.y - f.up; /* up and to the left */
        return { x, y - 20, x + w, y + 20 };
    }
    Box Arena::labelAt( const Look & l ) const
    {
        return { l.labelX - 18, l.labelY - 23, l.labelX + 18, l.labelY + 24 };
    }
    Box Arena::buttonAt( const int i ) const
    {
        const int x = fifths( 708 ), y = fifths( 21 + 51 * i );
        return { x, y, x + 57, y + 38 };
    }
    bool Arena::dead( const int button ) const
    {
        const int who = _battle.acting();
        const bool mine = ours() && !plays();
        switch ( button ) {
        case DEFEND:
            return !mine;
        case WAIT:
            return !mine || _battle.fighter( who ).waits;
        case HAND:
            return !mine || !_battle.fighter( who ).is( SHOOTS );
        case AUTO: /* while something is shown the original has only the settings alive; ours stays so when it fights by itself, to end that */
            return _battle.over() != Battle::GOES_ON || ( plays() && !( _auto >> leads() & 1 ) );
        case RETREAT:
        case SURRENDER:
            return !mine;
        case CAST:
            return !mine || !_battle.fighter( who ).casts();
        case OPTIONS:
            return false;
        default:
            return true;
        }
    }

    void Arena::panel( const Canvas & c )
    {
        for ( const char * const s : { "Background", "Border" } )
            put( c, part( BAR, s ), 0, 0 );
        char group[64];
        for ( int i = 0; i < BUTTONS; ++i ) {
            const Box b = buttonAt( i );
            if ( Box{ b.x0 - 4, b.y0 - 4, b.x1 + 10, b.y1 + 10 }.cut( c.box() ).empty() )
                continue;
            const char * name = KIND_[i];
            if ( i == HAND && ours() && _battle.canShoot( _battle.acting() ) && !_hand )
                name = "shoot";
            if ( i == CAST && _spell >= 0 )
                name = "cancel_spell";
            snprintf( group, sizeof group, "%s.%s", BUTTON, name );
            put( c, part( group, dead( i ) ? ( i == CAST && _spell >= 0 ? "disabled" : "Disabled" ) : i == CAST && _spell >= 0 ? ( i == _button ? "highlighted" : "released" ) : i == AUTO && _auto >> leads() & 1 ? "Pressed" : i == _button ? "Highlighted" : "Released" ), b.x0, b.y0 );
        }
        const bool tells_ = _now < _r->deedTill;
        const int who = tells_ ? _r->deedOf : plays() && _r->doer < _battle.fighters() ? _r->doer : _battle.acting();
        if ( who < 0 || c.y + c.h <= fifths( 430 ) )
            return;
        const Fighter & f = _battle.fighter( who );
        const int x = fifths( 719 ), y = fifths( 455 ); /* in the middle of the ring */
        if ( f.hero() ) {
            snprintf( group, sizeof group, "layers.icons.hero.%s.52", SCHOOL[faceIn( *_pack, *_world, f.what & ~HERO )] );
            put( c, part( group, _world->hero( f.what & ~HERO ).face ), x, y );
        }
        else
            put( c, part( FACES, _world->creature( f.what ).word ), x, y );
        put( c, part( BAR, "Ring_Released" ), 0, 0 );
        if ( tells_ )
            return block( c, _font, _small, { fifths( 708 ), fifths( 522 ), fifths( 783 ), fifths( 572 ) }, _r->deed );
        put( c, part( BAR, "Health_Icon" ), 0, 0 );
        char s[24];
        snprintf( s, sizeof s, "%ld", static_cast<long>( f.health - f.hurt ) );
        middle( c, _font, { fifths( 744 ), fifths( 531 ), fifths( 782 ), fifths( 564 ) }, s, 0x0020 );
    }

    void Arena::draw( const Canvas & c )
    {
        const Box all = c.box();
        if ( _ends )
            return window( c );
        ground( c );
        const Box field = all.cut( { 0, 0, FIELD_W, SHOW_H } );
        if ( !field.empty() ) {
            const auto under_ = [&]( const int who, const int k ) {
                const Look & l = _r->look[who];
                int x, y;
                place( l.row, l.column, l.up, x, y );
                const Seen s{ _r->mark[k][_battle.fighter( who ).foot & 7], static_cast<int16_t>( x ), static_cast<int16_t>( y ), 0 };
                show( c, field, s, SHADOW );
                show( c, field, s, PICTURE );
            };
            const auto marks_ = [&]( const int who ) {
                if ( who == _battle.acting() && !plays() )
                    under_( who, 0 );
                if ( who == _target && !plays() )
                    under_( who, 1 );
            };
            const int n = _battle.fighters(), acts_ = ours() && !plays() ? _battle.acting() : -1;
            if ( _r->fort.level && lies() )
                show( c, field, doorAt( _now ), PICTURE );
            for ( int i = 0; i < n; ++i )
                if ( !_r->look[i].up )
                    marks_( i );
            for ( int i = 0; i < n; ++i )
                if ( !_r->look[i].up )
                    show( c, field, _r->look[i].seen, SHADOW );
            for ( int i = 0; i < n; ++i ) /* who fell lies below the others */
                if ( _r->look[i].dead && !_r->look[i].up )
                    show( c, field, _r->look[i].seen, PICTURE );
            bool before = false; /* what comes now stands before who acts */
            Box about = {};
            if ( acts_ >= 0 ) { /* always the same, whatever it does there */
                const Look & l = _r->look[acts_];
                const float half = static_cast<float>( _battle.fighter( acts_ ).foot ) * 0.5f;
                int x, y;
                place( l.row + half, l.column + half, l.up, x, y );
                about = { x - 24, y - _r->model[l.model].high * NUM / DEN, x + 24, y + 12 };
            }
            for ( int i = 0; i < FIELD + _things; ++i ) {
                const int is = _r->order[i];
                if ( is < FIELD ) {
                    if ( _r->look[is].up )
                        marks_( is );
                    if ( !_r->look[is].dead || _r->look[is].up )
                        show( c, field, _r->look[is].seen, PICTURE );
                    before = before || is == acts_;
                    continue;
                }
                const Thing_ & t = _r->thing[is - FIELD];
                Seen s{ t.head, t.x, t.y, 0 };
                if ( t.part == Fort::GATE + 1 ) {
                    if ( lies() )
                        continue;
                    s = doorAt( _now );
                }
                const Box clip = field.cut( { t.x0, 0, t.x1, SHOW_H } );
                const Box over = before && t.part ? about.cut( boxOf( s ) ).cut( { t.x0, 0, t.x1, SHOW_H } ) : Box{};
                if ( over.empty() || clip.cut( boxOf( s ) ).empty() ) {
                    show( c, clip, s, PICTURE );
                    continue;
                }
                memcpy( _r->behind, c.px, static_cast<size_t>( c.w * c.h ) * sizeof *c.px ); /* he is seen through it */
                show( c, clip, s, PICTURE );
                for ( int k = c.w * c.h; k--; )
                    if ( c.px[k] != _r->behind[k] )
                        c.px[k] = mix( c.px[k], _r->behind[k], 8 );
            }
            for ( const Missile & m : _r->missile )
                if ( m.on )
                    show( c, field, m.seen, PICTURE );
            for ( const Glow & g : _r->glow )
                if ( g.on )
                    show( c, field, g.seen, PICTURE );
            for ( int i = 0; i < FIELD + _things; ++i ) {
                const int is = _r->order[i];
                if ( is >= FIELD || _r->look[is].dead )
                    continue;
                const Look & l = _r->look[is];
                const Box b = labelAt( l );
                if ( b.cut( field ).empty() )
                    continue;
                char name[24], group[64];
                const int side = _battle.commander( is );
                snprintf( name, sizeof name, l.lit ? "selected_%d" : "frame_1", l.lit );
                snprintf( group, sizeof group, "%s.%s", LABELS, COLOUR[std::min<int>( _foe[side].player, NOBODY )] );
                put( c, part( group, name ), b.x0, b.y0, &field );
                if ( _battle.fighter( is ).hero() ) { /* it has a bar instead of the number */
                    const int most = _battle.fighter( is ).health, x = b.x0 + fifths( 3 ), y = b.y0 + fifths( 15 );
                    put( c, part( HEALTH, "background" ), x, y, &field );
                    const Box part_ = Box{ x, y, x + 2 + 22 * std::clamp<int32_t>( l.hits, 0, most ) / std::max( most, 1 ), y + 20 }.cut( field );
                    put( c, part( HEALTH, "health_bar" ), x, y, &part_ );
                    const int whole = _world->mostPoints( _battle.fighter( is ).what & ~HERO );
                    const Box mana = Box{ x, y, x + 2 + 22 * std::clamp<int>( _battle.fighter( is ).points, 0, whole ) / std::max( whole, 1 ), y + 20 }.cut( field );
                    put( c, part( HEALTH, "mana_bar" ), x, y, &mana );
                }
                else {
                    snprintf( name, sizeof name, l.many > 9999 ? "%ldk" : "%ld", static_cast<long>( l.many > 9999 ? l.many / 1000 : l.many ) );
                    middle( c, _font, { b.x0 + fifths( 2 ), b.y0 + fifths( 11 ), b.x0 + fifths( 36 ), b.y0 + fifths( 32 ) }, name );
                }
            }
            for ( const Float & f : _r->rise )
                if ( f.on ) {
                    const int x = floatAt( f ).x0, y = f.y - f.up;
                    put( c, f.icon, x + _large.width( f.s ), y - ( f.icon ? ( f.icon->ref.y1 + f.icon->ref.y0 ) / 2 : 0 ), &field );
                    if ( c.x < PANEL_X )
                        _large.draw( c, x, y - _large.height() / 2, f.s, f.colour, 0x0020 );
                }
        }
        if ( c.x + c.w > PANEL_X )
            panel( c );
        _r->notice.draw( c );
        _r->detail.draw( c );
    }

    void Arena::paint( Box b )
    {
        b = b.cut( { 0, 0, SHOW_W, SHOW_H } );
        const Change change( b, _screen, 60000 ); /* not for what moves: each would wait for the beam */
        constexpr int WIDE = 160, HIGH = CANVAS / WIDE;
        for ( int y = b.y0; y < b.y1; y += HIGH )
            for ( int x = b.x0; x < b.x1; x += WIDE ) {
                const Canvas c{ _canvas, x, y, std::min( WIDE, b.x1 - x ), std::min( HIGH, b.y1 - y ) };
                draw( c );
                if ( h3::paletteCounting() )
                    for ( int i = 0; i < c.w * c.h; ++i )
                        h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
                else
                    toPalette( c, _screen + y * SHOW_W + x, SHOW_W );
                h3::alive();
            }
    }
    void Arena::mark( const Box & b )
    {
        const Box in_ = b.cut( { 0, 0, SHOW_W, SHOW_H } );
        if ( in_.empty() )
            return;
        const auto area = []( const Box & k ) { return ( k.x1 - k.x0 ) * ( k.y1 - k.y0 ); };
        for ( int i = 0; i < _marks; ++i ) /* together when that is no more to draw */
            if ( const Box both = _mark[i].with( in_ ); area( both ) <= ( area( _mark[i] ) + area( in_ ) ) * 5 / 4 ) {
                _mark[i] = both;
                return;
            }
        if ( _marks < MARKS )
            _mark[_marks++] = in_;
        else
            _mark[MARKS - 1] = _mark[MARKS - 1].with( in_ );
    }
    void Arena::count() const
    {
        const auto tint = []( const Tint & t, const uint32_t times ) {
            for ( int i = 0; i < 16; ++i )
                if ( t.weight[i] )
                    h3::paletteCount( ( t.colour[i] >> 11 ) << 3, ( t.colour[i] >> 5 & 63 ) << 2, ( t.colour[i] & 31 ) << 3, t.weight[i] * times );
        };
        for ( int i = 0; i < _battle.fighters(); ++i )
            for ( const auto & d : _r->model[_r->look[i].model].head )
                for ( const Head * const h : d )
                    if ( h )
                        tint( h->tint, 6 );
        Notice::count( *_pack, _canvas );
        Detail::count( *_pack, _canvas );
    }
    void Arena::all()
    {
        _marks = 0;
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    void Arena::film( const uint32_t ms )
    {
        if ( _ends && _r->reel.step( ms ) )
            paint( _r->reel.changed( _r->screenOfFilm.x0, _r->screenOfFilm.y0 ) );
    }

    /* ---- what moves ---- */
    void Arena::start( const int who, const Doing d, const uint32_t ms, const bool once )
    {
        Look & l = _r->look[who];
        l.doing = d;
        l.since = ms;
        l.till = once ? ms + lasts( _r->model[l.model], d, l.facing ) : 0;
        if ( uint32_t room = _ring.size() / 2; once && d != FIDGET )
            ready( _r->model[l.model], d, l.facing, room );
        static const char * const DOES[DOINGS] = { nullptr, nullptr, "fidget", "prewalk", "walk", "postwalk", "melee", "ranged", "flinch", "die", "block", "cast_spell" };
        if ( once && DOES[d] )
            voice( who, DOES[d] );
    }
    void Arena::voice( const int who, const char * const does )
    {
        char name[64];
        nameOf( name, sizeof name, _battle.fighter( who ).what );
        if ( strcmp( does, "walk" ) )
            soundOf( name, does );
        else if ( !( _walker = soundOf( name, does, true ) ) )
            soundOf( name, "prewalk" );
    }
    void Arena::doorSounds( const char * const does ) const
    {
        const int kind = _foe[1].walls ? _foe[1].kind : _foe[0].kind;
        char name[24];
        snprintf( name, sizeof name, "castle.%s", kind < TOWNS ? SCHOOL[kind] : "garrison" );
        soundOf( name, does );
    }
    bool Arena::busy( const int who ) const
    {
        const Look & l = _r->look[who];
        return l.there && !l.dead && l.till && l.doing != FIDGET;
    }

    /* where it is now, and what of it is seen */
    void Arena::move( Look & l, const uint32_t ms )
    {
        Model & m = _r->model[l.model];
        const int who = static_cast<int>( &l - _r->look );
        int doing = l.doing, frame = -1;
        if ( doing == WALKS ) {
            uint32_t at = ms - l.since;
            int k = 0;
            float way = 0;
            while ( k < 2 && at >= l.time[k] ) {
                at -= l.time[k];
                way += l.part[k++];
            }
            way += l.part[k] * static_cast<float>( std::min<uint32_t>( at, l.time[k] ) ) / static_cast<float>( std::max<uint32_t>( l.time[k], 1 ) );
            doing = SETS_OFF + k;
            int i = l.from;
            float step = 0;
            for ( ; i + 1 < l.from + l.steps; ++i ) {
                const Battle::Cell2 &a = _battle.step( i ), &b = _battle.step( i + 1 );
                step = a.row != b.row && a.column != b.column ? 22.6f : 16;
                if ( way < step || i + 2 == l.from + l.steps )
                    break;
                way -= step;
            }
            const Battle::Cell2 &a = _battle.step( i ), &b = _battle.step( std::min( i + 1, l.from + l.steps - 1 ) );
            const float part_ = step > 0 ? std::min( way / step, 1.0f ) : 1;
            l.row = static_cast<float>( a.row ) + static_cast<float>( b.row - a.row ) * part_;
            l.column = static_cast<float>( a.column ) + static_cast<float>( b.column - a.column ) * part_;
            for ( int d = 0; d < DIRECTIONS; ++d )
                if ( ROW_BY[d] == b.row - a.row && COLUMN_BY[d] == b.column - a.column )
                    l.facing = static_cast<uint8_t>( d );
            if ( !head( m, doing, l.facing ) )
                doing = head( m, WALKS, l.facing ) ? WALKS : IDLE;
            if ( const Head * const h = head( m, doing, l.facing ) )
                frame = static_cast<int>( at * m.fps[doing] * 3 / 2000 ) % std::max<int>( h->frames, 1 );
        }
        Head * h = head( m, doing, l.facing );
        if ( !h && doing == IDLE )
            h = head( m, doing = STAND, l.facing );
        if ( !h ) /* it has no such pictures */
            h = head( m, doing = head( m, IDLE, l.facing ) ? IDLE : STAND, l.facing );
        if ( h && frame < 0 ) {
            const uint32_t at = ms - l.since, frames = std::max<uint32_t>( h->frames, 1 );
            frame = static_cast<int>( l.till ? std::min( at * m.fps[doing] * 3 / 2000, frames - 1 ) : _battle.fighter( who ).ill[FROZEN] ? 0 : at * m.fps[doing] / 1000 % frames );
        }
        if ( l.dead && h )
            frame = std::max<int>( h->frames, 1 ) - 1;
        l.up = static_cast<int16_t>( l.doing == WALKS ? 0 : upAt( _battle.fighter( who ).foot, l.row, l.column ) );
        const Seen now = seenAt( m, h, l.row, l.column, l.up, frame );
        if ( !( now == l.seen ) ) {
            /* only what the two frames cover */
            const auto part_ = [&]( const Seen & s ) {
                Box b = {};
                for ( int i = 0; s.head && i < s.head->refs; ++i )
                    if ( const Ref & r = s.head->ref()[i]; !r.frame || r.frame == s.frame + 1 )
                        b = b.with( r.box() );
                return b.empty() ? boxOf( s ) : b.moved( s.x, s.y );
            };
            mark( part_( l.seen ) );
            l.seen = now;
            mark( part_( l.seen ) );
        }
        const int foot = _battle.fighter( who ).foot;
        const float half = static_cast<float>( foot ) * 0.5f;
        int x, y;
        place( l.row + half, l.column + half, static_cast<float>( m.high + LABEL_UP + l.up ), x, y );
        y = std::max( y, 23 );
        const uint8_t lit = !l.dead && who == _battle.acting() && !plays() ? static_cast<uint8_t>( 1 + ms / 110 % 8 ) : 0;
        if ( x != l.labelX || y != l.labelY || lit != l.lit ) {
            mark( labelAt( l ) );
            l.labelX = static_cast<int16_t>( x );
            l.labelY = static_cast<int16_t>( y );
            l.lit = lit;
            mark( labelAt( l ) );
        }
    }

    void Arena::rise( const int who, const char * const icon, const char * const s, const uint32_t ms )
    {
        const Look & l = _r->look[who];
        const float half = static_cast<float>( _battle.fighter( who ).foot ) * 0.5f;
        int x, y;
        place( l.row + half, l.column + half, static_cast<float>( _r->model[l.model].high + l.up ), x, y );
        rises( x, y, icon, s, ms, VOICE[std::min<int>( _foe[_battle.commander( who )].player, 6 )] );
    }
    int Arena::leads() const
    {
        if ( !_foe[0].mine || !_foe[1].mine )
            return _foe[1].mine;
        const int who = _battle.acting();
        return who >= 0 ? _battle.commander( who ) : 0;
    }
    void Arena::rush()
    {
        if ( _acts < 0 )
            _acts = 0;
        _auto = 3;
        _battle.forget();
        if ( _battle.over() == Battle::GOES_ON )
            _battle.think();
        _battle.forget();
        _next = 0;
    }
    void Arena::rises( const int x, const int y, const char * const icon, const char * const s, const uint32_t ms, const uint16_t colour )
    {
        Float * f = _r->rise;
        for ( Float & k : _r->rise )
            if ( !k.on ) {
                f = &k;
                break;
            }
        int n = 0; /* those that rise there already */
        for ( const Float & k : _r->rise )
            n += k.on && &k != f && abs( k.x - x ) < 40 && abs( k.y - k.up - y ) < 36;
        *f = {};
        f->since = ms;
        f->x = static_cast<int16_t>( x );
        f->y = static_cast<int16_t>( std::max( y, 44 ) + n * 18 ); /* below them */
        f->colour = colour;
        f->icon = icon ? part( TOLD, icon ) : nullptr;
        f->on = true;
        snprintf( f->s, sizeof f->s, "%s", s );
    }
    void Arena::tells( const int who, const char * const key, const uint32_t ms, const int spell )
    {
        char name[48], s[64];
        const auto told = [&]( const char * const form ) {
            snprintf( name, sizeof name, form, key );
            return _world->phrase( name, s, sizeof s );
        };
        if ( const int is = spell < 0 ? spellOf( *_world, key ) : -1; is >= 0 ) /* it speaks for itself */
            return deed( who, _world->spell( is ).name, ms );
        if ( told( "combat_action.%s" ) || told( "combat_action.%s_effect" ) ) {
            if ( char * const at = strstr( s, "%Spell" ); at && spell >= 0 ) {
                char all[64];
                snprintf( all, sizeof all, "%.*s%s%s", static_cast<int>( at - s ), s, _world->spell( spell ).name, at + 6 );
                snprintf( s, sizeof s, "%s", all );
            }
        }
        else {
            snprintf( name, sizeof name, "%s.spells", key ); /* the harm that a spell does */
            if ( !_world->phrase( name, s, sizeof s ) ) {
                snprintf( s, sizeof s, "%s", key );
                for ( char & c : s )
                    c = c == '_' ? ' ' : c;
                s[0] = static_cast<char>( s[0] - ( s[0] >= 'a' && s[0] <= 'z' ? 32 : 0 ) );
            }
        }
        deed( who, s, ms, !strcmp( key, "wait" ) || !strcmp( key, "defend" ) ? 0 : strstr( key, "_attack" ) || strstr( key, "_retaliation" ) ? 1 : 2 );
    }
    void Arena::deed( const int who, const char * const s, const uint32_t ms, const int rank )
    {
        if ( ms < _r->deedTill && rank < _r->deedRank )
            return;
        snprintf( _r->deed, sizeof _r->deed, "%s", s );
        _r->deedOf = static_cast<uint8_t>( who );
        _r->deedRank = static_cast<uint8_t>( rank );
        _r->deedTill = ms + 1000;
        mark( { PANEL_X, fifths( 430 ), SHOW_W, SHOW_H } );
    }

    /* ---- spells ---- */
    Arena::Glow * Arena::glows( const float row, const float column, const uint32_t from )
    {
        for ( Glow & g : _r->glow )
            if ( !g.on ) {
                g = {};
                g.on = true;
                g.model = -1;
                g.row = row;
                g.column = column;
                g.up = static_cast<int16_t>( upAt( 1, row, column ) );
                g.since = from;
                return &g;
            }
        return nullptr;
    }
    void Arena::glow( const int who, const char * word, const uint32_t from )
    {
        static const char * const AS[][2] = { { "mass healing", "heal" }, { "bloodfrenzy", "bloodlust" }, { "divine aura", "holy armor" }, { "divine retribution", "holy word" }, { "steal all enchantments", "steal enchantment" },
                                              { "cloud of confusion", "confusion" }, { "chain lightning", "lightning" }, { "evil hour", "evil hour" }, { "magic_resistance", "resist_spell" } };
        for ( const auto & a : AS )
            if ( !strcmp( a[0], word ) )
                word = a[1];
        if ( !strncmp( word, "mass ", 5 ) )
            word += 5;
        if ( !strncmp( word, "summon ", 7 ) && strcmp( word, "summon stinkbug" ) )
            word = strcmp( word, "summon imps" ) && strcmp( word, "summon demon" ) ? "summon leprechaun" : "summon imps";
        char name[64];
        snprintf( name, sizeof name, "animation.spell.%s.h4d", word );
        const uint32_t is = hashed( name );
        int i = 0;
        while ( i < LIGHTS && _r->lightOf[i] && _r->lightOf[i] != is )
            ++i;
        if ( i == LIGHTS )
            return;
        if ( !_r->lightOf[i] ) {
            _r->lightOf[i] = is;
            _r->light[i] = _own->moving( name, NUM, DEN ); /* some have none */
        }
        Head * const h = _r->light[i];
        const Look & l = _r->look[who];
        const float half = static_cast<float>( _battle.fighter( who ).foot ) * 0.5f;
        if ( Glow * const g = h ? glows( l.row + half, l.column + half, from ) : nullptr ) {
            g->head = h;
            g->fps = std::max<uint8_t>( h->fps, 1 );
            g->till = from + std::max<uint32_t>( h->frames, 1 ) * 1000 / g->fps * 2 / 3;
            _hold = std::max( _hold, from + ( g->till - from ) / 2 );
        }
    }
    void Arena::bursts( const char * const figure, const int doing, const int facing, const float row, const float column, const uint32_t from )
    {
        const int is = model( figure );
        if ( is < 0 )
            return;
        Model & m = _r->model[is];
        Head * const h = head( m, doing, facing );
        if ( Glow * const g = h ? glows( row, column, from ) : nullptr ) {
            g->model = static_cast<int8_t>( is );
            g->doing = static_cast<uint8_t>( doing );
            g->facing = static_cast<uint8_t>( facing );
            g->head = h;
            g->fps = m.fps[doing];
            g->till = from + lasts( m, doing, facing );
            _hold = std::max( _hold, from + ( g->till - from ) / 2 );
        }
    }
    /* the caster's pose, what flies from it and what it does where it falls */
    void Arena::casts( const Act & a, const uint32_t ms )
    {
        const Spell & s = _world->spell( a.spell );
        Look & l = _r->look[a.who];
        Model & m = _r->model[l.model];
        l.facing = a.facing;
        const int pose = head( m, CONJURES, l.facing ) ? CONJURES : head( m, RANGED, l.facing ) ? RANGED : MELEE;
        start( a.who, static_cast<Doing>( pose ), ms, true );
        tells( a.who, "cast_spell", ms, a.spell );
        soundSpell( s.word );
        const uint32_t from = ms + std::max<uint32_t>( 200, m.key[pose] * 2000u / ( std::max<uint32_t>( m.fps[pose], 1 ) * 3 ) );
        _hold = std::max( _hold, from );
        if ( s.missile && a.whom != a.who )
            launch( a, from, s.missile );
        const uint32_t at = _hold;
        const float row = static_cast<float>( a.row ), column = static_cast<float>( a.column );
        if ( s.does == BURSTS && s.ill == ILLS )
            bursts( "spells.fireball", STOPS, 0, row, column, at );
        else if ( s.does == BURSTS )
            bursts( "spells.cloud of confusion", CONJURES, 0, row, column, at );
        else if ( s.does == ENCIRCLES )
            bursts( "spells.fire ring", CONJURES, 0, row, column, at );
        else if ( s.does == SPARKS ) {
            const float half = static_cast<float>( _battle.fighter( a.who ).foot ) * 0.5f;
            bursts( "spells.sparks", MELEE, a.facing, l.row + half, l.column + half, at );
        }
    }

    void Arena::launch( const Act & a, const uint32_t from, const char * what )
    {
        const Fighter & f = _battle.fighter( a.who );
        Look & l = _r->look[a.who];
        const Model & m = _r->model[l.model];
        const bool shot = !what;
        what = what ? what : f.hero() && _world->casts( f.what & ~HERO ) ? "magic" : "arrow";
        if ( shot && !f.hero() )
            for ( const auto & s : SHOTS )
                if ( !strcasecmp( s.who, _world->creature( f.what ).word ) )
                    what = s.what;
        char name[40];
        snprintf( name, sizeof name, "missile.%s", what );
        const int is = model( name );
        const int16_t * const o = m.from[a.facing & 7];
        Missile * to = _r->missile;
        for ( Missile & k : _r->missile )
            if ( !k.on ) {
                to = &k;
                break;
            }
        *to = {};
        to->on = is >= 0;
        to->model = static_cast<int8_t>( is );
        to->facing = a.facing;
        to->arcs = shot && ( f.is( AREA ) || f.is( GREAT_AREA ) );
        to->from[0] = l.row + static_cast<float>( o[0] ) / 16;
        to->from[1] = l.column + static_cast<float>( o[1] ) / 16;
        to->from[2] = static_cast<float>( o[2] + l.up );
        to->to[0] = static_cast<float>( a.row );
        to->to[1] = static_cast<float>( a.column );
        to->to[2] = a.whom < _battle.fighters() ? static_cast<float>( _r->model[_r->look[a.whom].model].high ) * 0.5f + _r->look[a.whom].up : static_cast<float>( upAt( 1, a.row, a.column ) );
        const float r = to->to[0] - to->from[0], c = to->to[1] - to->from[1];
        to->since = from;
        to->till = from + static_cast<uint32_t>( sqrtf( r * r + c * c ) * ( to->arcs ? 18 : 11 ) ) + 40;
        _hold = std::max( _hold, to->till );
    }

    void Arena::begin( const Act & a, const uint32_t ms )
    {
        Look & l = _r->look[a.who];
        Model & m = _r->model[l.model];
        char s[24];
        _hold = std::max( _hold, ms );
        if ( ( a.kind == Act::WALK || a.kind == Act::STRIKE || a.kind == Act::SHOT || a.kind == Act::CASTS || a.kind == Act::WAITS || a.kind == Act::DEFENDS ) && _r->doer != a.who ) {
            _r->doer = a.who;
            mark( { PANEL_X, fifths( 430 ), SHOW_W, SHOW_H } );
        }
        switch ( a.kind ) {
        case Act::WALK: {
            l.from = a.from;
            l.steps = a.steps;
            if ( a.steps < 2 || _battle.fighter( a.who ).is( JUMPS ) ) {
                l.row = a.row;
                l.column = a.column;
                l.facing = a.facing;
                break;
            }
            l.length = 0;
            for ( int i = a.from; i + 1 < a.from + a.steps; ++i )
                l.length += _battle.step( i ).row != _battle.step( i + 1 ).row && _battle.step( i ).column != _battle.step( i + 1 ).column ? 22.6f : 16;
            /* the setting off and the stopping, and as many rounds of steps as fit between them */
            for ( int d = 0; d < DIRECTIONS; ++d )
                if ( ROW_BY[d] == _battle.step( a.from + 1 ).row - _battle.step( a.from ).row && COLUMN_BY[d] == _battle.step( a.from + 1 ).column - _battle.step( a.from ).column )
                    l.facing = static_cast<uint8_t>( d );
            uint32_t time[3], room = _ring.size() / 2;
            for ( int k = 0; k < 3; ++k )
                time[k] = lasts( m, SETS_OFF + k, l.facing );
            /* the clock waits while they are read: then it goes without a stop, the turns on its way too */
            for ( int k = 0; k < 2; ++k )
                ready( m, SETS_OFF + k, l.facing, room );
            for ( int i = a.from; i + 1 < a.from + a.steps; ++i )
                for ( int d = 0; d < DIRECTIONS; ++d )
                    if ( ROW_BY[d] == _battle.step( i + 1 ).row - _battle.step( i ).row && COLUMN_BY[d] == _battle.step( i + 1 ).column - _battle.step( i ).column )
                        ready( m, WALKS, d, room );
            const float ends = static_cast<float>( ( time[0] ? m.length[0] : 0 ) + ( time[2] ? m.length[2] : 0 ) ), round = static_cast<float>( std::max<int>( m.length[1], 16 ) );
            int rounds = time[1] ? static_cast<int>( ( l.length - ends ) / round + 0.5f ) : 0;
            if ( rounds < 1 && ( l.length > ends * 2 || ends <= 0 ) )
                rounds = 1;
            rounds = std::max( rounds, 0 );
            const float all_ = std::max( ends + static_cast<float>( rounds ) * round, 1.0f ), by = l.length / all_;
            l.part[0] = time[0] ? static_cast<float>( m.length[0] ) * by : 0;
            l.part[1] = static_cast<float>( rounds ) * round * by;
            l.part[2] = time[2] ? static_cast<float>( m.length[2] ) * by : 0;
            l.time[0] = static_cast<uint16_t>( time[0] );
            l.time[1] = static_cast<uint16_t>( std::min<uint32_t>( rounds * ( time[1] ? time[1] : 600 ), 20000 ) );
            l.time[2] = static_cast<uint16_t>( time[2] );
            l.doing = WALKS;
            l.since = ms;
            l.till = ms + l.time[0] + l.time[1] + l.time[2];
            voice( a.who, "walk" );
            break;
        }
        case Act::STRIKE:
        case Act::ANSWER:
            l.facing = a.facing;
            start( a.who, MELEE, ms, true );
            _hold = std::max( _hold, ms + m.key[MELEE] * 2000u / ( std::max<uint32_t>( m.fps[MELEE], 1 ) * 3 ) );
            tells( a.who, a.kind == Act::ANSWER ? "melee_retaliation" : "melee_attack", ms );
            break;
        case Act::SHOT:
            l.facing = a.facing;
            start( a.who, RANGED, ms, true );
            tells( a.who, "ranged_attack", ms );
            launch( a, ms + m.key[RANGED] * 2000u / ( std::max<uint32_t>( m.fps[RANGED], 1 ) * 3 ) );
            break;
        case Act::HURT:
            if ( !busy( a.who ) && a.left > 0 )
                start( a.who, FLINCH, ms, true );
            snprintf( s, sizeof s, "-%ld", static_cast<long>( a.n ) );
            if ( habits.damage )
                rise( a.who, a.luck > 0 ? "good_luck" : a.luck < 0 ? "Bad_Luck" : "damage", s, ms );
            if ( habits.deaths && a.dead > 0 && !_battle.fighter( a.who ).hero() ) {
                snprintf( s, sizeof s, "-%ld", static_cast<long>( a.dead ) );
                rise( a.who, "Death", s, ms );
            }
            if ( a.word )
                tells( a.whom < _battle.fighters() ? a.whom : a.who, a.word, ms );
            l.many = a.left;
            l.hits = std::max<int32_t>( 0, l.hits - a.n );
            mark( labelAt( l ) );
            _hold = std::max( _hold, ms + 200 );
            break;
        case Act::MENDED:
            snprintf( s, sizeof s, "+%ld", static_cast<long>( a.n ) );
            if ( habits.words )
                rise( a.who, "heal", s, ms );
            if ( a.word )
                tells( a.who, a.word, ms );
            l.many = a.left;
            l.hits += a.n;
            mark( labelAt( l ) );
            _hold = ms + 250;
            break;
        case Act::FALLS:
            start( a.who, DIES, ms, true );
            l.many = 0;
            _hold = std::max( _hold, ms + 200 );
            break;
        case Act::CASTS:
            casts( a, ms );
            break;
        case Act::GLOWS:
            glow( a.who, _world->spell( a.spell ).word, ms );
            break;
        case Act::COMES:
        case Act::RISES: {
            char name[64];
            nameOf( name, sizeof name, _battle.fighter( a.who ).what );
            l.model = static_cast<int8_t>( std::max( 0, model( name ) ) );
            l.dead = false;
            l.there = true;
            l.row = a.row;
            l.column = a.column;
            l.facing = a.facing;
            l.many = a.left;
            l.hits = a.kind == Act::COMES ? a.left * _battle.fighter( a.who ).health : a.n;
            start( a.who, IDLE, ms, false );
            if ( a.kind == Act::RISES ) {
                snprintf( s, sizeof s, "%ld", static_cast<long>( a.n ) );
                if ( habits.words )
                    rise( a.who, "heal", s, ms );
            }
            move( l, ms );
            mark( labelAt( l ) );
            _hold = std::max( _hold, ms + 250 );
            break;
        }
        case Act::GOES:
            mark( boxOf( l.seen ) );
            l.there = false;
            l.seen = {};
            break;
        case Act::MOVES:
            l.row = a.row;
            l.column = a.column;
            _hold = std::max( _hold, ms + 250 );
            break;
        case Act::BLOCKED:
            if ( !busy( a.who ) )
                start( a.who, GUARDS, ms, true );
            tells( a.who, "block", ms );
            _hold = ms + 200;
            break;
        case Act::TURNS:
            l.facing = a.facing;
            break;
        case Act::GATE: {
            Door & d = _r->door;
            const Thing_ & t = _r->thing[d.thing];
            if ( a.dead ) {
                d.moves = static_cast<uint8_t>( a.dead );
                d.open = a.dead == 1;
                doorSounds( "open" );
                d.since = ms;
                _hold = std::max( _hold, ms + doorLasts() );
            }
            else {
                snprintf( s, sizeof s, "-%ld", static_cast<long>( a.n ) );
                const Box b = boxOf( doorAt( ms ) );
                doorSounds( a.left > 0 ? "flinch" : "die" );
                rises( ( b.x0 + b.x1 ) / 2, b.y0 + ( b.y1 - b.y0 ) / 3, "damage", s, ms );
                mark( b );
                d.left = static_cast<int16_t>( a.left );
                _hold = std::max( _hold, ms + 200 );
            }
            mark( boxOf( { d.head[3], t.x, t.y, 0 } ) );
            mark( boxOf( doorAt( ms ) ) );
            break;
        }
        default:
            if ( a.word ) {
                tells( a.who, a.word, ms, a.spell ? a.spell : -1 );
                glow( a.who, a.word, ms );
                soundOf( "spell", a.word );
            }
            _hold = std::max( _hold, ms + 250 );
        }
    }

    /* The next acts, when those before are over: a wound comes with the blow, everything else waits till who does it stands */
    void Arena::play( const uint32_t ms )
    {
        while ( _next < _battle.acts() && static_cast<int32_t>( ms - _hold ) >= 0 ) {
            const Act & a = _battle.act( _next );
            const bool at_once = a.kind == Act::HURT || a.kind == Act::TELLS || a.kind == Act::MENDED || a.kind == Act::BLOCKED || ( a.kind >= Act::GLOWS && a.kind != Act::MOVES && !( a.kind == Act::GATE && a.dead == 2 ) );
            if ( !at_once && ( busy( a.who ) || ( a.whom < _battle.fighters() && a.kind != Act::FALLS && busy( a.whom ) ) ) )
                return;
            begin( a, ms );
            while ( ++_next < _battle.acts() && _battle.act( _next ).with )
                begin( _battle.act( _next ), ms );
        }
        if ( _next < _battle.acts() || static_cast<int32_t>( ms - _hold ) < 0 )
            return;
        for ( int i = 0; i < _battle.fighters(); ++i )
            if ( busy( i ) )
                return;
        _battle.forget();
        _next = 0;
        for ( int i = 0; i < _battle.fighters(); ++i ) { /* and all is as the rules have it */
            const Fighter & f = _battle.fighter( i );
            Look & l = _r->look[i];
            if ( l.many != f.many || l.hits != f.hits() )
                mark( labelAt( l ) );
            l.many = f.many;
            l.hits = f.hits();
            l.row = f.row;
            l.column = f.column;
            if ( !l.dead )
                l.facing = f.facing;
        }
        _r->door.left = _battle.gate().left;
        _r->door.open = _battle.gate().open;
        _r->door.moves = 0;
        _spell = _first = -1;
        turns();
    }

    bool Arena::ours() const
    {
        const int who = _battle.acting();
        return who >= 0 && !( _auto >> _battle.commander( who ) & 1 ) && _foe[_battle.commander( who )].mine && !_battle.rages( who );
    }
    void Arena::turns() /* the next one acts */
    {
        _target = -1;
        reach( ours() );
        if ( ours() )
            _hand = _hand && _battle.canShoot( _battle.acting() );
        aim();
        mark( { 0, 0, SHOW_W, SHOW_H } );
    }
    void Arena::reach( const bool is )
    {
        _shade = is;
        memset( _r->reach, 0, sizeof _r->reach );
        if ( !is )
            return;
        const Fighter & f = _battle.fighter( _battle.acting() );
        for ( int r = 0; r < Battle::SIZE; ++r )
            for ( int c = 0; c < Battle::SIZE; ++c )
                if ( Battle::there( r, c ) && _battle.lands( r, c ) )
                    for ( int i = 0; i < f.foot; ++i )
                        for ( int j = 0; j < f.foot; ++j )
                            if ( const int at = ( r + i ) * Battle::SIZE + c + j; Battle::covers( f.foot, i, j ) )
                                _r->reach[at >> 3] = static_cast<uint8_t>( _r->reach[at >> 3] | 1 << ( at & 7 ) );
        int row, column;
        for ( int t = 0; t < _battle.towers(); ++t ) /* one climbs it or not */
            for ( int size = Battle::HIGH, i = 0, is = _battle.climb( t, row, column ); i < size * size; ++i )
                if ( const int at = ( _battle.tower( t ).row + i / size ) * Battle::SIZE + _battle.tower( t ).column + i % size; _battle.cell( at / Battle::SIZE, at % Battle::SIZE ) & Battle::TOWER )
                    _r->reach[at >> 3] = static_cast<uint8_t>( is ? _r->reach[at >> 3] | 1 << ( at & 7 ) : _r->reach[at >> 3] & ~( 1 << ( at & 7 ) ) );
    }

    void Arena::paintMarks()
    {
        const int marks = _marks;
        _marks = 0;
        for ( int i = 0; i < marks; ++i )
            paint( _mark[i] );
    }
    bool Arena::step( const uint32_t now )
    {
        if ( _r->detail.is() ) {
            _late = now - _now;
            paintMarks();
            return true;
        }
        const uint32_t ms = now - _late;
        _now = ms;
        if ( _ends )
            return true;
        if ( _acts < 0 ) { /* the first time */
            _acts = 0;
            _hold = ms;
            _fidget = ms + 2000;
            if ( !_battle.acts() )
                turns();
        }
        if ( !_r->notice.is() ) {
            if ( plays() )
                play( ms );
            else if ( _battle.over() == Battle::GOES_ON && !ours() && static_cast<int32_t>( ms - _hold ) >= 150 ) {
                const uint64_t from = h3::nowUs();
                if ( !yields() )
                    _battle.think();
                slowest = std::max( slowest, static_cast<uint32_t>( ( h3::nowUs() - from ) / 1000 ) );
                _hold = ms;
                play( ms );
            }
        }
        const int n = _battle.fighters();
        for ( int i = 0; i < n; ++i ) {
            Look & l = _r->look[i];
            if ( l.till && static_cast<int32_t>( ms - l.till ) >= 0 ) {
                if ( l.doing == DIES ) {
                    l.dead = true;
                    mark( labelAt( l ) );
                    mark( boxOf( l.seen ) ); /* it is drawn below the others now */
                }
                else if ( l.doing == WALKS ) {
                    if ( _walker )
                        soundStop( _walker );
                    else
                        voice( i, "postwalk" );
                    _walker = 0;
                    move( l, l.till );
                    l.row = _battle.step( l.from + l.steps - 1 ).row;
                    l.column = _battle.step( l.from + l.steps - 1 ).column;
                    const int foot = _battle.fighter( i ).foot;
                    if ( const int t = _battle.towers() ? _battle.towerAt( foot, static_cast<int>( l.row ), static_cast<int>( l.column ) ) : -1; t >= 0 ) { /* up it goes */
                        l.row = static_cast<float>( _battle.tower( t ).row + ( _battle.tower( t ).size - foot ) / 2 );
                        l.column = static_cast<float>( _battle.tower( t ).column + ( _battle.tower( t ).size - foot ) / 2 );
                    }
                }
                if ( !l.dead )
                    start( i, IDLE, ms, false );
                l.till = 0;
            }
            if ( l.there && ( !l.dead || l.seen.head == nullptr ) )
                move( l, ms );
        }
        /* now and then one of those who stand does something */
        if ( static_cast<int32_t>( ms - _fidget ) >= 0 && n ) {
            const int who = static_cast<int>( ( ms >> 3 ) % static_cast<uint32_t>( n ) );
            _fidget = ms + 900;
            if ( !_r->look[who].dead && !_r->look[who].till && _battle.fighter( who ).awake() ) {
                start( who, FIDGET, ms, true );
                _fidget = _r->look[who].till + 1000 + ( ms >> 2 ) % 2000;
            }
        }
        for ( Missile & m : _r->missile ) {
            if ( !m.on || static_cast<int32_t>( ms - m.since ) < 0 )
                continue;
            mark( boxOf( m.seen ) );
            if ( static_cast<int32_t>( ms - m.till ) >= 0 ) {
                m.on = false;
                continue;
            }
            const float k = static_cast<float>( ms - m.since ) / static_cast<float>( std::max<uint32_t>( m.till - m.since, 1 ) );
            const float up = m.from[2] + ( m.to[2] - m.from[2] ) * k + ( m.arcs ? 600 * k * ( 1 - k ) : 0 );
            Model & is = _r->model[m.model];
            Head * const h = head( is, WALKS, m.facing );
            m.seen = seenAt( is, h, m.from[0] + ( m.to[0] - m.from[0] ) * k, m.from[1] + ( m.to[1] - m.from[1] ) * k, up, static_cast<int>( h ? ( ms - m.since ) * is.fps[WALKS] / 1000 % std::max<uint32_t>( h->frames, 1 ) : 0 ) );
            mark( boxOf( m.seen ) );
        }
        for ( Glow & g : _r->glow ) {
            if ( !g.on || static_cast<int32_t>( ms - g.since ) < 0 )
                continue;
            Seen now;
            g.on = static_cast<int32_t>( ms - g.till ) < 0;
            const int frame = std::min<int>( ( ms - g.since ) * g.fps * 3 / 2000, std::max<int>( g.head->frames, 1 ) - 1 );
            if ( g.on && g.model >= 0 )
                now = seenAt( _r->model[g.model], g.head, g.row - static_cast<float>( _r->model[g.model].foot ) * 0.5f, g.column - static_cast<float>( _r->model[g.model].foot ) * 0.5f, g.up, frame );
            else if ( g.on ) {
                int x, y;
                place( g.row, g.column, g.up, x, y );
                now = { g.head, static_cast<int16_t>( x ), static_cast<int16_t>( std::max( y, -g.head->y0 - 40 ) ), static_cast<int16_t>( frame ) };
            }
            if ( !( now == g.seen ) ) {
                mark( boxOf( g.seen ) );
                g.seen = now;
                mark( boxOf( g.seen ) );
            }
        }
        if ( _r->deedTill && ms >= _r->deedTill ) {
            _r->deedTill = 0;
            mark( { PANEL_X, fifths( 430 ), SHOW_W, SHOW_H } );
        }
        for ( Float & f : _r->rise ) {
            if ( !f.on )
                continue;
            const auto box = [&]() { return floatAt( f ); };
            const uint32_t at = ms - f.since;
            const int16_t up = static_cast<int16_t>( std::min<uint32_t>( at, RISES_MS ) * RISES_BY / RISES_MS );
            if ( at && up == f.up && at < RISES_MS )
                continue;
            mark( box() );
            f.up = up;
            f.on = at < RISES_MS;
            mark( box() );
        }
        if ( Door & d = _r->door; d.moves ) {
            if ( ms - d.since > doorLasts() )
                d.moves = 0;
            mark( boxOf( doorAt( ms ) ) );
        }
        /* the far ones first */
        const auto depth = [&]( const int i ) {
            if ( i < FIELD && _r->look[i].up )
                if ( const int t = _battle.towerAt( _battle.fighter( i ).foot, static_cast<int>( _r->look[i].row ), static_cast<int>( _r->look[i].column ) ); t >= 0 )
                    return depthOf( _battle.tower( t ).row, _battle.tower( t ).column, _battle.tower( t ).size, _battle.tower( t ).size ) + 0.5f;
            return i >= FIELD ? static_cast<float>( _r->thing[i - FIELD].depth ) * 0.25f : depthOf( _r->look[i].row, _r->look[i].column, _battle.fighter( i ).foot, _battle.fighter( i ).foot );
        };
        if ( _acts == 0 ) {
            _acts = 1;
            for ( int i = 0; i < FIELD + _things; ++i )
                _r->order[i] = static_cast<int16_t>( i );
        }
        for ( int i = 1; i < FIELD + _things; ++i )
            for ( int k = i; k && depth( _r->order[k - 1] ) > depth( _r->order[k] ); --k ) {
                std::swap( _r->order[k - 1], _r->order[k] );
                for ( const int is : { _r->order[k - 1], _r->order[k] } ) /* it may stand where it stood, but before another */
                    if ( is < FIELD && _r->look[is].there ) {
                        mark( boxOf( _r->look[is].seen ) );
                        mark( labelAt( _r->look[is] ) );
                    }
            }
        /* where it can go, the marks below them and the buttons */
        if ( const int is = ( _battle.acting() + 1 ) << 4 | plays() << 3 | ( _auto >> leads() & 1 ) << 2 | _shade << 1 | ( _battle.over() != Battle::GOES_ON ); is != _state ) {
            _state = is;
            mark( { 0, 0, SHOW_W, SHOW_H } );
        }
        paintMarks();
        if ( !plays() && ours() && !_r->notice.is() && ms - _rests > 400 ) {
            readies();
            _rests = ms - 250; /* not one right after the other: those who stand there move */
        }
        if ( _battle.over() == Battle::GOES_ON || plays() )
            return true;
        for ( const Float & f : _r->rise )
            if ( f.on )
                return true;
        for ( const Glow & g : _r->glow )
            if ( g.on )
                return true;
        return false;
    }

    /* ---- the player's orders ---- */
    bool Arena::hit( const Seen & s, const int x, const int y )
    {
        for ( int k = 0; s.head && k < s.head->refs; ++k ) {
            Ref & r = s.head->ref()[k];
            if ( r.what != PICTURE || ( r.frame && r.frame != s.frame + 1 ) || !in( r.box().moved( s.x, s.y ), x, y ) )
                continue;
            if ( const uint8_t * const data = _ring.get( *_own, r ); data && skinSeen( r, data, true, x - s.x, y - s.y ) )
                return true;
        }
        return false;
    }
    int Arena::wallAt( const int x, const int y )
    {
        for ( int i = FIELD + _things; i--; )
            if ( const int is = _r->order[i] - FIELD; is >= 0 && _r->thing[is].part ) {
                const Thing_ & t = _r->thing[is];
                const bool gate = t.part == Fort::GATE + 1;
                if ( ( !gate && t.tower < 0 ) || ( gate && lies() ) )
                    continue;
                if ( hit( gate ? doorAt( _now ) : Seen{ t.head, t.x, t.y, 0 }, x, y ) )
                    return is;
            }
        return -1;
    }
    int Arena::under( const int x, const int y )
    {
        for ( int i = FIELD + _things; i--; ) {
            const int is = _r->order[i];
            if ( is >= FIELD || _r->look[is].dead )
                continue;
            const Look & l = _r->look[is];
            if ( hit( l.seen, x, y ) || in( labelAt( l ), x, y ) )
                return is;
        }
        return -1;
    }

    /* what a click there would do, and the pointer for it */
    void Arena::aim()
    {
        const int was = _target;
        _target = -1;
        _do = 0;
        _pointer = P_NORMAL;
        if ( ours() && !plays() && _x < PANEL_X && !asks() ) {
            const int who = _battle.acting();
            const Fighter & f = _battle.fighter( who );
            const int on = under( _x, _y );
            const float gx = static_cast<float>( _x ) * DEN / NUM - 590, gy = static_cast<float>( _y ) * DEN / NUM + 304;
            const float column = ( gy / 8 + gx / 16 ) / 2, row = ( gy / 8 - gx / 16 ) / 2;
            if ( _spell >= 0 ) {
                const Spell & s = _world->spell( _spell );
                const int y = static_cast<int>( floorf( row ) ), x = static_cast<int>( floorf( column ) );
                const bool bodies = s.does == RAISES || s.does == REVIVES || ( s.does == SACRIFICES && _first >= 0 );
                int whom = on;
                if ( bodies && ( whom < 0 || !( _first < 0 ? _battle.suits( _spell, whom ) : _battle.seconds( _spell, _first, whom ) ) ) )
                    whom = corpse( y, x );
                _pointer = P_NO_CAST;
                if ( _first >= 0 && ( s.does == SHOVES || s.does == TELEPORTS ) ) {
                    _row = y - _battle.fighter( _first ).foot / 2;
                    _column = x - _battle.fighter( _first ).foot / 2;
                    _target = _first;
                    if ( _battle.places( _spell, _first, _row, _column ) )
                        _do = 4, _pointer = s.does == SHOVES ? P_DISPLACE : P_TELEPORT;
                }
                else if ( _first >= 0 ) {
                    if ( whom >= 0 && _battle.seconds( _spell, _first, whom ) )
                        _do = 4, _target = whom, _pointer = s.does == SACRIFICES ? P_SECOND : P_CLIENT;
                }
                else if ( s.bursts() || s.does == SPARKS ) {
                    _row = on >= 0 ? _battle.fighter( on ).row + _battle.fighter( on ).foot / 2 : y;
                    _column = on >= 0 ? _battle.fighter( on ).column + _battle.fighter( on ).foot / 2 : x;
                    if ( Battle::there( _row, _column ) )
                        _do = 4, _target = on, _pointer = P_CAST;
                }
                else if ( whom >= 0 && _battle.suits( _spell, whom ) )
                    _do = 4, _target = whom, _pointer = s.does == SACRIFICES ? P_SACRIFICE : s.does == PUTS && s.ill == PROTECTED ? P_MARTYR : P_CAST;
            }
            else
            if ( on >= 0 && on != who && _battle.commander( on ) != _battle.commander( who ) ) {
                const int by = _hand ? 0 : _battle.harms( who, on );
                const Look & l = _r->look[on];
                const float half = static_cast<float>( _battle.fighter( on ).foot ) * 0.5f;
                int degrees = static_cast<int>( atan2f( column - l.column - half, -( row - l.row - half ) ) * 57.29578f ), is = 0;
                degrees += degrees < 0 ? 360 : 0;
                if ( by > 0 || ( !_hand && ( f.is( AREA ) || f.is( GREAT_AREA ) ) && _battle.reaches( on ) ) ) {
                    _do = 1;
                    _target = on;
                    _pointer = P_SHOOT + ( by >= 8 ? 3 : by >= 4 ? 2 : by >= 2 ? 1 : 0 );
                }
                else if ( _battle.angle( on, degrees, _row, _column, is ) ) {
                    _do = 2;
                    _target = on;
                    /* from the upper right clockwise; the blow goes the other way */
                    _pointer = P_STRIKE + static_cast<int>( static_cast<float>( is + 45 + 180 ) / 22.5f + 0.5f ) % 16;
                }
            }
            else if ( const int wall = on < 0 && _r->fort.level ? wallAt( _x, _y ) : -1; wall >= 0 && _r->thing[wall].tower >= 0 && _battle.climb( _r->thing[wall].tower, _row, _column ) ) {
                _do = 3;
                _pointer = f.is( FLIES ) || f.is( JUMPS ) ? P_FLY : P_WALK;
            }
            else if ( wall >= 0 && _r->thing[wall].part == Fort::GATE + 1 && _battle.besets( _row, _column ) ) {
                _do = 5;
                _pointer = P_STRIKE + static_cast<int>( ( 180 + 45 + 180 ) / 22.5f + 0.5f ) % 16;
            }
            else if ( on < 0 && row >= 0 && column >= 0 && _battle.landing( static_cast<int>( row ), static_cast<int>( column ), _row, _column ) && _battle.costTo( _row, _column ) > 0 ) {
                _do = 3;
                _pointer = f.is( FLIES ) || f.is( JUMPS ) ? P_FLY : P_WALK;
            }
        }
        if ( was != _target )
            for ( const int i : { was, _target } )
                if ( i >= 0 ) { /* the ring below it */
                    const Look & l = _r->look[i];
                    int x, y;
                    place( l.row, l.column, l.up, x, y );
                    if ( Head * const h = _r->mark[1][_battle.fighter( i ).foot & 7] )
                        mark( boxOf( { h, static_cast<int16_t>( x ), static_cast<int16_t>( y ), 0 } ) );
                }
    }
    void Arena::point( const int x, const int y )
    {
        if ( x != _x || y != _y )
            _rests = _now;
        _x = x;
        _y = y;
        if ( _r->detail.is() ) {
            _pointer = P_NORMAL;
            return;
        }
        if ( _r->notice.is() ) {
            Box changed;
            _pointer = P_NORMAL;
            if ( _r->notice.point( x, y, changed ) )
                paint( changed );
            return;
        }
        int on = -1;
        for ( int i = 0; i < BUTTONS && !_ends; ++i )
            if ( in( buttonAt( i ), x, y ) && !dead( i ) )
                on = i;
        if ( _ends )
            on = in( { fifths( 717 ), fifths( 545 ), fifths( 776 ), fifths( 583 ) }, x, y ) ? 0 : -1;
        if ( on != _button ) {
            _button = on;
            if ( _ends )
                paint( { fifths( 700 ), fifths( 530 ), SHOW_W, SHOW_H } );
            else
                redraw();
        }
        if ( _ends )
            _pointer = P_NORMAL;
        else
            aim();
    }
    int Arena::corpse( const int row, const int column ) const
    {
        for ( int i = 0; i < _battle.fighters(); ++i ) {
            const Fighter & f = _battle.fighter( i );
            if ( !f.alive() && _r->look[i].there && Battle::covers( f.foot, row - f.row, column - f.column ) && row >= f.row && column >= f.column && row < f.row + f.foot && column < f.column + f.foot &&
                 ( _first < 0 ? _battle.suits( _spell, i ) : _battle.seconds( _spell, _first, i ) ) )
                return i;
        }
        return -1;
    }
    void Arena::mind( const int spell )
    {
        _spell = spell;
        _first = -1;
        if ( spell < 0 )
            _battle.uses = -1;
        redraw();
        aim();
    }
    /* what was chosen in the book */
    void Arena::choose( const int spell, const int how )
    {
        _battle.uses = static_cast<int8_t>( how );
        if ( spell < 0 || asks() || !ours() || plays() || !_battle.canCast( spell ) )
            return;
        if ( _world->spell( spell ).aims() )
            return mind( spell );
        if ( _battle.cast( spell, {} ) ) {
            _shade = false;
            _hold = _now;
        }
    }
    void Arena::does()
    {
        bool done = false;
        if ( _do == 1 )
            done = _battle.shoot( _target );
        else if ( _do == 2 )
            done = _battle.strike( _target, _row, _column );
        else if ( _do == 3 )
            done = _battle.walk( _row, _column );
        else if ( _do == 5 )
            done = _battle.breach( _row, _column );
        else if ( _do == 4 ) {
            const Spell & s = _world->spell( _spell );
            Battle::Aim a;
            if ( Battle::twice( s ) && _first < 0 ) {
                _first = _target;
                return aim();
            }
            a.whom = _first >= 0 ? _first : _target;
            a.other = _first >= 0 ? _target : -1;
            if ( s.bursts() || s.does == SPARKS || s.does == SHOVES || s.does == TELEPORTS )
                a.row = _row, a.column = _column;
            done = _battle.cast( _spell, a );
            if ( done )
                mind( -1 );
        }
        if ( done ) {
            _shade = false;
            _hold = _now;
        }
    }
    void Arena::click( const int x, const int y )
    {
        point( x, y );
        if ( _r->detail.is() ) {
            Box changed;
            if ( _r->detail.click( x, y, changed ) )
                tellsNoMore();
            else if ( !changed.empty() )
                paint( changed );
            return;
        }
        if ( _r->notice.is() ) {
            Box changed;
            const int choice = _r->notice.click( x, y, changed );
            if ( !changed.empty() )
                paint( changed );
            return answer( choice );
        }
        if ( _ends ) {
            _leaves = _button == 0;
            return;
        }
        if ( _button < 0 )
            return does();
        static const uint8_t LETTER[BUTTONS] = { 'c', 'd', 'w', 'm', 'a', 'o', 'r', 's' };
        sound( "miscellaneous.button" );
        key( LETTER[_button] );
    }
    void Arena::tellsNoMore()
    {
        const Box b = _r->detail.box();
        _r->detail.close();
        paint( b );
        point( _x, _y );
    }
    bool Arena::ask( const int x, const int y )
    {
        if ( _ends || _r->notice.is() )
            return false;
        if ( _r->detail.is() )
            return tellsNoMore(), true;
        const int on = x < PANEL_X ? under( x, y ) : -1;
        if ( on < 0 )
            return false;
        const auto opens = [&]() { return _r->detail.open( *_pack, *_world, _battle, on, PANEL_X ); };
        bool is = opens();
        if ( !is && _ring.size() ) { /* no room for it: that of the pictures, which are read again, or of the sounds */
            _ring.close();
            if ( !( is = opens() ) ) {
                soundLend( _lent = true );
                is = opens();
                soundLend( false );
            }
            ringOpen();
        }
        if ( void * const left = is ? bigAlloc( 192 * 1024 ) : nullptr ) /* for a hint over it */
            bigFree( left );
        else if ( is && _ring.size() )
            _ring.close(), ringOpen();
        if ( is )
            point( x, y ), paint( _r->detail.box() );
        return is;
    }
    void Arena::wheel( const int by )
    {
        Box changed;
        if ( !_r->detail.is() )
            return;
        _r->detail.wheel( by, changed );
        if ( !changed.empty() )
            paint( changed );
    }
    bool Arena::key( const uint8_t letter )
    {
        if ( _r->detail.is() ) {
            if ( letter == '\n' || letter == 27 )
                tellsNoMore();
            return true;
        }
        if ( _r->notice.is() ) {
            if ( letter != '\n' && letter != 27 )
                return true;
            Box changed;
            const int choice = _r->notice.key( letter == '\n', changed );
            if ( !changed.empty() )
                paint( changed );
            answer( choice );
            return true;
        }
        if ( _ends ) {
            _leaves = letter == '\n' || letter == 27;
            return true;
        }
        if ( letter == 27 && _spell >= 0 ) {
            mind( -1 );
            return true;
        }
        switch ( letter ) {
        case 'c':
            if ( _spell >= 0 )
                mind( -1 );
            else if ( !dead( CAST ) )
                _opens = true;
            return true;
        case 'd':
        case 'w':
            if ( dead( letter == 'd' ? DEFEND : WAIT ) )
                return true;
            _shade = false;
            _hold = _now;
            if ( letter == 'd' )
                _battle.defend();
            else
                _battle.wait();
            return true;
        case 'm':
            if ( !dead( HAND ) ) {
                _hand = !_hand;
                redraw();
                aim();
            }
            return true;
        case 'a':
            if ( dead( AUTO ) )
                return true;
            _auto = static_cast<uint8_t>( _auto ^ 1 << leads() );
            if ( !plays() )
                turns();
            redraw();
            return true;
        case 'o':
            _sets = true;
            return true;
        case 'r':
            if ( !dead( RETREAT ) )
                retreats( false );
            return true;
        case 's':
            if ( !dead( SURRENDER ) )
                retreats( true );
            return true;
        default:
            return false;
        }
    }

    /* ---- who gives up ---- */
    void Arena::says( const char * const text, const Say::Kind kind, const int pays )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        snprintf( s.text, sizeof s.text, "%s", text );
        s.kind = kind;
        if ( pays >= 0 ) { /* the price, and the heroes who leave with what is left */
            s.layout = Say::SURRENDER;
            Say::Icon & gold = s.icon[s.icons++];
            gold.set = Say::MATERIAL;
            gold.name = Store::hash( "gold", 4 );
            snprintf( gold.words, sizeof gold.words, "%ld", static_cast<long>( _cost ) );
            Stack own[STACKS];
            left( pays, own );
            for ( const Stack & k : own )
                if ( k.what != NONE && k.what & HERO && s.icons < sizeof s.icon / sizeof *s.icon ) {
                    Say::Icon & i = s.icon[s.icons++];
                    i.set = static_cast<Say::Set>( Say::FACE + _world->schoolOf( k.what & ~HERO ) % TOWNS );
                    i.name = _world->hero( k.what & ~HERO ).face;
                    snprintf( i.words, sizeof i.words, "%s", _world->hero( k.what & ~HERO ).name );
                }
        }
        s.x = FIELD_W / 2;
        s.y = SHOW_H / 2;
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
        else
            _asks = NOTHING;
    }
    void Arena::left( const int side, Stack ( &to )[STACKS] ) const
    {
        for ( Stack & s : to )
            s = { NONE, 0 };
        for ( int i = 0; i < _battle.fighters(); ++i )
            if ( const Fighter & f = _battle.fighter( i ); f.side == side && f.slot < STACKS && f.alive() )
                to[f.slot] = { f.what, static_cast<uint16_t>( std::min<int32_t>( f.many, 65535 ) ) };
    }
    /* only heroes retreat, and only to a town of theirs; who pays keeps everybody, but the neutral ones take no gold */
    const char * Arena::barred( const int side, const bool pays, int & town, int32_t & cost )
    {
        Stack s[STACKS];
        left( side, s );
        World::Exit why = World::EXITS;
        const int player = _foe[side].player;
        town = _world->refuge( player, &why );
        cost = pays ? std::max<int32_t>( _world->ransom( s ), 1 ) : 0;
        const bool inside = side && _foe[1].walls, garrison = inside && _foe[1].kind >= TOWNS;
        if ( _battle.binds() >= 0 )
            return "shackles_prevent_retreat.misc";
        if ( pays && _foe[1 - side].player >= PLAYERS )
            return "no_surrender_to_neutral.combat";
        if ( inside && !pays )
            return "no_retreat_from_town.combat";
        if ( garrison )
            return "town_blocked_surrender.combat";
        if ( !pays && std::none_of( s, s + STACKS, []( const Stack & k ) { return k.what != NONE && k.what & HERO; } ) )
            return "no_heroes.misc";
        if ( town < 0 )
            return why == World::NO_TOWN ? ( pays ? "no_town_after_surrender.combat" : "no_town_after_retreat.combat" ) : why == World::TOO_CLOSE ? "town_too_close.combat" : pays ? "town_blocked_surrender.combat" : "town_blocked_retreat.combat";
        if ( pays && ( player >= PLAYERS || _world->funds[player][GOLD] < cost ) )
            return "insufficient_gold.combat";
        return nullptr;
    }
    void Arena::retreats( const bool pays )
    {
        int town = -1;
        const char * const no = barred( _battle.commander( _battle.acting() ), pays, town, _cost );
        char text[400], n[14];
        _world->phrase( no ? no : pays ? "wish_to_surrender.combat" : "wish_to_retreat.combat", text, sizeof text );
        if ( town >= 0 )
            replaced( text, sizeof text, "%town_name", _world->town( town ).name );
        snprintf( n, sizeof n, "%ld", static_cast<long>( _cost ) );
        replaced( text, sizeof text, "%surrender_cost", n );
        if ( const int who = _battle.binds(); who >= 0 ) {
            replaced( text, sizeof text, "%hero_name", _battle.fighter( who ).hero() ? _world->hero( _battle.fighter( who ).what & ~HERO ).name : "" );
            replaced( text, sizeof text, "%an_artifact", "the Shackles of War" );
        }
        _asks = no ? NOTHING : pays ? PAYS : LEAVES;
        says( text, no ? Say::TELLS : Say::ASKS, !no && pays ? _battle.commander( _battle.acting() ) : -1 );
    }
    /* once for an army: when it is less than half as strong as the other, and would not live through the next turn or can do nothing any more */
    bool Arena::yields()
    {
        const int side = _battle.commander( _battle.acting() );
        if ( side < 0 || _foe[side].player >= PLAYERS || _gave >> side & 1 || _battle.rages( _battle.acting() ) )
            return false;
        const bool mine = _foe[side].mine;
        if ( !mine && ( !_foe[1 - side].mine || !_world->setup.level ) )
            return false;
        double worth[2] = {}, hits[2] = {}, harm[2] = {};
        for ( int i = 0; i < _battle.fighters(); ++i )
            if ( const Fighter & f = _battle.fighter( i ); f.alive() ) {
                worth[f.side] += static_cast<double>( f.worth ) * f.many;
                hits[f.side] += f.hits();
                harm[f.side] += ( f.least + f.most ) / 2. * f.many;
            }
        if ( worth[side] * 2 > worth[1 - side] || ( harm[1 - side] < hits[side] && harm[side] * 50 > hits[1 - side] ) )
            return false;
        _gave = static_cast<uint8_t>( _gave | 1 << side );
        if ( mine )
            return offers( side, true, "suggest_surrender.misc" ) || offers( side, false, "suggest_retreat.misc" );
        if ( _world->setup.level == 1 && ( _chance >> 9 & 1 ) )
            return false;
        int town = -1;
        if ( barred( side, true, town, _cost ) ) {
            int32_t nothing = 0;
            return !barred( side, false, town, nothing ) && _battle.flee( side );
        }
        /* a hero who has a better tongue than anybody there is not asked */
        Stack s[2][STACKS];
        int skill[2] = {}, who[2];
        for ( int k = 0; k < 2; ++k ) {
            left( k, s[k] );
            who[k] = _world->persuades( s[k], skill[k] );
        }
        const auto well = [&]( const int k ) { return who[k] < 0 ? 0 : static_cast<int>( _world->hero( who[k] ).skill[skill[k]] ); };
        const bool forced = well( side ) > well( 1 - side );
        char text[400], n[40];
        _world->phrase( forced ? "forced_surrender.combat" : "request_surrender.misc", text, sizeof text );
        if ( forced ) {
            const Hero & h = _world->hero( who[side] );
            replaced( text, sizeof text, "%Hero_name", h.name );
            _world->nameOfSkill( static_cast<uint8_t>( skill[side] ), n, sizeof n );
            replaced( text, sizeof text, "%skill_name", n );
            _world->phrase( h.man ? "his.hero" : "her.hero", n, sizeof n );
            replaced( text, sizeof text, "%his", n );
        }
        replaced( text, sizeof text, "%town_name", _world->town( town ).name );
        snprintf( n, sizeof n, "%ld", static_cast<long>( _cost ) );
        replaced( text, sizeof text, "%surrender_cost", n );
        _asks = forced ? FORCES : BEGS;
        says( text, forced ? Say::TELLS : Say::ASKS );
        return true;
    }
    /* false: it cannot be */
    bool Arena::offers( const int side, const bool pays, const char * const is )
    {
        int town = -1;
        int32_t cost = 0;
        if ( side < 0 || barred( side, pays, town, cost ) )
            return false;
        char text[400], n[14];
        _world->phrase( is, text, sizeof text );
        replaced( text, sizeof text, "%town_name", _world->town( town ).name );
        snprintf( n, sizeof n, "%ld", static_cast<long>( cost ) );
        replaced( text, sizeof text, "%surrender_cost", n );
        _cost = cost;
        _asks = pays ? OFFERS : LEAVES;
        ++offered;
        says( text, Say::ASKS, pays ? side : -1 );
        return _asks != NOTHING;
    }
    void Arena::answer( const int choice )
    {
        if ( choice < 0 )
            return;
        const Box b = _r->notice.box();
        _r->notice.close();
        paint( b );
        const Asked asked = _asks;
        _asks = NOTHING;
        const int side = asked == NOTHING ? -1 : _battle.commander( _battle.acting() );
        if ( asked == FORCES || ( choice && asked != NOTHING ) )
            _battle.flee( side, asked == LEAVES ? 0 : _cost );
        else if ( asked == OFFERS )
            offers( side, false, "suggest_retreat_instead.misc" );
    }

    /* ---- the pointers ---- */
    bool Arena::pointerRead( const int which, uint8_t * const to, const int room, int & w, int & h, int & x, int & y )
    {
        if ( which < 0 || which >= POINTERS )
            return false;
        char file[64];
        if ( which < P_STRIKE )
            snprintf( file, sizeof file, "layers.cursor.combat.%s", POINTER[which] );
        else if ( which < P_CAST )
            snprintf( file, sizeof file, "layers.cursor.combat.arrow.%s", WINDS[which - P_STRIKE] );
        else
            snprintf( file, sizeof file, "layers.cursor.combat.%s", CASTS_[which - P_CAST] );
        const Part * const p = part( file, which < P_STRIKE ? POINTER_LAYER[which] : which == P_CAST ? "frame_01" : which == P_DISPLACE ? "northeast" : "1" );
        const Part * const spot = part( file, which == P_NO_CAST ? "Hot_Spot" : "hot_spot" );
        if ( !p || !p->data )
            return false;
        pointerMade( *p, _canvas, to, room, room, w, h );
        const bool none = !which || !spot; /* the end of the wand is its corner */
        x = none ? 0 : std::clamp( spot->ref.x0 - p->ref.x0, 0, w - 1 );
        y = none ? 0 : std::clamp( spot->ref.y0 - p->ref.y0, 0, h - 1 );
        return true;
    }

    const char * Arena::wrong() const
    {
        if ( missing )
            return "a picture is missing";
        if ( _r->detail.is() )
            if ( const char * const w = _r->detail.wrong() )
                return w;
        for ( int i = 0; i < _battle.fighters() && !plays(); ++i ) {
            const Fighter & f = _battle.fighter( i );
            const Look & l = _r->look[i];
            if ( l.many != f.many || l.dead == f.alive() || ( f.alive() && !l.there ) )
                return "it is not seen who lives";
            if ( f.alive() && ( l.row != static_cast<float>( f.row ) || l.column != static_cast<float>( f.column ) || l.facing != f.facing ) )
                return "it stands elsewhere";
        }
        if ( const Battle::Gate & g = _battle.gate(); g.most && !plays() && ( _r->door.left != g.left || _r->door.open != g.open ) )
            return "the gate is not as it is seen";
        return _battle.wrong();
    }
    void Arena::hint( const int x, const int y, const bool held, char * const text, const uint32_t room )
    {
        text[0] = 0;
        if ( _r->detail.is() )
            return _r->detail.hint( x, y, held, text, room );
        if ( _r->notice.is() )
            return static_cast<void>( h4::tell( _pack->store(), _r->notice.tip( x, y ), held, text, room ) );
        if ( _ends )
            return;
        static const char * const NAME[BUTTONS] = { "cast_spell", "defend", "wait", "melee_mode", "auto_combat", "options", "retreat", "surrender" };
        for ( int i = 0; i < BUTTONS; ++i )
            if ( in( buttonAt( i ), x, y ) )
                return void( _world->advice( "combat_screen", i == HAND && !_hand ? "ranged_mode" : NAME[i], held, text, room ) );
        if ( x >= PANEL_X || held )
            return;
        const int on = under( x, y );
        if ( on < 0 )
            return;
        const Fighter & t = _battle.fighter( on );
        const char * const name = t.hero() ? _world->hero( t.what & ~HERO ).name : t.many == 1 ? _world->creature( t.what ).one : _world->creature( t.what ).name;
        if ( _spell >= 0 && _do == 4 ) {
            _world->phrase( "cast_spell.combat", text, room );
            return;
        }
        if ( ( _do != 1 && _do != 2 ) || _target != on )
            return void( snprintf( text, room, "%s", name ) );
        int32_t least, most;
        _battle.range( _battle.acting(), on, _do == 1, least, most );
        char damage[48], n[16];
        _world->phrase( "attack.combat", text, room );
        _world->phrase( least == most ? "text_damage_range_1" : "text_damage_range_2", damage, sizeof damage );
        snprintf( n, sizeof n, "%ld", static_cast<long>( least ) );
        replaced( damage, sizeof damage, "%damage_low", n );
        replaced( damage, sizeof damage, "%damage", n );
        snprintf( n, sizeof n, "%ld", static_cast<long>( most ) );
        replaced( damage, sizeof damage, "%damage_high", n );
        replaced( text, room, "%creature_name", name );
        replaced( text, room, "%damage", damage );
    }
}
