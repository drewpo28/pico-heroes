/*
 * pico-heroes - Heroes I on the PC.
 *   h1map HEROES.AGG MAP...                   every map is read, and what is in it is looked at
 *   h1map HEROES.AGG MAP -all OUT.ppm [SEED]  the whole map
 *   h1map HEROES.AGG MAP -walk [OUT.ppm]      the screen, scrolled here and there: always as if drawn anew
 *   h1map HEROES.AGG MAP -army [OUT.ppm] [DAYS] [TIMES] [SEED]  the heroes of all the players, their armies so many times as large, walk about:
 *                                             their ways, what they take, days, the fog, places, battles
 *   h1map HEROES.AGG MAP -town [TURNS] [SEED] [SHOTS]  the mouse and the keys do what they like in towns: all is paid for, nobody lost,
 *                                             always as if drawn anew
 *   h1map HEROES.AGG MAP -rivals [DAYS] [SEED] [HUMAN] [OUT.ppm]  whole games of the computer against itself, or against a first player who only sits there
 *   h1map HEROES.AGG MAPS-DIR -menu [TURNS] [SEED] [SHOTS]  the menu, the lists, the options
 *   h1map HEROES.AGG MAP -save [DAYS] [SEED]   the computer plays; every fifth day the game is saved and goes on in the copy as well
 *   h1map HEROES.AGG - -sprites               every sprite of the archive is one
 *   h1map HEROES.AGG - -battle OUT.ppm MS [SEED] [X Y] [KEYS]  a battle on the screen, as it is so many milliseconds later
 *   h1map HEROES.AGG - -arena [HOW MANY] [FIRST]  battles on the screen: always as if drawn anew
 *   h1map HEROES.AGG - -rules [HOW MANY]      battles without a picture, of all creatures against all: the rules hold
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../src/heroes1/core/battle.h"
#include "platform.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <string>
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
        if ( !w.open( m ) )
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
    void army( const h1::Agg & a, const char * const name, const char * const out, const int days, const int times, const uint32_t chance )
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
            m.begin( chance );
            if ( !w.open( m ) || !v.open( a, m ) || !s.open( a, v, m, w, screen, band ) || !other.open( a, v, m, w, anew, band ) )
                return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            uint32_t seed = chance - 8, ms = 1000;
            const auto any = [&seed]( const int n ) {
                seed = seed * 1103515245 + 12345;
                return static_cast<int>( ( seed >> 16 ) % static_cast<uint32_t>( n ) );
            };
            const auto bad = [&]( const char * const what, const int x, const int y ) {
                if ( ++wrong < 30 )
                    printf( "WRONG: %s, day %d: %s, %d %d\n", name, w.day, what, x, y );
            };
            double told = 0, planned = 0;
            int tells = 0, plans = 0, compared = 0, count[World::EVENTS] = {}, none = 0, far = 0, shapes[32] = {};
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
                s.buttons();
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
            for ( int i = 0; i < w.heroes(); ++i ) /* so they come further */
                for ( Stack & k : const_cast<Hero &>( w.hero( i ) ).army )
                    k.many = static_cast<int16_t>( k.many * times );
            int starts = 0, out4 = 0, joined = 0, victories = 0, defeats = 0, bothDead = 0, walled = 0, gates = 0, sieges = 0, built = 0, recruits = 0, proclaimed = 0, grown = 0, hired = 0, friends = 0, places[128] = {};
            size_t longest = 0;
            Message window;
            Hire hire;
            int launched = 0, boarded = 0, landed = 0, rode = 0, called = 0, refused = 0, seaDoors = 0, most4 = 0;
            /* who sails is on the water, and his ship is his alone; the others lie on it, one in a cell */
            const auto afloat = [&] {
                int free = 0, aboard = 0, sailors = 0;
                const auto wet = [&]( const int x, const int y ) { return m.ground( x, y ) == WATERY && !( m.at( x, y ).second & BLOCKED ) && m.at( x, y ).kind != A_WRECK; };
                for ( int i = 0; i < SHIPS; ++i ) {
                    const Ship & k = w.ship( i );
                    aboard += k.is && k.aboard;
                    if ( !k.is || k.aboard )
                        continue;
                    ++free;
                    if ( !wet( k.x, k.y ) || w.heroAt( k.x, k.y ) >= 0 || w.shipAt( k.x, k.y ) != i || k.dir > 7 )
                        bad( "a ship where it cannot be", k.x, k.y );
                }
                for ( int i = 0; i < w.heroes(); ++i ) {
                    const Hero & h = w.hero( i );
                    sailors += h.sails();
                    if ( h.sails() ? !wet( h.x, h.y ) || !w.ship( h.boat - 1 ).is || !w.ship( h.boat - 1 ).aboard : m.ground( h.x, h.y ) == WATERY && m.at( h.x, h.y ).kind != A_WRECK )
                        bad( "a hero on the water without a ship, or on land with it", h.x, h.y );
                    for ( int k = 0; k < i && h.sails(); ++k )
                        if ( w.hero( k ).boat == h.boat )
                            bad( "two in one ship", i, k );
                }
                if ( aboard != sailors )
                    bad( "ships of nobody", aboard, sailors );
                most4 = std::max( most4, free + aboard );
            };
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
                    for ( int turn = 0; turn < 40 && w.chosen >= 0 && w.hero( w.chosen ).owner == p && w.canGo( w.hero( w.chosen ) ); ++turn ) {
                        const Hero & h = w.hero( w.chosen );
                        /* the nearest thing of those tried, or somewhere */
                        int gx = -1, gy = -1;
                        w.lifted = !any( 6 );
                        const bool sails = h.sails();
                        if ( const int spell = any( sails ? 12 : 25 ) ? -1 : sails ? DIMENSION_DOOR : SUMMON_BOAT; spell >= 0 ) {
                            Hero & he = w.papers( w.chosen );
                            he.book = true;
                            he.learn( spell );
                            const int times = h.timesOf( spell ), sx = h.x, sy = h.y;
                            if ( spell == SUMMON_BOAT ) {
                                int own = -1, others = -1, spot = -1, at[SHIPS] = {};
                                for ( int i = 0; i < SHIPS; ++i )
                                    if ( const Ship & k = w.ship( i ); k.is && !k.aboard ) {
                                        at[i] = k.x * SIZE + k.y + 1;
                                        own = k.last == h.id ? i : own;
                                        others = k.last != Hero::NOBODY && k.owner == h.owner ? i : others;
                                    }
                                for ( int d = 0; d < 8 && spot < 0; ++d )
                                    if ( const int x = h.x + World::DX[d], y = h.y + World::DY[d]; Map::in( x, y ) && m.ground( x, y ) == WATERY && !( m.at( x, y ).second & BLOCKED ) && m.at( x, y ).kind < 128 && w.heroAt( x, y ) < 0 && w.shipAt( x, y ) < 0 )
                                        spot = x * SIZE + y + 1;
                                w.cast( spell );
                                int went = -1, changed = 0;
                                for ( int i = 0; i < SHIPS; ++i )
                                    if ( const Ship & k = w.ship( i ); k.is && !k.aboard && at[i] != k.x * SIZE + k.y + 1 )
                                        went = i, ++changed;
                                const bool can = spot >= 0 && ( own >= 0 || others >= 0 );
                                if ( changed != can || can == ( *w.tale.text != 0 ) || ( can && ( w.ship( went ).x * SIZE + w.ship( went ).y + 1 != spot || ( own >= 0 && w.ship( went ).last != h.id ) ) ) )
                                    bad( "a ship that was called", spot, went );
                                ++( can ? called : refused );
                            }
                            else {
                                const int x = any( SIZE ), y = any( SIZE );
                                const bool may = !( m.at( x, y ).second & BLOCKED ) && m.at( x, y ).kind < 128 && w.heroAt( x, y ) < 0 && w.shipAt( x, y ) < 0, sea = m.ground( x, y ) == WATERY;
                                w.door( x, y );
                                if ( ( h.x == x && h.y == y ) != ( may && sea ) || ( !( may && sea ) && ( h.x != sx || h.y != sy ) ) || !h.sails() )
                                    bad( "a door at sea", x, y );
                                seaDoors += may && sea;
                                w.next();
                                if ( !may )
                                    he.cast( spell );
                            }
                            if ( h.timesOf( spell ) >= times )
                                bad( "a spell that costs nothing", spell, times );
                            afloat();
                            was = w.lifted;
                            update();
                            centre();
                            s.tell();
                            same();
                            continue;
                        }
                        for ( int r = 1; r < 14 && gx < 0; ++r )
                            for ( int k = 0; k < 4 * r && gx < 0; ++k ) {
                                const int x = h.x + any( 2 * r + 1 ) - r, y = h.y + any( 2 * r + 1 ) - r;
                                if ( !Map::in( x, y ) || ( x == h.x && y == h.y ) )
                                    continue;
                                const int kind = m.at( x, y ).kind;
                                bool want = w.heroAt( x, y ) >= 0 || kind == A_RESOURCE || ( kind == A_MONSTER && k % 3 ) || ( kind > 128 && kind != A_TOWN && kind != A_CASTLE && w.stops( x, y ) && k % 2 ) || ( r > 10 && k > r * 3 );
                                if ( w.shipAt( x, y ) >= 0 && !sails )
                                    want = want || any( 3 );
                                else if ( sails )
                                    want = ( m.ground( x, y ) == WATERY ? ( kind >= 128 && kind != A_WRECK ) || ( r > 5 && !any( 6 ) ) : !any( 25 ) ) || ( w.heroAt( x, y ) >= 0 && any( 2 ) );
                                for ( int i = 0; i < m.mines; ++i )
                                    want = want || ( m.mine[i].x == x && m.mine[i].y == y && w.mineOwner( i ) != p );
                                for ( int i = 0; i < m.towns; ++i )
                                    want = want || ( m.town[i].x == x && m.town[i].y == y && w.ownerOf( m.town[i] ) != p );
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
                        if ( plans % 16 == 0 ) /* the walls of my towns, and a town that is chosen instead of him */
                            for ( int i = 0; i < m.towns; ++i ) {
                                const Town & town = m.town[i];
                                const bool own = w.ownerOf( town ) == w.me;
                                int walls = 0, shut = 0; /* one of them is open on a single map */
                                for ( int x = town.x - 2; x <= town.x + 1; ++x )
                                    shut += ( m.at( x, town.y - 1 ).second & BLOCKED ) != 0;
                                for ( int y = town.y - 3; y <= town.y + 1; ++y )
                                    for ( int x = town.x - 3; x <= town.x + 2; ++x )
                                        if ( w.wallsOf( x, y ) == i ) {
                                            ++walls;
                                            if ( own && w.pointer( x, y ) != 3 )
                                                bad( "the pointer over a town of mine", x, y );
                                        }
                                if ( walls != shut || shut < 3 || w.wallsOf( town.x, town.y ) >= 0 )
                                    bad( "the walls of a town", town.x, town.y );
                                if ( !own )
                                    continue;
                                const int he = w.chosen;
                                w.chooseTown( i );
                                update();
                                s.tell();
                                if ( w.chosen >= 0 || w.chosenTown != i || w.steps() || w.pointer( town.x, town.y - 1 ) != 3 )
                                    bad( "a town that is chosen", w.chosen, w.chosenTown );
                                if ( getenv( "RING" ) )
                                    save( getenv( "RING" ), screen, Show::W, Show::H );
                                w.choose( he );
                                update();
                                s.tell();
                                for ( int k = 0; k < TOWNS; ++k ) /* the list as it was before */
                                    s.scroll( 606, 177 );
                                if ( w.chosenTown >= 0 )
                                    bad( "two that are chosen", w.chosen, w.chosenTown );
                            }
                        const double t = now();
                        const bool is = w.plan( gx, gy );
                        planned += now() - t;
                        ++plans;
                        looked = std::max( looked, w.looked );
                        update();
                        none += !is;
                        w.unaim();
                        const int away = w.farTo( gx, gy ), shape = w.pointer( gx, gy );
                        if ( ( away >= 0 ) != is || away > 20000 || shape < 0 || shape > 31 || shape == 1 || ( is && !shape && !v.scene.dark( gx, gy ) ) )
                            bad( "the pointer", away, shape );
                        ++shapes[std::clamp( shape, 0, 31 )];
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
                            if ( dir < 0 || !w.open( x, y, dir, sails ) )
                                bad( "a step that cannot be", to.x, to.y );
                            if ( i + 1 < w.steps() && w.stops( to.x, to.y, gx * SIZE + gy ) )
                                bad( "a way through", to.x, to.y );
                            if ( ( m.ground( to.x, to.y ) == WATERY ) != sails && i + 1 < w.steps() )
                                bad( "a way over land and sea", to.x, to.y );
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
                            const bool sailed = h.sails();
                            const int ship = w.shipAt( gx, gy );
                            e = w.walk( ms );
                            ++count[e];
                            if ( h.sails() != sailed ) {
                                const int free = w.shipAt( bx, by );
                                if ( h.left || w.steps() || h.x != gx || h.y != gy || ( sailed ? free < 0 || w.ship( free ).last != h.id || w.ship( free ).owner != p : h.boat != ship + 1 ) || ( e != World::MOVED && !( sailed && e == World::MET_MONSTER ) ) )
                                    bad( "he goes aboard, or ashore", h.x, h.y );
                                ++( sailed ? landed : boarded );
                            }
                            if ( e == World::MET_MONSTER && ( m.at( w.foeX, w.foeY ).kind != A_MONSTER || std::max( abs( w.foeX - h.x ), abs( w.foeY - h.y ) ) != 1 || w.much <= 0 ) )
                                bad( "monsters that are not there", w.foeX, w.foeY );
                            if ( ( h.x != bx || h.y != by ) && e != World::MOVED && ( h.left >= left || std::max( abs( h.x - bx ), abs( h.y - by ) ) != 1 ) )
                                bad( "a step for nothing", h.x, h.y );
                            if ( h.left < 0 || m.at( h.x, h.y ).second & BLOCKED || ( w.chosen >= 0 && w.heroAt( h.x, h.y ) != w.chosen ) )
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
                        /* what comes of it, one after another */
                        const int id = h.id;
                        const auto open_ = [&]( const Tale & tale ) {
                            const bool whole = memchr( tale.text, 0, sizeof tale.text ) && strlen( tale.text ) + 1 < sizeof tale.text;
                            longest = std::max( longest, strlen( tale.text ) );
                            if ( !whole || !*tale.text || tale.icons > 2 || !window.open( a, tale, Message::ON_MAP ) )
                                return bad( "a window that cannot be", tale.icons, 0 );
                            const Box b = window.box();
                            if ( b.y1 > 480 || b.y0 < 0 )
                                bad( "a window over the edge", b.y0, b.y1 );
                            static uint8_t over[Show::W * Show::H];
                            window.draw( { over, Show::W, { 0, 0, Show::W, Show::H } } );
                            window.close();
                        };
                        int things = 0;
                        for ( ; e != World::STOPPED && e != World::NOTHING; e = w.next() ) {
                            if ( things )
                                ++count[e];
                            if ( ++things > 12 )
                                return bad( "it never ends", e, 0 );
                            if ( e != World::LOST && ( w.chosen < 0 || w.hero( w.chosen ).id != id ) ) {
                                bad( "he is gone and it goes on", e, 0 );
                                break;
                            }
                            const Hero & h = w.hero( std::max( w.chosen, 0 ) );
                            if ( e == World::TOOK ) {
                                if ( w.kingdom( p ).funds[w.what] != had[w.what] + w.much || w.much <= 0 || m.at( gx, gy ).kind == A_RESOURCE )
                                    bad( "a pile not taken", gx, gy );
                                status( Show::FIND, w.what, w.much );
                            }
                            else if ( e == World::OWNED || e == World::TOLD ) {
                                bool mine = e == World::TOLD;
                                for ( int i = 0; i < m.mines; ++i )
                                    mine = mine || ( m.mine[i].x == h.x && m.mine[i].y == h.y && w.mineOwner( i ) == p );
                                if ( !mine )
                                    bad( "a mine not taken", h.x, h.y );
                                ++places[m.at( gx, gy ).kind & 127];
                                open_( w.tale );
                                w.answer( any( 4 ) );
                                status( Show::FUNDS );
                            }
                            else if ( e == World::HIRE ) {
                                int32_t cost[STUFFS], before_[STUFFS];
                                w.costOf( w.what, cost );
                                memcpy( before_, w.kingdom( p ).funds, sizeof before_ );
                                const int most = w.mostToHire(), many = most ? any( most + 1 ) : 0;
                                if ( !hire.open( a, w.what, w.much, cost, most ) )
                                    bad( "no window to hire", w.what, 0 );
                                hire.close();
                                w.hire( many );
                                hired += many;
                                for ( int i = 0; i < STUFFS; ++i )
                                    if ( w.kingdom( p ).funds[i] != before_[i] - many * cost[i] || w.kingdom( p ).funds[i] < 0 )
                                        bad( "the price", i, many );
                            }
                            else if ( e == World::GREW ) {
                                int more = 0;
                                for ( int k = 0; k < 4; ++k )
                                    more += w.more[k];
                                if ( more != w.levels || !more || w.hero( w.chosen ).level != levelOf( w.hero( w.chosen ).experience ) )
                                    bad( "levels", more, w.levels );
                            }
                            else if ( e == World::MET_GUARD || e == World::MET_TOWN || e == World::MET_MONSTER || ( e == World::MET_HERO && w.hero( w.who ).owner != p ) ) {
                                if ( e == World::MET_MONSTER && w.offers() && any( 3 ) ) {
                                    int before = 0, after = 0;
                                    for ( const Stack & k : h.army )
                                        before += k.kind == w.what ? std::max<int>( k.many, 0 ) : 0;
                                    const int what = w.what, much = w.much;
                                    w.join();
                                    for ( const Stack & k : h.army )
                                        after += k.kind == what ? std::max<int>( k.many, 0 ) : 0;
                                    ++joined;
                                    if ( after != before + much || m.at( w.foeX, w.foeY ).kind == A_MONSTER )
                                        bad( "they have not joined", w.foeX, w.foeY );
                                    continue;
                                }
                                const bool guards = e == World::MET_GUARD || e == World::MET_TOWN;
                                const int siege = w.besieged();
                                if ( ( e == World::MET_TOWN ) != ( siege >= 0 && w.who < 0 ) || ( siege >= 0 && w.who >= 0 && ( w.hero( w.who ).x != m.town[siege].x || w.hero( w.who ).y != m.town[siege].y || w.hero( w.who ).owner != w.ownerOf( m.town[siege] ) ) ) )
                                    bad( "a siege of another town", siege, w.who );
                                if ( siege >= 0 && w.who < 0 && ( w.ownerOf( m.town[siege] ) == p || !w.guard( siege ).stacks() ) )
                                    bad( "a town that has no garrison, or is his own", siege, w.who );
                                Script none_;
                                Battle b;
                                Battle::Army one, two;
                                const Hero was_ = h;
                                one.hero = &w.papers( w.chosen );
                                one.computer = two.computer = true;
                                two.hero = w.who >= 0 ? &w.papers( w.who ) : nullptr;
                                two.kind = static_cast<uint8_t>( w.what );
                                two.many = w.much;
                                if ( siege >= 0 ) {
                                    two.guards = w.guard( siege ).army;
                                    two.keep = w.keep( siege );
                                    walled += two.keep.walls;
                                    gates += w.who >= 0;
                                }
                                b.open( one, two, 1 + static_cast<uint32_t>( any( 30000 ) ) );
                                for ( int who; ( who = b.next( none_ ) ) != Battle::OVER && b.rounds() < 300; )
                                    if ( who >= 0 )
                                        b.play( who, none_ );
                                Stack left[STACKS], theirs[STACKS];
                                b.survivors( 0, left );
                                b.survivors( 1, theirs );
                                const bool won = b.winner() == 0, both = b.winner() == Battle::NOBODY_WINS; /* nobody is left on either side */
                                bothDead += both;
                                const int heroes = w.heroes(), kind = w.what, met = w.who, fx = w.foeX, fy = w.foeY;
                                const int32_t gain = won ? b.experienceFor( 0 ) : 0;
                                ( won ? victories : defeats )++;
                                const int relics = h.relics;
                                w.fought( won, left, theirs, gain, !won && !both && any( 2 ) );
                                sieges += siege >= 0;
                                if ( siege >= 0 && ( ( w.ownerOf( m.town[siege] ) == p ) != won || ( won && w.guard( siege ).stacks() ) || ( !won && !both && met < 0 && !w.guard( siege ).stacks() ) ) )
                                    bad( "a town after a battle", siege, won );
                                if ( w.heroes() != heroes - ( !won || met >= 0 ) - ( both && met >= 0 ) )
                                    bad( "so many heroes cannot be", w.heroes(), heroes );
                                if ( met < 0 && !guards && ( m.at( fx, fy ).kind == A_MONSTER ) == ( won || both ) )
                                    bad( "the monsters are there after a victory, or not after a defeat", fx, fy );
                                if ( met < 0 && !guards && !won && !both && m.at( fx, fy ).sprite1 != kind )
                                    bad( "other monsters", fx, fy );
                                if ( won ) {
                                    if ( w.hero( w.chosen ).blessed || w.hero( w.chosen ).relics < relics )
                                        bad( "blessings after a battle", w.hero( w.chosen ).blessed, relics );
                                    const Hero & now_ = w.hero( w.chosen );
                                    int more = 0;
                                    for ( int k = 0; k < 4; ++k )
                                        more += now_.skill[k] - was_.skill[k];
                                    if ( now_.id != was_.id || now_.experience != was_.experience + gain || now_.level != levelOf( now_.experience ) || more != now_.level - was_.level || more != w.levels )
                                        bad( "his experience", more, w.levels );
                                    grown += more;
                                }
                                for ( int i = 0; i < w.heroes(); ++i ) {
                                    bool any_ = false;
                                    for ( const Stack & k : w.hero( i ).army )
                                        any_ = any_ || k.many > 0;
                                    if ( !any_ )
                                        bad( "a hero without an army", w.hero( i ).x, w.hero( i ).y );
                                }
                            }
                            else if ( e == World::MET_HERO ) { /* a friend: they stand beside each other and exchange something */
                                const Hero & o = w.hero( w.who );
                                if ( w.who == w.chosen || std::max( abs( o.x - h.x ), abs( o.y - h.y ) ) != 1 || h.dir > 7 || h.x + World::DX[h.dir] != o.x || h.y + World::DY[h.dir] != o.y )
                                    bad( "a friend who is not there", o.x, o.y );
                                static uint8_t kept[sizeof screen];
                                memcpy( kept, screen, sizeof kept );
                                Papers papers_;
                                if ( !papers_.meet( a, w, w.chosen, w.who, screen, band, Show::VIEW * Show::BAND ) )
                                    bad( "no window to meet", 0, 0 );
                                papers_.close();
                                if ( memcmp( kept, screen, sizeof kept ) )
                                    bad( "the meeting leaves something behind", 0, 0 );
                                w.papers( w.chosen ).give( any( STACKS ), w.papers( w.who ), any( STACKS ) );
                                ++friends;
                            }
                            else if ( e == World::CAME )
                                status( any( 2 ) ? Show::NOTE : Show::DATE, 0, 0, "Nothing happens\nhere yet" );
                            update();
                        }
                        rode += sails && w.chosen >= 0 && w.hero( w.chosen ).id == id && w.hero( w.chosen ).sails() && m.at( gx, gy ).kind == A_WHIRLPOOL && ( w.hero( w.chosen ).x != gx || w.hero( w.chosen ).y != gy );
                        afloat();
                        w.lifted = was = false;
                        update();
                        s.tell();
                        status( Show::AUTO );
                        same();
                    }
                    w.lifted = false;
                    w.forget();
                    update();
                }
                /* in the towns something is built, some are hired, and heroes */
                for ( int i = 0; i < m.towns; ++i ) {
                    const int p = w.ownerOf( m.town[i] );
                    if ( p < 0 )
                        continue;
                    w.me = p;
                    int32_t cost[STUFFS], had[STUFFS];
                    if ( w.burg( i ).has( DOCK ) && any( 2 ) ) {
                        const_cast<Kingdom &>( w.kingdom( p ) ).funds[WOOD] += any( 15 );
                        memcpy( had, w.kingdom( p ).funds, sizeof had );
                        const int x = m.town[i].x - 1, y = m.town[i].y + 1, lay = w.shipAt( x, y );
                        int ships = 0, now_ = 0;
                        for ( int k = 0; k < SHIPS; ++k )
                            ships += w.ship( k ).is;
                        const bool fits = lay < 0 && w.heroAt( x, y ) < 0 && ships < SHIPS, pays = had[GOLD] >= World::SHIP_GOLD && had[WOOD] >= World::SHIP_WOOD;
                        if ( w.mayLaunch( i ) != ( !fits ? World::NO_PLACE : pays ? World::CAN_LAUNCH : World::NO_FUNDS ) || w.launch( i ) != ( fits && pays ) )
                            bad( "a ship launched, or not", i, lay );
                        for ( int k = 0; k < SHIPS; ++k )
                            now_ += w.ship( k ).is;
                        if ( now_ != ships + ( fits && pays ) || ( fits && pays && w.shipAt( x, y ) < 0 ) || w.kingdom( p ).funds[GOLD] != had[GOLD] - ( fits && pays ) * World::SHIP_GOLD || w.kingdom( p ).funds[WOOD] != had[WOOD] - ( fits && pays ) * World::SHIP_WOOD )
                            bad( "the price of a ship", i, now_ );
                        launched += fits && pays;
                        afloat();
                    }
                    const int k = any( 4 ) ? any( BUILDINGS ) : static_cast<int>( DOCK );
                    w.costOf( i, k, cost );
                    memcpy( had, w.kingdom( p ).funds, sizeof had );
                    const bool may = w.mayBuild( i, k ) == World::MAY;
                    if ( w.build( i, k ) != may || ( may && w.mayBuild( i, any( BUILDINGS ) ) == World::MAY ) )
                        bad( "built, or not", i, k );
                    for ( int n = 0; n < STUFFS; ++n )
                        if ( w.kingdom( p ).funds[n] != had[n] - ( may ? cost[n] : 0 ) || w.kingdom( p ).funds[n] < 0 )
                            bad( "the price of a building", i, k );
                    built += may;
                    const int tier = any( TIERS ), most = w.mostToHire( i, tier );
                    if ( most && !w.hire( i, tier, 1 + any( most ) ) && w.guard( i ).room( breedOf( m.town[i].side, tier ) ) )
                        bad( "they are not hired", i, tier );
                    if ( w.kingdom( p ).funds[GOLD] < 0 )
                        bad( "debts", i, w.kingdom( p ).funds[GOLD] );
                    const World::Hiring can = w.mayHire( i );
                    const int heroes = w.heroes(), of = w.heroesOf( p );
                    if ( any( 5 ) )
                        continue;
                    if ( w.hireHero( i, any( 2 ) ) != ( can == World::CAN_HIRE ) || w.heroes() != heroes + ( can == World::CAN_HIRE ) || w.heroesOf( p ) > OF_ONE )
                        bad( "a hero hired, or not", i, can );
                    if ( can != World::CAN_HIRE )
                        continue;
                    ++recruits;
                    if ( w.heroesOf( p ) != of + 1 || w.heroAt( m.town[i].x, m.town[i].y ) != w.chosen )
                        bad( "he is not at the gate", i, w.chosen );
                    for ( int k1 = 0; k1 < w.heroes(); ++k1 )
                        for ( int k2 = 0; k2 < k1; ++k2 )
                            if ( w.hero( k1 ).id == w.hero( k2 ).id )
                                bad( "the same hero twice", k1, k2 );
                    update();
                    s.tell();
                    for ( int n = any( 4 ); n > 0; --n )
                        s.scroll( 532 + 72 * any( 2 ) + any( 24 ), 176 + any( 128 ) );
                }
                w.choose( w.chosen );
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
                        else if ( w.mineOwner( i ) == p && m.mine[i].kind == 22 )
                            want[p][GOLD] += 1000;
                    for ( int i = 0; i < w.heroes(); ++i )
                        for ( int k = 0; k < w.hero( i ).relics && w.hero( i ).owner == p; ++k )
                            want[p][GOLD] += w.hero( i ).bag[k] == 26 ? 1000 : w.hero( i ).bag[k] == 27 ? 750 : w.hero( i ).bag[k] == 28 ? 500 : 0;
                }
                if ( w.endDay() ) {
                    ++proclaimed;
                    if ( ( w.day - 1 ) % 7 || !*w.tale.text || !memchr( w.tale.text, 0, sizeof w.tale.text ) )
                        bad( "a proclamation", w.day, 0 );
                }
                for ( int i = 0; i < m.towns; ++i )
                    if ( w.ownerOf( m.town[i] ) < 0 && !w.guard( i ).stacks() )
                        bad( "nobody guards a town of nobody", i, 0 );
                for ( int p = 0; p < PLAYERS; ++p )
                    if ( w.kingdom( p ).plays && memcmp( want[p], w.kingdom( p ).funds, sizeof want[p] ) )
                        bad( "a day's income", p, 0 );
                for ( int i = 0; i < w.heroes(); ++i )
                    if ( w.hero( i ).left != w.mostOf( w.hero( i ) ) )
                        bad( "a day's movement", i, w.hero( i ).left );
            }
            int carried = 0, builds = 0;
            for ( int i = 0; i < m.towns; ++i )
                for ( int k = 0; k < BUILDINGS; ++k )
                    builds += w.burg( i ).has( k );
            for ( int i = 0; i < w.heroes(); ++i )
                carried += w.hero( i ).relics;
            int owned = 0;
            for ( int i = 0; i < m.mines; ++i )
                owned += w.mineOwner( i ) >= 0;
            for ( const uint8_t * p = screen + Show::W * Show::H; p < screen + sizeof screen; ++p )
                wrong += *p != 0xA5;
            for ( const uint8_t * p = band + Show::VIEW * Show::BAND; p < band + sizeof band; ++p )
                wrong += *p != 0xA5;
            printf( "pointers:" );
            for ( const int n : shapes )
                printf( " %d", n );
            printf( "\n" );
            printf( "%s: %d heroes, %d days; steps %d, taken %d, mines %d (%d of %d owned), towns %d, monsters %d, heroes met %d (%d friends), told %d, guards %d, hired %d, moved %d, lost %d, artifacts %d; %d joined, %d won, %d lost, %d with nobody left, %d levels; ways %d (%d none, %d not today) %.2f ms, %u cells; told in %.2f ms, compared %d\n",
                    strrchr( name, '/' ) ? strrchr( name, '/' ) + 1 : name, starts, days, count[World::STEPPED], count[World::TOOK], count[World::OWNED], owned, m.mines, count[World::CAME], count[World::MET_MONSTER],
                    count[World::MET_HERO], friends, count[World::TOLD], count[World::MET_GUARD], hired, count[World::MOVED], count[World::LOST], carried, joined, victories, defeats, bothDead, grown, plans, none, far, planned / std::max( plans, 1 ), looked, told / tells, compared );
            printf( "towns: %d built, %d stand; %d heroes hired, %d garrisons fought (%d behind walls, %d with a hero), %d weeks told\n", built, builds, recruits, sieges, walled, gates, proclaimed );
            printf( "sea: %d ships launched, %d at most, %d times aboard, %d ashore, %d whirlpools, %d ships called, %d not, %d doors\n", launched, most4, boarded, landed, rode, called, refused, seaDoors );
            printf( "places, text %zu:", longest );
            for ( int i = 0; i < 128; ++i )
                if ( places[i] )
                    printf( " %d:%d", i + 128, places[i] );
            printf( "\n" );
        }
        if ( memoryNow != before )
            printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong;
    }

    /* another game for each seed: colours, levels, who holds together */
    h1::Setup setupOf( const uint32_t seed, const char * const name )
    {
        h1::Setup s;
        if ( const char * const c = strstr( name, "CAMP" ); c && strstr( c, ".CMP" ) && seed % 2 ) { /* as a campaign's mission */
            const int id = c[4] - '0';
            int lord = static_cast<int>( seed / 2 % 4 );
            lord = ( lord + ( id == 5 + lord ) ) % 4;
            s.campaign( lord, id, 1 );
            return s;
        }
        s.colour = static_cast<uint8_t>( seed % 4 );
        s.difficulty = static_cast<uint8_t>( seed / 4 % 4 );
        for ( int i = 0; i < 3; ++i )
            s.level[i] = static_cast<uint8_t>( 1 + ( seed * 7 + i * ( 1 + seed / 3 ) ) % 4 );
        if ( seed % 5 == 2 )
            s.level[seed % 3] = 0;
        s.hill = seed % 3 == 0;
        return s;
    }

    /* whole games: whoever is out stays out, nobody has debts, everybody is where he can be, each turn ends */
    void rivals( const h1::Agg & a, const char * const name, const int days, const uint32_t chance, const bool human, const char * const out )
    {
        int ended_ = 0, outcome = 0, dugUp = 0; /* the ultimate artifact, by a computer */
        using namespace h1;
        const size_t before = memoryNow;
        {
            Map m;
            World w;
            View v;
            Show s;
            Rival r;
            static uint8_t screen[Show::W * Show::H], band[Show::VIEW * Show::BAND];
            if ( !m.open( name ) )
                return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            m.begin( chance );
            if ( !w.open( m, setupOf( chance, name ) ) || !r.open( w, m ) || !v.open( a, m ) || !s.open( a, v, m, w, screen, band ) )
                return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            const auto bad = [&]( const char * const what, const int x, const int y ) {
                if ( ++wrong < 30 )
                    printf( "WRONG: %s, day %d: %s, %d %d\n", name, w.day, what, x, y );
            };
            if ( !human )
                const_cast<Kingdom &>( w.kingdom( w.me ) ).human = false;
            w.lifted = !human;
            uint32_t ms = 1000, walks = 0, fields = 0, calls = 0, out_ = 0, yields = 0, came = 0;
            double worst = 0, all = 0, slow = 0;
            int turns = 0, ends = 0, repainted = 0;
            bool plays[PLAYERS];
            for ( int p = 0; p < PLAYERS; ++p )
                plays[p] = w.kingdom( p ).plays;
            const auto left = [&] {
                int n = 0;
                for ( int p = 0; p < PLAYERS; ++p ) {
                    bool more = w.kingdom( p ).plays;
                    for ( int k = 0; k < p; ++k )
                        more = more && !( w.kingdom( k ).plays && w.allies( k, p ) );
                    n += more;
                }
                return n;
            };
            const auto check = [&] {
                for ( int p = 0; p < PLAYERS; ++p ) {
                    for ( int k = 0; k < STUFFS; ++k )
                        if ( w.kingdom( p ).funds[k] < 0 )
                            bad( "debts", p, k );
                    if ( w.heroesOf( p ) > OF_ONE || ( !w.kingdom( p ).plays && ( w.heroesOf( p ) || ( plays[p] && w.townsOf( p ) ) ) ) )
                        bad( "heroes of nobody, or too many", p, w.heroesOf( p ) );
                }
                for ( int i = 0; i < w.heroes(); ++i ) {
                    const Hero & h = w.hero( i );
                    if ( !h.stacks() )
                        bad( "a hero without an army", h.x, h.y );
                    if ( w.heroAt( h.x, h.y ) != i || m.at( h.x, h.y ).second & BLOCKED )
                        bad( "a hero where he cannot be", h.x, h.y );
                    if ( ( m.ground( h.x, h.y ) == WATERY && m.at( h.x, h.y ).kind != A_WRECK ) != h.sails() || h.left < 0 || h.relics > h.space() || h.level != levelOf( h.experience ) )
                        bad( "a hero as he cannot be", h.id, h.left );
                    for ( int k = 0; k < i; ++k )
                        if ( w.hero( k ).id == h.id )
                            bad( "the same hero twice", h.id, k );
                    for ( const Stack & k : h.army )
                        if ( k.many < 0 || k.kind >= CREATURES )
                            bad( "an army that cannot be", k.kind, k.many );
                }
                for ( int i = 0; i < m.towns; ++i ) {
                    for ( const int n : w.burg( i ).many )
                        if ( n < 0 )
                            bad( "less than nobody", i, n );
                    for ( const Stack & k : w.guard( i ).army )
                        if ( k.many < 0 )
                            bad( "a garrison that cannot be", i, k.many );
                    if ( const int o = w.ownerOf( m.town[i] ); o >= 0 && plays[o] && !w.kingdom( o ).plays )
                        bad( "a town of who is out", i, o );
                }
            };
            check();
            while ( w.day <= days && left() > 1 && ( !human || w.kingdom( w.me ).plays ) ) {
                if ( human )
                    w.ended( w.me );
                for ( int turn = human; turn < w.players; ++turn ) {
                    const int p = w.order[turn];
                    if ( !w.kingdom( p ).plays )
                        continue;
                    if ( w.begun( p ) )
                        ++out_;
                    const int day = w.day;
                    r.begin( p );
                    const double t = now();
                    int n = 0;
                    for ( Rival::Doing d = Rival::WORKS; d != Rival::DONE; ) {
                        const double t2 = now();
                        d = r.step( ms );
                        slow = std::max( slow, now() - t2 );
                        dugUp += r.ultimate;
                        r.ultimate = false;
                        ++calls;
                        ms += 8;
                        if ( ++n > 400000 ) {
                            bad( "his turn never ends", p, w.chosen );
                            return;
                        }
                        if ( d == Rival::WALKS ) {
                            ++walks;
                            if ( w.walking() && walks % 40 == 0 ) {
                                w.tell( v.scene );
                                Box b;
                                while ( w.dirty( b ) )
                                    s.repaint( b );
                                ++repainted;
                            }
                        }
                        if ( d == Rival::FIGHTS ) {
                            if ( !human || w.chosen < 0 || w.hero( w.chosen ).owner != p || ( w.who < 0 && w.besieged() < 0 ) || ( w.who >= 0 ? w.hero( w.who ).owner : w.ownerOf( m.town[w.besieged()] ) ) != w.me ) {
                                bad( "a battle with nobody", w.who, w.besieged() );
                                return;
                            }
                            ++fields;
                            Battle::Army one, two;
                            one.hero = &w.papers( w.chosen );
                            one.computer = one.flees = two.computer = true;
                            two.hero = w.who >= 0 ? &w.papers( w.who ) : nullptr;
                            if ( const int town = w.besieged(); town >= 0 ) {
                                two.keep = w.keep( town );
                                two.guards = w.guard( town ).army;
                            }
                            const int whose = one.hero->owner, id = two.hero ? two.hero->id : -1;
                            one.purse = w.kingdom( whose ).funds[GOLD];
                            two.purse = w.kingdom( w.me ).funds[GOLD];
                            const int gold = one.purse + two.purse;
                            Battle b;
                            Script none;
                            b.open( one, two, 1 + fields * 77 );
                            for ( int who; ( who = b.next( none ) ) != Battle::OVER && b.rounds() < 300; )
                                if ( who >= 0 ) {
                                    if ( fields % 2 && b.unit( who ).side && b.can( who, { Action::YIELD, -1, -1 } ) )
                                        b.act( who, { Action::YIELD, -1, -1 }, none );
                                    else
                                        b.play( who, none );
                                }
                            Stack x[STACKS], y[STACKS];
                            b.survivors( 0, x );
                            b.survivors( 1, y );
                            const bool won = b.winner() == 0;
                            w.fought( won, x, y, won ? b.experienceFor( 0 ) : b.winner() == 1 ? b.experienceFor( 1 ) : 0, b.fled(), b.sold() ? b.ransom( 1 ) : 0 );
                            if ( b.sold() ) {
                                ++yields;
                                const int o = w.offer( w.me, 0 ).id == id ? 0 : 1;
                                if ( w.offer( w.me, o ).id != id || !std::equal( y, y + STACKS, w.offer( w.me, o ).army, []( const Stack & p, const Stack & q ) { return p.kind == q.kind && p.many == q.many; } ) )
                                    bad( "who has surrendered does not wait with his army", id, o );
                                if ( w.kingdom( whose ).funds[GOLD] + w.kingdom( w.me ).funds[GOLD] != gold || w.kingdom( w.me ).funds[GOLD] < 0 || w.kingdom( w.me ).funds[GOLD] != two.purse - b.ransom( 1 ) )
                                    bad( "the ransom", b.ransom( 1 ), gold );
                            }
                        }
                    }
                    const double took = now() - t;
                    all += took;
                    worst = std::max( worst, took );
                    ++turns;
                    if ( w.day != day || w.walking() )
                        bad( "a turn that has not ended", p, w.walking() );
                    w.ended( p );
                    for ( int k = 0; k < PLAYERS; ++k )
                        ends += w.falls( k );
                    check();
                }
                if ( const auto o = w.outcome(); o && !ended_ ) {
                    ended_ = w.day;
                    outcome = o;
                }
                w.choose( w.nextHero( -1 ) );
                const auto beasts = [&m] {
                    int n = 0;
                    for ( int c = 0; c < SIZE * SIZE; ++c )
                        n += m.at( c / SIZE, c % SIZE ).kind == A_MONSTER;
                    return n;
                };
                const int wild = beasts();
                w.endDay();
                if ( const int more = beasts() - wild; more ) {
                    came += more;
                    if ( w.day % 28 != 1 || more < 0 || more > 90 || !strstr( w.tale.text, "population doubles" ) )
                        bad( "creatures from nowhere", more, w.day );
                }
                if ( human )
                    w.begun( w.me );
                w.tell( v.scene );
                Box b;
                while ( w.dirty( b ) )
                    ;
            }
            if ( out ) {
                s.all();
                s.tell();
                s.status( Show::RIVAL, 1 );
                save( out, screen, Show::W, Show::H );
            }
            int towns[PLAYERS + 1] = {}, mines = 0;
            for ( int i = 0; i < m.towns; ++i )
                ++towns[w.ownerOf( m.town[i] ) + 1];
            for ( int i = 0; i < m.mines; ++i )
                mines += w.mineOwner( i ) >= 0;
            printf( "%s: day %d, %d left, %d fell, %u banished; towns %d of nobody, %d %d %d %d; mines %d of %d; plans %u (%u cells each), steps %u, seen %u, battles %u (%u won), on the field %u (%u surrendered), %u came in a month, built %u, hired %u, heroes %u, ships %u, holes %u (%d right), mission %d by day %d: %d; a turn %.1f ms, the worst %.0f, a call %.1f at most\n",
                    strrchr( name, '/' ) ? strrchr( name, '/' ) + 1 : name, w.day, left(), ends, out_, towns[0], towns[1], towns[2], towns[3], towns[4], mines, m.mines, r.count.plans, r.count.looked / std::max( r.count.plans, 1u ), r.count.steps, walks,
                    r.count.battles, r.count.won, fields, yields, came, r.count.built, r.count.hired, r.count.heroes, r.count.ships, r.count.digs, dugUp, w.setup.mission, ended_, outcome, all / std::max( turns, 1 ), worst, slow );
        }
        if ( memoryNow != before )
            printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong;
    }

    /* the menu and the options: whatever is clicked and typed, the screen is always as if drawn anew. shots: a picture of each pane */
    void menu( const h1::Agg & a, const char * const dir, const int turns, const uint32_t from, const char * const shots )
    {
        using namespace h1;
        const size_t before = memoryNow;
        {
            std::vector<MapCard> cards;
            for ( const auto & e : std::filesystem::directory_iterator( dir ) ) {
                const std::string n = e.path().filename().string();
                MapCard c;
                if ( e.path().extension() == ".MAP" && mapCard( e.path().string().c_str(), n.c_str(), c ) )
                    cards.push_back( c );
            }
            std::sort( cards.begin(), cards.end(), []( const MapCard & x, const MapCard & y ) { return x.order < y.order; } );
            std::vector<SaveCard> games( 14 );
            for ( size_t i = 0; i < games.size(); ++i )
                snprintf( games[i].name, sizeof games[i].name, "GAME%d", static_cast<int>( i ) );
            std::vector<uint8_t> screen( Desk::W * Desk::H ), was, first( screen.size() );
            for ( size_t i = 0; i < first.size(); ++i )
                first[i] = static_cast<uint8_t>( 10 + i / 640 / 16 % 2 );
            Desk d;
            d.folder = dir;
            d.maps = cards.data();
            d.mapCount = static_cast<int>( cards.size() );
            d.saves = games.data();
            d.saveCount = static_cast<int>( games.size() );
            d.scores.begin();
            if ( !d.scores.right() )
                printf( "WRONG: the scores\n" ), ++wrong;
            uint32_t seed = from * 2654435761u | 1;
            const auto roll = [&seed]( const int n ) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                return static_cast<int>( static_cast<uint64_t>( seed ) * n >> 32 );
            };
            /* each lord's way through the campaign */
            for ( int lord = 0; lord < 4; ++lord )
                for ( int id = 1, n = 1, day = 1; id; id = missionAfter( lord, id ), ++n, day += 97 ) {
                    char file[300];
                    snprintf( file, sizeof file, "%s/CAMP%d.CMP", dir, id );
                    Map m;
                    World o;
                    Rival r;
                    Setup s;
                    s.campaign( lord, id, day );
                    if ( !m.open( file ) ) {
                        printf( "WRONG: %s: %s\n", file, h3::lastError ), ++wrong;
                        break;
                    }
                    m.begin( from * 100 + id );
                    static const uint8_t SIDES[4] = { KNIGHT, BARBARIAN, SORCERESS, WARLOCK };
                    const bool two = id >= 5 && id < 9;
                    if ( !o.open( m, s ) || !r.open( o, m ) || o.me != s.colour || o.players != ( two ? 2 : 4 ) || o.players != 1 + s.computers() || o.day != day || missionNumber( lord, id ) != n || id == 5 + lord || strncmp( m.name, missionOf( id ).title, sizeof m.name - 1 ) || o.outcome() )
                        printf( "WRONG: lord %d, mission %d begins otherwise\n", lord, id ), ++wrong;
                    const Kingdom & k = o.kingdom( o.me );
                    if ( k.home < 0 || m.town[k.home].side != SIDES[lord] || !m.town[k.home].castle || o.heroesOf( o.me ) != 1 || k.funds[GOLD] != 10000 || o.offer( o.me, 0 ).side != SIDES[lord] )
                        printf( "WRONG: lord %d, mission %d: his castle, hero or purse %d\n", lord, id, static_cast<int>( k.funds[GOLD] ) ), ++wrong;
                    for ( int i = 0; i < PLAYERS; ++i )
                        if ( const int p = o.order[i]; o.kingdom( p ).plays != ( i < o.players ) || ( i && i < o.players && ( o.kingdom( p ).human || o.kingdom( p ).level != missionOf( id ).level || !o.townsOf( p ) || !o.heroesOf( p ) || o.allies( p, o.order[1] ) != ( id == 9 || i == 1 ) ) ) )
                            printf( "WRONG: lord %d, mission %d: player %d\n", lord, id, i ), ++wrong;
                    if ( ( id == 9 ) != ( n == ( 8 ) ) )
                        printf( "WRONG: lord %d: %d is number %d\n", lord, id, n ), ++wrong;
                }
            uint32_t ms = 0;
            int seen[Desk::PANES] = {}, wishes[16] = {};
            for ( int p = Desk::MAIN; p < Desk::PANES && shots; ++p ) {
                screen = first;
                d.days = 47;
                d.percent = 85;
                d.setup = {};
                d.setup.humans = p == Desk::SETUP ? 2 : 1;
                if ( p >= Desk::LORD && p != Desk::TRIUMPH && p != Desk::NAME )
                    d.setup.campaign( p % 4, p == Desk::KING ? 9 : 1 + p % 4, 30 );
                d.ended = 1 + p % 8;
                if ( !d.open( a, static_cast<Desk::Pane>( p ), screen.data() ) )
                    printf( "WRONG: %s\n", h3::lastError ), ++wrong;
                char name[200];
                snprintf( name, sizeof name, "%s%d.ppm", shots, p );
                save( name, screen.data(), Desk::W, Desk::H );
                d.close();
            }
            for ( int t = 0; t < turns; ++t ) {
                if ( !d.isOpen() ) {
                    static const Desk::Pane START[8] = { Desk::MAIN, Desk::MAIN, Desk::MAIN, Desk::SYSTEM, Desk::TRIUMPH, Desk::SAVE, Desk::ENDING, Desk::KING };
                    const Desk::Pane p = START[roll( 8 )];
                    screen = first;
                    d.days = 1 + roll( 700 );
                    if ( p == Desk::ENDING || p == Desk::KING ) {
                        const int lord = roll( 4 );
                        d.ended = p == Desk::KING ? 9 : 1 + roll( 4 );
                        d.setup.campaign( lord, p == Desk::KING ? 9 : missionAfter( lord, d.ended ), d.days );
                        snprintf( d.name, sizeof d.name, "SCENWN01" );
                    }
                    else if ( p == Desk::TRIUMPH || ( p == Desk::SYSTEM && roll( 2 ) ) )
                        d.setup = {};
                    if ( !d.open( a, p, screen.data() ) ) {
                        printf( "WRONG: %s\n", h3::lastError ), ++wrong;
                        return;
                    }
                }
                ++seen[d.pane()];
                ms += roll( 400 );
                d.step( ms );
                int x = roll( 640 ), y = roll( 480 );
                if ( roll( 4 ) ) /* something that is there */
                    for ( int k = 0; k < 200 && d.at( x, y ) < 0; ++k ) {
                        x = roll( 640 );
                        y = roll( 480 );
                    }
                Desk::Wish w = Desk::NOTHING;
                static const uint8_t KEYS[] = { Papers::BACK, Papers::ENTER, Papers::ESC, Papers::UP, Papers::DOWN, Papers::EARLIER, Papers::LATER, ' ', 'N', 'S', 'A', '7', 'Y', 'H', 'C', 'I' };
                const int what = roll( 8 );
                if ( what < 2 )
                    w = d.key( KEYS[roll( sizeof KEYS )] );
                else if ( what == 2 ) {
                    w = d.mouse( x, y, false, false, true, true );
                    if ( !w )
                        w = d.mouse( x, y, false, false, false, false );
                }
                else {
                    w = d.mouse( x, y, true, true, false, false );
                    if ( !w && roll( 6 ) == 0 )
                        w = d.mouse( x + 90, y, false, true, false, false );
                    if ( !w )
                        w = d.mouse( x, y, false, false, false, false );
                }
                ++wishes[w];
                if ( !d.isOpen() )
                    continue;
                was = screen;
                d.all();
                if ( was != screen )
                    printf( "WRONG: turn %d, pane %d: the screen is another than drawn anew\n", t, d.pane() ), ++wrong;
                const Setup & s = d.setup;
                if ( s.humans < 1 || s.humans > 4 || s.colour > 3 || s.difficulty > 3 || d.map < 0 || d.map >= d.mapCount || ( w == Desk::BEGIN && !s.mission && !( cards[d.map].humans >> ( s.humans - 1 ) & 1 ) ) || ( ( w == Desk::LOADS || w == Desk::SAVES ) && !*d.name ) )
                    printf( "WRONG: turn %d: settings that cannot be\n", t ), ++wrong;
                if ( w == Desk::BEGIN ) { /* and such a game begins */
                    Map m;
                    World o;
                    if ( !m.open( ( std::string( dir ) + "/" + ( s.mission ? "CAMP" + std::to_string( s.mission ) + ".CMP" : cards[d.map].file ) ).c_str() ) )
                        printf( "WRONG: %s\n", h3::lastError ), ++wrong;
                    m.begin( seed );
                    if ( !o.open( m, s ) || o.me != s.colour || o.players != s.humans + s.computers() )
                        printf( "WRONG: %s begins otherwise\n", cards[d.map].file ), ++wrong;
                    for ( int i = 0; i < PLAYERS; ++i )
                        if ( const int p = o.order[i]; o.kingdom( p ).plays != ( i < o.players ) || ( o.kingdom( p ).plays && ( o.kingdom( p ).human != ( i < s.humans ) || !( o.kingdom( p ).level || i < s.humans ) || !o.heroesOf( p ) ) ) )
                            printf( "WRONG: %s, %d of %d players: number %d\n", cards[d.map].file, o.players, m.seats(), i ), ++wrong;
                }
                if ( w && w != Desk::TASTE ) {
                    d.close();
                    if ( w == Desk::TOLD ) {
                        Scores::Line l = {};
                        snprintf( l.who, sizeof l.who, "%s", d.name );
                        const bool c = d.setup.mission;
                        l.lord = d.setup.lord;
                        l.value = static_cast<int16_t>( c ? d.days : Scores::points( d.days ) );
                        d.scores.add( c, l );
                        for ( int i = 1; i < Scores::LINES; ++i )
                            if ( d.scores.line[0][i].value > d.scores.line[0][i - 1].value || d.scores.line[1][i].value < d.scores.line[1][i - 1].value || !d.scores.right() )
                                printf( "WRONG: the scores' order\n" ), ++wrong;
                    }
                }
            }
            d.close();
            printf( "%zu maps; panes", cards.size() );
            for ( const int n : seen )
                printf( " %d", n );
            printf( "; wishes" );
            for ( const int n : wishes )
                printf( " %d", n );
            printf( "\n" );
        }
        if ( memoryNow != before )
            printf( "WRONG: %zu bytes are left\n", memoryNow - before ), ++wrong;
    }

    /* a game goes on from its saved copy as it does by itself; a spoiled copy is found out */
    void saves( const h1::Agg &, const char * const name, const int days, const uint32_t chance )
    {
        using namespace h1;
        const size_t before = memoryNow;
        {
            Map m[2];
            World w[2];
            Rival r[2];
            for ( int i = 0; i < 2; ++i ) {
                if ( !m[i].open( name ) )
                    return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
                m[i].begin( chance + i ); /* the second one begins otherwise */
                Setup s = setupOf( chance, name );
                s.hill ^= i;
                if ( !w[i].open( m[i], s ) || !r[i].open( w[i], m[i] ) )
                    return printf( "WRONG: %s: %s\n", name, h3::lastError ), void( ++wrong );
            }
            const_cast<Kingdom &>( w[0].kingdom( w[0].me ) ).human = false;
            std::vector<uint8_t> one( SAVE_ROOM ), two( SAVE_ROOM );
            const auto keep = [&]( const int i, std::vector<uint8_t> & to ) {
                const uint32_t n = gameSave( to.data(), SAVE_ROOM, "X.MAP", 1, m[i], w[i], r[i] );
                if ( !n )
                    printf( "WRONG: %s: %s\n", name, h3::lastError ), ++wrong;
                return n;
            };
            uint32_t ms = 1000, size = 0;
            int copies = 0, others = 0;
            for ( int day = 0; day < days; ++day ) {
                const int games = day % 5 == 4 ? 2 : 1;
                if ( games == 2 ) {
                    size = keep( 0, one );
                    std::vector<uint8_t> bad = one;
                    bad[sizeof( SaveHead ) + static_cast<size_t>( day ) * 977 % ( size - sizeof( SaveHead ) )] ^= 4;
                    if ( gameLoad( bad.data(), size, m[1], w[1], r[1] ) || gameLoad( one.data(), size - 1, m[1], w[1], r[1] ) )
                        printf( "WRONG: %s, day %d: a spoiled one is loaded\n", name, day ), ++wrong;
                    if ( !gameLoad( one.data(), size, m[1], w[1], r[1] ) || keep( 1, two ) != size || memcmp( one.data(), two.data(), size ) )
                        printf( "WRONG: %s, day %d: the loaded game is another\n", name, day ), ++wrong;
                    ++copies;
                }
                for ( int i = 0; i < games; ++i ) {
                    World & a = w[i];
                    for ( int t = 0; t < a.players; ++t ) {
                        const int p = a.order[t];
                        if ( !a.kingdom( p ).plays )
                            continue;
                        a.begun( p );
                        r[i].begin( p );
                        for ( int n = 0; r[i].step( ms + n * 8 ) != Rival::DONE && n < 400000; ++n )
                            ;
                        a.ended( p );
                        for ( int k = 0; k < PLAYERS; ++k )
                            a.falls( k );
                    }
                    a.choose( -1 );
                    a.endDay();
                }
                ms += 1000;
                if ( games == 2 ) {
                    keep( 0, one );
                    keep( 1, two );
                    others += one != two;
                }
            }
            if ( others )
                printf( "WRONG: %s: %d of %d games went on otherwise\n", name, others, copies ), ++wrong;
            printf( "%s: %d copies of %u bytes\n", strrchr( name, '/' ) ? strrchr( name, '/' ) + 1 : name, copies, size );
        }
        if ( memoryNow != before )
            printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong;
    }

    /* what the script tells is what has happened, nobody stands on another, every battle ends */
    void rules( const int battles )
    {
        using namespace h1;
        std::vector<Beat> beats( Script::MOST );
        Script s;
        s.beat = beats.data();
        uint32_t seed = 12345;
        const auto roll = [&seed]( const int n ) {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        int wins[2] = {}, longest = 0, rounds = 0, strikes = 0, shots = 0, morale = 0, frozen = 0, spells = 0, grown = 0, seconds = 0, fled = 0, stuck = 0, nobody = 0, rages = 0, sieges = 0, stones = 0, holes = 0, bolts = 0, cast[SPELLS] = {}, kinds[CREATURES] = {};
        for ( int n = 0; n < battles; ++n ) {
            Hero h[2] = {};
            for ( Hero & a : h ) {
                a.side = static_cast<uint8_t>( roll( 4 ) );
                a.skill[0] = static_cast<uint8_t>( roll( 6 ) );
                a.skill[1] = static_cast<uint8_t>( roll( 6 ) );
                a.skill[2] = static_cast<uint8_t>( roll( 8 ) );
                a.skill[3] = static_cast<uint8_t>( roll( 5 ) );
                a.book = roll( 3 );
                for ( int k = a.book ? roll( 20 ) : 0; k > 0; --k )
                    a.learn( roll( SPELLS ) );
                const int alone = roll( STACKS ); /* somebody is there always */
                for ( int i = 0; i < STACKS; ++i )
                    if ( i == alone || roll( 3 ) ) {
                        const int kind = roll( CREATURES );
                        a.army[i] = { static_cast<uint8_t>( kind ), static_cast<int16_t>( 1 + roll( 1 + 40000 / worthOf( kind ) % 3000 ) ) };
                    }
            }
            Battle b;
            const int kind = roll( CREATURES );
            Battle::Army one, two;
            one.hero = &h[0];
            one.computer = roll( 2 );
            if ( roll( 2 ) )
                two.hero = &h[1];
            else {
                two.kind = static_cast<uint8_t>( kind );
                two.many = 1 + roll( 40 );
            }
            if ( roll( 2 ) ) {
                two.keep.town = true;
                two.keep.walls = roll( 4 );
                two.keep.tavern = two.keep.walls && roll( 2 );
                two.keep.side = static_cast<uint8_t>( roll( 4 ) );
                two.keep.power = static_cast<uint8_t>( 5 + roll( 30 ) );
                two.keep.floors = static_cast<uint8_t>( roll( 5 ) );
            }
            if ( !roll( 8 ) )
                h[0].takes( static_cast<int>( std::find_if( RELIC, RELIC + RELICS, []( const Relic & r ) { return r.effect == FIRES; } ) - RELIC ) );
            b.open( one, two, 1 + static_cast<uint32_t>( n ) );
            sieges += b.siege();
            int wall[ROWS], thrown = 0, shot = 0, round = 0;
            for ( int i = 0; i < ROWS; ++i )
                wall[i] = b.wall( i );
            for ( int i = b.siege() ? 0 : roll( 4 ); i > 0; --i )
                b.block( roll( ROWS ) * COLS + 2 + roll( 3 ) );
            int many[MOST_UNITS], cell[MOST_UNITS], spell[MOST_UNITS], start[2] = {};
            for ( int i = 0; i < b.units(); ++i ) {
                many[i] = b.unit( i ).many;
                cell[i] = b.unit( i ).cell;
                spell[i] = NO_SPELL;
                start[b.unit( i ).side] += many[i];
                ++kinds[b.unit( i ).kind];
            }
            if ( !two.hero && start[1] != two.many ) {
                printf( "%d: %d monsters became %d\n", n, two.many, start[1] );
                ++wrong;
            }
            const auto bad = [&]( const char * const what, const int who ) {
                if ( ++wrong < 20 )
                    printf( "battle %d, round %d: %s, %s\n", n, b.rounds(), what, who < 0 ? "-" : b.unit( who ).breed().name );
            };
            const bool wild = !roll( 4 ); /* mine do whatever they may */
            for ( int turn = 0;; ++turn ) {
                s.n = 0;
                const int who = b.next( s );
                if ( who == Battle::OVER )
                    break;
                if ( b.rounds() > 400 ) {
                    ++stuck;
                    break;
                }
                if ( b.rounds() != round ) {
                    round = b.rounds();
                    thrown = shot = 0;
                }
                if ( who == Battle::FIRED ) {
                    for ( int i = 0; i < s.n; ++i ) {
                        const Beat & t = beats[i];
                        if ( t.what == Beat::STONE ) {
                            ++stones;
                            holes += !t.many;
                            if ( !b.siege() || ++thrown > 1 + ( h[0].gives( FIRES ) > 0 ) || wall[t.at] <= 0 || t.many >= wall[t.at] || ( t.at != 1 && t.at != 3 && ( wall[1] == 2 || wall[3] == 2 ) ) )
                                bad( "a stone that cannot be", t.at );
                            wall[t.at] = t.many;
                        }
                        else if ( t.what == Beat::BOLT ) {
                            ++bolts;
                            if ( !b.siege() || ++shot > 1 || b.unit( t.at ).side )
                                bad( "a bolt that cannot be", t.at );
                        }
                        else if ( t.what == Beat::HURT ) {
                            if ( t.n != 1 || t.hit[0].fell != ( t.hit[0].many < many[t.hit[0].who] ) )
                                bad( "the tower's dead do not agree", t.at );
                            many[t.hit[0].who] = t.hit[0].many;
                        }
                    }
                    for ( int i = 0; i < ROWS; ++i )
                        if ( wall[i] != b.wall( i ) )
                            bad( "another wall", -1 );
                    continue;
                }
                if ( who == Battle::FROZEN ) {
                    ++frozen;
                    continue;
                }
                if ( !b.unit( who ).able() )
                    bad( "acts though he cannot", who );
                for ( int i = 0; i < b.units(); ++i ) { /* a round may have ended some of them */
                    if ( b.unit( i ).spell != spell[i] && b.unit( i ).spell != NO_SPELL && b.unit( i ).many > 0 )
                        bad( "a spell out of nowhere", i );
                    spell[i] = b.unit( i ).spell;
                }
                const int side = b.unit( who ).side;
                Action a;
                const bool plays = wild && !b.computer( side );
                bool raging = b.rages( who, plays, a );
                if ( !raging ) {
                    Cast c = b.wish( side );
                    if ( c.spell != NO_SPELL && !b.canCast( side, c ) )
                        bad( SPELL[c.spell].name, c.at );
                    for ( int k = 0; plays && k < 40; ++k )
                        if ( const Cast w = { static_cast<uint8_t>( roll( SPELLS ) ), static_cast<int8_t>( roll( b.units() ) ), static_cast<int8_t>( roll( FIELD ) ) }; b.canAim( side, w ) )
                            c = w;
                    const int times = c.spell == NO_SPELL ? 0 : h[side].timesOf( c.spell ), known = h[side].spells;
                    if ( b.cast( side, c, s ) ) {
                        ++cast[c.spell];
                        if ( h[side].timesOf( c.spell ) != times - 1 || h[side].spells != known - ( times == 1 ) || !b.castDone( side ) || b.cast( side, c, s ) )
                            bad( "a spell not spent", who );
                        if ( b.winner() < 0 && b.unit( who ).many > 0 )
                            raging = b.rages( who, plays, a );
                    }
                }
                rages += raging;
                const bool alive = b.winner() < 0 && b.unit( who ).many > 0;
                if ( !raging && alive )
                    a = b.choose( who );
                if ( alive && !b.can( who, a ) )
                    bad( "the computer wants what is not allowed", who );
                if ( plays && !raging && alive ) {
                    const Action w = { static_cast<Action::What>( roll( 200 ) ? roll( 4 ) : 4 ), static_cast<int8_t>( roll( 3 ) ? roll( FIELD ) : -1 ), static_cast<int8_t>( roll( b.units() ) ) };
                    if ( b.can( who, w ) )
                        a = w;
                }
                b.act( who, a, s );
                longest = std::max( longest, s.n );
                if ( s.n >= Script::MOST )
                    bad( "the script is full", who );
                for ( int i = 0; i < s.n; ++i ) {
                    const Beat & t = beats[i];
                    if ( t.what == Beat::MAGIC )
                        for ( int k = 0; k < t.n; ++k )
                            spell[t.hit[k].who] = t.hit[k].many;
                    else if ( t.what == Beat::CALM )
                        spell[t.who] = NO_SPELL;
                    else if ( t.what == Beat::JUMP )
                        cell[t.who] = t.at;
                    if ( t.what == Beat::HURT ) {
                        if ( !t.n )
                            bad( "a blow that hits nobody", who );
                        for ( int k = 0; k < t.n; ++k ) {
                            if ( t.hit[k].fell != ( t.hit[k].many < many[t.hit[k].who] ) )
                                bad( "the dead do not agree", t.hit[k].who );
                            many[t.hit[k].who] = t.hit[k].many;
                            if ( spell[t.hit[k].who] == BLIND || spell[t.hit[k].who] == PARALYZE )
                                spell[t.hit[k].who] = NO_SPELL;
                        }
                        seconds += t.n > 1;
                    }
                    else if ( t.what == Beat::GROW ) {
                        many[t.who] = t.many;
                        ++grown;
                    }
                    else if ( t.what == Beat::WALK || t.what == Beat::FLY ) {
                        for ( int k = 0; k < t.n; ++k ) {
                            bool step = t.what == Beat::FLY;
                            for ( int d = 0; d < 6; ++d )
                                step = step || beside( cell[t.who], d ) == t.path[k];
                            if ( !step )
                                bad( "a step too long", t.who );
                            cell[t.who] = t.path[k];
                        }
                        if ( !t.n || ( t.what == Beat::WALK && t.n > ( spell[t.who] == HASTE ? 4 : spell[t.who] == SLOW ? 1 : b.unit( t.who ).breed().speed ) ) )
                            bad( "a way too long, or none", t.who );
                    }
                    else if ( t.what == Beat::SWING && b.dirOf( t.who, t.at ) < 0 )
                        bad( "strikes from afar", t.who );
                    else if ( t.what == Beat::SAY && ( ( *t.text && strlen( t.text ) < 5 ) || strlen( t.text ) > 95 ) )
                        bad( "a line that is too short or too long", t.who );
                    strikes += t.what == Beat::SWING;
                    shots += t.what == Beat::SHOT;
                    spells += t.what == Beat::MAGIC && t.good;
                    morale += t.what == Beat::MORALE;
                }
                uint64_t held = 0;
                for ( int i = 0; i < b.units(); ++i ) {
                    const Unit & u = b.unit( i );
                    if ( u.many != many[i] || u.cell != cell[i] )
                        bad( "the script tells another thing", i );
                    if ( u.many <= 0 )
                        continue;
                    if ( u.spell != spell[i] )
                        bad( "the script tells of another spell", i );
                    const uint64_t mine = uint64_t( 1 ) << u.cell | uint64_t( 1 ) << u.front();
                    if ( held & mine || u.front() / COLS != u.cell / COLS || u.top <= 0 || u.top > u.breed().health )
                        bad( "stands on another, or beyond the field", i );
                    held |= mine;
                    for ( int k = 0; k < ROWS; ++k )
                        if ( b.wall( k ) && mine >> ( k * COLS + WALL ) & 1 )
                            bad( "stands in the wall", i );
                }
            }
            if ( b.winner() == Battle::NOBODY_WINS )
                ++nobody;
            else if ( const int w = b.winner(); w >= 0 ) {
                ++wins[w];
                if ( b.experienceFor( w ) < 0 )
                    bad( "less than no experience", -1 );
            }
            fled += b.fled();
            rounds = std::max( rounds, b.rounds() );
        }
        int never = 0;
        for ( const int k : kinds )
            never += !k;
        printf( "spells:" );
        for ( int i = 0; i < SPELLS; ++i ) {
            if ( SPELL[i].fight )
                printf( " %s %d", SPELL[i].name, cast[i] );
            if ( SPELL[i].fight != ( cast[i] > 0 ) )
                printf( " (WRONG)" ), ++wrong;
        }
        if ( !stones || !holes || !bolts )
            printf( " (WRONG)" ), ++wrong;
        printf( "\n%d sieges, %d stones, %d holes in walls, %d bolts", sieges, stones, holes, bolts );
        printf( "\n%d times berserk, %d times all are dead\n", rages, nobody );
        printf( "%d battles, %d won by who attacks and %d by the other, %d without an end; at most %d rounds and %d beats\n"
                "%d strikes, %d of more than one, %d shots, %d spells, %d times ghosts grew, courage %d, panic %d, %d fled; %d creatures never came; %d wrong\n",
                battles, wins[0], wins[1], stuck, rounds, longest, strikes, seconds, shots, spells, grown, morale, frozen, fled, never, wrong );
    }

    /* the hero's screen and the meeting: the mouse and the keys do what they like. Nobody and nothing is lost but what is dismissed,
       and the screen is what all() would draw. SHOTS: a few pictures instead */
    void papers( const h1::Agg & a, const char * const name, const int turns, const uint32_t from, const char * const shots )
    {
        using namespace h1;
        Map m;
        World w;
        static uint8_t screen[Show::W * Show::H], band[Show::VIEW * Show::BAND], was[sizeof screen];
        if ( !m.open( name ) ) {
            printf( "WRONG: %s: %s\n", name, h3::lastError ), ++wrong;
            return;
        }
        uint32_t seed = from * 7919 + 17;
        const auto roll = [&seed]( const int n ) {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        int opened = 0, met = 0, compared = 0, gone = 0, left = 0, items[160] = {};
        size_t before = 0;
        double slowest = 0;
        for ( int turn = 0; turn < turns; ++turn ) {
            m.begin( from + static_cast<uint32_t>( turn ) );
            if ( !w.open( m ) || w.heroes() < 2 )
                return static_cast<void>( printf( "%s: no two heroes\n", name ) );
            uint64_t many[CREATURES] = {}, things[RELICS] = {};
            for ( int i = 0; i < 2; ++i ) {
                Hero & h = w.papers( i );
                h.owner = 0;
                h.id = static_cast<uint8_t>( i + roll( HEROES / 2 ) * 2 );
                h.side = static_cast<uint8_t>( roll( 4 ) );
                h.book = roll( 2 );
                h.spells = 0;
                h.skill[KNOWS] = static_cast<uint8_t>( 1 + roll( 9 ) );
                for ( int k = h.book ? roll( 30 ) : 0; k > 0; --k )
                    h.learn( roll( SPELLS ) );
                h.blessed = static_cast<uint8_t>( roll( 128 ) );
                h.experience = roll( 1500000 ) >> roll( 12 );
                h.relics = 0;
                for ( int k = roll( BAG + 1 ); k > 0; --k )
                    h.takes( roll( 3 ) ? 4 + roll( RELICS - 4 ) : 8 + roll( 5 ) );
                const int alone = roll( STACKS );
                for ( int k = 0; k < STACKS; ++k ) {
                    h.army[k] = { static_cast<uint8_t>( k * 5 + roll( 5 ) ), static_cast<int16_t>( k == alone || roll( 2 ) ? 1 + roll( roll( 4 ) ? 90 : 30000 ) : 0 ) };
                    many[h.army[k].kind] += h.army[k].many;
                }
                for ( int k = 0; k < h.relics; ++k )
                    ++things[h.bag[k]];
            }
            const int heroes = w.heroes();
            for ( uint8_t & p : was )
                p = static_cast<uint8_t>( roll( 256 ) );
            memcpy( screen, was, sizeof was );
            Papers p;
            const bool meets = roll( 3 );
            if ( !turn )
                before = memoryNow;
            const double t = now();
            if ( meets ? !p.meet( a, w, 0, 1, screen, band, sizeof band ) : !p.open( a, w, roll( 2 ), screen, band, sizeof band ) ) {
                printf( "WRONG: %s: no window: %s\n", name, h3::lastError ), ++wrong;
                return;
            }
            slowest = std::max( slowest, now() - t );
            ++( meets ? met : opened );
            bool open = true, dismissed = false;
            int x = 300, y = 200;
            bool held = false, asks = false;
            for ( int step = 0; step < 400 && open; ++step ) {
                int target = 0; /* something that can be met now */
                for ( int k = 0; k < 60; ++k ) {
                    target = roll( 148 );
                    if ( const Box b = p.boxOf( target ); !b.empty() && p.at( ( b.x0 + b.x1 ) / 2, ( b.y0 + b.y1 ) / 2 ) == target )
                        break;
                }
                const auto question = [&p] {
                    const Box yes = p.boxOf( 0 );
                    return p.at( ( yes.x0 + yes.x1 ) / 2, ( yes.y0 + yes.y1 ) / 2 ) == 0;
                };
                bool asked = question();
                if ( const Box b = p.boxOf( target ); !held && !asks && roll( 8 ) && !b.empty() && ( ( target != 50 && target != 100 ) || !roll( 5 ) ) ) {
                    x = ( b.x0 + b.x1 ) / 2;
                    y = ( b.y0 + b.y1 ) / 2;
                }
                else if ( !roll( 6 ) ) {
                    x = roll( 640 );
                    y = roll( 480 );
                }
                const int there = p.at( x, y );
                const bool click = !held && !asks && roll( 3 ), ask = !click && !held && !asks && !roll( 4 );
                held = click || ( held && !roll( 2 ) );
                asks = ask || ( asks && roll( 2 ) );
                if ( click && there >= 0 )
                    ++items[there];
                open = p.mouse( x, y, click, held, ask, asks, roll( 2 ) );
                asked = asked || ( open && question() );
                if ( open && !roll( 12 ) && !held && !asks )
                    open = p.key( static_cast<uint8_t>( "\x01\x01\x02\x03\x04 5 08\rYN\x1b"[roll( 14 )] ) );
                if ( open )
                    p.step( static_cast<uint32_t>( step * 40 ) );
                uint64_t now_[CREATURES] = {}, have[RELICS] = {};
                bool less = false;
                for ( int i = 0; i < w.heroes() && w.heroes() == heroes && i < 2; ++i ) {
                    const Hero & h = w.hero( i );
                    if ( !h.stacks() || h.relics > h.space() )
                        printf( "WRONG: %s, turn %d: a hero with %d stacks, %d artifacts\n", name, turn, h.stacks(), h.relics ), ++wrong;
                    for ( const Stack & k : h.army )
                        now_[k.kind] += std::max<int>( k.many, 0 );
                    for ( int k = 0; k < h.relics; ++k )
                        ++have[h.bag[k]];
                }
                if ( w.heroes() != heroes ) {
                    if ( !asked || open )
                        printf( "WRONG: %s, turn %d: a hero is gone, unasked\n", name, turn ), ++wrong;
                    dismissed = true;
                    break;
                }
                for ( int k = 0; k < CREATURES; ++k ) {
                    less = less || now_[k] < many[k];
                    if ( now_[k] > many[k] || ( now_[k] < many[k] && !asked ) )
                        printf( "WRONG: %s, turn %d, step %d: %s: %d became %d\n", name, turn, step, BREED[k].names, static_cast<int>( many[k] ), static_cast<int>( now_[k] ) ), ++wrong;
                }
                if ( memcmp( have, things, sizeof have ) )
                    printf( "WRONG: %s, turn %d, step %d: other artifacts\n", name, turn, step ), ++wrong;
                left += less;
                memcpy( many, now_, sizeof many );
                if ( open && !roll( 10 ) ) {
                    static uint8_t seen[sizeof screen];
                    memcpy( seen, screen, sizeof seen );
                    p.all();
                    ++compared;
                    if ( memcmp( seen, screen, sizeof seen ) ) {
                        size_t i = 0;
                        while ( seen[i] == screen[i] )
                            ++i;
                        printf( "WRONG: %s, turn %d, step %d: another picture, first at %zu, %zu\n", name, turn, step, i % 640, i / 640 ), ++wrong;
                    }
                }
                if ( shots && open && !roll( 12 ) ) {
                    char file[200];
                    snprintf( file, sizeof file, "%s%03d.ppm", shots, turn * 40 + step / 10 );
                    save( file, screen, Show::W, Show::H );
                }
            }
            gone += dismissed;
            p.close();
            if ( memcmp( screen, was, sizeof was ) )
                printf( "WRONG: %s, turn %d: what was on the screen is not back\n", name, turn ), ++wrong;
            w.close();
            if ( !turn )
                before = memoryNow;
            else if ( memoryNow != before )
                printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong, before = memoryNow;
        }
        int never = 0;
        for ( const int i : { 0, 1, 10, 11, 20, 21, 22, 23, 30, 31, 32, 33, 34, 40, 41, 42, 43, 50, 51, 52, 53, 54, 56, 60, 70, 100, 102, 103, 110, 115, 120, 134 } )
            if ( !items[i] ) {
                printf( " %d never clicked;", i );
                ++never;
            }
        printf( "%s: %d screens, %d meetings, %.1f ms at worst; compared %d, %d heroes and %d stacks dismissed, %d never; %d wrong\n", name, opened, met, slowest, compared, gone, left, never, wrong );
    }

    /* magic on the map: as papers() above */
    void magic( const h1::Agg & a, const char * const name, const int turns, const uint32_t from, const char * const shots )
    {
        using namespace h1;
        Map m;
        World w;
        View v;
        Show s;
        static uint8_t screen[Show::W * Show::H], band[Show::VIEW * Show::BAND], was[sizeof screen];
        if ( !m.open( name ) ) {
            printf( "WRONG: %s: %s\n", name, h3::lastError ), ++wrong;
            return;
        }
        uint32_t seed = from * 7919 + 17;
        const auto roll = [&seed]( const int n ) {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        m.begin( from );
        if ( !w.open( m ) || !v.open( a, m ) || !s.open( a, v, m, w, screen, band ) || w.chosen < 0 )
            return static_cast<void>( printf( "%s: no hero\n", name ) );
        int opened = 0, compared = 0, cast[SPELLS] = {}, gates = 0, doors = 0, tired = 0, failed = 0, items[64] = {}, stoned = 0, holes = 0, ultimates = 0;
        double slowest = 0;
        size_t before = 0;
        const auto bad = [&]( const char * const what, const int x, const int y ) {
            if ( ++wrong < 20 )
                printf( "WRONG: %s: %s, %d, %d\n", name, what, x, y );
        };
        for ( int turn = 0; turn < turns; ++turn ) {
            Hero & h = w.papers( w.chosen );
            h.book = roll( 9 );
            h.skill[KNOWS] = static_cast<uint8_t>( 1 + roll( 4 ) );
            for ( int k = roll( 2 ) * 20; k > 0; --k )
                h.learn( roll( SPELLS ) );
            h.left = static_cast<int16_t>( roll( 4 ) ? 5 + roll( 60 ) : 0 );
            w.lifted = !roll( 3 );
            /* to an obelisk now and then, as one walks there */
            int stones[SIZE], n = 0;
            for ( int i = 0; i < SIZE * SIZE && n < SIZE; ++i )
                if ( m.at( i / SIZE, i % SIZE ).kind == AN_OBELISK )
                    stones[n++] = i;
            if ( const int k = n && !h.sails() && !roll( 3 ) ? stones[roll( n )] : -1; k >= 0 )
                for ( int d = 0; d < 8; ++d ) {
                    const int bx = k / SIZE - World::DX[d], by = k % SIZE - World::DY[d], was_ = w.piecesOf( w.me ), sx = h.x, sy = h.y;
                    if ( !Map::in( bx, by ) || m.ground( bx, by ) == WATERY || w.heroAt( bx, by ) >= 0 || m.at( bx, by ).second & BLOCKED || m.at( bx, by ).kind >= 128 || !w.open( bx, by, d ) || w.guard( bx, by ) >= 0 || w.guard( k / SIZE, k % SIZE ) >= 0 )
                        continue;
                    h.x = static_cast<uint8_t>( bx );
                    h.y = static_cast<uint8_t>( by );
                    h.left = 100;
                    w.lifted = true;
                    if ( !w.plan( k / SIZE, k % SIZE ) || !w.go( 0 ) ) {
                        bad( "no way to an obelisk", bx, by );
                        break;
                    }
                    World::Event e = World::NOTHING;
                    for ( uint32_t t = 0; e == World::NOTHING && t < 9000; t += 50 )
                        e = w.walk( t );
                    if ( e != World::TOLD )
                        bad( "an obelisk says nothing", bx, by );
                    w.answer( true );
                    while ( ( e = w.next() ) != World::STOPPED && e != World::NOTHING )
                        ;
                    if ( w.puzzled >= 0 ? w.puzzled != was_ || w.piecesOf( w.me ) < was_ : w.piecesOf( w.me ) != was_ )
                        bad( "the pieces", was_, w.piecesOf( w.me ) );
                    stoned += w.puzzled >= 0;
                    if ( h.x == k / SIZE && h.y == k % SIZE ) { /* back: nobody stays there */
                        h.x = static_cast<uint8_t>( sx );
                        h.y = static_cast<uint8_t>( sy );
                    }
                    break;
                }
            if ( w.buried() < 0 )
                bad( "nothing lies in the ground", turn, 0 );
            else if ( w.heroAt( w.buried() / SIZE, w.buried() % SIZE ) < 0 && !roll( 8 ) && !h.sails() ) {
                h.x = static_cast<uint8_t>( w.buried() / SIZE );
                h.y = static_cast<uint8_t>( w.buried() % SIZE );
            }
            else if ( const int x = roll( SIZE ), y = roll( SIZE ); !h.sails() && roll( 2 ) && m.ground( x, y ) != WATERY && m.at( x, y ).kind < 128 && !( m.at( x, y ).second & BLOCKED ) && w.heroAt( x, y ) < 0 ) {
                h.x = static_cast<uint8_t>( x );
                h.y = static_cast<uint8_t>( y );
            }
            if ( roll( 3 ) )
                h.left = static_cast<int16_t>( w.mostOf( h ) );
            const auto way = static_cast<Sorcery::Way>( w.puzzled >= 0 ? Sorcery::PUZZLE_FIRST : w.advised ? Sorcery::SEER_FIRST : roll( Sorcery::WAYS ) );
            w.tell( v.scene );
            Box d;
            while ( w.dirty( d ) )
                ;
            s.go( h.x * TILE - Show::VIEW / 2, h.y * TILE - Show::VIEW / 2 );
            s.all();
            memcpy( was, screen, sizeof was );
            before = turn ? before : memoryNow;
            const auto hole = [&]( const Hero & h, const int sx, const int sy, const int left, const int bag, const Cell & stood ) {
                const Cell & c = m.at( sx, sy );
                if ( !memcmp( &stood, &c, sizeof c ) )
                    return false;
                ++holes;
                const bool there = !ultimates && w.buried() == sx * SIZE + sy;
                ultimates += there;
                if ( left < w.mostOf( h ) || h.left || stood.sprite1 != NO_SPRITE || stood.sprite2 != NO_SPRITE || m.ground( sx, sy ) == WATERY || h.relics != bag + there || ( there && h.bag[bag] >= ULTIMATES ) )
                    bad( "the digging", sx, sy );
                return true;
            };
            const int left0 = h.left, bag0 = h.relics;
            const Cell stood0 = m.at( h.x, h.y );
            Sorcery p;
            const double t = now();
            if ( !p.open( a, w, m, v, way, screen, band, sizeof band ) ) {
                bad( "no window", turn, 0 );
                return;
            }
            slowest = std::max( slowest, now() - t );
            ++opened;
            hole( h, h.x, h.y, left0, bag0, stood0 );
            bool open = true, held = false, asks = false, jumps = false;
            int x = 300, y = 200;
            uint32_t ms = 0;
            for ( int step = 0; step < 300 && open; ++step ) {
                const int sx = h.x, sy = h.y, left = h.left, known = h.spells, bag = h.relics;
                const Cell stood = m.at( h.x, h.y );
                int times[SPELLS], now_[SPELLS];
                for ( int i = 0; i < SPELLS; ++i )
                    times[i] = h.timesOf( i );
                int target = 0;
                for ( int k = 0; k < 60; ++k ) {
                    target = roll( 39 );
                    if ( const Box b = p.boxOf( target ); !b.empty() && p.at( ( b.x0 + b.x1 ) / 2, ( b.y0 + b.y1 ) / 2 ) == target )
                        break;
                }
                if ( const Box b = p.boxOf( target ); !held && !asks && roll( 8 ) && !b.empty() && ( target < 20 || target > 30 || !roll( 4 ) ) ) {
                    x = ( b.x0 + b.x1 ) / 2;
                    y = ( b.y0 + b.y1 ) / 2;
                }
                else if ( !roll( 6 ) ) {
                    x = roll( 640 );
                    y = roll( 480 );
                }
                const bool click = !held && !asks && roll( 3 ), ask = !click && !held && !asks && !roll( p.choosing() ? 40 : 6 );
                held = click || ( held && !roll( 2 ) );
                asks = ask || ( asks && roll( 2 ) );
                if ( const int i = click ? p.at( x, y ) : -1; i >= 0 )
                    ++items[i];
                if ( p.choosing() && roll( 2 ) ) {
                    const int cx = roll( SIZE ), cy = roll( SIZE );
                    const bool may = !( m.at( cx, cy ).second & BLOCKED ) && m.at( cx, cy ).kind < 128 && w.heroAt( cx, cy ) < 0, land = m.ground( cx, cy ) != WATERY;
                    open = p.door( cx, cy );
                    jumps = may && land;
                    if ( may != ( h.timesOf( DIMENSION_DOOR ) != times[DIMENSION_DOOR] ) || open == jumps || ( jumps && ( h.x != cx || h.y != cy ) ) )
                        bad( "the door", cx, cy );
                    doors += jumps;
                }
                else
                    open = p.mouse( x, y, click, held, ask, asks );
                if ( open && !roll( 12 ) && !held && !asks )
                    open = p.key( static_cast<uint8_t>( "\x03\x04 CM\r\x1b"[roll( 7 )] ) );
                p.step( ms += 40 );
                int spent = 0, which = -1;
                for ( int i = 0; i < SPELLS; ++i )
                    if ( now_[i] = h.timesOf( i ); now_[i] != times[i] && ( which < 0 || i == TOWN_GATE || i == DIMENSION_DOOR ) )
                        which = i;
                if ( which == TOWN_GATE || ( which < 0 && ( h.x != sx || h.y != sy ) ) ) { /* the guild may give it back */
                    const int at = w.heroAt( h.x, h.y );
                    bool mine = false;
                    for ( int i = 0; i < m.towns; ++i )
                        mine = mine || ( m.town[i].x == h.x && m.town[i].y == h.y && w.ownerOf( m.town[i] ) == h.owner );
                    if ( !mine || at != w.chosen || ( h.x == sx && h.y == sy ) )
                        bad( "the gate", h.x, h.y );
                    ++gates;
                    jumps = true;
                    which = TOWN_GATE;
                }
                else
                    for ( int i = 0; i < SPELLS; ++i )
                        spent += times[i] - now_[i];
                if ( spent > 1 || ( which >= 0 && SPELL[which].fight && which != TOWN_GATE && !jumps ) || known - h.spells > 1 )
                    bad( "too much is spent", spent, which );
                if ( which >= 0 )
                    ++cast[which];
                if ( hole( h, sx, sy, left, bag, stood ) )
                    ;
                else if ( h.left != left ) {
                    if ( h.left != std::max( left - 12, 0 ) )
                        bad( "his movement", left, h.left );
                    ++tired;
                }
                if ( which != TOWN_GATE && which != DIMENSION_DOOR && ( h.x != sx || h.y != sy ) )
                    bad( "he is elsewhere", which, turn );
                failed += *w.tale.text && which < 0 && h.left != left;
                if ( open && !roll( 10 ) ) {
                    static uint8_t seen[sizeof screen];
                    memcpy( seen, screen, sizeof seen );
                    p.all();
                    ++compared;
                    if ( memcmp( seen, screen, sizeof seen ) ) {
                        size_t i = 0;
                        while ( seen[i] == screen[i] )
                            ++i;
                        bad( "another picture", static_cast<int>( i % 640 ), static_cast<int>( i / 640 ) );
                    }
                }
                if ( shots && open && !roll( 10 ) ) {
                    char file[200];
                    snprintf( file, sizeof file, "%s%03d.ppm", shots, turn * 10 + step / 30 );
                    save( file, screen, Show::W, Show::H );
                }
            }
            p.close();
            if ( memcmp( screen, was, sizeof was ) )
                bad( "what was on the screen is not back", turn, 0 );
            const World::Event e = w.next();
            if ( ( e == World::MOVED ) != jumps )
                bad( "he has moved, or not", e, jumps );
            if ( !turn )
                before = memoryNow;
            else if ( memoryNow != before )
                bad( "bytes are left", static_cast<int>( memoryNow - before ), turn ), before = memoryNow;
        }
        printf( "%s: %d windows, %.1f ms at worst; compared %d; %d gates, %d doors, %d times tired, %d failed, %d obelisks of %d, %d holes, %d ultimate; cast:", strrchr( name, '/' ) + 1, opened, slowest, compared, gates, doors, tired, failed, stoned, w.obelisks(), holes, ultimates );
        for ( int i = 0; i < SPELLS; ++i )
            if ( cast[i] )
                printf( " %s %d", SPELL[i].name, cast[i] );
        printf( "; clicked:" );
        for ( int i = 0; i < 64; ++i )
            if ( items[i] )
                printf( " %d", i );
        printf( "\n" );
    }

    /* towns: as papers() above */
    void town( const h1::Agg & a, const char * const name, const int turns, const uint32_t from, const char * const shots )
    {
        using namespace h1;
        Map m;
        World w;
        static uint8_t screen[Show::W * Show::H + 640], band[Show::VIEW * Show::BAND + 64];
        memset( screen + Show::W * Show::H, 0xA5, 640 );
        memset( band + Show::VIEW * Show::BAND, 0xA5, 64 );
        if ( !m.open( name ) ) {
            printf( "WRONG: %s: %s\n", name, h3::lastError ), ++wrong;
            return;
        }
        uint32_t seed = from * 7919 + 17;
        const auto roll = [&seed]( const int n ) {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        int visits = 0, compared = 0, built = 0, ships = 0, hired = 0, recruits = 0, books = 0, dismissed = 0, items[160] = {}, shot = 0;
        size_t before = 0;
        double slowest = 0, longest = 0;
        uint32_t ms = 1000;
        for ( int turn = 0; turn < turns; ++turn ) {
            m.begin( from + static_cast<uint32_t>( turn ) );
            for ( int i = 0; i < m.towns; ++i ) {
                m.town[i].side = static_cast<uint8_t>( roll( 4 ) );
                m.town[i].castle = roll( 4 );
            }
            if ( !w.open( m ) )
                return static_cast<void>( printf( "WRONG: %s: %s\n", name, h3::lastError ) );
            int which[TOWNS], owned = 0;
            for ( int i = 0; i < m.towns; ++i )
                if ( w.ownerOf( m.town[i] ) >= 0 )
                    which[owned++] = i;
            if ( !owned )
                return static_cast<void>( printf( "%s: no town of anybody\n", name ) );
            const int t = which[roll( owned )], owner = w.ownerOf( m.town[t] ), side = m.town[t].side;
            w.me = owner;
            const bool rich = roll( 3 );
            for ( int visit = 0; visit < 6; ++visit ) {
                for ( int k = 0; k < STUFFS; ++k )
                    const_cast<Kingdom &>( w.kingdom( owner ) ).funds[k] = rich ? 100 + roll( k == GOLD ? 60000 : 90 ) : roll( k == GOLD ? 3000 : 12 );
                if ( w.heroes() && w.heroAt( m.town[t].x, m.town[t].y ) < 0 && roll( 2 ) ) {
                    Hero & h = w.papers( 0 );
                    h.x = m.town[t].x;
                    h.y = m.town[t].y;
                    h.owner = static_cast<uint8_t>( owner );
                    h.book = roll( 2 );
                    if ( roll( 4 ) == 0 )
                        while ( h.relics < BAG && h.takes( 4 + roll( 20 ) ) )
                            ;
                }
                Papers p;
                Street s;
                if ( !turn && !visit )
                    before = memoryNow;
                double clock = now();
                if ( !s.open( a, w, m, t, p, screen, band, Show::VIEW * Show::BAND ) ) {
                    printf( "WRONG: %s: no town: %s\n", name, h3::lastError ), ++wrong;
                    return;
                }
                slowest = std::max( slowest, now() - clock );
                ++visits;
                bool open = true, held = false, asks = false;
                int x = 300, y = 200;
                struct Sum
                {
                    int64_t many[CREATURES], waits[TIERS];
                    int32_t funds[STUFFS];
                    int heroes, floors, built, ships;
                    bool book, busy;
                };
                const auto count = [&]( Sum & to ) {
                    to = {};
                    const int who = w.heroAt( m.town[t].x, m.town[t].y );
                    for ( const Stack & k : w.guard( t ).army )
                        to.many[k.kind] += std::max<int>( k.many, 0 );
                    for ( int i = 0; i < STACKS && who >= 0; ++i )
                        to.many[w.hero( who ).army[i].kind] += std::max<int>( w.hero( who ).army[i].many, 0 );
                    for ( int i = 0; i < TIERS; ++i )
                        to.waits[i] = w.burg( t ).many[i];
                    memcpy( to.funds, w.kingdom( owner ).funds, sizeof to.funds );
                    to.heroes = w.heroes();
                    for ( int i = 0; i < SHIPS; ++i )
                        to.ships += w.ship( i ).is;
                    to.floors = w.burg( t ).floors;
                    to.built = w.burg( t ).built;
                    to.busy = w.burg( t ).busy;
                    to.book = who >= 0 && w.hero( who ).book;
                };
                Sum was;
                count( was );
                for ( int step = 0; step < 300 && open; ++step ) {
                    int32_t costs[BUILDINGS][STUFFS];
                    for ( int k = 0; k < BUILDINGS; ++k )
                        w.costOf( t, k, costs[k] );
                    int target = 0;
                    for ( int k = 0; k < 60 && !p.isOpen(); ++k ) {
                        target = roll( 132 );
                        if ( const Box b = s.boxOf( target ); !b.empty() && ( target >= 120 || s.at( ( b.x0 + b.x1 ) / 2, ( b.y0 + b.y1 ) / 2 ) == target ) )
                            break;
                    }
                    for ( const int k : { 45, 46, 71 } ) /* seldom met by chance: a hero to hire */
                        if ( const Box b = s.boxOf( k ); !b.empty() && !p.isOpen() && !roll( 6 ) && s.at( b.x0 + 9, b.y0 + 9 ) == k )
                            target = k;
                    const auto question = [&s] {
                        const Box yes = s.boxOf( 0 );
                        return !yes.empty() && s.at( ( yes.x0 + yes.x1 ) / 2, ( yes.y0 + yes.y1 ) / 2 ) == 0;
                    };
                    bool asked = question() || p.isOpen();
                    if ( p.isOpen() ) {
                        const Box b = p.boxOf( roll( 148 ) );
                        if ( !held && !b.empty() )
                            x = ( b.x0 + b.x1 ) / 2, y = ( b.y0 + b.y1 ) / 2;
                    }
                    else if ( const Box b = s.boxOf( target ); !held && !asks && roll( 8 ) && !b.empty() && ( target != 100 || !roll( 6 ) ) )
                        x = target >= 120 ? b.x0 + roll( b.x1 - b.x0 ) : ( b.x0 + b.x1 ) / 2, y = target >= 120 ? b.y0 + roll( b.y1 - b.y0 ) : ( b.y0 + b.y1 ) / 2;
                    else if ( !roll( 6 ) )
                        x = roll( 640 ), y = roll( 480 );
                    const int there = p.isOpen() ? -1 : s.at( x, y );
                    const bool click = !held && !asks && roll( 3 ), ask = !click && !held && !asks && !roll( 4 );
                    held = click || ( held && !roll( 2 ) );
                    asks = ask || ( asks && roll( 2 ) );
                    if ( click && there >= 0 )
                        ++items[there];
                    ms += 40;
                    clock = now();
                    s.step( ms );
                    open = s.mouse( x, y, click, held, ask, asks, roll( 2 ) );
                    asked = asked || ( open && question() );
                    if ( open && !roll( 12 ) && !held && !asks )
                        open = s.key( static_cast<uint8_t>( "\x01\x01\x02\x03\x04 5 08\rYNM\x1b\r"[roll( 16 )] ) );
                    longest = std::max( longest, now() - clock );
                    Sum is;
                    count( is );
                    const auto bad = [&]( const char * const what, const int64_t one, const int64_t two ) {
                        if ( ++wrong < 30 )
                            printf( "WRONG: %s, turn %d, visit %d, step %d: %s: %d, %d\n", name, turn, visit, step, what, static_cast<int>( one ), static_cast<int>( two ) );
                    };
                    /* what it should have cost */
                    int32_t cost[STUFFS] = {};
                    const bool more = is.built != was.built || is.floors != was.floors, hero = is.heroes > was.heroes;
                    if ( more ) {
                        int what = GUILD;
                        for ( int k = 0; k < BUILDINGS; ++k )
                            if ( ( is.built ^ was.built ) >> k & 1 )
                                what = k;
                        memcpy( cost, costs[what], sizeof cost );
                        if ( was.busy || !is.busy || ( is.built & was.built ) != was.built )
                            bad( "a building", was.built, is.built );
                        ++built;
                    }
                    for ( int i = 0; i < TIERS; ++i ) {
                        const int kind = breedOf( side, i );
                        const int64_t gone = was.waits[i] - is.waits[i];
                        if ( gone > 0 ) {
                            cost[GOLD] += static_cast<int32_t>( gone ) * TRADE[kind].gold;
                            if ( TRADE[kind].rare )
                                cost[TRADE[kind].rare - 1] += static_cast<int32_t>( gone );
                            if ( is.many[kind] != was.many[kind] + gone )
                                bad( "they have not come", gone, is.many[kind] - was.many[kind] );
                            was.many[kind] += gone;
                            hired += static_cast<int>( gone );
                        }
                        else if ( gone && !more )
                            bad( "more to hire from nowhere", i, gone );
                    }
                    if ( hero ) {
                        cost[GOLD] += World::HERO_COSTS;
                        ++recruits;
                    }
                    else if ( is.book && !was.book ) {
                        cost[GOLD] += World::BOOK_COSTS;
                        ++books;
                    }
                    if ( is.ships != was.ships ) {
                        cost[GOLD] += World::SHIP_GOLD;
                        cost[WOOD] += World::SHIP_WOOD;
                        if ( is.ships != was.ships + 1 || !w.burg( t ).has( DOCK ) || w.shipAt( m.town[t].x - 1, m.town[t].y + 1 ) < 0 )
                            bad( "a ship", was.ships, is.ships );
                        ++ships;
                    }
                    for ( int i = 0; i < STUFFS; ++i )
                        if ( is.funds[i] != was.funds[i] - cost[i] || is.funds[i] < 0 )
                            bad( "the price", i, was.funds[i] - is.funds[i] );
                    for ( int i = 0; i < CREATURES && !hero; ++i )
                        if ( is.many[i] != was.many[i] ) {
                            if ( is.many[i] > was.many[i] || !asked )
                                bad( BREED[i].names, was.many[i], is.many[i] );
                            ++dismissed;
                        }
                    if ( const int who = w.heroAt( m.town[t].x, m.town[t].y ); who >= 0 && !w.hero( who ).stacks() )
                        bad( "a hero without an army", who, 0 );
                    was = is;
                    if ( open && s.still() && !roll( 10 ) ) {
                        static uint8_t seen[Show::W * Show::H];
                        memcpy( seen, screen, sizeof seen );
                        s.all();
                        ++compared;
                        if ( memcmp( seen, screen, sizeof seen ) ) {
                            size_t i = 0, last = sizeof seen - 1;
                            while ( seen[i] == screen[i] )
                                ++i;
                            while ( seen[last] == screen[last] )
                                --last;
                            printf( "  %zu %zu to %zu %zu, papers %d, clicked %d\n", i % 640, i / 640, last % 640, last / 640, p.isOpen(), there );
                            if ( shots && shot < 90 ) {
                                char file[200];
                                snprintf( file, sizeof file, "%swrong%d.ppm", shots, shot++ );
                                save( file, seen, Show::W, Show::H );
                                snprintf( file, sizeof file, "%swrong%d.ppm", shots, shot++ );
                                save( file, screen, Show::W, Show::H );
                            }
                            bad( "another picture", static_cast<int64_t>( i % 640 ), static_cast<int64_t>( i / 640 ) );
                        }
                    }
                    if ( shots && shot < 60 && open && s.still() && step % 60 == 59 ) {
                        char file[200];
                        snprintf( file, sizeof file, "%s%03d.ppm", shots, shot++ );
                        save( file, screen, Show::W, Show::H );
                    }
                }
                p.close();
                s.close();
                if ( memoryNow > before + 4096 && !turn && !visit )
                    printf( "WRONG: %s: %zu bytes are left\n", name, memoryNow - before ), ++wrong;
                w.endDay();
            }
            const size_t with = memoryNow;
            w.close();
            if ( !turn )
                before = memoryNow;
            else if ( memoryNow != before )
                printf( "WRONG: %s: %zu bytes are left of %zu\n", name, memoryNow - before, with ), ++wrong, before = memoryNow;
        }
        for ( const uint8_t * p = screen + Show::W * Show::H; p < screen + sizeof screen; ++p )
            wrong += *p != 0xA5;
        for ( const uint8_t * p = band + Show::VIEW * Show::BAND; p < band + sizeof band; ++p )
            wrong += *p != 0xA5;
        printf( "%s: %d visits, %d built, %d hired, %d heroes, %d books, %d ships, %d stacks dismissed; compared %d; opened in %.1f ms, a step %.1f at worst; clicked:", strrchr( name, '/' ) + 1, visits, built, hired, recruits, books, ships, dismissed, compared, slowest,
                longest );
        for ( int i = 0; i < 132; ++i )
            if ( items[i] )
                printf( " %d", i );
        printf( "\n" );
    }

    /* two armies and a place, all by the seed */
    struct Fight
    {
        h1::Hero hero[2] = {};
        h1::Battle battle;
        h1::Arena arena;
        std::vector<uint8_t> screen = std::vector<uint8_t>( h1::Arena::W * h1::Arena::H ), band = std::vector<uint8_t>( h1::Show::VIEW * h1::Show::BAND );
        uint32_t seed;
        int roll( const int n )
        {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        }
        bool open( const h1::Agg & a, const uint32_t from )
        {
            using namespace h1;
            seed = from * 7919 + 17;
            for ( Hero & h : hero ) {
                h.id = static_cast<uint8_t>( roll( HEROES ) );
                h.side = static_cast<uint8_t>( roll( 4 ) );
                h.owner = static_cast<uint8_t>( roll( 4 ) );
                for ( uint8_t & k : h.skill )
                    k = static_cast<uint8_t>( roll( 5 ) );
                h.spells = 0;
                h.book = roll( 4 );
                for ( int k = h.book ? roll( 25 ) : 0; k > 0; --k )
                    h.learn( roll( SPELLS ) );
                const int alone = roll( STACKS );
                for ( int i = 0; i < STACKS; ++i )
                    if ( i == alone || roll( 3 ) ) {
                        const int kind = roll( CREATURES );
                        h.army[i] = { static_cast<uint8_t>( kind ), static_cast<int16_t>( 1 + roll( 1 + 20000 / worthOf( kind ) % 400 ) ) };
                    }
            }
            Battle::Army one, two;
            one.hero = &hero[0];
            two.computer = true;
            two.hero = roll( 2 ) ? &hero[1] : nullptr;
            two.kind = static_cast<uint8_t>( roll( CREATURES ) );
            two.many = 1 + roll( 30 );
            two.keep.walls = two.keep.town = from % 2;
            two.keep.side = static_cast<uint8_t>( from / 2 % 4 );
            two.keep.power = static_cast<uint8_t>( 5 + roll( 30 ) );
            if ( from % 3 == 0 ) { /* the computer attacks: somebody plays the right side, a garrison perhaps */
                one.computer = true;
                one.flees = roll( 2 );
                two.computer = false;
                if ( !two.hero )
                    two.guards = hero[1].army;
            }
            one.purse = two.purse = from % 5 ? 50000 : 0;
            battle.open( one, two, from );
            Arena::Field f;
            f.ground = static_cast<uint8_t>( roll( 7 ) );
            f.woods = roll( 2 );
            if ( arena.open( a, battle, f, from, screen.data(), band.data(), static_cast<int>( band.size() ) ) )
                return true;
            printf( "WRONG: battle %u: %s\n", from, h3::lastError ), ++wrong;
            return false;
        }
    };

    void battleShot( const h1::Agg & a, const char * const out, const int ms, const uint32_t seed, const int x, const int y, const char * keys )
    {
        static Fight f;
        if ( !f.open( a, seed ) )
            return;
        f.arena.all();
        f.arena.automatic = keys && *keys == 'A'; /* from the beginning */
        keys += f.arena.automatic;
        for ( int t = 1; t < ms; t += 16 )
            f.arena.step( static_cast<uint32_t>( t ) );
        for ( const char * k = keys; k && *k; ++k )
            f.arena.key( static_cast<uint8_t>( *k == '.' ? 13 : *k ) );
        for ( int t = 0; t < 64; t += 16 )
            f.arena.step( static_cast<uint32_t>( ms + t ) );
        printf( "pointer %d\n", f.arena.pointer( x, y ) );
        save( out, f.screen.data(), h1::Arena::W, h1::Arena::H );
    }

    /* the mouse and the keys do what they like; what is on the screen is what all() would draw */
    void arena( const h1::Agg & a, const int battles, const int first )
    {
        using namespace h1;
        int steps = 0, over = 0, wins = 0, looked = 0;
        double worst = 0, sum = 0;
        uint64_t points = 0;
        for ( int n = first; n < first + battles; ++n ) {
            static Fight f;
            f.arena.close();
            if ( !f.open( a, static_cast<uint32_t>( n + 1 ) ) )
                continue;
            f.arena.all();
            const bool lazy = n % 2;
            uint32_t t = 0;
            int turns = 0;
            for ( ; !f.arena.over() && turns < 60000; ++turns ) {
                t += static_cast<uint32_t>( 8 + f.roll( lazy ? 60 : 16 ) );
                const double from = now();
                f.arena.step( t );
                const double took = now() - from;
                sum += took;
                worst = std::max( worst, took );
                ++steps;
                if ( !f.roll( 6 ) ) {
                    const int x = f.roll( 640 ), y = f.roll( 480 );
                    if ( const int p = f.arena.pointer( x, y ); p < -1 || ( p > 14 && p < Arena::CHARM ) || p >= Arena::CHARM + SPELLS + 1 )
                        printf( "WRONG: battle %d: pointer %d\n", n, p ), ++wrong;
                    f.arena.click( x, y, !f.roll( 9 ) );
                    if ( f.roll( 2 ) )
                        f.arena.hold( f.roll( 640 ), f.roll( 480 ) );
                    f.arena.asks( f.roll( 2 ) );
                    f.arena.let( f.roll( 3 ) ? x : f.roll( 640 ), f.roll( 3 ) ? y : f.roll( 480 ) );
                }
                if ( !f.roll( 40 ) )
                    f.arena.key( static_cast<uint8_t>( "AST H\r\x1b NCC\x03\x04"[f.roll( 13 )] ) );
                if ( !f.roll( 25 ) && !f.arena.over() ) {
                    f.arena.step( t ); /* what a click has changed */
                    const std::vector<uint8_t> was = f.screen;
                    f.arena.all();
                    ++looked;
                    if ( was != f.screen ) {
                        size_t i = 0;
                        while ( was[i] == f.screen[i] )
                            ++i;
                        if ( ++wrong < 10 )
                            printf( "WRONG: battle %d, at %u ms: another picture, first at %zu, %zu\n", n, t, i % 640, i / 640 );
                    }
                }
            }
            over += f.arena.over();
            wins += f.arena.over() && f.battle.winner() == 0;
            points += f.arena.redrawn;
            f.arena.redrawn = 0;
            if ( !f.arena.over() )
                printf( "WRONG: battle %d does not end\n", n ), ++wrong;
        }
        printf( "%d battles, %d over, %d won; %d steps, %.3f ms each, the worst %.1f, %d points redrawn; %d looks; %d wrong\n", battles, over, wins, steps, sum / std::max( steps, 1 ), worst,
                static_cast<int>( points / static_cast<uint64_t>( std::max( steps, 1 ) ) ), looked, wrong );
    }
}

/* every sound of the archive goes through the mixer; the songs are a folder's of our own making, each byte its song and its place */
void sounds( const h1::Agg & agg, const char * const folder, const char * const out )
{
    std::vector<int16_t> all;
    int16_t frames[h1::SOUND_BLOCK * 2];
    const auto mix = [&]( const int blocks ) {
        int peak = 0;
        for ( int i = 0; i < blocks; ++i ) {
            h1::soundFeed();
            h1::soundMix( frames );
            all.insert( all.end(), frames, frames + h1::SOUND_BLOCK * 2 );
            for ( const int16_t f : frames )
                peak = std::max( peak, std::abs( static_cast<int>( f ) ) );
        }
        return peak;
    };
    const auto check = [&]( const bool ok, const char * const what ) {
        if ( !ok )
            printf( "WRONG: %s\n", what ), ++wrong;
    };
    int n = 0;
    for ( int i = 0; i < agg.count(); ++i )
        if ( const char * const name = agg.nameOf( i ); strstr( name, ".82m" ) ) {
            const int blocks = static_cast<int>( ( agg.sizeOf( name ) + h1::SOUND_BLOCK - 1 ) / h1::SOUND_BLOCK );
            h1::sound( name );
            const int peak = mix( blocks + 1 );
            if ( peak < 1000 || h1::soundCount().now )
                printf( "WRONG: %s: peak %d, %d still there\n", name, peak, h1::soundCount().now ), ++wrong;
            ++n;
        }
    for ( int i = 0; i < 400; ++i ) { /* all at once */
        h1::soundOf( "move", i * 7 % 28, 100 );
        h1::soundOf( "spell", i % 19, 100 );
        const h1::Around near[4] = { { static_cast<uint8_t>( i / 40 ), 50 }, { 20, 13 }, { 14, 8 }, { 10, 25 } };
        h1::soundAround( near, i % 100 < 60 ? 4 : 0 );
        mix( 10 );
    }
    h1::soundQuiet();
    mix( 200 );
    check( !h1::soundCount().now, "it is not quiet" );

    if ( folder ) {
        /* 0: 300000 bytes, 5: 200000, both ground's; 28: 50000, once; 47: 70000, resumes; 43 is not there */
        for ( const auto & [track, size] : std::initializer_list<std::pair<int, int>>{ { 0, 300000 }, { 5, 200000 }, { 28, 50000 }, { 47, 70000 } } ) {
            char path[300];
            snprintf( path, sizeof path, "%s/heroes%02d.82m", folder, track );
            FILE * const f = fopen( path, "wb" );
            for ( int k = 0; f && k < size; ++k )
                fputc( static_cast<int8_t>( track == 28 ? 100 : track + 20 ), f );
            if ( f )
                fclose( f );
        }
        const auto level = [&] { return static_cast<int>( frames[0] ); };
        h1::musicPlay( 0 );
        mix( 200 );
        const int sea = level();
        check( h1::soundCount().song == 0 && sea > 1000, "the first song" );
        mix( 12000 ); /* more than twice round */
        check( h1::soundCount().song == 0 && level() == sea, "the first song does not go round" );
        h1::musicPlay( 5 );
        mix( 20 );
        check( h1::soundCount().song == 0 && level() < sea, "it does not fade" );
        mix( 400 );
        check( h1::soundCount().song == 5 && level() > sea, "the second song" );
        h1::musicOnce( 28 );
        mix( 300 );
        check( h1::soundCount().song == 28 && level() > 3 * sea, "the one between" );
        h1::musicPlay( 5 ); /* as the map asks all the time */
        mix( 3 );
        mix( 900 );
        check( h1::soundCount().song == 5, "the one between does not end" );
        h1::musicPlay( 47 );
        mix( 30 );
        mix( 400 );
        check( h1::soundCount().song == 47, "the tavern's song" );
        h1::musicPlay( 43 );
        mix( 200 );
        check( h1::soundCount().song == -1 && !level(), "a song that is not there" );
        h1::musicOnce( 43 );
        h1::musicPlay( 0 );
        mix( 200 );
        check( h1::soundCount().song == 0 && level() == sea, "the first song again" );
        h1::soundLevel( 0, 0 );
        mix( 5 );
        check( !level(), "it is not silent" );
        h1::soundLevel( 1, 10 );
        mix( 5 );
        check( level() > 0 && level() < sea / 5, "softly" );
        h1::musicPlay( -1 );
        mix( 300 );
        check( h1::soundCount().song == -1, "the end" );
    }
    if ( FILE * const f = out ? fopen( out, "wb" ) : nullptr ) {
        const uint32_t bytes = static_cast<uint32_t>( all.size() * 2 ), head[11] = { 0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 0x20001, h1::SOUND_RATE, h1::SOUND_RATE * 4, 0x100004, 0x61746164, bytes };
        fwrite( head, 1, sizeof head, f );
        fwrite( all.data(), 2, all.size(), f );
        fclose( f );
    }
    printf( "%d sounds, %u asked for, %u read; %.0f s of sound; %d wrong\n", n, h1::soundCount().asked, h1::soundCount().loads, static_cast<double>( all.size() ) / 2 / h1::SOUND_RATE, wrong );
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h1map HEROES.AGG MAP... | MAP -all OUT.ppm [SEED] | MAP -walk [OUT.ppm] | MAP -army [OUT.ppm] [DAYS] [TIMES] [SEED] | MAP -papers [TURNS] [SEED] [SHOTS] | MAP -magic [TURNS] [SEED] [SHOTS] | MAP -town [TURNS] [SEED] [SHOTS] | MAP -rivals [DAYS] [SEED] [HUMAN] [OUT.ppm] | MAPS-DIR -menu [TURNS] [SEED] [SHOTS] | MAP -save [DAYS] [SEED] | - -sprites | FOLDER -sound [OUT.wav] | - -battle OUT.ppm MS [SEED] [X Y] [KEYS] | - -arena [HOW MANY] [FIRST] | - -rules [HOW MANY]\n" ), 1;
    h1::Agg agg;
    if ( !agg.open( argv[1] ) || !h1::paletteRead( agg, palette ) )
        return printf( "%s\n", h3::lastError ), 1;
    const bool hears = argc > 3 && !strcmp( argv[3], "-sound" );
    if ( !h1::soundOpen( agg, hears ? argv[2] : "" ) )
        return printf( "no sound\n" ), 1;
    if ( hears )
        sounds( agg, strcmp( argv[2], "-" ) ? argv[2] : nullptr, argc > 4 ? argv[4] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-sprites" ) )
        sprites( agg );
    else if ( argc > 5 && !strcmp( argv[3], "-battle" ) )
        battleShot( agg, argv[4], atoi( argv[5] ), argc > 6 ? atoi( argv[6] ) : 1, argc > 7 ? atoi( argv[7] ) : 300, argc > 8 ? atoi( argv[8] ) : 200, argc > 9 ? argv[9] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-arena" ) )
        arena( agg, argc > 4 ? atoi( argv[4] ) : 20, argc > 5 ? atoi( argv[5] ) : 0 );
    else if ( argc > 3 && !strcmp( argv[3], "-rules" ) )
        rules( argc > 4 ? atoi( argv[4] ) : 5000 );
    else if ( argc > 3 && !strcmp( argv[3], "-walk" ) )
        walk( agg, argv[2], argc > 4 ? argv[4] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-papers" ) )
        papers( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 40, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 1, argc > 6 ? argv[6] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-magic" ) )
        magic( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 60, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 1, argc > 6 ? argv[6] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-town" ) )
        town( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 20, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 1, argc > 6 ? argv[6] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-menu" ) )
        menu( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 1000, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 1, argc > 6 ? argv[6] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-save" ) )
        saves( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 60, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 1 );
    else if ( argc > 3 && !strcmp( argv[3], "-rivals" ) )
        rivals( agg, argv[2], argc > 4 ? atoi( argv[4] ) : 56, argc > 5 ? static_cast<uint32_t>( atoi( argv[5] ) ) : 11, argc > 6 && atoi( argv[6] ), argc > 7 ? argv[7] : nullptr );
    else if ( argc > 3 && !strcmp( argv[3], "-army" ) )
        army( agg, argv[2], argc > 4 && argv[4][0] != '-' ? argv[4] : nullptr, argc > 5 ? atoi( argv[5] ) : 21, argc > 6 ? atoi( argv[6] ) : 1, argc > 7 ? static_cast<uint32_t>( atoi( argv[7] ) ) : 11 );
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
    if ( const h1::SoundCount c = h1::soundCount(); c.asked ) {
        printf( "%u sounds asked for\n", c.asked );
        if ( c.missing )
            printf( "WRONG: %u of them are not there\n", c.missing ), ++wrong;
    }
    printf( "%d wrong\n", wrong );
    return wrong != 0;
}
