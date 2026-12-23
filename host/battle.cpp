/*
 * pico-heroes3 - battles on the PC: h3battle DATA-DIR MAP OUT-DIR [FROM TO]; FROM -1: the map's part,
 * from 200 on: each three of the creatures. Many battles that the computer fights with
 * itself, by the rules alone; then some on the screen, with a look at the picture after every step.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/core/battle.h"
#include "../src/core/fight.h"
#include "../src/core/scene.h"
#include "platform.h"

namespace
{
    using namespace h3;
    int bad;
    uint32_t dice = 1;
    int roll( const int n )
    {
        dice = dice * 1664525 + 1013904223;
        return static_cast<int>( ( dice >> 8 ) % static_cast<uint32_t>( n ) );
    }
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    bool used( const int who )
    {
        return who != 122 && who != 124 && who != 126 && who != 128;
    }

    void someArmy( FightSide & s, const double value )
    {
        const int n = 1 + roll( ARMY );
        for ( int i = 0; i < ARMY; ++i ) {
            s.army[i] = { NOBODY, 0 };
            int who = roll( CREATURES );
            if ( i >= n || !used( who ) )
                continue;
            s.army[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( std::max( 1.0, value / n / worldCreature( who ).value * ( 60 + roll( 80 ) ) / 100 ) ) };
        }
        if ( s.army[0].who == NOBODY )
            s.army[0] = { 0, 10 };
        s.hero = true;
        s.attack = roll( 10 );
        s.defense = roll( 10 );
    }

    void whole( const Fight & f, const int number )
    {
        int seen[HEXES] = {};
        for ( int i = 0; i < f.count; ++i ) {
            const Fighter & t = f.f[i];
            const int full = worldCreature( t.who ).hp;
            check( t.many <= t.was && ( t.many ? t.hp > 0 && t.hp <= full : t.hp == 0 ), "a stack's life", number, i );
            if ( !t.many )
                continue;
            for ( const int h : { static_cast<int>( t.at ), f.tail( i ) } )
                if ( h != -1 ) {
                    check( hexField( h ) && !f.blocked[h] && !seen[h], "a stack's place", number, h );
                    if ( hexField( h ) )
                        ++seen[h];
                }
        }
        if ( f.now >= 0 )
            check( f.f[f.now].many && !f.f[f.now].acted == !f.f[f.now].cheered, "whose turn", number, f.now );
        check( f.tells < 128, "too much to tell", number, f.tells );
    }

    void rules( const int battles )
    {
        static Fight f;
        long rounds = 0, acts = 0, tells = 0;
        int wins = 0, longest = 0, most = 0, strikes = 0, shots = 0, waits = 0;
        for ( int n = 0; n < battles; ++n ) {
            FightSide a = {}, b = {};
            const double value = 500.0 * ( 1 + roll( 200 ) );
            someArmy( a, value );
            someArmy( b, value );
            f.begin( a, b, static_cast<uint8_t>( roll( 9 ) ), !roll( 8 ), static_cast<uint32_t>( n * 7919 + 1 ) );
            whole( f, n );
            int k = 0;
            for ( ; f.winner < 0 && k < 5000; ++k ) {
                f.tells = 0;
                Order o = f.think();
                if ( !roll( 20 ) && !f.f[f.now].waited )
                    o = { DO_WAIT, 0, 0 }, ++waits;
                uint8_t next[15];
                check( f.order( next, 15 ) == 15 && next[0] == f.now, "the order", n );
                strikes += o.what == DO_STRIKE;
                shots += o.what == DO_SHOOT;
                const bool done = f.act( o );
                check( done, "the computer's order", n, o.what );
                whole( f, n );
                most = std::max( most, f.tells );
                tells += f.tells;
                if ( !done )
                    break;
            }
            check( f.winner >= 0 && f.left( 1 - f.winner ) == 0 && f.left( f.winner ) > 0, "the end", n, f.round );
            if ( f.winner < 0 )
                printf( "  battle %d: %d rounds, stacks %d and %d\n", n, f.round, f.left( 0 ), f.left( 1 ) );
            wins += f.winner == 0;
            acts += k;
            rounds += f.round;
            longest = std::max( longest, f.round );
        }
        printf( "%d battles: the left side won %d; %.1f rounds, %d at most; %.1f turns, %d blows, %d shots, %d waits; told %.1f a turn, %d at most\n", battles, wins,
                double( rounds ) / battles, longest, double( acts ) / battles, strikes, shots, waits, double( tells ) / std::max( acts, 1L ), most );
    }

    /* the numbers of the original's texts */
    void numbers()
    {
        static Fight f;
        const auto duel = [&]( const int who, const int many, const int whom, const int size, const int attack, const int defense, const uint8_t ground ) {
            FightSide a = {}, b = {};
            for ( int i = 0; i < ARMY; ++i )
                a.army[i] = b.army[i] = { NOBODY, 0 };
            a.army[0] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( many ) };
            b.army[0] = { static_cast<uint16_t>( whom ), static_cast<uint16_t>( size ) };
            a.attack = attack;
            b.defense = defense;
            f.begin( a, b, ground, false, 5 );
        };
        int low, high;
        duel( 0, 10, 56, 10, 0, 0, 5 ); /* pikemen 4 on skeletons 4: 1-3 each */
        f.guess( 0, 1, false, 0, low, high );
        check( low == 10 && high == 30, "pikemen on skeletons", low, high );
        duel( 0, 10, 56, 10, 10, 0, 5 ); /* ten more of attack: half as much again */
        f.guess( 0, 1, false, 0, low, high );
        check( low == 15 && high == 45, "a strong hero's pikemen", low, high );
        duel( 0, 10, 56, 10, 0, 8, 5 ); /* eight of defense: a fifth less */
        f.guess( 0, 1, false, 0, low, high );
        check( low == 8 && high == 24, "against a strong defense", low, high );
        duel( 2, 10, 56, 10, 0, 0, 5 ); /* archers 6 on 4 over the whole field: half of 110% */
        f.guess( 0, 1, true, 0, low, high );
        check( low == 11 && high == 16, "archers from afar", low, high );
        duel( 10, 1, 56, 10, 0, 0, 5 ); /* a cavalier 15 on 4, 10 hexes: 55% + 50% */
        f.guess( 0, 1, false, 10, low, high );
        check( low == 30 && high == 51, "a cavalier's charge", low, high );
        check( hexFar( 86, 100 ) == 14 && hexFar( 18, 35 ) == 1 && hexFar( 18, 36 ) != 2 + 1, "distances", hexFar( 86, 100 ), hexFar( 18, 35 ) );
        for ( int h = 0; h < HEXES; ++h )
            for ( int d = 0; d < 6; ++d ) {
                const int to = hexNear( h, d );
                check( to < 0 || ( hexFar( h, to ) == 1 && hexNear( to, ( d + 3 ) % 6 ) == h ), "a hex's neighbours", h, d );
            }
    }

    /* ---- the screen ---- */
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        if ( !f )
            return;
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void same( const char * what, const int step, const int number )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        if ( memcmp( out, before, sizeof out ) ) {
            int n = 0, x = -1, y = -1;
            for ( int i = 0; i < OUT_W * OUT_H; ++i )
                if ( out[i] != before[i] && !n++ )
                    x = i % OUT_W * 5 / 4, y = i / OUT_W * 5 / 4;
            check( false, what, number, step );
            printf( "  %d pixels, the first at %d, %d\n", n, x, y );
        }
    }

    /* number: also the ground and the way it is played: by clicks at random places, or by the computer */
    void screen( const Archives & a, const int number )
    {
        Battle w = {};
        FightSide l = {}, r = {};
        const double value = 2000.0 * ( 1 + roll( 30 ) );
        someArmy( l, value * 1.3 );
        someArmy( r, value );
        if ( number >= 200 ) { /* each creature in its turn, against its neighbours */
            for ( int i = 0; i < ARMY; ++i )
                l.army[i] = r.army[i] = { NOBODY, 0 };
            for ( int i = 0; i < 6; ++i )
                if ( const int who = ( ( number - 200 ) * 3 + i / 2 ) % CREATURES; used( who ) )
                    ( i & 1 ? r : l ).army[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( 1 + 4000 / worldCreature( who ).value ) };
        }
        memcpy( w.army[0], l.army, sizeof l.army );
        memcpy( w.army[1], r.army, sizeof r.army );
        w.ground = static_cast<uint8_t>( number % 9 );
        w.shore = number % 10 == 9;
        w.seed = static_cast<uint32_t>( number * 7919 + 13 );
        snprintf( w.name, sizeof w.name, "somebody" );
        const size_t memory = memoryNow;
        static uint8_t map[sizeof out];
        touchAll();
        show();
        memcpy( map, out, sizeof out );
        memoryPeak = 0;
        if ( !battleOpen( a, w ) ) {
            check( false, lastError, number );
            return;
        }
        const size_t peak = memoryPeak;
        touchAll();
        show();
        const std::string name = "battle" + std::to_string( number );
        save( name );
        const bool plays = number % 3 != 2;
        const uint32_t drawn = stats.drawnPx;
        int steps = 0, clicks = 0, aims[20] = {}, orders = 0, shots = 0, still = 0;
        if ( !plays )
            battleKey( 'a' );
        const char *title, *text;
        for ( ; battleFight().winner < 0 && steps < 60000; ++steps ) {
            battleStep( number >= 200 ? 8 : 16 );
            if ( battleWaits() ) {
                if ( ++still > 400 ) { /* the pointer finds nothing to do */
                    battleKey( 'd' );
                    still = 0;
                }
                const int x = roll( GAME_W ), y = 60 + roll( 500 );
                battleMouse( x, y, false, false );
                int px, py;
                const int f = battlePointer( px, py );
                ++aims[f];
                if ( !roll( 40 ) && shots < 4 ) {
                    show();
                    save( name + "_" + std::to_string( ++shots ) );
                }
                if ( f && f != 5 && f != 6 && ( f > 2 || !roll( 4 ) ) ) {
                    battleMouse( x, y, true, true );
                    battleMouse( x, y, false, false );
                    ++clicks;
                    orders += battleFight().tells > 0;
                    check( !battleWaits() || f == 5, "a click does what the pointer says", number, f );
                    still = 0;
                }
                if ( battleSays( title, text ) )
                    check( strlen( text ) > 40, "a stack's text", number );
            }
            show();
            if ( steps % ( number >= 200 ? 3 : 7 ) == 0 )
                same( "the picture of the battle", steps, number );
            if ( steps % 500 == 250 && shots < 7 && !battleWaits() )
                save( name + "_" + std::to_string( ++shots ) );
        }
        const double part = double( stats.drawnPx - drawn ) / std::max( steps, 1 ) / ( GAME_W * GAME_H ) / ( 1 + 1.0 / 7 );
        check( battleFight().winner >= 0, "the battle ends", number, steps );
        Outcome how;
        static Force mine[ARMY], theirs[ARMY];
        int experience = 0;
        check( !battleDone( how, mine, theirs, experience ), "it is not over before it is read", number );
        for ( int i = 0; i < 1000; ++i )
            battleStep( 16 );
        same( "the result", 0, number );
        save( name + "_end" );
        battleMouse( 580, 540, true, true );
        battleMouse( 580, 540, false, false );
        check( battleDone( how, mine, theirs, experience ), "the result's button", number );
        int left[2] = {};
        for ( int i = 0; i < ARMY; ++i )
            left[0] += mine[i].who != NOBODY, left[1] += theirs[i].who != NOBODY;
        check( how == BATTLE_WON ? left[0] && !left[1] && experience > 0 : !left[0] && left[1], "what is left", left[0], left[1] );
        printf( "battle %d on %d%s: %s, %d stacks, %d rounds, %d steps, %d clicks, %.0f%% of the picture a step, palette %.1f dB, memory %zu KB at most; aims", number, w.ground,
                w.shore ? " (shore)" : "", how == BATTLE_WON ? "won" : "lost", battleFight().count, battleFight().round, steps, clicks, part * 100, palettePsnr(), peak / 1024 );
        for ( int i = 0; i < 20; ++i )
            if ( aims[i] )
                printf( " %d:%d", i, aims[i] );
        printf( "\n" );
        battleClose();
        touchAll();
        show();
        check( !memcmp( map, out, sizeof out ), "the map after the battle", number );
        check( memoryNow == memory, "the battle's memory", int( memoryNow - memory ) );
    }

    /* ---- the map's part ---- */
    void onMap( const Archives & a, const char * file )
    {
        int fought[3] = {}, guards = 0, towns = 0;
        for ( int round = 0; round < 6; ++round ) {
            if ( !screenLoad( a, ADVENTURE, file, true ) || !worldPlays() )
                return check( false, "the map is loaded again", round );
            cacheSize( 1024 * 1024 );
            const World & w = world();
            for ( int step = 0; step < 6000 && w.now < MOST_HEROES; ++step ) {
                if ( !w.hero().walking ) {
                    if ( w.hero().points < 200 )
                        worldEndTurn();
                    worldClick( w.hero().x + roll( 19 ) - 9, w.hero().y + roll( 19 ) - 9, w.hero().z );
                    worldGo();
                }
                worldStep( 70 );
                worldEntered();
                worldMet();
                const Battle * const b = worldBattle();
                if ( !b )
                    continue;
                const Thing & t = map().thing[b->thing];
                const bool town = map().kind[t.kind].id == 98;
                ( town ? towns : guards ) += 1;
                int sum = 0;
                for ( const Force & f : b->army[1] )
                    if ( f.who != NOBODY )
                        sum += f.many, check( f.many > 0, "an empty stack" );
                check( town || sum == ( t.amount & ~SAME_AMOUNT ), "how many attack", sum, t.amount );
                check( b->ground < 8 && b->name[0], "where it is", b->ground );
                static Force half[ARMY], none[ARMY];
                for ( int i = 0; i < ARMY; ++i ) {
                    none[i] = half[i] = { NOBODY, 0 };
                    if ( b->army[1][i].who != NOBODY && b->army[1][i].many > 1 )
                        half[i] = { b->army[1][i].who, static_cast<uint16_t>( b->army[1][i].many / 2 ) };
                }
                const int thing = b->thing, heroes = w.heroes, id = w.hero().id;
                const int luck = roll( 100 );
                const Outcome how = luck < 75 ? BATTLE_WON : luck < 87 ? BATTLE_FLED : BATTLE_LOST;
                static Force mine[ARMY];
                memcpy( mine, b->army[0], sizeof mine );
                ++fought[how];
                worldFought( how, how == BATTLE_WON ? mine : none, how == BATTLE_WON ? none : half, how == BATTLE_WON ? 40 : 0 );
                if ( how == BATTLE_WON ) {
                    check( town ? map().thing[thing].owner == w.player : map().thing[thing].z == NOWHERE, "the beaten ones are gone" );
                    check( w.heroes == heroes && w.hero().id == id && w.hero().experience >= 40, "the winner" );
                }
                else {
                    bool there = false, waits = false;
                    for ( int i = 0; i < w.heroes; ++i )
                        there |= w.list[i].id == id;
                    for ( int i = 0; i < OFFERS; ++i )
                        waits |= w.offered[i] && w.offer[i].id == id && w.offer[i].army[0].many == 1 && w.offer[i].army[1].who == NOBODY;
                    check( w.heroes == heroes - 1 && !there && waits == ( how == BATTLE_FLED ), "the loser", w.heroes, waits );
                    int left = 0;
                    for ( const Force & f : half )
                        left += f.who == NOBODY ? 0 : f.many;
                    check( town || ( map().thing[thing].amount & ~SAME_AMOUNT ) == std::max( left, 1 ), "those who are left", left );
                    check( w.now == MOST_HEROES || w.hero().z != NOWHERE, "the next hero", w.now );
                    same( "the map without the hero", step, round );
                }
            }
        }
        printf( "on the map: %d battles with creatures, %d for towns; won %d, lost %d, fled %d\n", guards, towns, fought[0], fought[1], fought[2] );
        check( fought[0] + fought[1] + fought[2], "battles" );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return 1;
    static Archives a;
    where = argv[3];
    const int from = argc > 4 ? atoi( argv[4] ) : 0, to = argc > 5 ? atoi( argv[5] ) : from + 3;
    if ( !a.open( argv[1] ) || !textLoad( a.pictures ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !screenLoad( a, ADVENTURE, argv[2], true ) || !worldPlays() ) {
        printf( "%s\n", lastError ? lastError : "nobody to play for" );
        return 1;
    }
    cacheSize( 3072 * 1024 );
    if ( !from ) {
        numbers();
        rules( 3000 );
    }
    dice = static_cast<uint32_t>( from * 77 + 1000 );
    if ( from < 0 )
        onMap( a, argv[2] );
    for ( int i = from; i >= 0 && i < to; ++i )
        screen( a, i );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
