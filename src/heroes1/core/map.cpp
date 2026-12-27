/* pico-heroes - see h1.h: a map's file and what the game makes of it before the first day. SPDX-License-Identifier: GPL-2.0-or-later */
#include "h1.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace h1
{
    namespace
    {
        constexpr uint32_t MAGIC = 0x1112, HEAD = 0x554, START = 6, CELLS = SIZE * SIZE * sizeof( Cell );
        constexpr uint32_t RECORD = 3, MINES_AT = 36, SOUNDS_AT = 254, NOTES_AT = SOUNDS_AT + SIZE * SIZE;
        static_assert( sizeof( Cell ) == 10 );

        /* the kinds of mountains and of trees: what stands beside each other is one of them */
        constexpr uint8_t PEAKS = 52, WOODS = 56, WOODS_END = 60, FLOWERS = 50;
        uint8_t range( const uint8_t kind )
        {
            return kind >= PEAKS && kind < WOODS ? PEAKS : kind >= WOODS && kind <= WOODS_END ? WOODS : kind;
        }

        /* how much a creature counts for where monsters are left to chance, and how many come then */
        struct Wild
        {
            int32_t worth;
            uint8_t least, most;
        };
        constexpr Wild WILD[CREATURES] = {
#include "wild.inc"
        };
        struct
        {
            uint8_t kind;
            int32_t above, below;
        } constexpr CLASS[] = { { 191, 80, 2000 }, { 195, 0, 400 }, { 196, 80, 1000 }, { 197, 500, 2500 }, { 198, 2000, 100000 } };
        constexpr int GHOST = 26, FIRST_ARTIFACT = 4, ARTIFACT_KINDS = 37; /* the four ultimate ones lie in the ground */
    }
    int32_t worthOf( const int kind )
    {
        return WILD[kind].worth;
    }

    bool Map::open( const char * const file )
    {
        close();
        h3::File * const f = h3::fileOpen( file, false );
        if ( !f ) {
            lastError = "no such map";
            return false;
        }
        const uint32_t size_ = h3::fileSize( f );
        const bool fits = size_ >= START + CELLS + NOTES_AT && size_ < 1u << 20;
        _raw = fits ? static_cast<uint8_t *>( bigAlloc( size_ ) ) : nullptr;
        const bool read = _raw && h3::fileRead( f, 0, _raw, size_ );
        h3::fileClose( f );
        const uint32_t head = read && le2( _raw + HEAD ) == MAGIC ? HEAD : 0;
        if ( !read || le2( _raw + head ) != MAGIC || size_ < head + START + CELLS + NOTES_AT ) {
            lastError = fits && !_raw ? "no memory for the map" : "not a map of Heroes I";
            close();
            return false;
        }
        campaign = !head;
        if ( head ) {
            memcpy( name, _raw + 4, sizeof name - 1 );
            memcpy( about, _raw + 0x9A, 121 );
            difficulty = _raw[2];
            size = _raw[3];
        }
        _cell = reinterpret_cast<Cell *>( _raw + head + START );
        _tail = _raw + head + START + CELLS;
        _tailSize = size_ - head - START - CELLS;

        /* where the towns and mines are; an empty one says 0, 0 */
        for ( int i = 0; i < TOWNS; ++i ) {
            const uint8_t * const r = _tail + i * RECORD;
            if ( in( r[0], r[1] ) && at( r[0], r[1] ).group1 % 16 == TOWNS_ && at( r[0], r[1] ).kind >= 128 )
                town[towns++] = { r[0], r[1], static_cast<uint8_t>( std::min<int>( r[2] & 127, ANY_SIDE ) ), ( r[2] & 128 ) != 0, i < 4 };
        }
        for ( int i = 0; i < MINES; ++i ) {
            const uint8_t * const r = _tail + ( MINES_AT + i ) * RECORD;
            if ( in( r[0], r[1] ) && ( r[0] || r[1] ) && at( r[0], r[1] ).kind >= 128 )
                mine[mines++] = { r[0], r[1], r[2] };
        }
        const uint8_t * p = _tail + NOTES_AT;
        const uint8_t * const end = _tail + _tailSize;
        if ( end - p >= 4 ) {
            const uint32_t n = le4( p );
            p += 4;
            while ( static_cast<uint32_t>( _notes ) + 1 < n && end - p >= 4 && le4( p ) <= static_cast<uint32_t>( end - p - 4 ) ) {
                p += 4 + le4( p );
                ++_notes;
            }
        }
        settle();
        return true;
    }
    const uint8_t * Map::deed( const Town & t ) const
    {
        constexpr uint32_t DEED = 70;
        uint32_t n = 0;
        const uint8_t * const p = at( t.x, t.y ).amount ? note( at( t.x, t.y ).amount, n ) : nullptr;
        return p && n == DEED && p[0] && static_cast<int8_t>( p[1] ) != -2 ? p : nullptr;
    }
    int Map::loopAt( const int x, const int y ) const
    {
        constexpr int LOOPS = 22, FIRE = 10;
        const int l = in( x, y ) && _tail ? _tail[SOUNDS_AT + x * SIZE + y] : LOOPS;
        return l >= LOOPS || ( l == FIRE && at( x, y ).kind != A_CAMPFIRE ) ? -1 : l; /* a fire may be out */
    }
    int Map::seats() const
    {
        int castles = 0, owners = 0;
        bool said = false;
        for ( int i = 0; i < towns; ++i ) {
            castles += town[i].start;
            if ( const uint8_t * const p = deed( town[i] ) ) {
                said = true;
                if ( const int o = static_cast<int8_t>( p[1] ); o >= 0 && o < PLAYERS )
                    owners |= 1 << o;
            }
        }
        for ( int i = 0; i < SIZE * SIZE; ++i )
            if ( uint32_t n = 0; _cell[i].kind == A_HERO )
                if ( const uint8_t * const p = note( _cell[i].amount, n ); p && n && p[0] < PLAYERS )
                    owners |= 1 << p[0];
        return said ? __builtin_popcount( owners ) : std::min( castles, PLAYERS );
    }
    void Map::close()
    {
        bigFree( _raw );
        _raw = nullptr;
        _cell = nullptr;
        _tail = nullptr;
        _tailSize = 0;
        towns = mines = _notes = 0;
        memset( name, 0, sizeof name );
        memset( about, 0, sizeof about );
        difficulty = size = 0;
        campaign = false;
    }
    const uint8_t * Map::note( const int i, uint32_t & bytes ) const
    {
        if ( i < 1 || i > _notes )
            return nullptr;
        const uint8_t * p = _tail + NOTES_AT + 4;
        for ( int k = 1; k < i; ++k )
            p += 4 + le4( p );
        bytes = le4( p );
        return p + 4;
    }

    /* a slope alone: it shuts the cell, or it is a lower picture after all */
    void Map::slope( const int x, const int y )
    {
        Cell & c = at( x, y );
        const int k = c.kind - ( PEAKS + 1 );
        if ( c.sprite1 != NO_SPRITE || c.sprite2 == NO_SPRITE || k < 0 || k > 6 || k & 1 || x + 1 >= SIZE )
            return;
        const bool same = range( at( x + 1, y ).kind ) == range( c.kind );
        if ( ( k & 2 ) ? !same : same )
            c.second |= BLOCKED;
        else {
            c.group1 = c.group2;
            c.sprite1 = c.sprite2;
            c.group2 = 0;
            c.sprite2 = NO_SPRITE;
        }
    }

    void Map::take( const int x, const int y )
    {
        Cell & c = at( x, y );
        const uint8_t behind = c.second & ~BLOCKED;
        c.kind = c.amount = c.group1 = 0;
        c.sprite1 = NO_SPRITE;
        c.flags &= ~( MOVES1 | LOADED | FLAT );
        if ( behind && behind != 127 ) {
            c.kind = behind;
            c.second &= BLOCKED;
            slope( x, y );
        }
    }

    bool Map::settles( const int x, const int y, const int breed )
    {
        Cell & c = at( x, y );
        if ( c.kind || c.second || c.sprite1 != NO_SPRITE || ground( x, y ) == WATERY )
            return false;
        c.kind = A_MONSTER;
        c.group1 = MONSTERS;
        c.sprite1 = static_cast<uint8_t>( breed );
        c.amount = static_cast<uint8_t>( WILD[breed].least + chance( WILD[breed].most - WILD[breed].least + 1 ) );
        return true;
    }

    void Map::settle()
    {
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                Cell & c = at( x, y );
                const auto wall = []( const uint8_t group ) { return group % 16 == MOUNTAINS || group % 16 == TREES; };
                if ( c.sprite1 != NO_SPRITE && c.sprite2 != NO_SPRITE && wall( c.group1 ) && wall( c.group2 ) )
                    c.second |= BLOCKED;
                slope( x, y );
                if ( ( !x || !y || x == SIZE - 1 || y == SIZE - 1 ) && c.kind >= PEAKS && c.kind <= WOODS_END )
                    c.second |= BLOCKED;
                if ( c.kind == FLOWERS )
                    c.flags |= FLAT;
            }
    }

    uint32_t Map::chance( const uint32_t n )
    {
        _seed ^= _seed << 13;
        _seed ^= _seed >> 17;
        _seed ^= _seed << 5;
        return static_cast<uint32_t>( static_cast<uint64_t>( _seed ) * n >> 32 );
    }

    /* its twelve pictures: a village and a castle of each side */
    void Map::paint( const Town & t )
    {
        for ( int y = t.y - 2; y <= t.y; ++y )
            for ( int x = t.x - 2; x <= t.x + 1; ++x ) {
                if ( !in( x, y ) )
                    continue;
                Cell & c = at( x, y );
                const int part = ( y - t.y + 2 ) * 4 + x - t.x + 2, now = ( t.side * 2 + t.castle ) * 12 + part;
                if ( c.sprite1 != NO_SPRITE && c.group1 % 16 == TOWNS_ && c.sprite1 % 12 == part )
                    c.sprite1 = static_cast<uint8_t>( now );
                if ( c.sprite2 != NO_SPRITE && c.group2 % 16 == TOWNS_ && c.sprite2 % 12 == part )
                    c.sprite2 = static_cast<uint8_t>( now );
            }
    }

    void Map::begin( const uint32_t seed )
    {
        _seed = seed * 2654435761u | 1;
        for ( int i = 0; i < 8; ++i )
            chance( 2 );

        /* no two castles to start in are of one side when both are left to chance */
        bool taken[ANY_SIDE] = {};
        for ( int i = 0; i < towns; ++i ) {
            Town & t = town[i];
            if ( t.side == ANY_SIDE ) {
                do
                    t.side = static_cast<uint8_t>( chance( ANY_SIDE ) );
                while ( t.start && taken[t.side] );
                taken[t.side] = taken[t.side] || t.start;
            }
            paint( t );
        }

        uint8_t bag[ARTIFACT_KINDS];
        int left = 0;
        for ( int i = 0; i < SIZE * SIZE; ++i ) {
            Cell & c = _cell[i];
            if ( c.kind == ANY_RESOURCE ) {
                c.kind = A_RESOURCE;
                c.group1 = THINGS;
                c.sprite1 = static_cast<uint8_t>( PILE + chance( 7 ) );
            }
            else if ( ( c.kind == AN_ARTIFACT || c.kind == ANY_ARTIFACT ) && c.sprite1 >= ARTIFACT_KINDS ) {
                if ( !left ) /* each comes once before one comes twice */
                    for ( int k = FIRST_ARTIFACT; k < ARTIFACT_KINDS; ++k )
                        bag[left++] = static_cast<uint8_t>( k );
                const uint32_t k = chance( left );
                c.kind = AN_ARTIFACT;
                c.group1 = ARTIFACTS;
                c.sprite1 = bag[k];
                bag[k] = bag[--left];
            }
            const auto * const wild = std::find_if( std::begin( CLASS ), std::end( CLASS ), [&]( const auto & k ) { return k.kind == c.kind; } );
            if ( wild == std::end( CLASS ) && !( c.kind == A_MONSTER && !c.amount && c.sprite1 < CREATURES ) )
                continue;
            if ( wild != std::end( CLASS ) ) {
                do
                    c.sprite1 = static_cast<uint8_t>( chance( CREATURES ) );
                while ( WILD[c.sprite1].worth <= wild->above || WILD[c.sprite1].worth >= wild->below );
                c.kind = A_MONSTER;
                c.group1 = MONSTERS;
            }
            const Wild & w = WILD[c.sprite1];
            c.amount = static_cast<uint8_t>( w.least + chance( w.most - w.least + 1 ) );
            if ( c.sprite1 != GHOST && chance( 128 ) % 100 <= 25 )
                c.amount |= JOINS;
        }
    }
}
