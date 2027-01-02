/*
 * pico-heroes - see h4.h: the picture of a map. The ground is made cell by cell as a flat rhombus of 64 x 31, which is then stretched
 * between the heights of its corners and lit by its slopes; above it are the objects.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace h4
{
    struct View::Near /* an object in the part looked at */
    {
        int16_t x, y; /* where its picture's 0, 0 is in the map's */
        uint16_t thing, frame;
        Head * head;
        Box box() const
        {
            return Box{ head->x0, head->y0, head->x1, head->y1 }.moved( x, y );
        }
    };
    struct View::Piece /* columns of it that are equally deep; from == to: it lies */
    {
        uint16_t near_;
        int16_t from, to, depth; /* in 32 pixels */
    };
    struct View::Slot /* a ground */
    {
        uint32_t hash, used;
        uint8_t * data;
    };

    namespace
    {
        constexpr int NEARS = 1400, PIECES = 3500, SETS = 20, SIDE = 10, SLOTS = 40;
        constexpr uint32_t LEFT = 512 * 1024; /* two tables of texts at once, too, and a window */
        constexpr uint32_t RING_LEAST = 384 * 1024;
        constexpr uint32_t KEPT = 256 * 1024; /* of LEFT, when a place has more grounds than wake() found room for */
        constexpr uint32_t RING_LESS = 192 * 1024; /* what the objects' pictures give then, till the next wake(): a ground and a half */
        constexpr int AGAIN = 6; /* so many grounds read in a second instead of others: the same ones go round */
        H3_COLD View * awake_; /* who gives way to what is loaded, for h3::roomAlloc() */
        uint16_t flat_[2][64 * 32]; /* fast memory: the rhombus, column by column */
        uint8_t ends[64 * 31];

        /* names of the sets of masks by their numbers in the maps */
        const char * const MASKS[SETS] = { "water_to_land 1", "water_to_land 1", "water_to_land 2", "water_to_land 2", "water_to_land 3", "land_to_water 1", "land_to_water 1",
                                           "land_to_water 2", "land_to_water 2", "land_to_water 3", "road 1",          "road 1",          "road 2",          "road 2",
                                           "road 2",          "land 1",          "land 2",          "land 2",          "land 3",          "land 3" };
        const char * const PLAIN[9] = { "water", "grass", "rough", "swamp", "lava", "snow", "sand", "dirt", "subterranean" };
        const char * const SPECIAL[GROUNDS - 9] = { "river.water", "river.lava", "river.ice", "magic.all", "magic.life", "magic.order", "magic.death", "magic.chaos", "magic.nature", "special.personal_combat" };
        const char * const ROADS[4] = { "", "gravel", "dirt", "cobblestone" };

        uint32_t whole( const uint8_t * const p )
        {
            return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
        }
        int topOf( const int x )
        {
            return 15 - ( x < 32 ? x : 63 - x ) / 2;
        }
        /* the marks of the places where events happen, and of what an event takes away */
        bool editors( const uint32_t model )
        {
            for ( const char * const s : { "adv_object.editor.event trigger.h4d", "adv_object.editor.event trigger 2.h4d", "adv_object.editor.event trigger 3.h4d", "adv_object.editor.bomb.h4d" } )
                if ( Store::hash( s, static_cast<uint32_t>( strlen( s ) ) ) == model )
                    return true;
            return false;
        }
        uint32_t noise( const uint32_t seed, const int a, const int b )
        {
            uint32_t h = seed ^ static_cast<uint32_t>( a ) * 0x9E3779B1u ^ static_cast<uint32_t>( b ) * 0x85EBCA77u;
            h = ( h ^ h >> 15 ) * 0x2C1B3C6Du;
            h = ( h ^ h >> 12 ) * 0x297A2D39u;
            return h ^ h >> 15;
        }
    }

    bool View::masksRead()
    {
        uint32_t size = 0;
        _masks = _pack->store().load( "transition.transitions", size );
        if ( !_masks )
            return false;
        /* by set and number: 1 or 4 bits for each pixel of the rhombus */
        for ( int turn = 0; turn < 2; ++turn ) {
            uint32_t n = 0;
            for ( int i = 0; i < SETS; ++i ) {
                _maskFirst[i] = static_cast<uint16_t>( n );
                Bytes b( _masks, size );
                for ( uint32_t sets = b.u8(); sets-- && b.ok; ) {
                    const bool is = word( b ).is( MASKS[i] );
                    for ( uint32_t left = b.u32(); left-- && b.ok; ) {
                        b.u32();
                        if ( is && turn )
                            _maskAt[n] = static_cast<uint32_t>( b.p - _masks );
                        n += is;
                        b.take( b.u8() == 4 ? 544 : 160 );
                    }
                }
                if ( !b.ok ) {
                    lastError = "the masks of the ground are broken";
                    return false;
                }
            }
            for ( int i = SETS; i <= 32; ++i )
                _maskFirst[i] = static_cast<uint16_t>( n );
            if ( !turn && !( _maskAt = static_cast<uint32_t *>( bigAlloc( n * 4 + 4 ) ) ) ) {
                lastError = "no memory for the masks";
                return false;
            }
        }
        return true;
    }

    namespace
    {
        void nameOf( char ( &name )[64], const int what, const bool road, const int texture )
        {
            const int g = what & 31;
            if ( road )
                snprintf( name, sizeof name, "terrain.road.%s.%d", ROADS[g & 3], texture );
            else if ( g < 9 )
                snprintf( name, sizeof name, "terrain.%s.%d.%d", PLAIN[g], ( what >> 5 ) + 1, texture );
            else if ( g >= MAGIC && g <= MAGIC_ORDER )
                snprintf( name, sizeof name, "terrain.%s", SPECIAL[g - 9] );
            else
                snprintf( name, sizeof name, "terrain.%s.%d", SPECIAL[g - 9], texture );
        }
    }

    bool View::open( Pack & p, const Map & m, const Told told )
    {
        close();
        _pack = &p;
        _coarse = 0;
        _map = &m;
        _head = static_cast<Head **>( bigAlloc( m.models * sizeof( Head * ) + 1 ) );
        _high = static_cast<int16_t *>( bigAlloc( m.things * sizeof( int16_t ) + 1 ) );
        _near = static_cast<Near *>( bigAlloc( NEARS * sizeof( Near ) ) );
        _piece = static_cast<Piece *>( bigAlloc( PIECES * sizeof( Piece ) ) );
        _slot = static_cast<Slot *>( bigAlloc( SLOTS * sizeof( Slot ) ) );
        if ( _head )
            memset( _head, 0, m.models * sizeof( Head * ) );
        if ( _slot )
            memset( _slot, 0, SLOTS * sizeof( Slot ) );
        if ( !_head || !_high || !_near || !_piece || !_slot ) {
            lastError = "no memory for the picture of the map";
            close();
            return false;
        }
        for ( uint32_t i = 0; i < m.models; ++i ) {
            if ( editors( m.model[i] ) ) /* nobody sees those when one plays */
                continue;
            _head[i] = p.object( m.model[i] );
            if ( _head[i] )
                headBytes += _head[i]->bytes;
            else if ( !strncmp( lastError, "no ", 3 ) || !strncmp( lastError, "the card", 8 ) || !strncmp( lastError, "card", 4 ) ) {
                close();
                return false;
            }
            else
                ++missing; /* there is no such picture: the game would not start, here it is not seen */
            if ( told )
                told( i + 1, m.models );
            h3::alive();
        }
        /* how light an edge is by the difference of its ends */
        for ( int i = 0; i < 256; ++i ) {
            constexpr float PI = 3.14159265f;
            float a = atan2f( static_cast<float>( i - 128 ), 45.2548f ) + 0.75f * PI;
            if ( a > PI )
                a = 2 * PI - a;
            a -= PI / 2;
            _light[i] = static_cast<uint16_t>( 0x1555 + ( a > 0 ? a * 0xD556 / ( PI / 2 ) : 0 ) );
        }
        _top = _above[0] = _above[1] = 0;
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r <= m.size; ++r )
                for ( int k = 0; k <= m.size + 1; ++k )
                    if ( const int h = m.height( r, k, l ); h > 0 ) {
                        _top = std::max( _top, h );
                        if ( l < 2 && h > m.y( r, k ) ) /* a hill at the upper edge: one can look up to its top */
                            _above[l] = static_cast<int16_t>( std::max<int>( _above[l], h - m.y( r, k ) ) );
                    }
        for ( uint32_t i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Head * const h = headOf( t );
            _high[i] = static_cast<int16_t>( h ? standsAt( t, *h ) : 0 );
        }
        /* every ground there is, into the file while there is memory for it */
        uint32_t used[4] = {};
        const auto use = [&used]( const int what, const bool road ) { used[( road ? 2 : 0 ) + ( what >> 5 & 1 )] |= 1u << ( what & 31 ); };
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c )
                    if ( const Cell * const k = m.cell( r, c, l ) ) {
                        use( k->ground, false );
                        if ( k->over & 3 )
                            use( k->over & 3, true );
                        for ( int i = 0; i < k->grounds + k->roads; ++i )
                            use( m.reach[k->first + i].what, i >= k->grounds );
                    }
        for ( int i = 0; i < 128; ++i )
            for ( int texture = 1; texture < 3 && used[i / 32] >> ( i % 32 ) & 1; ++texture ) {
                char name[64];
                uint32_t at, bytes;
                if ( i > 63 && !( i & 3 ) )
                    continue;
                nameOf( name, ( i & 31 ) | ( i >> 5 & 1 ) << 5, i > 63, texture );
                p.ground( name, at, bytes ); /* that there is none is told when it is wanted */
                h3::alive();
            }
        if ( !masksRead() || !p.sync() ) {
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
        return true;
    }

    bool View::wake( const uint32_t groundBytes, const uint32_t ringBytes )
    {
        const int most = std::min<int>( SLOTS, static_cast<int>( groundBytes / Pack::GROUND ) );
        /* on the largest maps the objects' memory gives way; at last there is little left for the others, too */
        for ( uint32_t ring = ringBytes, left = LEFT;; ring -= ringBytes / 8 ) {
            rest();
            const bool is = _ring.open( ring );
            while ( _slots < most && ( _slot[_slots].data = static_cast<uint8_t *>( bigAlloc( Pack::GROUND ) ) ) )
                ++_slots;
            /* something is left for the others: a figure that is unpacked while one plays */
            void * rest_ = bigAlloc( left );
            while ( _slots > 4 && !rest_ ) {
                bigFree( _slot[--_slots].data );
                _slot[_slots].data = nullptr;
                rest_ = bigAlloc( left );
            }
            bigFree( rest_ );
            if ( is && rest_ && _slots >= 4 ) {
                _most = static_cast<uint8_t>( _slots );
                _ringMost = ring;
                awake_ = this;
                h3::makeRoom = []( const int step ) { return step >= 0 && awake_ && awake_->yield( 1 ); };
                break;
            }
            if ( ring <= ringBytes / 2 && left < LEFT ) {
                rest();
                lastError = "no memory for the pictures of the map";
                return false;
            }
            if ( ring <= ringBytes / 2 )
                left = LEFT / 4, ring = ringBytes + ringBytes / 8;
        }
        return true;
    }
    uint8_t * View::spare()
    {
        static_assert( sizeof flat_ == SPARE );
        return reinterpret_cast<uint8_t *>( flat_ );
    }
    void View::rest()
    {
        awake_ = nullptr;
        _ring.close();
        for ( int i = 0; _slot && i < SLOTS; ++i ) {
            bigFree( _slot[i].data );
            _slot[i] = {};
        }
        _slots = 0;
    }

    void View::regain()
    {
        const char * const why = lastError;
        if ( _first )
            _first( _whose ); /* before the grounds take the rest */
        lastError = why;
        if ( !_slots )
            return;
        if ( _ring.size() < ( _ringMost & ~7u ) )
            for ( uint32_t n = _ringMost; !_ring.open( n ) && n > _ringMost / 8; n -= _ringMost / 8 )
                ;
        lastError = why;
        while ( _slots && _slots < _most && ( _slot[_slots].data = static_cast<uint8_t *>( bigAlloc( Pack::GROUND ) ) ) )
            ++_slots;
    }
    bool View::yield( const int least )
    {
        if ( _slots <= least ) { /* at last the objects' pictures: they are read more often then */
            const uint32_t n = _ring.size() / 2;
            if ( least != 1 || _held )
                return false;
            if ( _more && _more( _whose ) ) /* what nobody misses while a window is over the map */
                return true;
            if ( !n )
                return false;
            if ( n < RING_LEAST ) /* nothing of them till regain(): a window is over the map */
                _ring.close();
            return n < RING_LEAST || _ring.open( n );
        }
        if ( _held )
            return false;
        bigFree( _slot[--_slots].data );
        _slot[_slots] = {};
        return true;
    }

    void View::close()
    {
        rest();
        for ( uint32_t i = 0; _head && i < _map->models; ++i )
            bigFree( _head[i] );
        for ( void * p : { static_cast<void *>( _head ), static_cast<void *>( _high ), static_cast<void *>( _near ), static_cast<void *>( _piece ), static_cast<void *>( _slot ), static_cast<void *>( _masks ),
                           static_cast<void *>( _maskAt ), static_cast<void *>( _actor ), static_cast<void *>( _seen ), static_cast<void *>( _star ) } )
            bigFree( p );
        *this = {};
    }

    /* the ground's or the road's picture: 10 x 10 tiles that fit together */
    const uint8_t * View::ground( const int what, const bool road, const int texture )
    {
        const uint32_t key = static_cast<uint32_t>( what | road << 8 | texture << 9 | 1 << 12 );
        Slot * oldest = _slot;
        for ( Slot * k = _slot; k < _slot + _slots; ++k ) {
            if ( k->hash == key ) {
                k->used = ++_clock;
                return k->data;
            }
            if ( k->used < oldest->used )
                oldest = k;
        }
        if ( !oldest->data ) { /* a window over the map has them all: till regain() there is nothing to read one into */
            ++missing;
            return nullptr;
        }
        /* a place with a road, a shore and three lands in two textures has more grounds than the four of the largest maps: each
           picture read them from the card again, 2.5 s for one. Then one more of what is left for the others; yield() gives it back */
        if ( oldest->hash && _slots < SLOTS ) {
            const uint32_t now = static_cast<uint32_t>( h3::nowUs() / 1000 );
            if ( now - _againAt > 1000 )
                _againAt = now, _again = 0;
            if ( ++_again > AGAIN ) {
                _held = true; /* nothing gives way for it */
                void * const kept = bigAlloc( KEPT );
                uint8_t * const more = kept ? static_cast<uint8_t *>( bigAlloc( Pack::GROUND ) ) : nullptr;
                bigFree( kept );
                _held = false;
                if ( more ) {
                    oldest = _slot + _slots++;
                    *oldest = {};
                    oldest->data = more;
                }
                else
                    _tight = true; /* then the objects' pictures give way: dirty(), where nobody has one of them */
                _again = 0;
            }
        }
        char name[64];
        nameOf( name, what, road, texture );
        uint32_t at, n = 0;
        _held = true; /* oldest is not to go now */
        if ( !_pack->ground( name, at, n ) )
            n = 0;
        _held = false;
        oldest->hash = 0;
        if ( !n || n > Pack::GROUND || !_pack->read( at, oldest->data, n ) ) {
            ++missing;
            return nullptr;
        }
        ++loads;
        loadedBytes += n;
        oldest->hash = key;
        oldest->used = ++_clock;
        return oldest->data;
    }

    void View::count() const
    {
        const auto tint = []( const Tint & t, const uint32_t times, const int light ) {
            for ( int i = 0; i < 16; ++i )
                if ( t.weight[i] ) {
                    const uint16_t c = lit( t.colour[i], light );
                    h3::paletteCount( ( c >> 11 ) << 3, ( c >> 5 & 63 ) << 2, ( c & 31 ) << 3, t.weight[i] * times );
                }
        };
        const Map & m = *_map;
        uint32_t used[128] = {};
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c )
                    if ( const Cell * const k = m.cell( r, c, l ) )
                        if ( !( k->over >> 2 & 3 ) || k->over >> 4 )
                            ++used[k->over & 3 ? 64 + ( k->over & 3 ) : k->ground & 63];
        for ( int i = 0; i < 128; ++i )
            if ( used[i] ) {
                char name[64];
                nameOf( name, i & 63, i > 63, 1 );
                uint32_t at, bytes;
                Tint t;
                if ( !_pack->ground( name, at, bytes ) || !_pack->read( at, &t, sizeof t ) )
                    continue;
                /* a texture's count is of 100 cells, by sixteens */
                tint( t, used[i] / 100 + 1, 16 );
                tint( t, used[i] / 400 + 1, 11 );
                tint( t, used[i] / 400 + 1, 20 );
                tint( t, used[i] / 300 + 1, 8 ); /* and in the fog */
            }
        uint16_t * const times = static_cast<uint16_t *>( bigAlloc( m.models * 2 + 2 ) );
        if ( times ) {
            memset( times, 0, m.models * 2 );
            for ( uint32_t i = 0; i < m.things; ++i )
                if ( m.thing[i].kind < GONE )
                    ++times[m.thing[i].model];
            for ( uint32_t i = 0; i < m.models; ++i )
                if ( _head[i] )
                    tint( _head[i]->tint, times[i], 16 );
        }
        bigFree( times );
        for ( int i = 0; _star && i < _star[400]; ++i )
            h3::paletteCount( ( _star[402 + 2 * i] >> 11 ) << 3, ( _star[402 + 2 * i] >> 5 & 63 ) << 2, ( _star[402 + 2 * i] & 31 ) << 3, 1 );
        for ( int i = 0; i < _actors; ++i )
            if ( _actor[i].head )
                tint( _actor[i].head->tint, 4, 16 );
    }

    const uint8_t * View::mask( const Reach & e ) const
    {
        const uint32_t at = _maskFirst[e.set] + e.shape;
        return e.set < SETS && at < _maskFirst[e.set + 1] ? _masks + _maskAt[at] : nullptr;
    }

    /* A cell of a ground into the rhombus. Pictures of 10 x 10 cells lie over the map in steps of 4, each moved a little and with
     * ragged edges, in an order that chance gives: so nothing is seen to repeat. */
    void H3_FAST( View::texture )( uint16_t * const to, const int what, const bool road, const int row, const int column, const uint8_t * const mask )
    {
        struct Patch
        {
            uint32_t order;
            int row, column, number;
        } patch[9];
        int n = 0;
        const int g = what & 31;
        const uint32_t seed = _map->seed + _level * 977 + ( road ? 64 : 0 ) + what;
        if ( !road && g >= MAGIC && g <= MAGIC_ORDER )
            patch[n++] = { 0, ( row & 3 ) + 3, ( column & 3 ) + 3, 1 };
        else {
            for ( int i = -1; i < 2; ++i )
                for ( int j = -1; j < 2; ++j ) {
                    const int a = ( row >> 2 ) + i, b = ( column >> 2 ) + j;
                    const uint32_t h = noise( seed, a, b );
                    const int r = row - a * 4 - static_cast<int>( ( h & 255 ) % 3 ) + 4, c = column - b * 4 - static_cast<int>( ( h >> 8 & 255 ) % 3 ) + 4;
                    if ( r >= 0 && r < SIDE && c >= 0 && c < SIDE )
                        patch[n++] = { h >> 17, r, c, static_cast<int>( h >> 16 & 1 ) + 1 };
                }
            for ( int i = 1; i < n; ++i )
                for ( int j = i; j && patch[j].order < patch[j - 1].order; --j )
                    std::swap( patch[j], patch[j - 1] );
        }
        int first = n - 1;
        while ( first > 0 && !( patch[first].row >= 2 && patch[first].row <= 7 && patch[first].column >= 2 && patch[first].column <= 7 ) )
            --first;
        const int bits = mask && *mask == 4 ? 4 : 1;
        for ( int i = first; i < n; ++i ) {
            const uint8_t * const data = ground( what, road, patch[i].number );
            if ( !data )
                continue;
            const uint16_t * const colour = reinterpret_cast<const uint16_t *>( data + sizeof( Tint ) );
            const uint8_t * const tile = data + reinterpret_cast<const uint32_t *>( data + sizeof( Tint ) + 512 )[patch[i].column * SIDE + patch[i].row];
            const uint32_t bytes = whole( tile );
            const uint8_t * seen = mask ? mask + 1 : nullptr;
            for ( int x = 0; x < _to; ++x ) {
                const int top = topOf( x ), rows = 31 - 2 * top;
                if ( x < _from ) {
                    if ( seen )
                        seen += ( rows * bits + 7 ) / 8;
                    continue;
                }
                const uint8_t * p = tile + 4 + whole( tile + 4 + bytes + x * 4 );
                uint16_t * const out = to + x * 32;
                bool clear = true;
                for ( int y = 0; y < rows; clear = !clear ) {
                    const int e = std::min( rows, y + *p++ );
                    if ( clear )
                        y = e;
                    else
                        for ( ; y < e; ++y ) {
                            const uint16_t c = colour[*p++];
                            const uint32_t v = !seen ? 15 : bits == 4 ? seen[y / 2] >> ( y % 2 * 4 ) & 15 : ( seen[y / 8] >> ( y % 8 ) & 1 ) * 15;
                            if ( v == 15 )
                                out[y] = c;
                            else if ( v )
                                out[y] = mix( out[y], c, v );
                        }
                }
                if ( seen )
                    seen += ( rows * bits + 7 ) / 8;
            }
        }
    }

    int H3_FAST( View::light )( const int row, const int column, const int level ) const
    {
        const Map & m = *_map;
        const int h = m.height( row, column, level );
        const auto edge = [&]( const int c0, const int c1 ) {
            const int a = m.corner( row, c0 ) ? m.height( row, c0, level ) : h, b = m.corner( row, c1 ) ? m.height( row, c1, level ) : h;
            return static_cast<int>( _light[std::clamp( a - b + 128, 0, 255 )] );
        };
        return ( edge( column - 1, column ) + edge( column, column + 1 ) ) / 2;
    }

    void H3_FAST( View::tile )( const Canvas & c, const int row, const int column, const int x, const int y, const Cell * const even )
    {
        const Map & m = *_map;
        const int level = _level;
        const Cell & cell = even ? *even : *m.cell( row, column, level );
        const int road = cell.over & 3;
        const bool rock = cell.over >> 2 & 3 && !( cell.over >> 4 ); /* solid: black, but it hides what is behind it */
        /* top, left, right, bottom */
        int h[4], s[4];
        for ( int i = 0; i < 4; ++i ) {
            const int r = row + ( i & 1 ), k = column + ( i >> 1 );
            h[i] = y + ( ( i & 1 ) + ( i >> 1 ) ) * 16 - ( even ? 0 : m.height( r, k, level ) );
            s[i] = even ? 16 << 11 : light( r, k, level );
        }
        if ( std::max( { h[0], h[1], h[2], h[3] } ) <= c.y || std::min( { h[0], h[1], h[2], h[3] } ) >= c.y + c.h )
            return;
        _from = std::max( 0, c.x - x ); /* the columns that are wanted */
        _to = std::min( 64, c.x + c.w - x );
        ++tiles;
        const Reach * const reach = m.reach + cell.first;
        uint16_t *const flat = flat_[0], *const way = flat_[1];
        if ( !rock && ( !road || cell.roads ) ) {
            texture( flat, cell.ground, false, row, column, nullptr );
            for ( int i = 0; i < cell.grounds; ++i )
                if ( const uint8_t * const k = mask( reach[i] ) )
                    texture( flat, reach[i].what, false, row, column, k );
        }
        if ( rock )
            memset( flat, 0, 64 * 32 * sizeof *flat );
        else if ( road ) {
            uint16_t * const to = cell.roads ? way : flat;
            texture( to, road, true, row, column, nullptr );
            memset( ends, 15, sizeof ends );
            for ( int i = cell.grounds; i < cell.grounds + cell.roads; ++i ) {
                const uint8_t * k = mask( reach[i] );
                if ( !k )
                    continue;
                if ( reach[i].what ) {
                    texture( to, reach[i].what, true, row, column, k );
                    continue;
                }
                const int bits = *k++ == 4 ? 4 : 1; /* here it ends */
                for ( int a = 0; a < 64; ++a ) {
                    const int rows = 31 - 2 * topOf( a );
                    for ( int b = 0; b < rows && a >= _from && a < _to; ++b ) {
                        const int v = bits == 4 ? k[b / 2] >> ( b % 2 * 4 ) & 15 : ( k[b / 8] >> ( b % 8 ) & 1 ) * 15;
                        ends[a * 31 + b] = static_cast<uint8_t>( std::min<int>( ends[a * 31 + b], 15 - v ) );
                    }
                    k += ( rows * bits + 7 ) / 8;
                }
            }
            for ( int a = _from; a < _to && cell.roads; ++a )
                for ( int b = 0; b < 31 - 2 * topOf( a ); ++b )
                    flat[a * 32 + b] = mix( flat[a * 32 + b], way[a * 32 + b], ends[a * 31 + b] );
        }
        else
            for ( int i = cell.grounds; i < cell.grounds + cell.roads; ++i )
                if ( const uint8_t * const k = reach[i].what ? mask( reach[i] ) : nullptr )
                    texture( flat, reach[i].what, true, row, column, k );
        for ( int i = _from; i < _to; ++i ) {
            const int k = ( i & 31 ) * 2 + 1;
            const auto between = [k]( const int a, const int b ) { return a * ( 64 - k ) + b * k; };
            const bool west = i < 32;
            const int top = ( west ? between( h[1], h[0] ) : between( h[0], h[2] ) ) >> 6, low = ( west ? between( h[1], h[3] ) : between( h[3], h[2] ) ) >> 6;
            const int l0 = ( west ? between( s[1], s[0] ) : between( s[0], s[2] ) ) >> 6, l1 = ( west ? between( s[1], s[3] ) : between( s[3], s[2] ) ) >> 6;
            if ( low <= top )
                continue;
            const int rows = 31 - 2 * topOf( i ), step = ( rows << 16 ) / ( low - top ), more = ( l1 - l0 ) / ( low - top );
            const int from = std::max( top, c.y ), to = std::min( low, c.y + c.h );
            int at = ( from - top ) * step, l = l0 + ( from - top ) * more + ( i & 1 ? 0x200 : 0 );
            if ( from >= to )
                continue;
            uint16_t * out = c.at( x + i, from );
            for ( int j = from; j < to; ++j, at += step, l += more, out += c.w ) {
                const int by = ( l + ( ( j - y ) & 1 ? 0x400 : 0 ) ) >> 11;
                const uint16_t is = flat[i * 32 + ( at >> 16 )];
                *out = by == 16 ? is : lit( is, by );
            }
        }
    }

    /* how high an object stands: the mean of the corners of its cells, of the flat ones if it has them */
    int View::standsAt( const Thing & t, const Head & o ) const
    {
        const Map & m = *_map;
        const bool some = o.flat;
        const auto flat = [&]( const int row, const int column ) { return o.flats()[( column * o.rows + row ) / 8] >> ( column * o.rows + row ) % 8 & 1; };
        int sum = 0, n = 0;
        for ( int i = 0; i <= o.rows; ++i )
            for ( int j = 0; j <= o.columns; ++j ) {
                bool used = !some;
                for ( int k = 0; k < 4 && !used; ++k ) {
                    const int a = i - ( k & 1 ), b = j - ( k >> 1 );
                    used = a >= 0 && b >= 0 && a < o.rows && b < o.columns && flat( a, b );
                }
                if ( used && m.corner( t.row + i, t.column + j ) ) {
                    sum += m.height( t.row + i, t.column + j, t.level );
                    ++n;
                }
            }
        return n ? ( sum + n / 2 ) / n : 0;
    }

    void View::look( const Box & b, const int level )
    {
        const Map & m = *_map;
        _level = level;
        _looked = b;
        /* who was there before goes on from the frame it has */
        struct Was
        {
            uint16_t thing, frame;
        };
        static Was was[NEARS] H3_COLD;
        const int wasNears = _nears;
        for ( int i = 0; i < wasNears; ++i )
            was[i] = { _near[i].thing, _near[i].frame };
        _nears = _pieces = _lying = _turn = 0;
        int k = 0;
        for ( uint32_t i = 0; i < m.things && _nears < NEARS; ++i ) {
            const Thing & t = m.thing[i];
            Head * const h = t.kind >= GONE || t.level != level ? nullptr : _head[t.model];
            if ( !h )
                continue;
            Near & n = _near[_nears];
            n = { static_cast<int16_t>( m.x( t.row, t.column ) ), static_cast<int16_t>( m.y( t.row, t.column ) - _high[i] ), static_cast<uint16_t>( i ), 0, h };
            if ( n.box().cut( b ).empty() )
                continue;
            while ( k < wasNears && was[k].thing < i )
                ++k;
            if ( k < wasNears && was[k].thing == i )
                n.frame = was[k].frame;
            const uint16_t is = static_cast<uint16_t>( _nears++ );
            if ( h->lies ) {
                if ( _pieces < PIECES )
                    _piece[_pieces++] = { is, 0, 0, 32767 };
                continue;
            }
            for ( int s = h->ix0 >> 5; s * 32 < h->ix1; ) {
                const auto depth = [&]( const int c ) { return h->deep ? h->depths()[std::clamp( c - h->first, 0, h->deep - 1 )] : 0; };
                int e = s + 1;
                while ( e * 32 < h->ix1 && depth( e ) == depth( s ) )
                    ++e;
                if ( _pieces < PIECES )
                    _piece[_pieces++] = { is, static_cast<int16_t>( s ), static_cast<int16_t>( e ), static_cast<int16_t>( std::clamp( depth( s ) - t.row - t.column, -32767, 32766 ) ) };
                s = e;
            }
        }
        std::sort( _piece, _piece + _pieces, []( const Piece & a, const Piece & c ) { return a.depth != c.depth ? a.depth > c.depth : a.near_ != c.near_ ? a.near_ < c.near_ : a.from < c.from; } );
        while ( _lying < _pieces && _piece[_lying].depth == 32767 )
            ++_lying;
        gather();
    }

    void H3_FAST( View::show )( const Canvas & c, const Box & clip, Head & h, const int x, const int y, const What what, const int frame )
    {
        if ( Box{ h.x0, h.y0, h.x1, h.y1 }.moved( x, y ).cut( clip ).empty() )
            return;
        Ref * const ref = h.ref();
        for ( int i = 0; i < h.refs; ++i ) {
            Ref & r = ref[i];
            if ( r.what != what || ( r.frame && r.frame != frame + 1 ) || r.box().moved( x, y ).cut( clip ).empty() )
                continue;
            const uint8_t * const data = _ring.get( *_pack, r );
            if ( data )
                skinDraw( c, clip, r, data, false, x, y );
            else
                ++missing;
        }
    }

    /* ---- what moves about ---- */
    bool View::actors( const int most )
    {
        bigFree( _actor );
        bigFree( _seen );
        _seens = _marks = _actors = 0;
        _actor = static_cast<Actor *>( bigAlloc( most * sizeof( Actor ) ) );
        _seen = static_cast<uint16_t *>( bigAlloc( SEEN * sizeof( uint16_t ) ) );
        if ( !_actor || !_seen ) {
            lastError = "no memory for the armies' pictures";
            return false;
        }
        memset( _actor, 0, most * sizeof( Actor ) );
        _actors = most;
        return true;
    }

    /* what was changed is told in a few boxes: near ones become one */
    void View::mark( const Box & b )
    {
        const Box in = b.cut( _looked );
        if ( in.empty() )
            return;
        for ( int i = 0; i < _marks; ++i )
            if ( !_mark[i].cut( { in.x0 - 8, in.y0 - 8, in.x1 + 8, in.y1 + 8 } ).empty() ) {
                _mark[i] = _mark[i].with( in );
                return;
            }
        if ( _marks < MARKS )
            _mark[_marks++] = in;
        else
            _mark[MARKS - 1] = _mark[MARKS - 1].with( in );
    }
    void View::drop( Thing & t )
    {
        if ( const Head * const h = headOf( t ); h && t.level == _level )
            mark( Box{ h->x0, h->y0, h->x1, h->y1 }.moved( _map->x( t.row, t.column ), _map->y( t.row, t.column ) - highOf( t ) ) );
        t.kind = GONE;
        look( _looked, _level );
    }
    void View::wears( Thing & t, const uint16_t model )
    {
        for ( int turn = 0; turn < 2; ++turn ) {
            if ( const Head * const h = headOf( t ); h && t.level == _level )
                mark( Box{ h->x0, h->y0, h->x1, h->y1 }.moved( _map->x( t.row, t.column ), _map->y( t.row, t.column ) - highOf( t ) ) );
            t.model = model;
            if ( const Head * const h = headOf( t ) ) /* the new one may stand higher or lower: before its place is marked */
                _high[&t - _map->thing] = static_cast<int16_t>( standsAt( t, *h ) );
        }
        look( _looked, _level );
    }
    bool View::dirty( Box & b )
    {
        if ( _tight ) { /* the grounds go round and nothing is left for one more: a ground takes some 25 ms to read, an object's picture a few */
            _tight = false;
            if ( _ring.size() && _ringMost >= RING_LEAST + RING_LESS ) {
                _ringMost -= RING_LESS;
                _ring.open( _ringMost );
            }
        }
        if ( !_marks )
            return false;
        b = _mark[--_marks];
        return true;
    }

    void View::put( const int place, const Actor & a )
    {
        if ( place >= _actors )
            return;
        Actor & is = _actor[place];
        if ( is.head == a.head && is.x == a.x && is.y == a.y && is.depth == a.depth && is.level == a.level && ( is.frame == a.frame || a.runs ) )
            return;
        if ( is.head && is.level == _level )
            mark( is.box() );
        const uint16_t frame = is.frame;
        is = a;
        if ( a.runs && a.head )
            is.frame = frame < a.head->frames ? frame : 0;
        if ( a.head && a.level == _level )
            mark( is.box() );
        _stale = true;
    }

    void View::gather()
    {
        _stale = false;
        _seens = 0;
        for ( int i = 0; i < _actors && _seens < SEEN; ++i )
            if ( _actor[i].head && _actor[i].level == _level && !_actor[i].box().cut( _looked ).empty() )
                _seen[_seens++] = static_cast<uint16_t>( i );
        std::sort( _seen, _seen + _seens, [this]( const uint16_t a, const uint16_t c ) { return _actor[a].depth != _actor[c].depth ? _actor[a].depth > _actor[c].depth : a < c; } );
    }

    /* Where a battle is: the ground around a cell, as if it were even, with nothing on it. Behind the map's edge and in the rock it goes on
     * as it is nearest to the middle. 0, 0 is the cell's upper corner */
    void View::land( const Canvas & c, const Spot & at, const int moat )
    {
        const Map & m = *_map;
        _level = at.level;
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const auto good = [&]( const int row, const int column ) {
            const Cell * const k = m.cell( row, column, _level );
            return k && !( k->over >> 2 & 3 ) ? k : nullptr;
        };
        for ( int s = ( ( c.y - 32 ) >> 4 ) - 1; s * 16 < c.y + c.h; ++s )
            for ( int d = ( ( c.x - 64 ) >> 5 ) - 1; d * 32 < c.x + c.w + 32; ++d ) { /* rows and columns together, columns less rows */
                if ( ( s ^ d ) & 1 )
                    continue;
                const int by = ( s - d ) / 2, right = ( s + d ) / 2;
                if ( by == moat || by == moat + 1 ) {
                    const Cell wet{ 0, RIVER, 0, 0, 0 };
                    tile( c, at.row + by, at.column + right, d * 32 - 32, s * 16, &wet );
                    continue;
                }
                const Cell * k = good( at.row + by, at.column + right );
                Cell alone;
                if ( !k ) {
                    const int n = std::max( { abs( by ), abs( right ), 1 } );
                    for ( int i = n; i-- && !k; )
                        k = good( at.row + by * i / n, at.column + right * i / n );
                    alone = k ? *k : Cell{ 0, GRASS, 0, 0, 0 };
                    alone.grounds = alone.roads = alone.over = 0;
                    k = &alone;
                }
                tile( c, at.row + by, at.column + right, d * 32 - 32, s * 16, k );
            }
    }

    void H3_FAST( View::draw )( const Canvas & c )
    {
        const Map & m = *_map;
        const Box all = c.box();
        if ( _stale )
            gather();
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        bool some = false; /* is there anything but the dark */
        /* the cells, the far ones first */
        const int far = m.size - m.size / 2;
        for ( int s = std::max( 0, ( ( c.y - 32 ) >> 4 ) + far ); s < 2 * m.size - 1; ++s ) {
            const int top = ( s - m.size ) * 16 + m.size * 8;
            if ( top + 32 <= c.y )
                continue;
            if ( top - _top >= c.y + c.h )
                break;
            /* x = ( size + s - 2 row ) * 32 - size * 16, and it begins 32 before */
            const int wide = ( m.size + s ) * 32 - m.size * 16 - 32;
            const int first = std::max( { 0, s - m.size + 1, ( wide - c.x - c.w ) >> 6 } ), last = std::min( { s, m.size - 1, ( wide - c.x + 64 ) >> 6 } );
            for ( int row = first; row <= last; ++row ) {
                const int left = m.x( row, s - row ) - 32;
                if ( left < c.x + c.w && left + 64 > c.x && m.cell( row, s - row, _level ) && !hidden( row, s - row ) ) {
                    tile( c, row, s - row, left, top );
                    some = true;
                }
            }
        }
        if ( !some && _fog && !_fog->lifted )
            return veil( c );
        /* first what lies, then all shadows, then what stands */
        for ( int i = 0; i < _lying; ++i ) {
            const Near & n = _near[_piece[i].near_];
            show( c, all, *n.head, n.x, n.y, SHADOW, n.frame );
            show( c, all, *n.head, n.x, n.y, PICTURE, n.frame );
        }
        int k = 0; /* of the Actors; one as deep as an object is nearer */
        const auto actor = [&]( const What what, const int i ) {
            const Actor & a = _actor[_seen[i]];
            show( c, all, *a.head, a.x, a.y, what, a.frame );
        };
        for ( ; k < _seens && _actor[_seen[k]].depth == LIES; ++k ) {
            actor( SHADOW, k );
            actor( PICTURE, k );
        }
        for ( int i = 0; i < _nears; ++i )
            if ( !_near[i].head->lies )
                show( c, all, *_near[i].head, _near[i].x, _near[i].y, SHADOW, _near[i].frame );
        for ( int i = k; i < _seens; ++i )
            actor( SHADOW, i );
        for ( int i = _lying; i < _pieces; ++i ) {
            const Piece & p = _piece[i];
            const Near & n = _near[p.near_];
            while ( k < _seens && _actor[_seen[k]].depth > p.depth )
                actor( PICTURE, k++ );
            const Box part = Box{ n.x + p.from * 32, c.y, n.x + p.to * 32, c.y + c.h }.cut( all );
            if ( !part.empty() )
                show( c, part, *n.head, n.x, n.y, PICTURE, n.frame );
        }
        while ( k < _seens )
            actor( PICTURE, k++ );
        veil( c );
    }

    uint16_t View::meanOf( const int ground ) const
    {
        char name[64];
        uint32_t at, bytes, all = 0, sum[3] = {};
        Tint t;
        nameOf( name, ground, false, 1 );
        if ( !_pack->ground( name, at, bytes ) || !_pack->read( at, &t, sizeof t ) )
            return 0;
        for ( int i = 0; i < 16; ++i ) {
            all += t.weight[i];
            sum[0] += ( t.colour[i] >> 11 ) * t.weight[i];
            sum[1] += ( t.colour[i] >> 5 & 63 ) * t.weight[i];
            sum[2] += ( t.colour[i] & 31 ) * t.weight[i];
        }
        return all ? static_cast<uint16_t>( sum[0] / all << 11 | sum[1] / all << 5 | sum[2] / all ) : 0;
    }

    /* ---- the fog: a corner is as light as the lightest of its cells, so what is seen fades into the cells beside it ---- */
    bool View::fog( const Fog * const f )
    {
        /* the few stars of the game's picture of the dark; it repeats itself */
        constexpr int W = 400, H = 200, ROWS = 25;
        bigFree( _star );
        _star = nullptr;
        _fog = f;
        Head * const h = _pack->group( "layers.shroud", 1, 1 );
        const Ref * const r = h && h->refs ? h->ref() : nullptr;
        uint8_t * const data = r ? static_cast<uint8_t *>( bigAlloc( r->bytes + 4 ) ) : nullptr;
        uint16_t * const px = static_cast<uint16_t *>( bigAlloc( W * ROWS * 2 ) );
        uint16_t * const all = static_cast<uint16_t *>( bigAlloc( W * H / 8 * 2 ) ); /* no more of them than one in so many */
        bool ok = data && px && all && _pack->read( r->at, data, r->bytes );
        uint32_t n = 0;
        for ( int turn = 0; ok && turn < 2; ++turn ) { /* how many a column has, then which */
            if ( !turn )
                memset( all, 0, ( W + 1 ) * 2 );
            for ( int y = 0; y < H; y += ROWS ) {
                const Canvas c{ px, 0, y, W, ROWS };
                memset( px, 0, W * ROWS * 2 );
                skinDraw( c, c.box(), *r, data, true, -r->x0, -r->y0 );
                for ( int k = 0; k < W * ROWS; ++k )
                    if ( const uint16_t v = px[k]; ( v >> 11 ) + ( v >> 5 & 63 ) / 2 + ( v & 31 ) > 6 ) {
                        if ( !turn )
                            ++all[k % W], ++n;
                        else if ( n < W * H / 16 - W ) {
                            uint16_t * const to = all + W + 1 + 2 * --all[k % W];
                            to[0] = static_cast<uint16_t>( y + k / W );
                            to[1] = v;
                        }
                    }
            }
            for ( int i = 1; !turn && i < W; ++i )
                all[i] = static_cast<uint16_t>( all[i] + all[i - 1] );
            all[W] = static_cast<uint16_t>( n );
            ok = n < W * H / 16 - W;
        }
        if ( ok && ( _star = static_cast<uint16_t *>( bigAlloc( ( W + 1 + 2 * n ) * 2 ) ) ) )
            memcpy( _star, all, ( W + 1 + 2 * n ) * 2 );
        for ( void * const p : { static_cast<void *>( h ), static_cast<void *>( data ), static_cast<void *>( px ), static_cast<void *>( all ) } )
            bigFree( p );
        if ( !_star )
            lastError = "the picture of the dark is broken, or no memory for it";
        return _star;
    }

    int View::shade( const int row, const int column ) const
    {
        static const uint8_t is[3] = { 16, 8, 0 };
        int least = 16;
        bool some = false;
        for ( int k = 0; k < 4 && least; ++k )
            if ( const int r = row - ( k & 1 ), c = column - ( k >> 1 ); _map->index( r, c ) >= 0 ) {
                least = std::min<int>( least, is[_fog->at( r, c, _level )] );
                some = true;
            }
        return some ? least : 0;
    }
    bool View::hidden( const int row, const int column ) const
    {
        return _fog && _fog->at( row, column, _level ) == Fog::DARK && shade( row, column ) == 16 && shade( row + 1, column ) == 16 && shade( row, column + 1 ) == 16 && shade( row + 1, column + 1 ) == 16;
    }

    /* the near cells first, and in each column only what no nearer one has covered: nothing is darkened twice */
    void View::veil( const Canvas & c )
    {
        const Map & m = *_map;
        if ( !_fog || _fog->lifted )
            return;
        const int far = m.size - m.size / 2;
        constexpr int STRIP = 128;
        for ( int x0 = c.x; x0 < c.x + c.w; x0 += STRIP ) {
            const int x1 = std::min( x0 + STRIP, c.x + c.w );
            int16_t limit[STRIP];
            std::fill( limit, limit + STRIP, static_cast<int16_t>( c.h ) );
            for ( int s = std::min( 2 * m.size - 2, ( ( c.y + c.h - 1 + _top ) >> 4 ) + far ); s >= 0; --s ) {
                const int top = ( s - m.size ) * 16 + m.size * 8;
                if ( top + 32 <= c.y )
                    break;
                const int wide = ( m.size + s ) * 32 - m.size * 16 - 32;
                const int first = std::max( { 0, s - m.size + 1, ( wide - x1 ) >> 6 } ), last = std::min( { s, m.size - 1, ( wide - x0 + 64 ) >> 6 } );
                for ( int row = first; row <= last; ++row ) {
                    const int column = s - row, left = m.x( row, column ) - 32;
                    if ( left >= x1 || left + 64 <= x0 || m.index( row, column ) < 0 )
                        continue;
                    const int h[4] = { top - m.height( row, column, _level ), top + 16 - m.height( row + 1, column, _level ), top + 16 - m.height( row, column + 1, _level ),
                                       top + 32 - m.height( row + 1, column + 1, _level ) };
                    if ( std::max( { h[0], h[1], h[2], h[3] } ) <= c.y )
                        continue;
                    const int d[4] = { shade( row, column ), shade( row + 1, column ), shade( row, column + 1 ), shade( row + 1, column + 1 ) };
                    const int all = d[0] + d[1] + d[2] + d[3];
                    for ( int x = std::max( x0, left ); x < std::min( x1, left + 64 ); ++x ) {
                        const int i = x - left, k = ( i & 31 ) * 2 + 1;
                        const auto between = [k]( const int a, const int b ) { return a * ( 64 - k ) + b * k; };
                        const bool west = i < 32;
                        const int y0 = ( west ? between( h[1], h[0] ) : between( h[0], h[2] ) ) >> 6, y1 = ( west ? between( h[1], h[3] ) : between( h[3], h[2] ) ) >> 6;
                        int16_t & end = limit[x - x0];
                        /* what is below all cells is beyond the map's edge: there is only what stands out over it */
                        for ( ; y1 > y0 && c.y + end > std::max( y1, c.y ); --end )
                            c.at( x, c.y + end - 1 )[0] = 0;
                        const int from = std::max( y0, c.y ), to = std::min( y1, c.y + end );
                        if ( from >= to || y1 <= y0 )
                            continue;
                        end = static_cast<int16_t>( from - c.y );
                        if ( !all )
                            continue;
                        uint16_t * p = c.at( x, from );
                        if ( all == 64 ) {
                            for ( int y = from; y < to; ++y, p += c.w )
                                *p = 0;
                            const int at = ( x % 400 + 400 ) % 400, begins = from - ( from % 200 + 200 ) % 200; /* the map's edge is before 0 */
                            for ( int n = _star[at]; n < _star[at + 1]; ++n )
                                for ( int y = begins + _star[401 + 2 * n]; y < to; y += 200 )
                                    if ( y >= from )
                                        *c.at( x, y ) = _star[402 + 2 * n];
                            continue;
                        }
                        const int a0 = ( west ? between( d[1], d[0] ) : between( d[0], d[2] ) ) << 6, a1 = ( west ? between( d[1], d[3] ) : between( d[3], d[2] ) ) << 6;
                        const int step = ( a1 - a0 ) / ( y1 - y0 );
                        int a = a0 + ( from - y0 ) * step + ( x & 1 ? 0x400 : 0 );
                        for ( int y = from; y < to; ++y, a += step, p += c.w )
                            if ( const int v = 16 - ( ( a + ( y & 1 ? 0x800 : 0 ) ) >> 12 ); v < 16 )
                                *p = v > 0 ? lit( *p, v ) : 0;
                    }
                }
            }
            for ( int x = x0; x < x1; ++x ) /* and above them */
                for ( int k = 0; k < limit[x - x0]; ++k )
                    *c.at( x, c.y + k ) = 0;
        }
    }

    void View::changed( const int row, const int column, const int level )
    {
        const Map & m = *_map;
        const int x = m.x( row, column ), y = m.y( row, column );
        if ( level != _level || Box{ x - 96, y - 32 - _top, x + 96, y + 64 }.cut( _looked ).empty() )
            return;
        int high = 0; /* it is seen in the cells around, too */
        for ( int k = 0; k < 16; ++k )
            high = std::max( high, m.height( row - 1 + k / 4, column - 1 + k % 4, level ) );
        for ( int j = std::max( 0, y - 32 - high + OVER ) / BLOCK_H; j <= ( y + 63 + OVER ) / BLOCK_H; ++j )
            for ( int i = std::max( 0, x - 96 ) / BLOCK_W; i <= ( x + 95 ) / BLOCK_W; ++i )
                _block[j % BLOCKS_H][i % BLOCKS_W / 32] |= 1u << i % 32;
    }
    bool View::veiled( const Box & on, Box & b )
    {
        const int top = std::max( 0, on.y0 + OVER ) / BLOCK_H, left = std::max( 0, on.x0 ) / BLOCK_W;
        for ( int j = top; j < top + BLOCKS_H; ++j )
            for ( int i = left; i < left + BLOCKS_W; ++i )
                if ( uint32_t & bits = _block[j % BLOCKS_H][i % BLOCKS_W / 32]; bits >> i % 32 & 1 ) {
                    bits &= ~( 1u << i % 32 );
                    b = Box{ i * BLOCK_W, j * BLOCK_H - OVER, ( i + 1 ) * BLOCK_W, ( j + 1 ) * BLOCK_H - OVER }.cut( on );
                    if ( !b.empty() )
                        return true;
                }
        return false;
    }

    /* another frame, if it is one: only what the two cover is changed */
    bool View::turn( const Head & h, uint16_t & is, const uint16_t frame, const int x, const int y, Box & changed )
    {
        if ( frame == is )
            return false;
        changed = {};
        const Ref * const ref = const_cast<Head &>( h ).ref();
        for ( int i = 0; i < h.refs; ++i )
            if ( ref[i].what != OTHER && ( ref[i].frame == frame + 1 || ref[i].frame == is + 1 ) )
                changed = changed.with( ref[i].box() );
        changed = changed.moved( x, y );
        is = frame;
        return true;
    }

    bool View::step( const uint32_t ms, Box & changed )
    {
        /* Where the objects' memory is small and many of them move (the largest map's beginning: more than 1152 KB of pictures, 768 KB
           for them), every picture was read from the card again, 700 KB a second. Then they show every second picture, and every
           fourth if that is not enough: half and a quarter of them to keep. Not while the view moves: that reads, too */
        const uint32_t now = static_cast<uint32_t>( h3::nowUs() / 1000 );
        if ( _stale || _ring.readBytes < _readWas )
            _readAt = now, _readWas = _ring.readBytes;
        else if ( now - _readAt > 2000 ) {
            if ( _ring.readBytes - _readWas > _ring.size() / 2 && _coarse < 2 && !steady )
                ++_coarse;
            _readAt = now, _readWas = _ring.readBytes;
        }
        if ( _stale )
            gather();
        while ( _turn < _nears + _seens ) {
            const int i = _turn++;
            if ( i < _nears ) {
                Near & n = _near[i];
                if ( n.head->frames > 1 && _fog && _fog->best( _map->thing[n.thing], n.head->rows, n.head->columns ) != Fog::SEEN )
                    continue;
                /* not all alike: each begins somewhere else */
                if ( n.head->frames > 1 && n.head->fps && turn( *n.head, n.frame, static_cast<uint16_t>( ( ms * n.head->fps / 1000 + n.thing * 7u ) % n.head->frames >> _coarse << _coarse ), n.x, n.y, changed ) )
                    return true;
                continue;
            }
            const int k = _seen[i - _nears];
            Actor & a = _actor[k];
            if ( a.runs && a.head->frames > 1 && turn( *a.head, a.frame, static_cast<uint16_t>( ( ms * a.runs / 1000 + k * 5u ) % a.head->frames ), a.x, a.y, changed ) )
                return true;
        }
        _turn = 0;
        return false;
    }

    const Thing * View::under( const int x, const int y, int * const actor )
    {
        if ( actor )
            *actor = -1;
        if ( _stale )
            gather();
        const auto in = [&]( Head & h, const int hx, const int hy, const int frame ) {
            Ref * const ref = h.ref();
            for ( int k = 0; k < h.refs; ++k )
                if ( ref[k].what == PICTURE && ( !ref[k].frame || ref[k].frame == frame + 1 ) && !ref[k].box().moved( hx, hy ).cut( { x, y, x + 1, y + 1 } ).empty()
                     && skinSeen( ref[k], _ring.get( *_pack, ref[k] ), false, x - hx, y - hy ) )
                    return true;
            return false;
        };
        int k = _seens - 1;
        const auto actors = [&]( const int depth ) { /* those that are nearer */
            for ( ; actor && k >= 0 && _actor[_seen[k]].depth <= depth; --k ) {
                const Actor & a = _actor[_seen[k]];
                if ( a.about != NONE && in( *a.head, a.x, a.y, a.frame ) ) {
                    *actor = _seen[k];
                    return true;
                }
            }
            return false;
        };
        for ( int i = _pieces; i--; ) {
            const Piece & p = _piece[i];
            const Near & n = _near[p.near_];
            if ( actors( p.depth ) )
                return nullptr;
            if ( _fog && _fog->best( _map->thing[n.thing], n.head->rows, n.head->columns ) == Fog::DARK )
                continue;
            if ( ( i < _lying || ( x >= n.x + p.from * 32 && x < n.x + p.to * 32 ) ) && in( *n.head, n.x, n.y, n.frame ) )
                return &_map->thing[n.thing];
        }
        actors( LIES );
        return nullptr;
    }
}
