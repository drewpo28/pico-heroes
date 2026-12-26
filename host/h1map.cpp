/*
 * pico-heroes - Heroes I on the PC.
 *   h1map HEROES.AGG MAP...                   every map is read, and what is in it is looked at
 *   h1map HEROES.AGG MAP -all OUT.ppm [SEED]  the whole map
 *   h1map HEROES.AGG MAP -walk [OUT.ppm]      the screen, scrolled here and there: always as if drawn anew
 *   h1map HEROES.AGG MAP -army [OUT.ppm] [DAYS]  the heroes of all the players walk about: their ways, what they take, days, the fog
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
        h1::World w;
        if ( !w.open( m, 7 ) )
            return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
        w.tell( v.scene );
        static uint8_t screen[Show::W * Show::H + 640], anew[sizeof screen], band[Show::VIEW * Show::BAND + 64];
        memset( screen, 0xA5, sizeof screen );
        memset( band, 0xA5, sizeof band );
        Show s, other;
        if ( !s.open( a, v, m, w, screen, band ) || !other.open( a, v, m, w, anew, band ) )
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
            w.day = day;
            s.status( Show::DATE );
            other.go( s.x(), s.y() );
            other.step( tick );
            other.press( pressed );
            other.status( Show::DATE );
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

    /* the heroes of all the players go for what they can reach */
    void army( const h1::Agg & a, const char * const name, const char * const out, const int days )
    {
        using namespace h1;
        const size_t before = memoryNow;
        {
            Map m;
            View v;
            World w;
            Show s, other;
            static uint8_t screen[Show::W * Show::H + 640], anew[sizeof screen], band[Show::VIEW * Show::BAND + 64];
            memset( screen, 0xA5, sizeof screen );
            memset( band, 0xA5, sizeof band );
            if ( !m.open( name ) )
                return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            m.begin( 11 );
            if ( !w.open( m, 11 ) || !v.open( a, m ) || !s.open( a, v, m, w, screen, band ) || !other.open( a, v, m, w, anew, band ) )
                return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            uint32_t seed = 3, ms = 1000;
            const auto any = [&seed]( const int n ) {
                seed = seed * 1103515245 + 12345;
                return static_cast<int>( ( seed >> 16 ) % static_cast<uint32_t>( n ) );
            };
            const auto bad = [&]( const char * const what, const int x, const int y ) {
                if ( ++wrong < 30 )
                    printf( "WRONG: %s, day %d: %s, %d %d\n", name, w.day, what, x, y );
            };
            double told = 0, planned = 0;
            int tells = 0, plans = 0, compared = 0, count[World::FOUND + 1] = {}, none = 0, far = 0;
            uint32_t looked = 0;
            const auto update = [&] {
                const double t = now();
                w.tell( v.scene );
                Box b;
                while ( w.dirty( b ) )
                    s.repaint( b );
                told += now() - t;
                ++tells;
            };
            const auto same = [&] {
                other.go( s.x(), s.y() );
                other.all();
                ++compared;
                for ( int k = 0; k < Show::W * Show::H; ++k )
                    if ( screen[k] != anew[k] )
                    {
                        Box d = { Show::W, Show::H, 0, 0 };
                        for ( int j = k; j < Show::W * Show::H; ++j )
                            if ( screen[j] != anew[j] )
                                d = { std::min( d.x0, j % Show::W ), std::min( d.y0, j / Show::W ), std::max( d.x1, j % Show::W ), j / Show::W };
                        const Actor & h = v.scene.actor[std::max( w.chosen, 0 )];
                        printf( "  %d %d to %d %d; the hero at %d %d, cell %d %d, frame %d %d, looks west %d\n", d.x0, d.y0, d.x1, d.y1, h.x - s.x() + 16, h.y - s.y() + 16, h.cx, h.cy, h.frame, h.mirror, v.scene.west );
                        return bad( "the screen is another", k % Show::W, k / Show::W );
                    }
            };
            const auto status = [&]( const Show::Status how, const int what = 0, const int much = 0, const char * const note = nullptr ) {
                s.status( how, what, much, note );
                other.status( how, what, much, note );
            };
            update();
            s.all();
            same();
            int starts = 0, out4 = 0;
            for ( int i = 0; i < w.heroes(); ++i ) { /* everyone can leave the place he begins at */
                const Hero & h = w.hero( i );
                ++starts;
                bool can = false;
                for ( int d = 0; d < 8; ++d )
                    can = can || w.open( h.x, h.y, d );
                out4 += can;
                if ( !can )
                    bad( "a hero is shut in", h.x, h.y );
                if ( m.at( h.x, h.y ).second & BLOCKED )
                    bad( "a hero in a wall", h.x, h.y );
            }
            bool pictured = !out;
            while ( w.day <= days ) {
                for ( int p = 0; p < PLAYERS; ++p ) {
                    if ( !w.kingdom( p ).plays )
                        continue;
                    w.me = p;
                    w.choose( w.nextHero( -1 ) );
                    if ( w.chosen < 0 )
                        continue;
                    const auto centre = [&] {
                        const Hero & h = w.hero( w.chosen );
                        s.go( h.x * TILE + TILE / 2 - Show::VIEW / 2, h.y * TILE + TILE / 2 - Show::VIEW / 2 );
                    };
                    update();
                    centre();
                    s.tell();
                    status( Show::AUTO );
                    bool was = false;
                    for ( int turn = 0; turn < 40 && w.canGo( w.hero( w.chosen ) ); ++turn ) {
                        const Hero & h = w.hero( w.chosen );
                        /* the nearest thing of those tried, or somewhere */
                        int gx = -1, gy = -1;
                        w.lifted = !any( 6 );
                        for ( int r = 1; r < 14 && gx < 0; ++r )
                            for ( int k = 0; k < 4 * r && gx < 0; ++k ) {
                                const int x = h.x + any( 2 * r + 1 ) - r, y = h.y + any( 2 * r + 1 ) - r;
                                if ( !Map::in( x, y ) || ( x == h.x && y == h.y ) )
                                    continue;
                                const int kind = m.at( x, y ).kind;
                                bool want = kind == A_RESOURCE || ( r > 10 && k > r * 3 );
                                for ( int i = 0; i < m.mines; ++i )
                                    want = want || ( m.mine[i].x == x && m.mine[i].y == y && w.mineOwner( i ) != p );
                                if ( want )
                                    gx = x, gy = y;
                            }
                        if ( gx < 0 )
                            continue;
                        if ( w.lifted != was ) {
                            update();
                            s.tell();
                            was = w.lifted;
                        }
                        const double t = now();
                        const bool is = w.plan( gx, gy );
                        planned += now() - t;
                        ++plans;
                        looked = std::max( looked, w.looked );
                        update();
                        none += !is;
                        if ( !is ) {
                            if ( w.steps() )
                                bad( "a way that is none", gx, gy );
                            continue;
                        }
                        /* each step is allowed, and only the last leads to where one stops */
                        int x = h.x, y = h.y;
                        for ( int i = 0; i < w.steps(); ++i ) {
                            const Arrow & to = v.scene.arrow[i];
                            int dir = -1;
                            for ( int d = 0; d < 8; ++d )
                                if ( x + World::DX[d] == to.x && y + World::DY[d] == to.y )
                                    dir = d;
                            if ( dir < 0 || !w.open( x, y, dir ) )
                                bad( "a step that cannot be", to.x, to.y );
                            if ( i + 1 < w.steps() && w.stops( to.x, to.y ) )
                                bad( "a way through", to.x, to.y );
                            if ( v.scene.dark( to.x, to.y ) )
                                bad( "a way in the dark", to.x, to.y );
                            x = to.x, y = to.y;
                        }
                        if ( x != gx || y != gy || !w.planned( gx, gy ) )
                            bad( "the way leads elsewhere", gx, gy );
                        if ( !any( 4 ) )
                            same();
                        if ( !w.go( ms ) ) {
                            ++far;
                            w.forget();
                            update();
                            continue;
                        }
                        int32_t had[STUFFS];
                        memcpy( had, w.kingdom( p ).funds, sizeof had );
                        World::Event e = World::NOTHING;
                        int guard = 0;
                        while ( w.walking() && ++guard < 5000 ) {
                            ms += 10 + any( 40 );
                            const int bx = h.x, by = h.y, left = h.left;
                            e = w.walk( ms );
                            ++count[e];
                            if ( ( h.x != bx || h.y != by ) && ( h.left >= left || std::max( abs( h.x - bx ), abs( h.y - by ) ) != 1 ) )
                                bad( "a step for nothing", h.x, h.y );
                            if ( h.left < 0 || m.at( h.x, h.y ).second & BLOCKED || ( w.heroAt( h.x, h.y ) != w.chosen ) )
                                bad( "he is where he cannot be", h.x, h.y );
                            if ( e == World::STEPPED && !any( 40 ) )
                                w.halt();
                            update();
                            if ( e != World::NOTHING ) {
                                s.go( s.x() + any( 65 ) - 32, s.y() + any( 65 ) - 32 );
                                s.tell();
                            }
                            if ( !any( 25 ) )
                                same();
                            if ( !pictured && w.day > 2 && w.steps() > 3 ) {
                                centre();
                                s.tell();
                                save( out, screen, Show::W, Show::H );
                                pictured = true;
                            }
                        }
                        if ( w.walking() )
                            return bad( "he walks for ever", h.x, h.y );
                        if ( e == World::TOOK ) {
                            if ( w.kingdom( p ).funds[w.what] != had[w.what] + w.much || w.much <= 0 || m.at( gx, gy ).kind == A_RESOURCE )
                                bad( "a pile not taken", gx, gy );
                            status( Show::FIND, w.what, w.much );
                        }
                        else if ( e == World::OWNED ) {
                            bool mine = false;
                            for ( int i = 0; i < m.mines; ++i )
                                mine = mine || ( m.mine[i].x == h.x && m.mine[i].y == h.y && w.mineOwner( i ) == p );
                            if ( !mine )
                                bad( "a mine not taken", h.x, h.y );
                            status( Show::FUNDS );
                        }
                        else
                            status( any( 2 ) ? Show::NOTE : Show::DATE, 0, 0, "Monsters:\nno battles yet" );
                        w.lifted = was = false;
                        update();
                        s.tell();
                        same();
                    }
                    w.lifted = false;
                    w.forget();
                    update();
                }
                /* a day brings what the towns and the mines give */
                int32_t want[PLAYERS][STUFFS];
                for ( int p = 0; p < PLAYERS; ++p ) {
                    memcpy( want[p], w.kingdom( p ).funds, sizeof want[p] );
                    for ( int i = 0; i < m.towns; ++i )
                        if ( w.ownerOf( m.town[i] ) == p )
                            want[p][GOLD] += m.town[i].castle ? 1000 : 250;
                    for ( int i = 0; i < m.mines; ++i )
                        if ( w.mineOwner( i ) == p && m.mine[i].kind < STUFFS )
                            want[p][m.mine[i].kind] += m.mine[i].kind == GOLD ? 1000 : m.mine[i].kind == WOOD || m.mine[i].kind == ORE ? 2 : 1;
                }
                w.endDay();
                for ( int p = 0; p < PLAYERS; ++p )
                    if ( w.kingdom( p ).plays && memcmp( want[p], w.kingdom( p ).funds, sizeof want[p] ) )
                        bad( "a day's income", p, 0 );
                for ( int i = 0; i < w.heroes(); ++i )
                    if ( w.hero( i ).left != w.mostOf( w.hero( i ) ) )
                        bad( "a day's movement", i, w.hero( i ).left );
            }
            int owned = 0;
            for ( int i = 0; i < m.mines; ++i )
                owned += w.mineOwner( i ) >= 0;
            for ( const uint8_t * p = screen + Show::W * Show::H; p < screen + sizeof screen; ++p )
                wrong += *p != 0xA5;
            for ( const uint8_t * p = band + Show::VIEW * Show::BAND; p < band + sizeof band; ++p )
                wrong += *p != 0xA5;
            printf( "%s: %d heroes, %d days; steps %d, taken %d, mines %d (%d of %d owned), towns %d, monsters %d, heroes met %d, other %d; ways %d (%d none, %d not today) %.2f ms, %u cells; told in %.2f ms, compared %d\n",
                    strrchr( name, '/' ) ? strrchr( name, '/' ) + 1 : name, starts, days, count[World::STEPPED], count[World::TOOK], count[World::OWNED], owned, m.mines, count[World::CAME], count[World::MET_MONSTER],
                    count[World::MET_HERO], count[World::FOUND], plans, none, far, planned / std::max( plans, 1 ), looked, told / tells, compared );
        }
        if ( memoryNow != before )
            printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h1map HEROES.AGG MAP... | MAP -all OUT.ppm [SEED] | MAP -walk [OUT.ppm] | MAP -army [OUT.ppm] [DAYS] | - -sprites\n" ), 1;
    h1::Agg agg;
    if ( !agg.open( argv[1] ) || !h1::paletteRead( agg, palette ) )
        return printf( "%s\n", h3::lastError ), 1;
    if ( argc > 3 && !strcmp( argv[3], "-sprites" ) )
        sprites( agg );
    else if ( argc > 3 && !strcmp( argv[3], "-walk" ) )
        walk( agg, argv[2], argc > 4 ? argv[4] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-army" ) )
        army( agg, argv[2], argc > 4 && argv[4][0] != '-' ? argv[4] : nullptr, argc > 5 ? atoi( argv[5] ) : 21 );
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
