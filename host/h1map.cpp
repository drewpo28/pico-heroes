/*
 * pico-heroes - Heroes I on the PC.
 *   h1map HEROES.AGG MAP...                   every map is read, and what is in it is looked at
 *   h1map HEROES.AGG MAP -all OUT.ppm [SEED]  the whole map
 *   h1map HEROES.AGG MAP -walk [OUT.ppm]      the screen, scrolled here and there: always as if drawn anew
 *   h1map HEROES.AGG - -sprites               every sprite of the archive is one
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../src/heroes1/core/h1.h"
#include "platform.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    uint8_t palette[256][3];
    int wrong = 0;

    double now()
    {
        return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
    void save( const char * const name, const uint8_t * const px, const int w, const int h )
    {
        FILE * const f = fopen( name, "wb" );
        fprintf( f, "P6\n%d %d\n255\n", w, h );
        std::vector<uint8_t> row( w * 3 );
        for ( int y = 0; y < h; ++y ) {
            for ( int x = 0; x < w; ++x )
                memcpy( &row[x * 3], palette[px[y * w + x]], 3 );
            fwrite( row.data(), 1, row.size(), f );
        }
        fclose( f );
    }

    /* the towns are whole, and nothing is left to chance any more */
    void look( const h1::Map & m, const char * const name )
    {
        using namespace h1;
        int monsters = 0, artifacts = 0, resources = 0, mines = 0, starts = 0, castles = 0;
        for ( int i = 0; i < m.towns; ++i ) {
            const Town & t = m.town[i];
            starts += t.start;
            castles += t.castle;
            for ( int part = 0; part < 12; ++part ) {
                const int x = t.x - 2 + part % 4, y = t.y - 2 + part / 4, want = ( t.side * 2 + t.castle ) * 12 + part;
                if ( !Map::in( x, y ) )
                    continue;
                const Cell & c = m.at( x, y );
                if ( !( c.group1 % 16 == TOWNS_ && c.sprite1 == want ) && !( c.group2 % 16 == TOWNS_ && c.sprite2 == want ) )
                    printf( "WRONG: %s: the town at %d %d, part %d: %d/%d %d/%d\n", name, t.x, t.y, part, c.group1, c.sprite1, c.group2, c.sprite2 ), ++wrong;
            }
        }
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                const Cell & c = m.at( x, y );
                monsters += c.kind == A_MONSTER;
                artifacts += c.kind == AN_ARTIFACT;
                resources += c.kind == A_RESOURCE;
                if ( ( c.kind >= ANY_ARTIFACT && c.kind <= ANY_MONSTER ) || ( c.kind >= MONSTER_1 && c.kind <= MONSTER_4 ) || ( c.kind == A_MONSTER && !( c.amount & 127 ) ) )
                    printf( "WRONG: %s: %d %d is still left to chance: %d\n", name, x, y, c.kind ), ++wrong;
                if ( c.kind == A_MINE || c.kind == A_SAWMILL || c.kind == A_CAVE ) {
                    ++mines;
                    bool is = false;
                    for ( int i = 0; i < m.mines; ++i )
                        is = is || ( m.mine[i].x == x && m.mine[i].y == y );
                    if ( !is )
                        printf( "WRONG: %s: the mine at %d %d is not in the list\n", name, x, y ), ++wrong;
                }
                if ( ( c.group1 % 16 >= GROUPS && c.sprite1 != NO_SPRITE ) || ( c.group2 % 16 >= GROUPS && c.sprite2 != NO_SPRITE ) )
                    printf( "WRONG: %s: %d %d has no such pictures: %d %d\n", name, x, y, c.group1, c.group2 ), ++wrong;
            }
        printf( "%-16s %s: %d towns (%d castles, %d to start in), %d mines of %d, %d monsters, %d artifacts, %d resources, %d notes\n", m.campaign ? "a campaign's" : m.name, name, m.towns, castles, starts, mines,
                m.mines, monsters, artifacts, resources, m.notes() );
        if ( starts != 4 && !m.campaign )
            printf( "WRONG: %s: %d castles to start in\n", name, starts ), ++wrong;
    }

    /* losing no byte and no line; what is a shadow is of one colour, its runs have no bytes */
    void sprites( const h1::Agg & a )
    {
        int files = 0, frames = 0, plain = 0;
        for ( int i = 0; i < a.count(); ++i ) {
            const char * const n = a.nameOf( i );
            const char * const dot = strrchr( n, '.' );
            bool is = false;
            for ( const char * const e : { ".icn", ".std", ".wlk", ".wip", ".atk", ".obj", ".xtl" } )
                is = is || ( dot && !strcmp( dot, e ) );
            if ( !is )
                continue;
            h1::Icn s;
            if ( !s.load( a, n ) ) {
                printf( "WRONG: %s: %s\n", n, h3::lastError ), ++wrong;
                continue;
            }
            ++files;
            for ( int k = 0; k < s.count(); ++k, ++frames )
                if ( !s.sound( k, false ) ) {
                    if ( s.sound( k, true ) )
                        ++plain;
                    else
                        printf( "WRONG: %s, %d\n", n, k ), ++wrong;
                }
        }
        printf( "%d files, %d sprites, %d of one colour\n", files, frames, plain );
    }

    /* moved, moving and pressed, the screen is what another one drawn at once is */
    void walk( const h1::Agg & a, const char * const name, const char * const out )
    {
        using h1::Show;
        h1::Map m;
        h1::View v;
        if ( !m.open( name ) || !v.open( a, m ) )
            return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
        m.begin( 7 );
        static uint8_t screen[Show::W * Show::H + 640], anew[sizeof screen], band[Show::VIEW * Show::BAND + 64];
        memset( screen, 0xA5, sizeof screen );
        memset( band, 0xA5, sizeof band );
        Show s, other;
        if ( !s.open( a, v, m, screen, band ) || !other.open( a, v, m, anew, band ) )
            return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
        s.all();
        if ( m.towns )
            s.go( m.town[0].x * h1::TILE - 224, m.town[0].y * h1::TILE - 224 );
        if ( out )
            save( out, screen, Show::W, Show::H );
        uint32_t seed = 5, tick = 0;
        int pressed = Show::NONE;
        const auto any = [&seed]( const int n ) {
            seed = seed * 1103515245 + 12345;
            return static_cast<int>( ( seed >> 16 ) % static_cast<uint32_t>( n ) );
        };
        double gone = 0, stepped = 0;
        for ( int i = 0; i < 400; ++i ) {
            const int far = any( 9 ) ? 40 : 1400;
            double t = now();
            s.go( s.x() + any( far * 2 + 1 ) - far, s.y() + any( far * 2 + 1 ) - far );
            gone += now() - t;
            tick += any( 5 ) ? 1 : any( 7 );
            t = now();
            s.step( tick );
            stepped += now() - t;
            if ( !any( 5 ) )
                s.press( pressed = any( Show::BUTTONS + 1 ) - 1 );
            const int day = 1 + i / 10;
            s.day( day );
            other.go( s.x(), s.y() );
            other.step( tick );
            other.press( pressed );
            other.day( day );
            other.all();
            if ( memcmp( screen, anew, Show::W * Show::H ) ) {
                int x = 0, y = 0;
                for ( int k = 0; k < Show::W * Show::H; ++k )
                    if ( screen[k] != anew[k] ) {
                        x = k % Show::W, y = k / Show::W;
                        break;
                    }
                printf( "WRONG: %s: at %d %d, step %d the screen is another from %d %d on\n", name, s.x(), s.y(), i, x, y ), ++wrong;
                break;
            }
        }
        for ( const uint8_t * p = screen + Show::W * Show::H; p < screen + sizeof screen; ++p )
            wrong += *p != 0xA5;
        for ( const uint8_t * p = band + Show::VIEW * Show::BAND; p < band + sizeof band; ++p )
            wrong += *p != 0xA5;
        for ( int y = 0; y < Show::H; ++y ) /* what is under a point */
            for ( int x = 0; x < Show::W; ++x ) {
                int tx = -1, ty = -1;
                const int b = Show::buttonAt( x, y );
                const bool on = Show::smallAt( x, y, tx, ty ), want = x >= 480 && x < 624 && y >= 320 && y < 392;
                wrong += ( b != Show::NONE ) != want || b >= Show::BUTTONS || on != ( x >= 480 && x < 624 && y >= 16 && y < 160 ) || ( on && ( tx < 0 || ty < 0 || tx > 1856 || ty > 1856 ) );
            }
        printf( "%s: %.2f ms to go, %.2f to step, %.1f cells a step\n", name, gone / 400, stepped / 400, s.redrawn / 400.0 );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h1map HEROES.AGG MAP... | MAP -all OUT.ppm [SEED] | MAP -walk [OUT.ppm] | - -sprites\n" ), 1;
    h1::Agg agg;
    if ( !agg.open( argv[1] ) || !h1::paletteRead( agg, palette ) )
        return printf( "%s\n", h3::lastError ), 1;
    if ( argc > 3 && !strcmp( argv[3], "-sprites" ) )
        sprites( agg );
    else if ( argc > 3 && !strcmp( argv[3], "-walk" ) )
        walk( agg, argv[2], argc > 4 ? argv[4] : nullptr );
    else if ( argc > 4 && !strcmp( argv[3], "-all" ) ) {
        h1::Map m;
        if ( !m.open( argv[2] ) )
            return printf( "%s\n", h3::lastError ), 1;
        m.begin( argc > 5 ? atoi( argv[5] ) : 1 );
        look( m, "" );
        h1::View v;
        double t = now();
        if ( !v.open( agg, m ) )
            return printf( "%s\n", h3::lastError ), 1;
        printf( "loaded in %.1f ms, memory %zu KB\n", now() - t, memoryNow / 1024 );
        std::vector<uint8_t> px( h1::WHOLE * h1::WHOLE );
        t = now();
        v.draw( { px.data(), h1::WHOLE, { 0, 0, h1::WHOLE, h1::WHOLE } }, 0 );
        printf( "drawn in %.1f ms, missing %u\n", now() - t, v.missing );
        wrong += v.missing != 0;
        save( argv[4], px.data(), h1::WHOLE, h1::WHOLE );
    }
    else {
        size_t most = 0;
        for ( int i = 2; i < argc; ++i ) {
            const size_t before = memoryNow;
            {
                h1::Map m;
                if ( !m.open( argv[i] ) ) {
                    printf( "WRONG: %s: %s\n", argv[i], h3::lastError ), ++wrong;
                    continue;
                }
                m.begin( i );
                most = std::max( most, memoryNow - before );
                const char * const s = strrchr( argv[i], '/' );
                look( m, s ? s + 1 : argv[i] );
                h1::View v;
                static uint8_t px[h1::WHOLE * h1::WHOLE], again[sizeof px];
                if ( !v.open( agg, m ) )
                    return printf( "%s\n", h3::lastError ), 1;
                v.draw( { px, h1::WHOLE, { 0, 0, h1::WHOLE, h1::WHOLE } }, i );
                if ( v.missing )
                    printf( "WRONG: %u pictures are missing\n", v.missing ), ++wrong;
                /* and by pieces it is the same */
                for ( int y = -40; y < h1::WHOLE; y += 147 )
                    for ( int x = -40; x < h1::WHOLE; x += 211 ) {
                        const h1::Box all{ x, y, x + 211, y + 147 }, b = all.cut( { 0, 0, h1::WHOLE, h1::WHOLE } );
                        static uint8_t piece[211 * 147];
                        v.draw( { piece, 211, all }, i );
                        for ( int j = b.y0; j < b.y1; ++j )
                            memcpy( again + j * h1::WHOLE + b.x0, piece + ( j - y ) * 211 + b.x0 - x, b.x1 - b.x0 );
                    }
                if ( memcmp( px, again, sizeof px ) )
                    printf( "WRONG: by pieces the picture is another\n" ), ++wrong;
            }
            if ( memoryNow != before )
                printf( "WRONG: %zu bytes are left\n", memoryNow - before ), ++wrong;
        }
        printf( "%d maps, at most %zu KB each\n", argc - 2, most / 1024 );
    }
    printf( "%d wrong\n", wrong );
    return wrong != 0;
}
