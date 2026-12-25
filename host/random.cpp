/*
 * pico-heroes3 - random maps: h3random DATA-DIR OUT-DIR [FIRST [COUNT [SIZE]]]. Each is made from its number, read back as any map, and
 * looked over: the ground has a picture everywhere, a hero gets to everything there is, and to another player only past a guard.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/ground.h"
#include "../src/heroes3/core/maker.h"
#include "platform.h"

using namespace h3;

namespace
{
    FILE * out;
    bool put( const void * from, const uint32_t n )
    {
        return fwrite( from, 1, n, out ) == n;
    }
    uint32_t luck;
    int dice( const int from, const int to )
    {
        luck = luck * 1664525 + 1013904223;
        return from + static_cast<int>( ( luck >> 8 ) % static_cast<uint32_t>( to - from + 1 ) );
    }

    struct Scan
    {
        const Map & m;
        int n;
        std::vector<char> block, guard, item;
        std::vector<int> what, seen, from;
        explicit Scan( const Map & from )
            : m( from ), n( from.size ), block( n * n * from.levels ), guard( block.size() ), item( block.size() ), what( block.size(), -1 )
        {
            for ( size_t i = 0; i < block.size(); ++i )
                block[i] = m.tile[i].terrain == ROCK;
            for ( int t = 0; t < m.things; ++t ) {
                const Thing & o = m.thing[t];
                const Kind & k = m.kind[o.kind];
                for ( int i = 0; i < 48; ++i ) {
                    const int x = o.x - i % 8, y = o.y - i / 8;
                    const bool b = k.block[i / 8] >> i % 8 & 1, v = k.visit[i / 8] >> i % 8 & 1;
                    if ( !b && !v )
                        continue;
                    if ( x < 0 || y < 0 || x >= n || y >= n ) {
                        block.clear();
                        return;
                    }
                    const int at = ( o.z * n + y ) * n + x;
                    if ( v ) {
                        twice += item[at] || block[at];
                        item[at] = 1;
                        what[at] = t;
                    }
                    else {
                        twice += item[at];
                        block[at] = 1;
                    }
                    if ( v && k.id == 54 )
                        for ( int d = 0; d < 9; ++d )
                            if ( const int cx = x + d % 3 - 1, cy = y + d / 3 - 1; cx >= 0 && cy >= 0 && cx < n && cy < n )
                                guard[( o.z * n + cy ) * n + cx] = 1;
                }
            }
        }
        int twice = 0;
        /* where a hero comes from there; brave: guards do not stop him, and he goes by boat */
        void walk( const int begin, const bool brave )
        {
            seen.assign( block.size(), 0 );
            from.assign( block.size(), -1 );
            std::vector<int> line = { begin };
            seen[begin] = 1;
            for ( size_t i = 0; i < line.size(); ++i ) {
                const int t = line[i], z = t / ( n * n ), x = t % n, y = t / n % n;
                const bool wet = m.tile[t].terrain == WATERS;
                const int on = item[t] ? m.kind[m.thing[what[t]].kind].id : 0, sub = item[t] ? m.kind[m.thing[what[t]].kind].sub : 0;
                const auto go = [&]( const int to ) {
                    if ( !seen[to] ) {
                        seen[to] = 1;
                        from[to] = t;
                        line.push_back( to );
                    }
                };
                if ( !brave && guard[t] )
                    continue;
                if ( on == 103 )
                    go( ( t + n * n ) % ( 2 * n * n ) );
                if ( on == 45 )
                    for ( size_t k = 0; k < item.size(); ++k )
                        if ( item[k] && m.kind[m.thing[what[k]].kind].id == 45 && m.kind[m.thing[what[k]].kind].sub == sub )
                            go( static_cast<int>( k ) );
                if ( on == 87 && brave ) /* a boat is built beside it */
                    for ( int d = 0; d < 25; ++d )
                        if ( const int cx = x + d % 5 - 2, cy = y + d / 5 - 2; cx >= 0 && cy >= 0 && cx < n && cy < n )
                            if ( const int to = ( z * n + cy ) * n + cx; m.tile[to].terrain == WATERS && !block[to] )
                                go( to );
                /* a thing with a body is entered and left from below only */
                const auto tall = [&]( const int at ) { return item[at] && ( m.kind[m.thing[what[at]].kind].block[0] || m.kind[m.thing[what[at]].kind].block[1] ) && !picked( at ); };
                for ( int d = 0; d < 9; ++d ) {
                    const int cx = x + d % 3 - 1, cy = y + d / 3 - 1;
                    if ( cx < 0 || cy < 0 || cx >= n || cy >= n )
                        continue;
                    const int to = ( z * n + cy ) * n + cx;
                    if ( block[to] && !item[to] )
                        continue;
                    if ( ( m.tile[to].terrain == WATERS ) != wet && ( !brave || !wet || item[to] ) )
                        continue;
                    if ( ( tall( to ) && cy > y ) || ( tall( t ) && cy < y ) )
                        continue;
                    if ( on == 9 && !brave )
                        continue;
                    go( to );
                }
            }
        }
        bool picked( const int at ) const
        {
            const int id = m.kind[m.thing[what[at]].kind].id;
            return id == 5 || id == 6 || id == 12 || id == 54 || ( id >= 65 && id <= 69 ) || id == 79 || id == 76 || id == 93 || id == 101 || id == 81 || id == 29 || id == 82 || id == 86 || id == 9;
        }
        void picture( const char * file ) const
        {
            static const uint8_t soil[10][3] = { { 110, 80, 40 }, { 220, 205, 140 }, { 40, 110, 30 }, { 190, 200, 210 }, { 70, 125, 110 }, { 135, 115, 50 }, { 130, 110, 95 }, { 75, 65, 65 }, { 20, 70, 140 }, { 0, 0, 0 } };
            FILE * const f = fopen( file, "wb" );
            if ( !f )
                return;
            constexpr int K = 5;
            fprintf( f, "P6 %d %d 255\n", n * m.levels * K, n * K );
            for ( int py = 0; py < n * K; ++py )
                for ( int px = 0; px < n * m.levels * K; ++px ) {
                    const int t = ( px / K / n * n + py / K ) * n + px / K % n;
                    uint8_t c[3];
                    memcpy( c, soil[m.tile[t].terrain], 3 );
                    const bool middle = px % K && py % K && px % K < K - 1 && py % K < K - 1;
                    if ( block[t] )
                        for ( uint8_t & i : c )
                            i = static_cast<uint8_t>( i / 2 );
                    if ( m.tile[t].road && middle && !block[t] )
                        c[0] = c[1] = c[2] = m.tile[t].road == 1 ? 90 : 170;
                    if ( item[t] && middle ) {
                        const int id = m.kind[m.thing[what[t]].kind].id;
                        const uint32_t k = id == 98 ? 0xFFFFFF : id == 54 ? 0xFF0000 : id == 53 ? 0xFF8000 : id == 45 || id == 103 || id == 87 || id == 9 || id == 10 ? 0xFF00FF : picked( t ) ? 0xFFFF00 : 0x00FFFF;
                        c[0] = static_cast<uint8_t>( k >> 16 );
                        c[1] = static_cast<uint8_t>( k >> 8 );
                        c[2] = static_cast<uint8_t>( k );
                    }
                    fwrite( c, 1, 3, f );
                }
            fclose( f );
        }
    };
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return 2;
    Lod pictures;
    if ( !pictures.open( ( std::string( argv[1] ) + "/H3bitmap.lod" ).c_str() ) )
        return 2;
    const int first = argc > 3 ? atoi( argv[3] ) : 1, count = argc > 4 ? atoi( argv[4] ) : 40, size = argc > 5 ? atoi( argv[5] ) : -1;
    int bad = 0, none = 0, open = 0, tries = 0, most = 0, bytes = 0;
    double slow = 0, all = 0;
    long sand = 0, tiles = 0;
    for ( int number = first; number < first + count; ++number ) {
        luck = static_cast<uint32_t>( number ) * 2654435761u;
        luck ^= luck >> 15;
        for ( int i = 0; i < 4; ++i )
            dice( 0, 1 );
        Wish w = WISH_USUAL;
        w.seed = static_cast<uint32_t>( number );
        w.size = static_cast<int8_t>( size >= 0 ? size : dice( 0, 3 ) );
        w.under = dice( 0, 1 );
        w.players = static_cast<int8_t>( dice( 0, 3 ) ? dice( 1, w.size ? 8 : 4 ) : -1 );
        w.computers = static_cast<int8_t>( w.players > 0 && dice( 0, 1 ) ? dice( w.players < 2, 8 - w.players ) : -1 );
        w.settle();
        if ( w.size == 0 && w.players + w.computers > 4 ) {
            w.players = std::min<int8_t>( w.players, 3 );
            w.computers = 1;
            w.settle();
        }
        const std::string file = std::string( argv[2] ) + "/random" + std::to_string( number ) + ".h3m";
        out = fopen( file.c_str(), "wb" );
        Made made;
        memoryPeak = memoryNow;
        const size_t before = wordless();
        const auto t0 = std::chrono::steady_clock::now();
        const bool ok = out && mapMake( pictures, w, put, made );
        const double ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
        if ( out )
            fclose( out );
        printf( "%4d: %3d x%d, %d + %d, water %d, strength %d: ", number, 36 * ( w.size + 1 ), 1 + w.under, w.players, w.computers, w.water, w.strength );
        const auto wrong = [&]( const char * what, const long x = 0, const long y = 0, const long z = 0 ) {
            ++bad;
            printf( "\n  WRONG: %s (%ld, %ld, %ld)", what, x, y, z );
        };
        if ( wordless() != before )
            wrong( "memory is not given back", static_cast<long>( memoryNow - before ) );
        if ( !ok ) {
            if ( strstr( lastError, "fits current" ) && !made.wrong )
                ++none;
            else
                wrong( made.wrong ? made.wrong : lastError );
            printf( "%s\n", lastError );
            remove( file.c_str() );
            continue;
        }
        slow = std::max( slow, ms );
        all += ms;
        tries += made.tries;
        most = std::max( most, made.things );
        bytes = std::max( bytes, made.bytes );
        printf( "%-24s %2d zones, %5d things of %3d kinds, %3d guards, %4d KB, %d tries, %.0f ms, %zu KB", made.pattern, made.zones, made.things, made.kinds, made.guards, made.bytes / 1024, made.tries, ms, ( memoryPeak - before ) / 1024 );
        if ( made.wrong )
            wrong( made.wrong );
        Map m;
        if ( !m.load( file.c_str() ) ) {
            wrong( lastError );
            printf( "\n" );
            continue;
        }
        if ( m.left != 124 )
            wrong( "it is not read to its end", m.left );
        int holes = 0;
        for ( int i = 0; i < m.size * m.size * m.levels; ++i )
            holes += !groundHolds( m.tile + i / ( m.size * m.size ) * m.size * m.size, m.size, i % m.size, i / m.size % m.size );
        for ( int i = 0; i < m.size * m.size * m.levels; ++i ) {
            sand += m.tile[i].terrain == SAND;
            ++tiles;
        }
        if ( holes )
            wrong( "no picture for the ground", holes );
        Scan look( m );
        if ( look.block.empty() )
            wrong( "a thing hangs over the edge" );
        else {
            if ( look.twice )
                wrong( "things on one another", look.twice );
            look.picture( ( file.substr( 0, file.size() - 4 ) + ".ppm" ).c_str() );
            int start[8], n = 0;
            for ( int p = 0; p < 8; ++p )
                if ( m.players >> p & 1 ) {
                    start[n++] = ( m.seat[p].at[2] * m.size + m.seat[p].at[1] ) * m.size + m.seat[p].at[0];
                    const int t = look.what[start[n - 1]];
                    if ( t < 0 || m.kind[m.thing[t].kind].id != 98 || m.thing[t].owner != p )
                        wrong( "a player's town is not there", p );
                }
            if ( n != w.players + w.computers )
                wrong( "not so many players", n );
            look.walk( start[0], true );
            int far = 0, fx = 0, fid = 0;
            for ( size_t i = 0; i < look.item.size(); ++i )
                if ( look.item[i] && !look.seen[i] && !far++ ) {
                    fx = static_cast<int>( i );
                    fid = m.kind[m.thing[look.what[i]].kind].id;
                }
            if ( far )
                printf( "\n  %d things out of reach", far ), wrong( "nobody gets there: x, y + 1000 z, id", fx % m.size, fx / m.size % m.size + 1000 * ( fx / m.size / m.size ), fid );
            int free = 0;
            for ( int i = 0; i < n; ++i ) {
                look.walk( start[i], false );
                for ( int k = 0; k < i; ++k ) {
                    free += look.seen[start[k]];
                    if ( look.seen[start[k]] && getenv( "H3_WAY" ) && free == 1 )
                        for ( int t = start[k]; t >= 0; t = look.from[t] )
                            printf( " %d,%d,%d", t % m.size, t / m.size % m.size, t / m.size / m.size );
                }
            }
            if ( free > made.open )
                wrong( "players without a guard between, and so many are to be", free, made.open );
            open += free;
        }
        m.drop();
        printf( "\n" );
    }
    printf( "%d maps, %d without a template; %d pairs of players without a guard between; %.2f tries, %.0f ms, at most %.0f; %d things, %d KB, %.2f %% sand; %d wrong\n", count, none, open, static_cast<double>( tries ) / std::max( 1, count - none ),
            all / std::max( 1, count - none ), slow, most, bytes / 1024, 100. * static_cast<double>( sand ) / static_cast<double>( std::max( 1L, tiles ) ), bad );
    return bad != 0;
}
