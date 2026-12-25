/*
 * pico-heroes3 - the windows about the kingdom on the PC: h3realm DATA-DIR MAP OUT-DIR. The overview, the quest log, the puzzle
 * and the thieves' guild at the beginning and with much of everything: drawn anew they are the same, under random clicks nothing
 * is lost, afterwards the map and the memory are as they were. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/heroes3/core/atlas.h"
#include "../src/heroes3/core/doll.h"
#include "../src/heroes3/core/kingdom.h"
#include "../src/heroes3/core/puzzle.h"
#include "../src/heroes3/core/quests.h"
#include "../src/heroes3/core/thieves.h"
#include "hear.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], map0[sizeof out], band[GAME_W * BAND_H];
    uint8_t colours[256][3];
    size_t memory;
    int sprites;
    std::string where;
    int bad;
    const Archives * a;
    uint32_t r = 1;
    int roll( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void check( const bool good, const char * what, const int x = 0, const int y = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, x, y );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what, const int n )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        for ( size_t i = 0; i < sizeof out; ++i )
            if ( out[i] != before[i] ) {
                printf( "%s %d: another at %d,%d of 640x480\n", what, n, static_cast<int>( i % OUT_W ), static_cast<int>( i / OUT_W ) );
                ++bad;
                return;
            }
    }
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return all().list[world().now];
    }

    void from() /* what is to be there again */
    {
        touchAll();
        show();
        memcpy( map0, out, sizeof out );
        memcpy( colours, palette, sizeof colours );
        memory = wordless();
        sprites = spriteCount();
        memoryPeak = 0;
    }
    void back( const char * what, const bool changed = false )
    {
        check( memoryPeak < memoryLimit, "the memory", int( memoryPeak / 1024 ) );
        touchAll();
        show();
        check( changed || !memcmp( map0, out, sizeof out ), what, 1 );
        check( !memcmp( colours, palette, sizeof colours ), what, 2 );
        check( wordless() == memory && spriteCount() == sprites, what, int( memoryNow - memory ), spriteCount() - sprites );
    }
    template <class What>
    void holds( const std::string & name, What what )
    {
        bad += hold( *a, out, name, 60, what, [] { show(); }, []( const std::string & s ) { save( s ); } );
    }

    int soldiers()
    {
        int n = 0;
        for ( int i = 0; i < world().heroes; ++i )
            for ( const Force & f : world().list[i].army )
                n += f.who == NOBODY ? 0 : f.many;
        for ( int i = 0; i < worldTowns(); ++i )
            if ( const Town & t = worldTown( i ); t.owner == world().player && worldKeeper( t ) < 0 )
                for ( int k = 0; k < ARMY; ++k )
                    n += t.guard[k].who == NOBODY ? 0 : t.guard[k].many;
        return n;
    }
    int arts()
    {
        int n = 0;
        for ( int i = 0; i < world().heroes; ++i ) {
            n += world().list[i].packed;
            for ( const uint16_t w : world().list[i].worn )
                n += w && !( w & ART_LOCK );
        }
        return n;
    }

    void overview( const std::string & name )
    {
        from();
        for ( int round = 0; round < 6; ++round ) {
            if ( !kingdomOpen( *a ) )
                return check( false, lastError );
            const int had = soldiers(), owned = arts();
            if ( round < 2 ) {
                kingdomTab( round );
                kingdomMouse( 400, 590, false, false, 0 );
                same( "the overview", round );
                save( name + ( round ? "-towns" : "-heroes" ) );
                holds( name + std::to_string( round ), kingdomTip );
            }
            KingdomTo to;
            int number;
            for ( int i = 0; i < 300 && !kingdomDone( to, number ); ++i ) {
                const int x = roll( GAME_W ), y = roll( GAME_H );
                kingdomMouse( x, y, false, false, 0 );
                kingdomMouse( x, y, true, true, 0 );
                if ( !( i % 9 ) )
                    same( "the overview, held", i );
                kingdomMouse( x + roll( 9 ) - 4, y + roll( 9 ) - 4, false, true, 0 );
                kingdomMouse( x, y, false, false, roll( 7 ) ? 0 : roll( 3 ) - 1 );
                static Ask said;
                if ( kingdomSays( said ) )
                    bad += asks( *a, out, "overview", said, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
                if ( dollSays( said ) && said.refusal )
                    dollAnswer( false ), touchAll();
                bool ok = true;
                divides( *a, ok );
                check( ok, "a stack is divided" );
                if ( !( i % 9 ) )
                    same( "the overview after a click", i );
            }
            if ( kingdomDone( to, number ) )
                check( to == KINGDOM_MAP || ( to == KINGDOM_HERO ? number >= 0 && number < MOST_HEROES : number >= 0 && worldTown( number ).owner == world().player ), "where to", to, number );
            if ( round == 1 )
                show(), save( name + "-clicked" );
            check( soldiers() == had, "nobody is lost", soldiers(), had );
            if ( worldTowns() )
                check( arts() <= owned, "no artifact is made", arts(), owned );
            kingdomClose();
            check( arts() == owned, "no artifact is lost", arts(), owned );
        }
        back( "after the overview", true );
    }

    void log( const std::string & name )
    {
        from();
        int x, y, z;
        for ( int round = 0; round < 4; ++round ) {
            if ( !questsOpen( *a ) )
                return check( false, lastError );
            questsMouse( 250, 180, false, false, 0 );
            same( "the quest log", round );
            if ( !round )
                save( name );
            for ( int i = 0; i < 200 && !questsDone( x, y, z ); ++i ) {
                const int px = round ? 215 + roll( 370 ) : 560, py = 30 + roll( 540 );
                questsMouse( px, py, i & 1, i & 1, roll( 5 ) ? 0 : roll( 3 ) - 1 );
                if ( !( i % 5 ) )
                    same( "the quest log, clicked", i );
            }
            questsEnd();
            check( questsDone( x, y, z ), "the log's end" );
            check( z < 0 || ( x >= 0 && y >= 0 && x < map().size && y < map().size && z < map().levels ), "the place of a quest", x, y );
            questsClose();
            back( "after the quest log" );
        }
    }

    void puzzle( const std::string & name )
    {
        from();
        if ( !puzzleOpen( *a ) )
            return check( false, lastError );
        show();
        for ( int i = 0; i < 40; ++i ) {
            puzzleStep( 50 );
            if ( !( i % 7 ) )
                same( "the puzzle", i );
            if ( i == 16 )
                save( name + "-fades" );
        }
        same( "the puzzle", 99 );
        save( name );
        for ( int i = 0; i < 900 && !puzzleDone(); ++i )
            puzzleMouse( 600 + roll( 200 ), 500 + roll( 100 ), i % 3 == 0, i % 3 == 0 );
        check( puzzleDone(), "the puzzle's button" );
        puzzleClose();
        back( "after the puzzle" );
    }

    /* the board has less memory left: the same picture is to come out */
    void tight()
    {
        static uint8_t wide[sizeof out];
        const auto look = [&] {
            if ( !puzzleOpen( *a ) )
                return check( false, lastError );
            puzzleStep( 9999 );
            touchAll();
            show();
            puzzleClose();
        };
        look();
        memcpy( wide, out, sizeof out );
        void * hog[64];
        int n = 0;
        while ( n < 64 && memoryNow + 1900 * 1024 < memoryLimit ) {
            hog[n] = bigAlloc( std::min<size_t>( 256 * 1024, memoryLimit - 1900 * 1024 - memoryNow + 4096 ) );
            if ( !hog[n] )
                break;
            ++n;
        }
        look();
        check( !memcmp( wide, out, sizeof out ), "the puzzle with little memory", n );
        while ( n )
            bigFree( hog[--n] );
        cacheSize( 2048 * 1024 );
    }

    void thieves( const std::string & name, const int taverns )
    {
        from();
        if ( !thievesOpen( *a, taverns ) )
            return check( false, lastError );
        same( "the thieves", taverns );
        save( name + std::to_string( taverns ) );
        if ( taverns > 5 )
            holds( name, thievesTip );
        for ( int i = 0; i < 900 && !thievesDone(); ++i )
            thievesMouse( 650 + roll( 150 ), 500 + roll( 100 ), i % 3 == 0, i % 3 == 0 );
        check( thievesDone(), "the thieves' button" );
        thievesClose();
        back( "after the thieves" );
    }

    /* he walks to all of this kind; every: only each so manieth */
    int visits( const int id, const int other, const int every )
    {
        const Map & m = map();
        int n = 0, seen = 0;
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind k = m.kind[t.kind];
            if ( t.z == NOWHERE || ( k.id != id && k.id != other ) || seen++ % every )
                continue;
            int x = -1, y = -1;
            for ( int row = 0; row < 6; ++row )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[row] >> c & 1 )
                        x = t.x - c, y = t.y - row;
            if ( x < 0 || y < 0 )
                continue;
            for ( int from = 0; from < 9; ++from ) { /* from a side that is free */
                const int hx = x + from % 3 - 1, hy = y + 1 - from / 3;
                if ( hx < 0 || hy < 0 || hx >= m.size || hy >= m.size || from == 4 )
                    continue;
                Hero & h = me();
                const Hero kept = h;
                h.x = static_cast<uint8_t>( hx );
                h.y = static_cast<uint8_t>( hy );
                h.z = t.z;
                h.points = h.most = 2000;
                h.steps = h.at = 0;
                h.walking = false;
                worldSleep( false );
                worldLookAround();
                worldClick( x, y, t.z );
                if ( me().steps != 1 ) {
                    me() = kept;
                    continue;
                }
                worldGo();
                for ( int s = 0; s < 60 && me().walking; ++s )
                    worldStep( 50 );
                static Stall s;
                static Ask q;
                bool there = false;
                for ( int k2 = 0; k2 < 9; ++k2 ) {
                    if ( worldAsks( a->pictures, q ) )
                        worldAnswer( std::max( q.options - 1, 0 ) ), there = true;
                    if ( worldStall( s ) ) {
                        there = true;
                        check( id != 57 || s.kind == STALL_PUZZLE, "an obelisk shows the puzzle", s.kind );
                        check( id != 97 || s.kind == STALL_THIEVES, "the den", s.kind );
                    }
                    if ( worldBattle() ) {
                        Force none[ARMY], left[ARMY];
                        for ( Force & f : none )
                            f = { NOBODY, 0 };
                        memcpy( left, me().army, sizeof left );
                        worldFought( BATTLE_WON, left, none, 0 );
                    }
                    if ( const Rise * const up = worldRise() )
                        worldRose( up->choices ? 0 : -1 );
                }
                n += there;
                break;
            }
        }
        return n;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3realm DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives files;
    a = &files;
    worldRivals( true );
    if ( !files.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), files.sprites ) || !textLoad( files.pictures ) || !screenLoad( files, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    show();
    save( "map" );
    overview( "a" );
    log( "a-quests" );
    puzzle( "a-puzzle" );
    for ( int i = 0; i <= 5; ++i )
        thieves( "a-thieves", i );

    /* much of everything */
    int seen, obelisks, now;
    worldObelisks( seen, obelisks );
    check( !seen, "no obelisk at the beginning", seen );
    if ( world().now < MOST_HEROES ) {
        const int half = visits( 57, 57, 2 );
        worldObelisks( now, obelisks );
        printf( "%d obelisks visited, %d of %d seen\n", half, now, obelisks );
        check( now >= std::min( half, 1 ) && now <= obelisks, "obelisks", now, obelisks );
        puzzle( "b-puzzle-half" );
        visits( 57, 57, 1 );
        worldObelisks( now, obelisks );
        puzzle( "b-puzzle" );
        tight();
        const int asked = visits( 83, 215, 1 );
        static uint16_t list[200];
        const int quests = worldQuests( list, 200 );
        printf( "%d seers and guards met, %d quests\n", asked, quests );
        for ( int i = 0; i < quests; ++i ) {
            static Quest q;
            worldQuest( list[i], q );
            if ( i < 12 )
                printf( "  %d,%d,%d: %s [%s]\n", q.x, q.y, q.z, q.text, q.limit );
            check( strlen( q.text ) > 8 && !strchr( q.text, '%' ) && !strstr( q.text, "  " ), "a quest's words", i );
        }
        log( "b-quests" );
        printf( "%d dens\n", visits( 97, 97, 1 ) );
    }
    for ( int i = 0; i < worldTowns(); ++i ) {
        Town & t = const_cast<Town &>( worldTown( i ) );
        if ( i % 3 == 0 && t.owner != world().player && worldKeeper( t ) < 0 )
            t.owner = static_cast<uint8_t>( world().player );
        t.has |= roll( 1 << 20 );
        for ( int k = 0; k < 7; ++k )
            t.pool[k] = static_cast<uint16_t>( roll( 300 ) );
    }
    int own = 0;
    for ( int i = 0; i < map().things; ++i ) {
        Thing & t = const_cast<Thing &>( map().thing[i] );
        const int id = map().kind[t.kind].id;
        if ( ( id == 53 || id == 220 || id == 17 || id == 20 || id == 42 || id == 33 || id == 219 || id == 87 ) && !roll( 2 ) )
            t.owner = static_cast<uint8_t>( world().player ), ++own;
    }
    for ( int i = 0; i < world().heroes; ++i ) {
        Hero & h = all().list[i];
        for ( int k = 0; k < 14; ++k )
            artGive( h, static_cast<uint16_t>( 10 + roll( 100 ) ) );
        for ( int k = 0; k < ARMY; ++k )
            if ( roll( 3 ) )
                h.army[k] = { static_cast<uint16_t>( roll( 118 ) ), static_cast<uint16_t>( 1 + roll( 2000 ) ) };
        for ( int k = 0; k < 8; ++k )
            h.able[k] = { static_cast<uint8_t>( ( k * 3 + i ) % 28 ), static_cast<uint8_t>( 1 + roll( 3 ) ) };
        h.machines = static_cast<uint8_t>( roll( 16 ) );
        h.book = true;
    }
    printf( "%d heroes, %d things of his\n", world().heroes, own );
    overview( "b" );
    thieves( "b-thieves", DEN_KNOWS );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
