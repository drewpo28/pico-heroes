/*
 * pico-heroes3 - several heroes on the PC: h3heroes DATA-DIR MAP OUT-DIR. Hires in the tavern, puts heroes into
 * the garrison and out of it, lets them walk and meet; no creature may be lost, two never stand on one
 * tile, and the kept picture is always the one drawn anew.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/heroes3/core/meet.h"
#include "../src/heroes3/core/panel.h"
#include "../src/heroes3/core/town.h"
#include "fight.h"
#include "hold.h"
#include "platform.h"

namespace
{
    uint8_t out[h3::OUT_W * h3::OUT_H], before[sizeof out], band[h3::GAME_W * h3::BAND_H];
    std::string where;
    int bad;
    uint32_t r = 1;
    int random( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void save( const char * name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", h3::OUT_W, h3::OUT_H );
        for ( const uint8_t p : out )
            fwrite( h3::palette[p], 1, 3, f );
        fclose( f );
    }
    void show()
    {
        h3::present( out, band, h3::SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    bool same( const char * what, const int step )
    {
        show();
        memcpy( before, out, sizeof out );
        h3::touchAll();
        show();
        for ( size_t k = 0; k < sizeof out; ++k )
            if ( out[k] != before[k] ) {
                printf( "WRONG %s: step %d differs at %zu,%zu\n", what, step, k % h3::OUT_W, k / h3::OUT_W );
                ++bad;
                return false;
            }
        return true;
    }
    const h3::Archives * files;
    int divided;
    void check( bool good, const char * what );
    void click( const int x, const int y, const bool town = true )
    {
        for ( const int down : { 0, 1, 0 } )
            town ? h3::townMouse( x, y, down, down, 0 ) : h3::meetMouse( x, y, down, down );
        bool fine = true;
        divided += divides( *files, fine );
        check( fine, "the window for a divided stack" );
    }
    /* all creatures of the player's heroes and towns */
    long creatures()
    {
        const h3::World & w = h3::world();
        long n = 0;
        for ( int i = 0; i < w.heroes; ++i )
            for ( const h3::Force & f : w.list[i].army )
                n += f.who == h3::NOBODY ? 0 : f.many;
        for ( int i = 0; i < h3::worldTowns(); ++i )
            if ( h3::worldTown( i ).owner == w.player )
                for ( const h3::Force & f : h3::worldTown( i ).guard )
                    n += f.who == h3::NOBODY ? 0 : f.many;
        return n;
    }
    void check( const bool good, const char * what )
    {
        if ( !good )
            printf( "WRONG: %s\n", what ), ++bad;
    }
    void sound( const int step ) /* the state as a whole */
    {
        const h3::World & w = h3::world();
        for ( int i = 0; i < w.heroes; ++i ) {
            const h3::Hero & h = w.list[i];
            int stacks = 0;
            for ( const h3::Force & f : h.army )
                stacks += f.who != h3::NOBODY && f.many;
            if ( !stacks || ( h.z == h3::NOWHERE ) != ( h.town != h3::NOWHERE ) )
                printf( "WRONG: step %d, %s has %d stacks, z %d, town %d\n", step, h.name, stacks, h.z, h.town ), ++bad;
            for ( int k = 0; k < i; ++k )
                if ( w.list[k].id == h.id || ( h.z != h3::NOWHERE && w.list[k].z == h.z && w.list[k].x == h.x && w.list[k].y == h.y ) )
                    printf( "WRONG: step %d, %s and %s are one, or on one tile\n", step, h.name, w.list[k].name ), ++bad;
        }
        check( ( w.now == h3::MOST_HEROES ) == !h3::worldWanderers() && w.hero().z != ( w.now == h3::MOST_HEROES ? 0 : h3::NOWHERE ), "the chosen hero" );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3heroes DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    h3::Archives a;
    files = &a;
    h3::worldDifficulty( 0 );
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures )
         || !h3::screenLoad( a, h3::ADVENTURE, argv[2], true ) || !h3::cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", h3::lastError ), 1;
    const h3::World & w = h3::world();
    if ( !h3::worldPlays() )
        return printf( "nobody to play for\n" ), 0;
    printf( "%d heroes at the start; in the taverns %s (%s), %s (%s)\n", w.heroes, w.offer[0].name, w.offer[0].rank, w.offer[1].name, w.offer[1].rank );
    int town = -1;
    for ( int i = 0; i < h3::worldTowns() && town < 0; ++i )
        if ( h3::worldTown( i ).owner == w.player && h3::worldTown( i ).has >> h3::TAVERN & 1 )
            town = i;
    int hired = 0, swaps = 0;
    if ( town >= 0 ) {
        const h3::Town & t = h3::worldTown( town );
        memoryPeak = 0;
        if ( !h3::townOpen( a, town ) )
            return printf( "WRONG: %s\n", h3::lastError ), 1;
        for ( int k = 0; k < 12; ++k ) {
            /* the one at the gate goes in, by his portrait and the place above */
            if ( h3::worldVisitor( t ) >= 0 && h3::worldKeeper( t ) < 0 ) {
                const long was = creatures();
                click( 260, 500 );
                click( 260, 400 );
                check( creatures() == was && ( h3::worldKeeper( t ) >= 0 || t.guard[0].who != h3::NOBODY ), "into the garrison" );
                ++swaps;
            }
            const int id = w.offer[k & 1].id, gold = w.have[h3::GOLD], heroes = w.heroes;
            const long was = creatures();
            const h3::HireState state = h3::worldHireState( t, k & 1 );
            int in = 0;
            for ( const h3::Force & f : w.offer[k & 1].army )
                in += f.who == h3::NOBODY ? 0 : f.many;
            for ( int i = 0; i < 40; ++i ) {
                click( 305 + random( 434 ), ( random( 2 ) ? 387 : 483 ) + random( 64 ) );
                if ( random( 6 ) == 0 )
                    click( 760, 395 );
                check( creatures() == was, "creatures moved in the town" );
            }
            same( "the town's stacks", k );
            h3::townTavern();
            click( 202 + 72 + 90 * ( k & 1 ) + 20, 34 + 320 );
            same( "tavern", k );
            if ( !k )
                save( "tavern" );
            click( 202 + 272 + 40, 34 + 355 + 20 );
            if ( state == h3::HIRE_CAN ) {
                check( w.heroes == heroes + 1 && w.list[heroes].id == id && w.have[h3::GOLD] == gold - h3::HERO_COST && creatures() == was + in, "a hero was hired" );
                check( h3::worldVisitor( t ) == heroes && w.now == heroes, "he is at the gate" );
                ++hired;
            }
            else {
                check( w.heroes == heroes && w.have[h3::GOLD] == gold, "nobody was hired" );
                h3::townBack();
            }
            same( "town", k );
            sound( k );
            if ( k == 1 )
                save( "town-two" );
        }
        printf( "%s: hired %d, %d times into the garrison, memory %zu KB at most\n", t.name, hired, swaps, memoryPeak / 1024 );
        h3::townClose();
    }
    /* they walk about, are changed, meet */
    int met = 0, days = 0, full = 0;
    h3::viewHero();
    for ( int k = 0; k < 4000 && !bad; ++k ) {
        if ( !w.hero().walking ) {
            const int what = random( 20 );
            int list[h3::WANDERING];
            const int n = h3::worldWanderers( list );
            if ( what == 0 && n )
                h3::worldSelect( list[random( n )] ), h3::viewHero();
            else if ( what == 1 )
                h3::worldSelect( h3::worldNext() );
            else if ( what == 2 && town >= 0 && h3::worldTown( town ).owner == w.player ) {
                const long was = creatures();
                h3::worldSwap( town );
                check( creatures() == was, "creatures after a swap" );
            }
            else if ( what == 3 && town >= 0 && h3::worldTown( town ).owner == w.player ) {
                const int heroes = w.heroes, slot = random( 2 );
                const bool can = h3::worldHireState( h3::worldTown( town ), slot ) == h3::HIRE_CAN;
                full += h3::worldHireState( h3::worldTown( town ), slot ) == h3::HIRE_MANY;
                check( h3::worldHire( town, slot ) == can && w.heroes == heroes + can && h3::worldWanderers() <= h3::WANDERING, "hired on the way" );
            }
            else if ( what < 7 && n > 1 ) { /* to another one, or near the town */
                const h3::Hero & o = w.list[list[random( n )]];
                h3::worldClick( o.x, o.y, o.z );
                h3::worldGo();
            }
            else if ( what < 12 )
                h3::worldClick( w.hero().x + random( 15 ) - 7, w.hero().y + random( 15 ) - 7, w.hero().z ), h3::worldGo();
            else if ( w.hero().points < 100 && h3::worldNext() < 0 )
                h3::worldEndTurn(), ++days;
        }
        h3::screenStep( 60 );
        fightWaiting();
        h3::worldEntered();
        const int other = h3::worldMet();
        if ( other >= 0 ) {
            const size_t memory = wordless();
            const long was = creatures();
            if ( !h3::meetOpen( a, w.now, other ) ) {
                printf( "WRONG: %s\n", h3::lastError );
                ++bad;
                break;
            }
            for ( int i = 0; i < 40; ++i ) {
                const int row = random( 2 );
                click( ( row ? 487 : 69 ) + random( 252 ), 131 + random( 32 ), false );
                if ( random( 6 ) == 0 )
                    click( 20, 140, false );
                if ( !same( "meeting", i ) )
                    break;
            }
            if ( !met )
                save( "meet" );
            check( creatures() == was, "creatures after a meeting" );
            click( 750, 580, false );
            check( h3::meetDone(), "Okay" );
            h3::meetClose();
            check( wordless() == memory, "memory after a meeting" );
            ++met;
        }
        sound( k );
        same( "map", k );
    }
    save( "map" );
    printf( "%d on the map, %d in all, %d meetings, %d stacks divided, %d days, %d times too many\n%d wrong\n", h3::worldWanderers(), w.heroes, met, divided, days, full, bad );
    h3::screenDrop();
    return bad;
}
