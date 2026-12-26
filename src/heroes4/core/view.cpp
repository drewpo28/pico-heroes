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
    struct View::Model
    {
        bool read, ok, lies;
        uint8_t fps, frames;
        int16_t x0, y0, x1, y1; /* with the shadow */
        int16_t ix0, ix1;
        int16_t first, columns;
        int16_t * deep;
    };
    struct View::Piece /* 32 columns of an object, or all of one that lies */
    {
        uint16_t thing;
        int16_t column, depth;
    };
    struct View::Kept
    {
        uint32_t hash, size, used;
        uint8_t * data;
        uint32_t * table; /* of a ground: where its 100 tiles are, then its colours */
    };

    namespace
    {
        constexpr int KEPT = 400, PIECES = 3000, SETS = 20, SIDE = 10, UNKNOWN = -32768, FAR = 460;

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
        uint32_t noise( const uint32_t seed, const int a, const int b )
        {
            uint32_t h = seed ^ static_cast<uint32_t>( a ) * 0x9E3779B1u ^ static_cast<uint32_t>( b ) * 0x85EBCA77u;
            h = ( h ^ h >> 15 ) * 0x2C1B3C6Du;
            h = ( h ^ h >> 12 ) * 0x297A2D39u;
            return h ^ h >> 15;
        }
        uint16_t lit( const uint16_t p, const int light ) /* 16: as it is */
        {
            const int r = ( p >> 11 ) * light >> 4, g = ( p >> 5 & 63 ) * light >> 4, b = ( p & 31 ) * light >> 4;
            return static_cast<uint16_t>( std::min( r, 31 ) << 11 | std::min( g, 63 ) << 5 | std::min( b, 31 ) );
        }
    }

    bool View::open( const Store & s, const Map & m, const uint32_t cacheBytes )
    {
        close();
        _store = &s;
        _map = &m;
        _room = cacheBytes;
        _model = static_cast<Model *>( bigAlloc( m.models * sizeof( Model ) + 1 ) );
        _piece = static_cast<Piece *>( bigAlloc( PIECES * sizeof( Piece ) ) );
        _kept = static_cast<Kept *>( bigAlloc( KEPT * sizeof( Kept ) ) );
        _high = static_cast<int16_t *>( bigAlloc( m.things * sizeof( int16_t ) + 1 ) );
        _light = static_cast<uint16_t *>( bigAlloc( 256 * sizeof( uint16_t ) ) );
        _tile = static_cast<uint16_t *>( bigAlloc( 2 * 64 * 32 * sizeof( uint16_t ) ) );
        uint32_t size = 0;
        if ( _model && _piece && _kept && _high && _light && _tile ) {
            memset( _model, 0, m.models * sizeof( Model ) );
            memset( _kept, 0, KEPT * sizeof( Kept ) );
            std::fill( _high, _high + m.things, static_cast<int16_t>( UNKNOWN ) );
            _masks = s.load( "transition.transitions", size );
        }
        else
            lastError = "no memory for the picture of the map";
        if ( !_masks ) {
            close();
            return false;
        }
        /* the masks by set and number: 1 or 4 bits for each pixel of the rhombus */
        uint32_t count = 0;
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
                    close();
                    return false;
                }
            }
            for ( int i = SETS; i <= 32; ++i )
                _maskFirst[i] = static_cast<uint16_t>( n );
            count = n;
            if ( !turn && !( _maskAt = static_cast<uint32_t *>( bigAlloc( count * 4 + 4 ) ) ) ) {
                lastError = "no memory for the masks";
                close();
                return false;
            }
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
        _top = 0;
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r <= m.size; ++r )
                for ( int k = 0; k <= m.size + 1; ++k )
                    _top = std::max( _top, m.height( r, k, l ) );
        return true;
    }

    void View::close()
    {
        for ( int i = 0; _kept && i < KEPT; ++i ) {
            bigFree( _kept[i].data );
            bigFree( _kept[i].table );
        }
        for ( uint32_t i = 0; _model && i < _map->models; ++i )
            bigFree( _model[i].deep );
        for ( void * p : { static_cast<void *>( _model ), static_cast<void *>( _piece ), static_cast<void *>( _kept ), static_cast<void *>( _high ), static_cast<void *>( _light ), static_cast<void *>( _tile ),
                           static_cast<void *>( _masks ), static_cast<void *>( _maskAt ) } )
            bigFree( p );
        *this = {};
    }

    const uint8_t * View::get( const uint32_t hash, uint32_t & size )
    {
        Kept *free = nullptr, *oldest = nullptr;
        for ( Kept * k = _kept; k < _kept + KEPT; ++k ) {
            if ( k->data && k->hash == hash ) {
                k->used = ++_clock;
                size = k->size;
                return k->data;
            }
            if ( !k->data )
                free = k;
        }
        const Store::Entry * const e = _store->find( hash );
        if ( !e )
            return nullptr;
        const uint32_t need = e->size & 0xFFFFFFF;
        const auto drop = [&] {
            oldest = nullptr;
            for ( Kept * k = _kept; k < _kept + KEPT; ++k )
                if ( k->data && ( !oldest || k->used < oldest->used ) )
                    oldest = k;
            if ( !oldest )
                return false;
            bigFree( oldest->data );
            bigFree( oldest->table );
            _used -= oldest->size;
            *oldest = {};
            free = oldest;
            return true;
        };
        while ( ( !free || _used + need > _room ) && drop() )
            ;
        uint8_t * data = nullptr;
        while ( !( data = _store->load( *e, size ) ) && drop() )
            ;
        if ( !data )
            return nullptr;
        ++loads;
        loadedBytes += size;
        _used += size;
        *free = { hash, size, ++_clock, data, nullptr };
        return data;
    }

    const uint32_t * View::tableOf( const uint8_t * const data ) const
    {
        for ( const Kept * k = _kept; k < _kept + KEPT; ++k )
            if ( k->data == data )
                return k->table;
        return nullptr;
    }

    /* the ground's or the road's picture: 10 x 10 tiles that fit together */
    const uint8_t * View::ground( const int what, const bool road, const int texture )
    {
        char name[64];
        const int g = what & 31;
        if ( road )
            snprintf( name, sizeof name, "terrain.road.%s.%d.h4d", ROADS[g & 3], texture );
        else if ( g < 9 )
            snprintf( name, sizeof name, "terrain.%s.%d.%d.h4d", PLAIN[g], ( what >> 5 ) + 1, texture );
        else if ( g >= MAGIC && g <= MAGIC_ORDER )
            snprintf( name, sizeof name, "terrain.%s.h4d", SPECIAL[g - 9] );
        else
            snprintf( name, sizeof name, "terrain.%s.%d.h4d", SPECIAL[g - 9], texture );
        uint32_t size;
        const uint8_t * const data = get( Store::hash( name, static_cast<uint32_t>( strlen( name ) ) ), size );
        if ( !data ) {
            ++missing;
            return nullptr;
        }
        Kept * k = _kept;
        while ( k->data != data )
            ++k;
        if ( k->table )
            return data;
        k->table = static_cast<uint32_t *>( bigAlloc( SIDE * SIDE * 4 + 512 ) );
        Bytes b( data, size );
        for ( int i = 0; i < SIDE * SIDE && k->table; ++i ) {
            k->table[i] = static_cast<uint32_t>( b.p - data );
            b.take( b.u32() );
            b.take( 256 );
        }
        const uint32_t colours = b.u32();
        const uint8_t * const c = b.take( colours * 3 );
        if ( !k->table || !c || colours > 256 ) {
            ++missing;
            bigFree( k->table );
            k->table = nullptr;
            return nullptr;
        }
        uint16_t * const colour = reinterpret_cast<uint16_t *>( k->table + SIDE * SIDE );
        memset( colour, 0, 512 );
        for ( uint32_t i = 0; i < colours; ++i )
            colour[i] = static_cast<uint16_t>( ( c[i * 3 + 2] >> 3 ) << 11 | ( c[i * 3 + 1] >> 2 ) << 5 | c[i * 3] >> 3 );
        return data;
    }

    const uint8_t * View::mask( const Reach & e ) const
    {
        const uint32_t at = _maskFirst[e.set] + e.shape;
        return e.set < SETS && at < _maskFirst[e.set + 1] ? _masks + _maskAt[at] : nullptr;
    }

    /* A cell of a ground into the rhombus. Pictures of 10 x 10 cells lie over the map in steps of 4, each moved a little and with
     * ragged edges, in an order that chance gives: so nothing is seen to repeat. */
    void View::texture( uint16_t * const to, const int what, const bool road, const int row, const int column, const int level, const uint8_t * const mask )
    {
        struct Patch
        {
            uint32_t order;
            int row, column, number;
        } patch[9];
        int n = 0;
        const int g = what & 31;
        const uint32_t seed = _map->seed + level * 977 + ( road ? 64 : 0 ) + what;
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
            const uint32_t * const table = data ? tableOf( data ) : nullptr;
            if ( !table )
                continue;
            const uint16_t * const colour = reinterpret_cast<const uint16_t *>( table + SIDE * SIDE );
            const uint8_t * const tile = data + table[patch[i].column * SIDE + patch[i].row];
            const uint32_t bytes = whole( tile );
            const uint8_t * seen = mask ? mask + 1 : nullptr;
            for ( int x = 0; x < 64; ++x ) {
                const int top = topOf( x ), rows = 31 - 2 * top;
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

    int View::light( const int row, const int column, const int level ) const
    {
        const Map & m = *_map;
        const int h = m.height( row, column, level );
        const auto edge = [&]( const int c0, const int c1 ) {
            const int a = m.corner( row, c0 ) ? m.height( row, c0, level ) : h, b = m.corner( row, c1 ) ? m.height( row, c1, level ) : h;
            return static_cast<int>( _light[std::clamp( a - b + 128, 0, 255 )] );
        };
        return ( edge( column - 1, column ) + edge( column, column + 1 ) ) / 2;
    }

    void View::tile( const Canvas & c, const Box & clip, const int row, const int column, const int level, const int x, const int y )
    {
        const Map & m = *_map;
        const Cell & cell = *m.cell( row, column, level );
        const int road = cell.over & 3;
        const bool rock = cell.over >> 2 & 3 && !( cell.over >> 4 ); /* solid: black, but it hides what is behind it */
        ++tiles;
        const Reach * const reach = m.reach + cell.first;
        uint16_t *const flat = _tile, *const way = _tile + 64 * 32;
        if ( !rock && ( !road || cell.roads ) ) {
            texture( flat, cell.ground, false, row, column, level, nullptr );
            for ( int i = 0; i < cell.grounds; ++i )
                if ( const uint8_t * const k = mask( reach[i] ) )
                    texture( flat, reach[i].what, false, row, column, level, k );
        }
        if ( rock )
            memset( flat, 0, 64 * 32 * sizeof *flat );
        else if ( road ) {
            uint16_t * const to = cell.roads ? way : flat;
            texture( to, road, true, row, column, level, nullptr );
            uint8_t ends[64 * 31];
            memset( ends, 15, sizeof ends );
            for ( int i = cell.grounds; i < cell.grounds + cell.roads; ++i ) {
                const uint8_t * k = mask( reach[i] );
                if ( !k )
                    continue;
                if ( reach[i].what ) {
                    texture( to, reach[i].what, true, row, column, level, k );
                    continue;
                }
                const int bits = *k++ == 4 ? 4 : 1; /* here it ends */
                for ( int a = 0; a < 64; ++a ) {
                    const int rows = 31 - 2 * topOf( a );
                    for ( int b = 0; b < rows; ++b ) {
                        const int v = bits == 4 ? k[b / 2] >> ( b % 2 * 4 ) & 15 : ( k[b / 8] >> ( b % 8 ) & 1 ) * 15;
                        ends[a * 31 + b] = static_cast<uint8_t>( std::min<int>( ends[a * 31 + b], 15 - v ) );
                    }
                    k += ( rows * bits + 7 ) / 8;
                }
            }
            for ( int a = 0; a < 64 && cell.roads; ++a )
                for ( int b = 0; b < 31 - 2 * topOf( a ); ++b )
                    flat[a * 32 + b] = mix( flat[a * 32 + b], way[a * 32 + b], ends[a * 31 + b] );
        }
        else
            for ( int i = cell.grounds; i < cell.grounds + cell.roads; ++i )
                if ( const uint8_t * const k = reach[i].what ? mask( reach[i] ) : nullptr )
                    texture( flat, reach[i].what, true, row, column, level, k );

        /* top, left, right, bottom */
        const int h[4] = { y - m.height( row, column, level ), y + 16 - m.height( row + 1, column, level ), y + 16 - m.height( row, column + 1, level ), y + 32 - m.height( row + 1, column + 1, level ) };
        const int s[4] = { light( row, column, level ), light( row + 1, column, level ), light( row, column + 1, level ), light( row + 1, column + 1, level ) };
        for ( int i = std::max( 0, clip.x0 - x ); i < std::min( 64, clip.x1 - x ); ++i ) {
            const int k = ( i & 31 ) * 2 + 1;
            const auto between = [k]( const int a, const int b ) { return a * ( 64 - k ) + b * k; };
            const bool west = i < 32;
            const int top = ( west ? between( h[1], h[0] ) : between( h[0], h[2] ) ) >> 6, low = ( west ? between( h[1], h[3] ) : between( h[3], h[2] ) ) >> 6;
            const int l0 = ( west ? between( s[1], s[0] ) : between( s[0], s[2] ) ) >> 6, l1 = ( west ? between( s[1], s[3] ) : between( s[3], s[2] ) ) >> 6;
            if ( low <= top )
                continue;
            const int rows = 31 - 2 * topOf( i ), step = ( rows << 16 ) / ( low - top ), more = ( l1 - l0 ) / ( low - top );
            const int from = std::max( top, clip.y0 ), to = std::min( low, clip.y1 );
            int at = ( from - top ) * step, l = l0 + ( from - top ) * more + ( i & 1 ? 0x200 : 0 );
            for ( int j = from; j < to; ++j, at += step, l += more )
                c.px[j * c.w + x + i] = lit( flat[i * 32 + ( at >> 16 )], ( l + ( j & 1 ? 0x400 : 0 ) ) >> 11 );
        }
    }

    /* how high an object stands: the mean of the corners of its cells, of the flat ones if it has them */
    int View::standsAt( const Thing & t, const Object & o ) const
    {
        const Map & m = *_map;
        bool some = false;
        for ( int i = 0; i < o.rows; ++i )
            for ( int j = 0; j < o.columns; ++j )
                some = some || o.flatCell( i, j );
        int sum = 0, n = 0;
        for ( int i = 0; i <= o.rows; ++i )
            for ( int j = 0; j <= o.columns; ++j ) {
                bool used = !some;
                for ( int k = 0; k < 4 && !used; ++k ) {
                    const int a = i - ( k & 1 ), b = j - ( k >> 1 );
                    used = a >= 0 && b >= 0 && a < o.rows && b < o.columns && o.flatCell( a, b );
                }
                if ( used && m.corner( t.row + i, t.column + j ) ) {
                    sum += m.height( t.row + i, t.column + j, t.level );
                    ++n;
                }
            }
        return n ? ( sum + n / 2 ) / n : 0;
    }

    View::Model * View::known( const int model, const uint8_t *& data, uint32_t & size )
    {
        Model & k = _model[model];
        data = nullptr;
        if ( k.read )
            return k.ok ? &k : nullptr;
        k.read = true;
        data = get( _map->model[model], size );
        Object o;
        if ( !data || !objectRead( data, size, o ) ) {
            ++missing;
            return nullptr;
        }
        Box all = o.image;
        if ( !o.shadow.empty() )
            all = all.empty() ? o.shadow : Box{ std::min( all.x0, o.shadow.x0 ), std::min( all.y0, o.shadow.y0 ), std::max( all.x1, o.shadow.x1 ), std::max( all.y1, o.shadow.y1 ) };
        k.x0 = static_cast<int16_t>( all.x0 );
        k.y0 = static_cast<int16_t>( all.y0 );
        k.x1 = static_cast<int16_t>( all.x1 );
        k.y1 = static_cast<int16_t>( all.y1 );
        k.ix0 = static_cast<int16_t>( o.image.x0 );
        k.ix1 = static_cast<int16_t>( o.image.x1 );
        k.lies = o.lies;
        k.fps = static_cast<uint8_t>( o.fps );
        k.frames = static_cast<uint8_t>( std::min( o.frames, 255 ) );
        k.first = static_cast<int16_t>( o.first );
        k.columns = static_cast<int16_t>( o.columnsDeep );
        k.deep = static_cast<int16_t *>( bigAlloc( o.columnsDeep * 2 + 2 ) );
        k.ok = k.deep;
        for ( int i = 0; i < o.columnsDeep && k.deep; ++i )
            k.deep[i] = static_cast<int16_t>( o.depths[i * 2] | o.depths[i * 2 + 1] << 8 );
        return k.ok ? &k : nullptr;
    }

    void View::draw( const Canvas & c, const int x, const int y, const int level, const uint32_t ms )
    {
        const Map & m = *_map;
        const Box clip{ 0, 0, c.w, c.h };
        memset( c.px, 0, c.w * c.h * sizeof *c.px );

        /* the cells, the far ones first */
        for ( int s = 0; s < 2 * m.size - 1; ++s ) {
            const int top = ( s - m.size ) * 16 + m.size * 8 - y;
            if ( top + 32 <= 0 || top - _top >= c.h )
                continue;
            for ( int row = std::max( 0, s - m.size + 1 ); row <= std::min( s, m.size - 1 ); ++row ) {
                const int left = m.x( row, s - row ) - x;
                if ( left < c.w && left + 64 > 0 && m.cell( row, s - row, level ) )
                    tile( c, clip, row, s - row, level, left, top );
            }
        }

        /* what is seen: first what lies, then all shadows, then what stands, in stripes of 32 pixels sorted by depth */
        int n = 0;
        const auto place = [&]( const Thing & t, int & a, int & b ) {
            a = m.x( t.row, t.column ) - x;
            b = m.y( t.row, t.column ) - y - _high[&t - m.thing];
        };
        for ( uint32_t i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const int a = m.x( t.row, t.column ) - x, b = m.y( t.row, t.column ) - y;
            if ( t.kind == ARMY || t.level != level || a < -FAR || a > c.w + FAR || b < -FAR || b > c.h + FAR )
                continue;
            const uint8_t * data;
            uint32_t size;
            const Model * const k = known( t.model, data, size );
            if ( !k )
                continue;
            if ( _high[i] == UNKNOWN ) {
                Object o;
                if ( !data )
                    data = get( m.model[t.model], size );
                _high[i] = data && objectRead( data, size, o ) ? static_cast<int16_t>( standsAt( t, o ) ) : 0;
            }
            int u, v;
            place( t, u, v );
            if ( u + k->x1 <= 0 || u + k->x0 >= c.w || v + k->y1 <= 0 || v + k->y0 >= c.h )
                continue;
            ++objects;
            if ( k->lies ) {
                if ( n < PIECES )
                    _piece[n++] = { static_cast<uint16_t>( i ), -32768, 32767 };
                continue;
            }
            for ( int s = k->ix0 >> 5; s * 32 < k->ix1; ++s )
                if ( n < PIECES && u + s * 32 + 32 > 0 && u + s * 32 < c.w ) {
                    const int d = k->columns ? k->deep[std::clamp( s - k->first, 0, k->columns - 1 )] : 0;
                    _piece[n++] = { static_cast<uint16_t>( i ), static_cast<int16_t>( s ), static_cast<int16_t>( std::clamp( d - t.row - t.column, -32767, 32766 ) ) };
                }
        }
        std::sort( _piece, _piece + n, []( const Piece & a, const Piece & b ) {
            return a.depth != b.depth ? a.depth > b.depth : a.thing != b.thing ? a.thing < b.thing : a.column < b.column;
        } );
        int lie = 0;
        while ( lie < n && _piece[lie].column == -32768 )
            ++lie;
        const auto show = [&]( const Piece & p, const bool shadow, const Box & part ) {
            const Thing & t = m.thing[p.thing];
            uint32_t size;
            const uint8_t * const data = get( m.model[t.model], size );
            Object o;
            if ( !data || !objectRead( data, size, o ) )
                return;
            int u, v;
            place( t, u, v );
            objectDraw( c, part, o, shadow, o.frames ? static_cast<int>( ms * static_cast<uint32_t>( o.fps ) / 1000 % o.frames ) : 0, u, v );
        };
        for ( int i = 0; i < lie; ++i )
            show( _piece[i], true, clip ), show( _piece[i], false, clip );
        for ( uint32_t i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            if ( t.kind == ARMY || t.level != level || _high[i] == UNKNOWN || !_model[t.model].ok || _model[t.model].lies )
                continue;
            int u, v;
            place( t, u, v );
            const Model & k = _model[t.model];
            if ( u + k.x1 > 0 && u + k.x0 < c.w && v + k.y1 > 0 && v + k.y0 < c.h )
                show( { static_cast<uint16_t>( i ), 0, 0 }, true, clip );
        }
        for ( int i = lie; i < n; ) {
            /* stripes beside each other in one go */
            int e = i + 1;
            while ( e < n && _piece[e].thing == _piece[i].thing && _piece[e].column == _piece[e - 1].column + 1 )
                ++e;
            const int u = m.x( m.thing[_piece[i].thing].row, m.thing[_piece[i].thing].column ) - x;
            show( _piece[i], false, { u + _piece[i].column * 32, 0, u + _piece[e - 1].column * 32 + 32, c.h } );
            i = e;
        }
    }
}
