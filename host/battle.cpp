/*
 * pico-heroes - battles on the PC: h3battle DATA-DIR MAP OUT-DIR [FROM TO]; FROM -1: the map's part,
 * from 200 on: each three of the creatures, from 300 on: each spell, from 500 on: sieges. Many battles that the computer fights with
 * itself, by the rules alone; then some on the screen, with a look at the picture after every step.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/heroes3/core/battle.h"
#include "../src/heroes3/core/prefs.h"
#include "../src/heroes3/core/book.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/towns.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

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
        s.book = true;
        s.power = roll( 16 );
        s.mana = 200;
        for ( uint8_t & k : s.can )
            k = static_cast<uint8_t>( roll( 4 ) );
        s.machines = static_cast<uint8_t>( roll( 8 ) );
        memset( s.spells, 255, sizeof s.spells );
    }

    void schools( uint8_t * can, const int grade )
    {
        for ( int i = FIRE_MAGIC; i <= EARTH_MAGIC; ++i )
            can[i] = static_cast<uint8_t>( grade );
    }

    int casts[SPELLS];
    /* a spell at random, at a random place that will do; what it says of itself is looked at */
    void someSpell( Fight & f, const int number )
    {
        const int id = QUICKSAND + roll( SPELLS - QUICKSAND ), me = f.team( f.now );
        if ( f.cannot( id ) )
            return;
        const Wants w = f.wants( id );
        int first = NO_HEX, second = NO_HEX;
        for ( int i = 0; i < 400 && w != WANTS_NOTHING; ++i ) {
            const int h = roll( HEXES ), to = roll( HEXES );
            if ( w == WANTS_TWO ? f.aimsNext( id, h, to ) : f.aims( id, h ) ) {
                first = h;
                second = w == WANTS_TWO ? to : NO_HEX;
                break;
            }
        }
        if ( w != WANTS_NOTHING && first == NO_HEX )
            return;
        const int round = f.round, mana = f.side[me].mana, price = f.price( me, id );
        const bool done = f.castSpell( id, first, second );
        int drained = 0;
        for ( int i = 0; i < f.tells; ++i )
            drained += f.tell[i].what == TOLD_LEECH && !f.tell[i].killed && f.f[f.tell[i].who].side != me ? f.tell[i].sum : 0;
        check( done && ( f.cast[me] || f.winner >= 0 || f.round > round ) && f.side[me].mana == mana - price - drained, "a spell is cast", number, id );
        check( f.tells > 0 && f.tell[0].what == TOLD_CAST && f.tell[0].sum == id, "a spell is told", number, id );
        ++casts[id];
    }

    void whole( const Fight & f, const int number )
    {
        int seen[HEXES] = {};
        for ( int i = 0; i < f.count; ++i ) {
            const Fighter & t = f.f[i];
            const int full = f.full( i );
            check( t.many <= t.was && t.risen <= t.many && ( t.many ? t.hp > 0 && t.hp <= full : t.hp == 0 ), "a stack's life", number, i );
            if ( !t.many )
                continue;
            for ( const int h : { static_cast<int>( t.at ), f.tail( i ) } )
                if ( h != -1 ) {
                    check( ( hexField( h ) || ( f.machine( i ) && h >= 0 && h < HEXES ) ) && !f.blocked[h] && !seen[h], "a stack's place", number, h );
                    if ( h >= 0 && h < HEXES )
                        ++seen[h];
                }
        }
        if ( f.now >= 0 )
            check( f.f[f.now].many && f.f[f.now].who != CATAPULT && f.f[f.now].who != CART && !f.still( f.now ) && !f.f[f.now].acted == !f.f[f.now].cheered, "whose turn", number, f.now );
        for ( int i = 0; i < f.spots; ++i )
            for ( int k = 0; k < f.spot[i].hexes; ++k )
                check( hexField( f.spot[i].hex[k] ) && f.blocked[f.spot[i].hex[k]] == ( f.spot[i].id == FORCE_FIELD ), "a spot", number, f.spot[i].id );
        check( f.tells < 160, "too much to tell", number, f.tells );
    }

    /* sieges: every battle is one for a town of the next type */
    void rules( const int battles, const bool sieges = false )
    {
        static Fight f;
        long rounds = 0, acts = 0, tells = 0;
        int aimed = 0, broken = 0, soaked = 0, towers = 0, walls = 0;
        int healed = 0, bolts = 0, placed = 0;
        int wins = 0, longest = 0, most = 0, strikes = 0, shots = 0, waits = 0;
        for ( int n = 0; n < battles; ++n ) {
            FightSide a = {}, b = {};
            const double value = 500.0 * ( 1 + roll( 200 ) );
            someArmy( a, value );
            someArmy( b, value );
            f.begin( a, b, static_cast<uint8_t>( roll( 9 ) ), !roll( 8 ), static_cast<uint32_t>( n * 7919 + 1 ),
                     sieges ? Siege{ static_cast<uint8_t>( 1 + n / 9 % 3 ), static_cast<uint8_t>( n % 9 ), static_cast<uint8_t>( 5 + roll( 20 ) ) } : Siege{} );
            whole( f, n );
            int k = 0;
            for ( ; f.winner < 0 && k < 5000; ++k ) {
                f.tells = 0;
                if ( f.arranging ) {
                    const int side = f.f[f.now].side, other = roll( f.count ), hex = roll( HEXES ), col = side ? HEX_COLS - 1 - hex % HEX_COLS : hex % HEX_COLS;
                    ++placed;
                    check( f.round == 0 && std::abs( a.can[TACTICS] - b.can[TACTICS] ) * 2 + 1 == f.arranging && ( a.can[TACTICS] > b.can[TACTICS] ) == !side, "who places his stacks", n, f.arranging );
                    check( f.cannot( MAGIC_ARROW ) && !f.act( { DO_DEFEND, 0, 0 } ) && !f.act( { DO_WAIT, 0, 0 } ), "only that, before the battle", n );
                    const bool his = f.f[other].side == side && f.f[other].many && !f.machine( other );
                    check( f.act( { DO_PICK, 0, f.f[other].at } ) == his && ( !his || f.now == other ), "another stack", n, other );
                    if ( const bool can = hexField( hex ) && f.canGo( hex ) && hex != f.f[f.now].at; f.act( { DO_MOVE, static_cast<uint8_t>( hex ), 0 } ) )
                        check( can && col <= f.arranging && f.f[f.now].at == hex, "a stack is placed", n, hex );
                    else
                        check( !can, "it cannot be placed", n, hex );
                    whole( f, n );
                    if ( !roll( 6 ) ) {
                        f.tells = 0;
                        check( f.act( f.think() ) && !f.arranging && ( f.round == 1 || f.winner >= 0 ), "the battle begins", n, f.round );
                        whole( f, n );
                    }
                    continue;
                }
                if ( f.aiming() ) { /* the catapult is the hero's */
                    int sum = 0, left = 0;
                    for ( const uint8_t w : f.wall )
                        sum += w;
                    Order o = f.think();
                    if ( roll( 2 ) )
                        o.target = PART_HEX[roll( PARTS )];
                    const bool there = [&] {
                        for ( int p = 0; p < PARTS; ++p )
                            if ( PART_HEX[p] == o.target && f.wall[p] )
                                return true;
                        return false;
                    }();
                    check( f.now < 0 && !f.act( { DO_DEFEND, 0, 0 } ) && f.act( o ) == there, "the catapult is aimed", n, o.target );
                    for ( const uint8_t w : f.wall )
                        left += w;
                    check( there ? left == sum - 1 || left == sum - 2 : left == sum, "what it broke", sum, left );
                    aimed += there;
                    whole( f, n );
                    continue;
                }
                if ( n % 2 && !roll( 3 ) ) {
                    someSpell( f, n );
                    whole( f, n );
                    most = std::max( most, f.tells );
                    if ( f.winner >= 0 )
                        break;
                    f.tells = 0;
                    if ( f.aiming() )
                        continue;
                }
                Order o = f.think();
                if ( f.canBreak( f.now ) && roll( 2 ) ) {
                    const Order at = { DO_BREAK, 0, PART_HEX[roll( PARTS )] };
                    bool there = false;
                    for ( int p = 0; p < PARTS; ++p )
                        there |= PART_HEX[p] == at.target && f.wall[p];
                    if ( there )
                        o = at;
                }
                if ( !roll( 20 ) && !f.f[f.now].waited && !f.machine( f.now ) )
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
                for ( int i = 0; i < f.tells; ++i ) {
                    broken += f.tell[i].what == TOLD_WALL && f.tell[i].sum && !f.tell[i].killed;
                    soaked += f.tell[i].what == TOLD_HURT && f.tell[i].who == BY_MOAT;
                    towers += f.tell[i].what == TOLD_TOWER;
                    healed += f.tell[i].what == TOLD_TENT;
                    bolts += f.tell[i].what == TOLD_SHOOT && f.f[f.tell[i].who].who == BALLISTA;
                    walls += o.what == DO_BREAK;
                }
                if ( !done )
                    break;
            }
            check( f.winner >= 0 && f.left( 1 - f.winner ) == 0 && ( n % 2 || f.left( f.winner ) > 0 ), /* a spell may kill all */ "the end", n, f.round );
            if ( f.winner < 0 )
                printf( "  battle %d: %d rounds, stacks %d and %d\n", n, f.round, f.left( 0 ), f.left( 1 ) );
            wins += f.winner == 0;
            acts += k;
            rounds += f.round;
            longest = std::max( longest, f.round );
            if ( f.round > 150 ) {
                printf( "  battle %d: %d rounds;", n, f.round );
                for ( int i = 0; i < f.count; ++i )
                    if ( f.f[i].many )
                        printf( " %d:%s %d at %d (%d shots)", f.f[i].side, worldCreature( f.f[i].who ).name, f.f[i].many, f.f[i].at, f.f[i].shots );
                for ( int i = 0; i < f.count; ++i )
                    for ( int c = 0; c < CHARMS + ILLS; ++c )
                        if ( f.f[i].many && ( c < CHARMS ? f.f[i].turns[c] : f.f[i].ill[c - CHARMS] ) )
                            printf( " (%d: %s)", i, worldSpell( c < CHARMS ? SHIELD + c : STONE_GAZE + c - CHARMS ).name );
                for ( int i = 0; i < f.count && f.now >= 0; ++i )
                    if ( f.f[i].many )
                        printf( " <%d foe %d strike %d speed %d many %d>", i, f.foe( f.now, i ), f.canStrike( f.f[f.now].at, f.f[i].at ), f.speed( i ), f.f[i].many );
                printf( "; now %d, think %d\n", f.now, f.now < 0 ? -1 : f.think().what );
            }
        }
        for ( int id = QUICKSAND; id < SPELLS; ++id )
            check( casts[id] > ( id == EARTHQUAKE && !sieges ? -1 : 5 ), "each spell is cast", id, casts[id] );
        printf( "%d battles: the left side won %d; %.1f rounds, %d at most; %.1f turns, %d blows, %d shots, %d waits; told %.1f a turn, %d at most\n", battles, wins,
                double( rounds ) / battles, longest, double( acts ) / battles, strikes, shots, waits, double( tells ) / std::max( acts, 1L ), most );
        printf( "  %d bolts of the ballistas, %d times the tents, %d stacks placed\n", bolts, healed, placed );
        check( bolts > 100 && healed > 100 && placed > 100, "the machines", bolts, healed );
        if ( sieges )
            printf( "  sieges: %d walls broken, %d times into the moat, %d shots of the towers, %d tellings of the cyclopes, %d aimed stones\n", broken, soaked, towers, walls, aimed );
    }

    /* each spell, by the numbers of the game's table */
    void spells()
    {
        static Fight f;
        const auto begin = [&]( const int who, const int many, const int whom, const int size, const int grade ) {
            FightSide a = {}, b = {};
            for ( int i = 0; i < ARMY; ++i )
                a.army[i] = b.army[i] = { NOBODY, 0 };
            a.army[0] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( many ) };
            b.army[0] = { static_cast<uint16_t>( whom ), static_cast<uint16_t>( size ) };
            a.hero = a.book = true;
            a.power = 5;
            a.mana = 100;
            schools( a.can, grade );
            memset( a.spells, 255, sizeof a.spells );
            f.begin( a, b, 5, false, 5 );
            f.stones = 0;
            memset( f.blocked, 0, sizeof f.blocked );
            while ( f.now >= 0 && f.f[f.now].side )
                f.act( { DO_DEFEND, 0, 0 } );
            f.cast[0] = false;
            f.tells = 0;
        };
        const auto life = [&]( const int i ) { return f.f[i].many ? ( f.f[i].many - 1 ) * worldCreature( f.f[i].who ).hp + f.f[i].hp : 0; };
        const auto hit = [&]( const int id, const int whom, const int grade, const int want ) {
            begin( 0, 10, whom, 100, grade );
            const int before = life( 1 );
            const bool done = f.castSpell( id, f.wants( id ) == WANTS_NOTHING ? static_cast<int>( NO_HEX ) : f.f[1].at );
            check( ( done == ( want > 0 ) || f.wants( id ) != WANTS_STACK ) && before - life( 1 ) == want, worldSpell( id ).name, before - life( 1 ), want );
        };
        hit( MAGIC_ARROW, 56, 0, 60 );
        hit( MAGIC_ARROW, 56, 3, 80 );
        hit( ICE_BOLT, 56, 2, 120 );
        hit( ICE_BOLT, 114, 0, 220 ); /* a fire elemental */
        hit( ICE_BOLT, 115, 0, 0 );
        hit( LIGHTNING, 112, 1, 270 );
        hit( LIGHTNING, 32, 1, 67 ); /* an iron golem: half */
        hit( IMPLOSION, 58, 3, 675 );
        hit( FIREBALL, 52, 1, 0 ); /* an efreet */
        hit( INFERNO, 58, 1, 70 );
        hit( ARMAGEDDON, 83, 3, 0 ); /* a black dragon */
        hit( ARMAGEDDON, 58, 3, 370 );
        hit( DEATH_RIPPLE, 58, 1, 0 );
        hit( DESTROY_UNDEAD, 58, 1, 60 );
        hit( TITANS_BOLT, 58, 0, 600 );
        begin( 12, 10, 58, 100, 1 ); /* angels */
        int low, high, l2, h2;
        f.guess( 0, 1, false, 0, low, high );
        check( f.speed( 0 ) == 12 && f.castSpell( HASTE, f.f[0].at ) && f.speed( 0 ) == 15, "haste", f.speed( 0 ) );
        check( !f.castSpell( BLESS, f.f[0].at ), "one spell a round" );
        f.cast[0] = false;
        check( f.castSpell( SLOW, f.f[1].at ) && f.speed( 1 ) == worldCreature( 58 ).speed * 3 / 4, "slow", f.speed( 1 ) );
        begin( 0, 10, 56, 100, 3 );
        f.guess( 0, 1, false, 0, low, high );
        check( f.wants( BLESS ) == WANTS_NOTHING && f.castSpell( BLESS ), "bless on all" );
        f.guess( 0, 1, false, 0, l2, h2 );
        check( l2 == h2 && h2 == high + 10, "bless", l2, high ); /* 1-3 each: 4 */
        begin( 0, 10, 2, 50, 1 );
        check( f.aims( BLIND, f.f[1].at ) && f.castSpell( BLIND, f.f[1].at ) && f.f[f.now].side == 0, "blind" );
        for ( int i = 0; i < 4; ++i ) {
            f.act( { DO_DEFEND, 0, 0 } );
            check( f.f[f.now].side == 0, "the blind do nothing", i );
        }
        f.act( { DO_DEFEND, 0, 0 } );
        check( !f.under( 1, BLIND ), "blindness passes" );
        begin( 0, 40, 58, 5, 1 );
        f.f[0].many = 10; /* thirty fell: 5 * 50 + 40 of life come back, for this battle */
        check( f.castSpell( RESURRECTION, f.f[0].at ) && f.f[0].many == 39 && f.f[0].risen == 29, "resurrection", f.f[0].many, f.f[0].risen );
        begin( 0, 10, 58, 5, 1 );
        check( f.castSpell( FIRE_ELEMENTAL ) && f.count == 3 && f.f[2].many == 10 && f.f[2].who == 114 && f.left( 0 ) == 1, "elementals", f.f[2].many );
        begin( 0, 10, 0, 5, 1 );
        check( f.castSpell( HYPNOTIZE, f.f[1].at ) && f.team( 1 ) == 0 && !f.foe( 0, 1 ), "hypnosis" );
        begin( 0, 10, 0, 5, 1 );
        check( f.castSpell( CLONE, f.f[0].at ) && f.f[2].many == 10 && f.f[2].stays == 5, "a clone" );
        begin( 0, 10, 56, 5, 1 );
        check( f.castSpell( FORCE_FIELD, 93 ) && f.blocked[93] && f.spots == 1, "a force field" );
        for ( int i = 0; i < 6; ++i )
            f.act( { DO_DEFEND, 0, 0 } );
        check( !f.blocked[93] && !f.spots, "it passes", f.spots );
    }

    void walls()
    {
        static Fight f;
        int d = 0; /* the defender's stack; the catapult is before it */
        const auto begin = [&]( const int who, const int whom, const uint8_t fort, const uint8_t type ) {
            FightSide a = {}, b = {};
            for ( int i = 0; i < ARMY; ++i )
                a.army[i] = b.army[i] = { NOBODY, 0 };
            a.army[0] = { static_cast<uint16_t>( who ), 1000 };
            b.army[0] = { static_cast<uint16_t>( whom ), 1000 };
            a.hero = a.book = true;
            a.mana = 100;
            memset( a.spells, 255, sizeof a.spells );
            f.begin( a, b, 5, false, 5, { fort, type, 10 } );
            f.cast[0] = false;
            for ( d = 0; !f.f[d].side; )
                ++d;
        };
        int low, high, l2, h2, sum = 0;
        begin( 2, 0, 3, 0 ); /* archers before a castle */
        for ( const int p : { WALL_UPPER, WALL_LOWER } )
            sum += f.wall[p];
        check( sum == 5 || sum == 6 || sum == 4 || sum == 3, "a castle's walls", sum );
        check( f.wall[TOWER_KEEP] == 2 && f.wall[TOWER_UPPER] == 2 && f.f[0].many < 1000, "the towers shoot first", f.f[0].many );
        check( f.walled( 0, d ) && !f.walled( d, 0 ), "the walls hide" );
        f.guess( 0, d, true, 0, low, high );
        memset( f.wall, 0, sizeof f.wall );
        f.f[0].at = 86, f.f[d].at = 100; /* through the gate that is no more */
        f.guess( 0, d, true, 0, l2, h2 );
        check( !f.walled( 0, d ) && ( l2 == low * 2 || l2 == low * 2 + 1 ), "no walls, no loss", low, l2 );
        begin( 0, 0, 2, 0 );
        check( !f.wall[TOWER_UPPER] && f.wall[TOWER_KEEP] && f.wall[THE_GATE] == 2 && f.wet( 0, 11 ), "a citadel" );
        check( !f.stands( 0, GATE_IN ) && !f.stands( 0, GATE_OUT ) && f.stands( d, GATE_IN ), "the gate knows its own" );
        f.f[0].at = GATE_BRIDGE;
        check( !f.stands( d, GATE_IN ), "somebody is on the bridge" );
        f.f[0].at = 90;
        f.f[d].at = GATE_IN;
        check( f.stands( 0, GATE_OUT ), "the gate is open" );
        f.f[d].at = 100;
        f.wall[THE_GATE] = 0;
        check( f.stands( 0, GATE_IN ), "the gate is broken" );
        check( f.price( 0, EARTHQUAKE ) > 0 && ( f.now != 0 || !f.cannot( EARTHQUAKE ) ), "an earthquake" );
        begin( 0, 0, 1, 7 );
        check( !f.wall[TOWER_KEEP] && !f.wet( 0, 11 ) && f.f[0].many == 1000, "a fort: neither towers nor a moat", f.f[0].many );
        begin( 0, 0, 2, 7 );
        check( f.wet( 0, 10 ) && f.wet( 0, GATE_BRIDGE ) && !f.wet( d, GATE_BRIDGE ), "a broad moat" );
        begin( 0, 0, 2, 2 );
        check( f.spots == 10 && f.spot[0].grade == TOWN_MINE && f.spellDamage( LAND_MINE, TOWN_MINE, 1, 0 ) == 150, "the mines" );
        begin( 0, 0, 0, 0 );
        check( !f.outside( 100 ) && f.cannot( EARTHQUAKE ), "no walls" );
    }

    /* the secondary skills */
    void abilities()
    {
        static Fight f;
        const auto duel = [&]( const int mine, const int level, const int theirs, const int other, const bool shot, const int want ) {
            FightSide a = {}, b = {};
            for ( int i = 0; i < ARMY; ++i )
                a.army[i] = b.army[i] = { NOBODY, 0 };
            a.army[0] = { static_cast<uint16_t>( shot ? 28 : 0 ), 100 };
            b.army[0] = { 56, 100 };
            a.can[mine] = static_cast<uint8_t>( level );
            b.can[theirs] = static_cast<uint8_t>( other );
            int low, high, l0, h0;
            FightSide c = a, d = b;
            c.can[mine] = d.can[theirs] = 0;
            f.begin( c, d, 5, false, 5 );
            f.guess( 0, 1, shot, 0, l0, h0 );
            f.begin( a, b, 5, false, 5 );
            f.guess( 0, 1, shot, 0, low, high );
            check( std::abs( high * 100 - h0 * want ) <= 200, "a skill in the battle", mine * 100 + theirs, high * 100 / h0 );
        };
        duel( OFFENSE, 3, LUCK, 0, false, 130 );
        duel( OFFENSE, 3, ARMORER, 3, false, 110 );
        duel( ARCHERY, 3, LUCK, 0, false, 100 );
        FightSide a = {}, b = {};
        for ( int i = 0; i < ARMY; ++i )
            a.army[i] = b.army[i] = { NOBODY, 0 };
        a.army[0] = b.army[0] = { 0, 100 };
        a.can[LEADERSHIP] = 2;
        f.begin( a, b, 5, false, 5 );
        check( f.spirits( 0 ) == 3 && f.spirits( 1 ) == 1, "leadership", f.spirits( 0 ), f.spirits( 1 ) );
        a.can[BALLISTICS] = 3;
        a.can[OFFENSE] = 0;
        f.begin( a, b, 5, false, 5, { 1, 0, 10 } );
        int sum = 0;
        for ( const uint8_t w : f.wall )
            sum += w;
        check( f.aiming() && f.now < 0, "ballistics" );
        const Order o = f.think();
        f.act( o );
        check( f.aiming(), "two stones" );
        f.act( f.think() );
        for ( const uint8_t w : f.wall )
            sum -= w;
        check( !f.aiming() && f.now >= 0 && sum == 4, "both of them hit", sum );
    }

    /* what creatures do beside blows */
    void beasts()
    {
        static Fight f;
        int d = 0;
        const auto begin = [&]( const int who, const int many, const int whom, const int size, const uint32_t seed, const bool heroes = false ) {
            FightSide a = {}, b = {};
            for ( int i = 0; i < ARMY; ++i )
                a.army[i] = b.army[i] = { NOBODY, 0 };
            a.army[0] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( many ) };
            b.army[0] = { static_cast<uint16_t>( whom ), static_cast<uint16_t>( size ) };
            a.hero = b.hero = heroes;
            a.book = b.book = heroes;
            a.mana = b.mana = heroes ? 100 : 0;
            memset( a.spells, 255, sizeof a.spells );
            memset( b.spells, 255, sizeof b.spells );
            f.begin( a, b, 1, false, seed );
            d = 1;
            f.stones = 0;
            memset( f.blocked, 0, sizeof f.blocked );
        };
        const auto told = [&]( const Told what, const int sum = -1 ) {
            int n = 0;
            for ( int i = 0; i < f.tells; ++i )
                n += f.tell[i].what == what && ( sum < 0 || f.tell[i].sum == sum );
            return n;
        };
        /* side by side, the first one strikes once; gives how often of 400 it did it */
        const auto often = [&]( const int who, const int whom, const int id, const auto & then ) {
            int n = 0;
            for ( int k = 0; k < 400; ++k ) {
                begin( who, 100, whom, 2000, static_cast<uint32_t>( k * 7919 + 3 ) );
                f.f[0].at = 90;
                f.f[1].at = static_cast<uint8_t>( f.nature( 1 ).does & WIDE ? 91 : 91 );
                do
                    f.act( { DO_DEFEND, 0, 0 } );
                while ( f.now == 1 );
                f.f[1].defends = false;
                f.tells = 0;
                if ( f.now != 0 || !f.act( { DO_STRIKE, 90, 91 } ) )
                    continue;
                if ( told( TOLD_KNACK, id ) ) {
                    ++n;
                    then();
                }
            }
            return n;
        };
        const auto nothing = [] {};
        const auto near = [&]( const int n, const int want, const char * what ) { check( std::abs( n - want ) < 40 || ( want == 400 && n > 380 ), what, n, want ); };
        near( often( 76, 0, STONE_GAZE, [&] { check( f.ill( 1, STONE_GAZE ) == ( f.f[1].ill[0] > 0 ) && !told( TOLD_STRIKE ) == false, "a stone" ); } ), 80, "medusas" );
        near( often( 24, 0, BLIND, nothing ), 80, "unicorns" );
        near( often( 24, 58, BLIND, nothing ), 0, "unicorns and the dead" );
        near( often( 59, 0, DISEASE, [&] { check( f.guard( 1 ) == worldCreature( 0 ).defense - 2, "the ill are weaker", f.guard( 1 ) ); } ), 80, "zombies" );
        near( often( 59, 56, DISEASE, nothing ), 0, "zombies and the dead" );
        near( often( 69, 0, AGE, [&] { check( f.full( 1 ) == 5, "the old have half of the life", f.full( 1 ) ); } ), 80, "ghost dragons" );
        near( often( 81, 0, PARALYZE, nothing ), 80, "scorpicores" );
        near( often( 93, 0, THUNDERBOLT, nothing ), 80, "thunderbirds" );
        near( often( 109, 4, POISON, [&] { check( f.f[1].venom >= 10 && f.full( 1 ) < 25, "the poisoned", f.full( 1 ) ); } ), 120, "wyvern monarchs" );
        near( often( 141, 0, CURSE, nothing ), 200, "mummies" );
        near( often( 105, 0, WEAKNESS, nothing ), 400, "dragon flies" );
        near( often( 135, 0, ACID_BREATH, [&] { check( f.f[1].rays >= 3 && f.f[1].rays % 3 == 0, "acid", f.f[1].rays ); } ), 400, "rust dragons" );
        near( often( 22, 8, BIND, [&] {
                  check( f.held( 1 ) || !f.f[0].many, "it is bound", f.f[0].many, f.f[0].at );
                  if ( f.now == 1 ) {
                      check( !f.canGo( 93 ) && f.canStrike( f.f[1].at, 90 ), "the bound can only strike" );
                      f.f[0].at = 120;
                      check( !f.held( 1 ), "till the tree goes away" );
                  }
              } ), 400, "dendroids" );
        /* a stone: nothing is asked of it, a blow does half, and then it is awake */
        begin( 0, 10, 0, 100, 5 );
        int low, high, l2, h2;
        f.guess( 0, 1, false, 0, low, high );
        f.f[1].ill[0] = 3;
        f.guess( 0, 1, false, 0, l2, h2 );
        check( h2 == high / 2, "stones are hard", h2, high );
        /* the dragon flies take the good spells */
        begin( 105, 10, 0, 1000, 5 );
        f.f[0].at = 90;
        f.f[1].at = 91;
        f.f[1].turns[BLESS - SHIELD] = 5;
        while ( f.now == 1 )
            f.act( { DO_DEFEND, 0, 0 } );
        f.act( { DO_STRIKE, 90, 91 } );
        check( !f.under( 1, BLESS ) && f.under( 1, WEAKNESS ), "good spells are gone" );
        /* wraiths and familiars */
        begin( 61, 5, 0, 10, 5, true );
        while ( f.round < 4 )
            f.act( { DO_DEFEND, 0, 0 } );
        check( f.side[1].mana <= 94 && f.side[0].mana == 100, "wraiths drain", f.side[1].mana );
        begin( 43, 5, 0, 10, 5, true );
        while ( f.now != 1 )
            f.act( { DO_DEFEND, 0, 0 } );
        f.side[0].mana = 0;
        const int price = f.price( 1, FIREBALL );
        check( f.castSpell( FIREBALL, 20 ) && f.side[0].mana == price / 5, "familiars", f.side[0].mana, price );
        /* a phoenix */
        begin( 0, 5000, 131, 10, 5 );
        f.f[0].at = 90;
        f.f[1].at = 91;
        while ( f.now == 1 )
            f.act( { DO_DEFEND, 0, 0 } );
        f.tells = 0;
        check( f.act( { DO_STRIKE, 90, 91 } ) && f.f[1].many == 2 && !f.f[1].casts && told( TOLD_RISE ) == 1 && f.winner < 0, "the phoenix rises", f.f[1].many );
        while ( f.now == 1 )
            f.act( { DO_DEFEND, 0, 0 } );
        check( f.now != 0 || f.act( { DO_STRIKE, 90, static_cast<uint8_t>( f.f[1].at ) } ), "again" );
        check( f.winner == 0, "but once", f.winner );
        /* fear */
        int fear = 0;
        for ( int k = 0; k < 400; ++k ) {
            begin( 0, 10, 132, 1, static_cast<uint32_t>( k * 7919 + 3 ) );
            f.act( { DO_DEFEND, 0, 0 } );
            fear += told( TOLD_FEAR ) != 0;
        }
        check( fear > 20 && fear < 90, "fear of the azure dragon", fear );
        /* the archangels raise, and may do it once */
        begin( 13, 2, 0, 10, 5 );
        f.f[1].side = 0;
        f.f[1].many = 1;
        f.f[1].was = 60;
        f.f[2] = f.f[1];
        f.f[2].side = 1;
        f.f[2].at = 95;
        f.f[2].many = 10;
        f.count = 3;
        while ( f.now != 0 )
            f.act( { DO_DEFEND, 0, 0 } );
        const int old = f.f[1].many;
        check( f.canTrick( f.f[1].at ) && f.act( { DO_TRICK, 0, f.f[1].at } ) && f.f[1].many == old + 20 && !f.f[1].risen && !f.tricks( 0 ), "archangels", f.f[1].many );
        /* demons */
        begin( 51, 7, 0, 10, 5 );
        f.f[2] = f.f[1];
        f.f[1].side = 0;
        f.f[1].many = 0;
        f.f[1].hp = 0;
        f.f[1].was = 60;
        f.f[2].at = 95;
        f.count = 3;
        while ( f.now != 0 )
            f.act( { DO_DEFEND, 0, 0 } );
        const int want = std::min( { 60, 600 / 35, 350 / 35 } );
        check( f.canTrick( f.f[1].at ) && f.think().what == DO_TRICK && f.act( { DO_TRICK, 0, f.f[1].at } ) && f.count == 4 && f.f[3].who == 48 && f.f[3].many == want && f.f[1].gone && f.lying( f.f[1].at, 0 ) != 1, "pit lords", f.f[3].many, want );
        Force left[ARMY];
        f.remains( 0, left );
        check( left[0].who == 51 && left[1].who == 48 && left[1].many == want, "the demons stay", left[1].many );
        /* the enchanters in the first round */
        begin( 136, 5, 0, 10, 5 );
        while ( f.round < 2 )
            f.act( { DO_DEFEND, 0, 0 } );
        check( f.f[0].casts == 4, "enchanters", f.f[0].casts );
        while ( f.round < 5 )
            f.act( { DO_DEFEND, 0, 0 } );
        check( f.f[0].casts == 3, "enchanters rest", f.f[0].casts );
        /* genies, ogres, elementals: on their own; the faerie dragons on the enemy */
        for ( const int who : { 37, 91, 123, 125, 127, 129, 134 } )
            for ( int k = 0; k < 40; ++k ) {
                begin( who, 5, who == 134 ? 58 : 0, 100, static_cast<uint32_t>( k * 77 + 1 ) );
                f.f[2] = f.f[1];
                f.f[2].at = 95;
                f.f[1].side = who == 134;
                f.count = 3;
                while ( f.now != 0 )
                    f.act( { DO_DEFEND, 0, 0 } );
                f.tells = 0;
                const int c = f.f[0].casts, life = f.f[1].many + f.f[2].many;
                check( f.canTrick( f.f[1].at ) && f.act( { DO_TRICK, 0, f.f[1].at } ) && f.f[0].casts == c - 1 && f.tell[0].what == TOLD_CAST && f.tell[0].who == 0, "a spell of its own", who, k );
                bool any = false;
                for ( const uint8_t n : f.f[1].turns )
                    any |= n != 0;
                check( who == 134 ? f.f[1].many + f.f[2].many <= life : any, "it works", who, k );
            }
    }

    /* war machines and tactics */
    void machines()
    {
        static Fight f;
        FightSide a = {}, b = {};
        for ( int i = 0; i < ARMY; ++i )
            a.army[i] = b.army[i] = { NOBODY, 0 };
        a.army[0] = { 0, 10 };
        a.army[1] = { 2, 5 };
        b.army[0] = { 56, 2000 };
        a.hero = b.hero = true;
        a.machines = 7;
        const auto find = [&]( const int who ) {
            for ( int i = 0; i < f.count; ++i )
                if ( f.f[i].who == who )
                    return i;
            return -1;
        };
        const auto until = [&]( const int who ) { /* its turn */
            for ( int i = 0; i < 60 && f.winner < 0 && f.f[f.now].who != who; ++i ) {
                f.tells = 0;
                f.act( { DO_DEFEND, 0, 0 } );
            }
            f.tells = 0;
            return f.f[f.now].who == who;
        };
        const auto told = [&]( const Told what ) {
            int n = 0;
            for ( int i = 0; i < f.tells; ++i )
                n += f.tell[i].what == what;
            return n;
        };
        f.begin( a, b, 5, false, 5 );
        check( f.count == 6 && find( CATAPULT ) < 0 && f.left( 0 ) == 2, "three machines", f.count );
        check( until( BALLISTA ) && !f.led( f.now ), "the ballista's turn" );
        int low, high;
        const int foe = find( 56 );
        f.guess( f.now, foe, true, 0, low, high );
        const Creature & c = worldCreature( BALLISTA );
        check( high == 1 || high == 2, "a bolt", low, high );
        printf( "ballista: %d-%d, shots %d: %d-%d\n", c.low, c.high, c.shots, low, high );
        const int shots = f.f[f.now].shots;
        check( shots == c.shots && f.act( f.think() ) && told( TOLD_SHOOT ) == 1 && f.f[find( BALLISTA )].shots == shots, "a bolt with the cart beside", told( TOLD_SHOOT ) );
        f.f[find( CART )].many = 0;
        f.f[find( CART )].hp = 0;
        check( until( BALLISTA ) && f.act( f.think() ) && f.f[find( BALLISTA )].shots == shots - 1, "and without it", f.f[find( BALLISTA )].shots );
        a.can[ARTILLERY] = 3;
        a.attack = 9;
        f.begin( a, b, 5, false, 5 );
        check( until( BALLISTA ) && f.led( f.now ), "a gunner leads it" );
        f.guess( f.now, foe, true, 0, low, high );
        check( low == 17 && high == 25, /* 20-30, +70% against those who defend themselves, from afar half */ "ten times the bolt, and the attack", low, high );
        check( f.act( f.think() ) && told( TOLD_SHOOT ) == 2 && told( TOLD_DEATH_BLOW ) == 2, "two bolts, both twice as strong", told( TOLD_SHOOT ), told( TOLD_DEATH_BLOW ) );
        for ( int skill = 0; skill < 4; ++skill ) {
            a.can[FIRST_AID] = static_cast<uint8_t>( skill );
            a.army[1] = { 12, 5 }; /* angels: 200 */
            f.begin( a, b, 5, false, 5 );
            check( !f.canHeal( 1 ) && f.f[1].hp == 200, "nobody is hurt" );
            f.f[1].hp = 20;
            check( until( TENT ) && f.led( f.now ) == ( skill > 0 ) && f.canHeal( 1 ) && !f.canHeal( 0 ) && !f.canHeal( find( BALLISTA ) ), "the wounded", skill );
            const int was = f.f[1].hp;
            check( f.act( f.think() ) && told( TOLD_TENT ) == 1, "first aid", skill );
            const int life = f.f[1].hp - was;
            check( skill ? life == 25 + 25 * skill : life > 0 && life <= 25, "its measure", skill, life );
        }
        f.begin( a, b, 5, false, 5, { 1, 0, 10 } );
        const int engine = find( CATAPULT );
        check( engine >= 0 && f.f[engine].at == CATAPULT_HEX, "the catapult stands there", engine );
        f.f[engine].many = 0;
        f.f[engine].hp = 0;
        int before = 0, after = 0;
        for ( const uint8_t w : f.wall )
            before += w;
        for ( const int round = f.round; f.winner < 0 && f.round < round + 2; f.tells = 0 )
            f.act( { DO_DEFEND, 0, 0 } );
        for ( const uint8_t w : f.wall )
            after += w;
        check( before == after, "a broken catapult throws nothing", before, after );
        a.can[TACTICS] = 3;
        b.can[TACTICS] = 1;
        f.begin( a, b, 5, false, 5 );
        check( f.arranging == 5 && f.now == 0 && f.round == 0, "tactics", f.arranging );
        b.can[TACTICS] = 3;
        f.begin( a, b, 5, false, 5 );
        check( !f.arranging && f.round == 1, "both know the same", f.arranging );
        a.can[TACTICS] = 0;
        f.begin( a, b, 5, false, 5 );
        check( f.arranging == 7 && f.f[f.now].side == 1, "the enemy's tactics", f.arranging );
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

    /* the hero of the map knows everything */
    void wizard( const int power, const int grade )
    {
        Hero & h = const_cast<World &>( world() ).list[world().now];
        h.book = true;
        h.mana = 990;
        h.skill[2] = static_cast<uint8_t>( power );
        for ( Able & k : h.able )
            k = {};
        for ( int i = 0; i < 4 && grade; ++i )
            h.able[i] = { static_cast<uint8_t>( FIRE_MAGIC + i ), static_cast<uint8_t>( grade ) };
        memset( h.spells, 255, sizeof h.spells );
    }

    /* the book over the battle: a spell is chosen by a click; -1: none */
    int fromBook( const Archives & a, const int number, const bool keep )
    {
        battleKey( 'c' );
        if ( !battleBook() )
            return -1;
        check( bookOpen( a, &battleFight() ), "the book in a battle", number );
        same( "the book over the battle", 0, number );
        if ( keep )
            save( "book" + std::to_string( number ) );
        for ( int i = 0; i < 200 && !bookDone(); ++i ) {
            if ( !roll( 6 ) )
                bookTurn( roll( 3 ) - 1 );
            if ( !roll( 12 ) )
                bookSchool( 1 );
            bookMouse( 90 + 117 + roll( 390 ), 92 + roll( 290 ), true, 0 );
            static Ask said;
            if ( bookSays( said ) )
                bad += asks( a, out, "book-battle", said, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
        }
        same( "the book, turned", 1, number );
        const int id = bookChosen();
        bookClose();
        touchAll();
        return id;
    }

    /* one spell, shown from its beginning to its end */
    void oneSpell( const Archives & a, const int id, const int grade )
    {
        Battle w = {};
        for ( int s = 0; s < 2; ++s )
            for ( int i = 0; i < ARMY; ++i ) {
                static const uint16_t who[2][ARMY] = { { 2, 6, 26, 60, 34, 10, 14 }, { 56, 4, 32, 92, 18, 40, 58 } };
                w.army[s][i] = { who[s][i], static_cast<uint16_t>( 40 / ( 1 + i ) ) };
            }
        if ( id == RESURRECTION || id == SACRIFICE || id == ANIMATE_DEAD )
            w.army[0][1] = { static_cast<uint16_t>( id == ANIMATE_DEAD ? 56 : 0 ), 3 };
        w.ground = static_cast<uint8_t>( id % 8 );
        w.seed = static_cast<uint32_t>( id * 7919 + 13 );
        if ( id == EARTHQUAKE )
            w.siege = { 3, static_cast<uint8_t>( grade ), 10 };
        snprintf( w.name, sizeof w.name, "somebody" );
        wizard( id == HYPNOTIZE ? 30 : 6, grade );
        const size_t memory = wordless();
        if ( !battleOpen( a, w ) )
            return check( false, lastError, id );
        touchAll();
        const Fight & f = battleFight();
        Fight & open = const_cast<Fight &>( f );
        for ( int i = 0; i < 4000 && !battleWaits(); ++i )
            battleStep( 16 );
        const std::string name = "spell" + std::to_string( id );
        if ( id == DISPEL || id == CURE )
            open.f[1].turns[WEAKNESS - SHIELD] = 3;
        if ( id == RESURRECTION || id == SACRIFICE || id == ANIMATE_DEAD ) /* most of them fell */
            open.f[1].was = 60;
        battleCast( id );
        const Wants wants = f.wants( id );
        for ( int turn = 0; turn < ( wants == WANTS_TWO ? 2 : wants != WANTS_NOTHING ); ++turn ) {
            bool found = false;
            int px, py;
            for ( int i = 0; i < 4000 && !found; ++i ) {
                const int x = 60 + roll( 680 ), y = 90 + roll( 450 );
                battleMouse( x, y, false, false );
                found = battlePointer( px, py ) >= SPELL_POINTER;
                if ( found && turn == 0 && ( wants == WANTS_HEX ) && ( x < 300 || x > 700 ) && i < 2000 )
                    found = false; /* for the picture's sake */
                if ( found ) {
                    if ( !turn )
                        same( "a spell is aimed", turn, id ), save( name + "_0" );
                    battleMouse( x, y, true, true );
                    battleMouse( x, y, false, false );
                }
            }
            check( found, "a place for the spell", id, turn );
        }
        check( f.cast[0] && f.side[0].mana < 990, worldSpell( id ).name, id );
        battleMouse( 400, 20, false, false );
        for ( int i = 0; i < 250; ++i ) {
            battleStep( 16 );
            if ( i % 5 == 0 )
                same( "the picture of a spell", i, id );
            if ( i == 24 || i == 55 || i == 80 || i == 249 ) {
                show();
                save( name + "_" + std::to_string( i ) );
            }
        }
        battleClose();
        check( wordless() == memory, "the spell's memory", id, int( memoryNow - memory ) );
        printf( "%s (%d), as %d: palette %.1f dB\n", worldSpell( id ).name, id, grade, palettePsnr() );
    }

    /* the same on the screen: the computer plays for both */
    void oneBeast( const Archives & a, const int number )
    {
        static const uint8_t who[] = { 22, 24, 59, 67, 69, 76, 81, 93, 105, 107, 109, 135, 136, 141, 13, 37, 51, 91, 125, 131, 132, 134, 61, 43, 53 };
        const int i = number % static_cast<int>( sizeof who ), it = who[i];
        Battle w = {};
        for ( int s = 0; s < 2; ++s )
            for ( Force & f : w.army[s] )
                f = { NOBODY, 0 };
        const int many = std::max( 3, 90000 / static_cast<int>( worldCreature( it ).value ) );
        w.army[0][0] = { who[i], static_cast<uint16_t>( many ) };
        w.army[0][2] = { 0, 30 };
        w.army[0][4] = { 10, 6 };
        w.army[1][1] = { 16, 1200 };
        w.army[1][2] = { 28, 40 };
        w.army[1][5] = { 16, 900 };
        w.ground = static_cast<uint8_t>( i % 8 );
        w.seed = static_cast<uint32_t>( number * 7919 + 13 );
        snprintf( w.name, sizeof w.name, "somebody" );
        wizard( 1, 0 );
        const_cast<World &>( world() ).list[world().now].book = false;
        const size_t memory = wordless();
        if ( !battleOpen( a, w ) )
            return check( false, lastError, it );
        touchAll();
        battleKey( 'a' );
        const Fight & f = battleFight();
        /* its dice are thrown before: such ones are taken that it does what it can, soon */
        static Fight trial;
        const auto does = [&]( const Fight & g ) {
            for ( int n = 0; n < g.tells; ++n )
                if ( const Tell & l = g.tell[n]; l.what == TOLD_KNACK || l.what == TOLD_CAST || l.what == TOLD_FEAR || l.what == TOLD_LEECH || l.what == TOLD_RISE )
                    return true;
            return false;
        };
        bool found = it == 53 || it == 43 || it == 51 || it == 125; /* there is no hero to take from, and the shield is a simple blow */
        for ( uint32_t k = 1; k < 60 && !found; ++k ) {
            trial = f;
            trial.seed = k * 7919;
            trial.tells = 0;
            for ( int n = 0; n < 40 && trial.winner < 0 && !found; ++n ) {
                trial.tells = 0;
                trial.act( trial.think() );
                found = does( trial );
            }
            if ( found )
                const_cast<Fight &>( f ).seed = k * 7919;
        }
        check( found || it == 61, "it can do something", it );
        int seen = 0, steps = 0, saved = 0;
        for ( ; steps < 30000 && f.winner < 0; ++steps ) {
            battleStep( 16 );
            const bool now = does( f );
            seen += now;
            if ( now && seen % 12 == 0 && saved < 14 ) {
                same( "a creature's doing", steps, it );
                save( "beast" + std::to_string( it ) + "_" + std::to_string( saved++ ) );
            }
            if ( steps % 97 == 0 )
                same( "a creature's battle", steps, it );
        }
        check( f.winner >= 0, "it ends", it );
        battleClose();
        check( wordless() == memory, "its memory", it, int( memoryNow - memory ) );
        printf( "%s: %d steps, %d with its own doings, palette %.1f dB\n", worldCreature( it ).plural, steps, seen, palettePsnr() );
    }

    /* harpies fly there, strike where they are seen, and go home: nothing else */
    void harpies( const Archives & a )
    {
        int blows = 0;
        for ( int time = 0; time < 6; ++time ) {
            Battle w = {};
            for ( int s = 0; s < 2; ++s )
                for ( Force & f : w.army[s] )
                    f = { NOBODY, 0 };
            w.army[0][3] = { static_cast<uint16_t>( 72 + time % 2 ), 40 };
            w.army[1][time] = { static_cast<uint16_t>( time < 3 ? 0 : 10 ), static_cast<uint16_t>( time < 3 ? 100 : 20 ) };
            w.ground = 2;
            w.seed = static_cast<uint32_t>( time * 7919 + 5 );
            snprintf( w.name, sizeof w.name, "somebody" );
            if ( !battleOpen( a, w ) )
                return check( false, lastError );
            touchAll();
            battleKey( 'a' );
            const Fight & f = battleFight();
            int seen = battleSeen( 0 ), moves = 0, home = seen, far = seen;
            bool strikes = false;
            const auto end = [&] {
                if ( strikes && home != far ) {
                    ++blows;
                    check( moves == 2 && seen == home, "harpies go there and home", moves, seen );
                }
                moves = 0;
                strikes = false;
                home = far = seen;
            };
            uint8_t who = 255;
            for ( int i = 0; i < 20000 && f.winner < 0; ++i ) {
                battleStep( 16 );
                if ( f.now != who ) {
                    end();
                    who = static_cast<uint8_t>( f.now );
                }
                for ( int n = 0; n < f.tells; ++n )
                    strikes |= f.tell[n].what == TOLD_STRIKE && f.tell[n].who == 0 && f.f[0].at == home;
                if ( battleSeen( 0 ) != seen ) {
                    seen = battleSeen( 0 );
                    ++moves;
                    if ( moves == 1 )
                        far = seen;
                    if ( blows < 2 && moves == 1 ) {
                        for ( int k = 0; k < 15; ++k )
                            battleStep( 16 );
                        show();
                        save( "harpies" + std::to_string( blows ) );
                    }
                }
            }
            battleClose();
        }
        check( blows > 3, "harpies strike", blows );
        printf( "%d blows of harpies\n", blows );
    }

    /* number: also the ground and the way it is played: by clicks at random places, or by the computer */
    /* from 1000 on the same ones, but the person is the one who is attacked; from 2000 on he surrenders, if he may */
    /* the same one as Quick Combat: only its result, over the map */
    void quickly( const Archives & a, const Battle & w, const int told )
    {
        static uint8_t map[sizeof out];
        memcpy( map, out, sizeof out );
        const size_t memory = wordless();
        const uint64_t from = nowUs();
        prefs.quick = 1;
        const bool opens = battleOpen( a, w );
        const int took = static_cast<int>( nowUs() - from );
        prefs.quick = 0;
        if ( !opens || !battleQuick() ) {
            check( false, lastError ? lastError : "a quick battle", told );
            battleClose();
            return;
        }
        check( battleQuick() && battleFight().winner >= 0 && !battleWaits(), "it is over at once", told );
        check( !( battleFight().fled && battleFight().winner != w.mine ), "the person's hero does not flee", told );
        for ( int i = 0; i < 20; ++i ) {
            battleMouse( roll( 800 ), roll( 500 ), i & 1, false );
            battleStep( 40 );
        }
        same( "a quick battle's result", 0, told );
        save( "quick" + std::to_string( told ) );
        size_t changed = 0;
        for ( int y = 0; y < OUT_H; ++y )
            for ( int x = 0; x < OUT_W; ++x )
                changed += ( x < 165 * 4 / 5 - 1 || x > 640 * 4 / 5 + 1 ) && map[y * OUT_W + x] != out[y * OUT_W + x];
        check( !changed, "the map around it", told, int( changed ) );
        Outcome how, theirHow;
        static Force left[2][ARMY];
        int experience = 0;
        check( !battleDone( how, theirHow, left[0], left[1], experience ), "it is to be read", told );
        battleMouse( 580, 540, true, true );
        battleMouse( 580, 540, false, false );
        check( battleDone( how, theirHow, left[0], left[1], experience ), "its button", told );
        check( ( how == BATTLE_WON ) == ( battleFight().winner == w.mine ), "whose it is", told );
        int stacks[2] = {};
        for ( int s = 0; s < 2; ++s )
            for ( const Force & f : left[s] )
                stacks[s] += f.who != NOBODY && f.many;
        check( how == BATTLE_WON ? stacks[0] : !stacks[0], "what is left", stacks[0], stacks[1] );
        printf( "  quick %d: %s, %d rounds, %d stacks, %d us, memory %zu KB\n", told, how == BATTLE_WON ? "won" : "lost", battleFight().round, stacks[how != BATTLE_WON], took, memoryPeak / 1024 );
        battleClose();
        touchAll();
        show();
        check( !memcmp( map, out, sizeof out ), "the map after a quick battle", told );
        check( wordless() == memory, "a quick battle's memory", int( memoryNow - memory ) );
    }

    void screen( const Archives & a, const int told )
    {
        const bool defends = told / 1000 & 1;
        bool sells = told / 1000 & 2, sold = false;
        const int number = told % 1000;
        Battle w = {};
        FightSide l = {}, r = {};
        const double value = 2000.0 * ( 1 + roll( 30 ) );
        someArmy( l, value * 1.3 );
        someArmy( r, value );
        const bool siege = number >= 500 && number < 800;
        w.around = number >= 800; /* a bank */
        w.hush = number >= 800 && number % 2;
        if ( siege ) {
            w.siege = { static_cast<uint8_t>( 3 - ( number - 500 ) / 9 % 3 ), static_cast<uint8_t>( number % 9 ), 12 };
            w.siege.type = static_cast<uint8_t>( ( number - 500 ) % 9 );
            l.army[2] = { static_cast<uint16_t>( 94 + number % 2 ), 12 };
            r.army[1] = { 0, 60 };
        }
        if ( number >= 200 && number < 500 ) { /* each creature in its turn, against its neighbours */
            for ( int i = 0; i < ARMY; ++i )
                l.army[i] = r.army[i] = { NOBODY, 0 };
            for ( int i = 0; i < 6; ++i )
                if ( const int who = ( ( number - 200 ) * 3 + i / 2 ) % CREATURES; used( who ) )
                    ( i & 1 ? r : l ).army[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( 1 + 4000 / worldCreature( who ).value ) };
        }
        memcpy( w.army[0], l.army, sizeof l.army );
        memcpy( w.army[1], r.army, sizeof r.army );
        w.ground = static_cast<uint8_t>( number % 9 );
        w.field = static_cast<uint8_t>( number % 7 == 6 && number % 9 < 8 ? FIELD_CURSED + number / 7 % ( FIELDS - FIELD_CURSED ) : number % 10 == 9 ? FIELD_SHORE : FIELD_LAND );
        w.seed = static_cast<uint32_t>( number * 7919 + 13 );
        snprintf( w.name, sizeof w.name, "somebody" );
        const bool magic = number % 2 && ( number < 200 || siege );
        if ( magic )
            wizard( 5, number % 4 );
        Hero & chief = const_cast<World &>( world() ).list[world().now];
        chief.machines = static_cast<uint8_t>( number * 3 % 8 );
        static const uint8_t arts[4] = { 0, TACTICS, ARTILLERY, FIRST_AID };
        for ( int i = 4; i < ABLE; i += 3 )
            chief.able[i] = { arts[( number + i / 7 ) % 4], static_cast<uint8_t>( arts[( number + i / 7 ) % 4] ? 1 + number % 3 : 0 ) };
        const_cast<World &>( world() ).list[world().now].able[5] = { BALLISTICS, static_cast<uint8_t>( siege ? number % 4 : 0 ) };
        const_cast<World &>( world() ).list[world().now].able[6] = { NECROMANCY, static_cast<uint8_t>( number % 3 ) };
        static Hero rival;
        if ( number % 3 == 2 && !siege ) { /* they have a hero too: each of the classes, each colour */
            rival = chief;
            rival.machines = 0;
            rival.type = static_cast<uint8_t>( number / 3 % 18 );
            rival.id = static_cast<uint8_t>( number * 5 % 128 );
            rival.owner = static_cast<uint8_t>( number / 3 % 8 );
            w.hero = &rival;
        }
        if ( defends ) {
            rival = chief;
            rival.type = static_cast<uint8_t>( number / 3 % 18 );
            rival.id = static_cast<uint8_t>( number * 5 % 128 );
            rival.owner = static_cast<uint8_t>( number / 3 % 8 );
            w.left = &rival;
            w.hero = number % 5 == 4 ? nullptr : &chief; /* a garrison alone */
            w.mine = 1;
        }
        sells &= w.hero && !( defends && siege );
        const_cast<World &>( world() ).have[GOLD] = 1000000;
        const size_t memory = wordless();
        static uint8_t map[sizeof out];
        touchAll();
        show();
        memcpy( map, out, sizeof out );
        memoryPeak = 0;
        if ( !sells )
            quickly( a, w, told );
        memoryPeak = 0;
        if ( !battleOpen( a, w ) ) {
            check( false, lastError, number );
            return;
        }
        const size_t peak = memoryPeak;
        touchAll();
        show();
        const std::string name = "battle" + std::to_string( told );
        save( name );
        const bool plays = number % 3 != 2;
        const uint32_t drawn = stats.drawnPx;
        int steps = 0, clicks = 0, aims[20] = {}, orders = 0, spells = 0, shots = 0, still = 0;
        if ( !plays )
            battleKey( 'a' );
        const char * text;
        int placed = 0, his = 0, throws = 0;
        for ( ; battleFight().winner < 0 && steps < 60000; ++steps ) {
            if ( battleFight().arranging && battleWaits() ) {
                if ( !placed++ ) {
                    battleMouse( 200, 300, false, false );
                    same( "the stacks are placed", steps, number );
                    save( name + "_tactics" );
                }
                if ( placed == 12 ) {
                    battleMouse( 213 + 80, 575, true, true );
                    same( "the next stack's button", steps, number );
                    battleMouse( 213 + 80, 575, false, false );
                }
                else if ( placed > 60 ) {
                    battleMouse( 419 + 80, 575, true, true );
                    battleMouse( 419 + 80, 575, false, false );
                    check( !battleFight().arranging, "Start combat", number );
                    same( "the battle begins", steps, number );
                }
            }
            battleStep( number >= 200 && !siege ? 8 : 16 );
            if ( sells && steps == 900 && battleFight().winner < 0 ) {
                battleKey( 's' );
                const bool asked = battleAsks( text );
                check( asked && strstr( text, "gold" ), "his price", number );
                printf( "    %s\n", text );
                battleAnswer( asked );
                sold = asked;
            }
            if ( battleWaits() && magic && battleHero() && !battleFight().arranging && !battleFight().cast[defends] && !roll( 30 ) ) {
                const int id = fromBook( a, number, !spells );
                if ( id >= 0 ) {
                    ++spells;
                    battleCast( id );
                }
            }
            if ( battleWaits() ) {
                if ( ++still > 400 ) { /* the pointer finds nothing to do */
                    battleKey( 27 );
                    if ( still > 420 ) {
                        battleKey( battleFight().arranging ? '\r' : 'd' );
                        still = 0;
                    }
                }
                const int x = roll( GAME_W ), y = 60 + roll( 500 );
                battleMouse( x, y, false, false );
                int px, py;
                const int f = battlePointer( px, py );
                ++aims[f >= SPELL_POINTER ? 19 : f];
                if ( !roll( 40 ) && shots < 4 ) {
                    show();
                    save( name + "_" + std::to_string( ++shots ) );
                }
                if ( f && f != 5 && f != 6 && ( f > 2 || !roll( 4 ) ) ) {
                    battleMouse( x, y, true, true );
                    battleMouse( x, y, false, false );
                    ++clicks;
                    orders += battleFight().tells > 0;
                    check( !battleWaits() || f == 5 || f >= SPELL_POINTER, "a click does what the pointer says", number, f );
                    still = 0;
                }
                static int asked;
                if ( f == 5 && battleWaits() && ( ++asked < 9 || !( asked % 50 ) ) )
                    battleMouse( x, y, true, true ), battleMouse( x, y, false, false );
                if ( battleSays( text ) )
                    check( strlen( text ) > 40, "a stack's text", number );
                static Tip about;
                about = {};
                if ( battleAbout( about ) ) { /* its window, closed by its button, a key or a click there */
                    static int views;
                    static uint8_t field[sizeof out], window[sizeof out];
                    touchAll();
                    show();
                    memcpy( field, out, sizeof out );
                    const size_t memory = wordless();
                    const uint32_t cache = cacheSize();
                    check( about.stays && about.many > 0 && about.left > 0 && about.health >= about.left, "what is told of a stack", number, about.many );
                    if ( !tipOpen( a, about, GAME_W / 2, GAME_H / 2 ) )
                        check( false, lastError, number );
                    else {
                        show();
                        memcpy( window, out, sizeof out );
                        touchAll();
                        show();
                        check( !memcmp( window, out, sizeof out ) && memcmp( field, out, sizeof out ), "the window about a stack", number );
                        if ( ++views < 4 )
                            save( name + "_about" + std::to_string( views ) );
                        check( tipMouse( 10, 10, true, true ) == TIP_NOTHING && tipMouse( 10, 10, false, false ) == TIP_NOTHING, "beside its button", number );
                        const int bx = ( GAME_W - 298 ) / 2 + 240, by = ( GAME_H - 311 ) / 2 + 250;
                        tipMouse( bx, by, true, true );
                        check( tipMouse( bx, by, false, false ) == TIP_OKAY, "its button", number );
                        tipClose();
                        show();
                        check( !memcmp( field, out, sizeof out ), "the field after the window", number );
                        check( wordless() - cacheSize() == memory - cache, "the window's memory", number, int( memoryNow - memory ) );
                    }
                }
            }
            show();
            if ( siege && ( steps == 60 || steps == 110 || steps == 150 || steps == 400 ) )
                save( name + "_s" + std::to_string( steps ) );
            if ( const Fight & f = battleFight(); f.tells && f.tell[0].what == TOLD_CAST && f.tell[0].killed != defends && ++throws % 40 == 0 && throws < 400 )
                save( name + "_his" + std::to_string( throws / 40 ) ); /* the other hero casts */
            if ( steps % ( number >= 200 && !siege ? 3 : 7 ) == 0 )
                same( "the picture of the battle", steps, number );
            if ( steps % 400 == 90 )
                bad += hold( a, out, name, 25, [&]( const int x, const int y, h3::Tip & t ) { return battleTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
            if ( steps % 500 == 250 && shots < 9 && !battleWaits() )
                save( name + "_" + std::to_string( ++shots ) );
        }
        const double part = double( stats.drawnPx - drawn ) / std::max( steps, 1 ) / ( GAME_W * GAME_H ) / ( 1 + 1.0 / 7 );
        check( battleFight().winner >= 0, "the battle ends", number, steps );
        Outcome how, theirHow;
        static Force mine[ARMY], theirs[ARMY];
        int experience = 0;
        check( !battleDone( how, theirHow, mine, theirs, experience ), "it is not over before it is read", number );
        for ( int i = 0; i < 1000; ++i )
            battleStep( 16 );
        same( "the result", 0, number );
        save( name + "_end" );
        battleMouse( 580, 540, true, true );
        battleMouse( 580, 540, false, false );
        check( battleDone( how, theirHow, mine, theirs, experience ), "the result's button", number );
        int left[2] = {};
        for ( int i = 0; i < ARMY; ++i )
            left[0] += mine[i].who != NOBODY, left[1] += theirs[i].who != NOBODY;
        if ( how == BATTLE_WON && number % 3 && ( !defends || w.hero ) ) {
            int dead = 0, had = 0;
            for ( const Force & f : mine )
                dead += f.who == 56 || f.who == 57 ? f.many : 0;
            for ( int i = 0; i < battleFight().count; ++i )
                had += battleFight().f[i].side == defends && ( battleFight().f[i].who == 56 || battleFight().f[i].who == 57 ) ? battleFight().f[i].many : 0;
            check( dead > had || left[0] == ARMY, "necromancy", dead, had );
        }
        check( theirHow == ( how == BATTLE_WON ? battleFight().fled ? BATTLE_FLED : BATTLE_LOST : BATTLE_WON ) && ( how == BATTLE_SOLD ) == sold, "how it was for both", how, theirHow );
        for ( int s = 0; s < 2; ++s )
            his += battleFight().side[s].hero && s != defends && battleFight().side[s].book ? battleMana( true ) : 0;
        check( how == BATTLE_WON ? left[0] && ( !left[1] || battleFight().fled ) && ( experience > 0 ) == ( !defends || w.hero ) : ( !left[0] != battleFight().fled ) && ( left[1] || magic ), "what is left", left[0], left[1] );
        printf( "battle %d on %d (%d): %s, %d stacks, %d rounds, %d steps, %d clicks, %d spells, his mana %d, %.0f%% of the picture a step, palette %.1f dB, memory %zu KB at most; aims", number, w.ground,
                w.field, how == BATTLE_WON ? battleFight().fled ? "won, he fled" : "won" : how == BATTLE_SOLD ? "sold" : "lost", battleFight().count, battleFight().round, steps, clicks, spells, his, part * 100, palettePsnr(), peak / 1024 );
        for ( int i = 0; i < 20; ++i )
            if ( aims[i] )
                printf( " %d:%d", i, aims[i] );
        printf( "\n" );
        battleClose();
        touchAll();
        show();
        check( !memcmp( map, out, sizeof out ), "the map after the battle", number );
        static Ask gets;
        while ( battleAfter( gets ) )
            bad += asks( a, out, "after", gets, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
        check( wordless() == memory, "the battle's memory", int( memoryNow - memory ) );
    }

    /* ---- the map's part ---- */
    void onMap( const Archives & a, const char * file )
    {
        int fought[3] = {}, guards = 0, towns = 0, forts = 0, razed = 0, left = 0;
        for ( int round = 0; round < 6; ++round ) {
            if ( !screenLoad( a, ADVENTURE, file, true ) || !worldPlays() )
                return check( false, "the map is loaded again", round );
            savages();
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
                const int kind = map().kind[t.kind].id;
                const bool gate = kind == 33 || kind == 219; /* a garrison: its guards are kept elsewhere, and it stays */
                check( town || gate || kind == 34 || kind == 79 || sum == ( t.amount & ~SAME_AMOUNT ), "how many attack", sum, kind );
                forts += b->siege.fort != 0;
                check( town ? b->siege.type < 9 && b->siege.fort < 4 && b->siege.built < 40 : !b->siege.fort, "the walls", b->siege.fort, b->siege.built );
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
                int which = -1, own = -1; /* a town taken loses its capitol, if its new master has one */
                for ( int i = 0; town && i < worldTowns(); ++i )
                    if ( worldTown( i ).thing == thing )
                        which = i;
                    else if ( worldTown( i ).owner == w.player )
                        own = i;
                const uint64_t halls = 7ull << TOWN_HALL;
                const bool two = own >= 0 && luck & 1;
                if ( town ) {
                    for ( int i = 0; i < worldTowns(); ++i )
                        if ( worldTown( i ).owner == w.player )
                            const_cast<Town &>( worldTown( i ) ).has &= ~( 1ull << CAPITOL );
                    const_cast<Town &>( worldTown( which ) ).has |= halls;
                    if ( two )
                        const_cast<Town &>( worldTown( own ) ).has |= halls;
                }
                worldFought( how, how == BATTLE_WON ? mine : none, how == BATTLE_WON ? none : half, how == BATTLE_WON ? 40 : 0 );
                if ( how == BATTLE_WON ) {
                    if ( town ) {
                        check( ( worldTown( which ).has & halls ) == ( two ? halls & ~( 1ull << CAPITOL ) : halls ), "the capitol of a town that was taken", which, two );
                        check( !two || worldTown( own ).has >> CAPITOL & 1, "his own capitol stays", own );
                        ++( two ? razed : left );
                    }
                    check( town || gate ? map().thing[thing].owner == w.player : map().thing[thing].z == NOWHERE, "the beaten ones are gone", kind );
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
                    check( gate || kind == 79 || town || ( map().thing[thing].amount & ~SAME_AMOUNT ) == std::max( left, 1 ), "those who are left", left );
                    check( w.now == MOST_HEROES || w.hero().z != NOWHERE, "the next hero", w.now );
                    same( "the map without the hero", step, round );
                }
            }
        }
        printf( "on the map: %d battles with creatures, %d for towns (%d with walls; the capitol went %d times, stayed %d); won %d, lost %d, fled %d\n", guards, towns, forts, razed, left, fought[0], fought[1], fought[2] );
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
        abilities();
        machines();
        spells();
        beasts();
        walls();
        rules( 3000 );
        memset( casts, 0, sizeof casts );
        rules( 3000, true );
        harpies( a );
    }
    dice = static_cast<uint32_t>( from * 77 + 1000 );
    if ( from < 0 )
        onMap( a, argv[2] );
    for ( int i = from; i >= 0 && i < to; ++i )
        if ( i >= 420 && i < 500 )
            oneBeast( a, i - 420 );
        else if ( i >= 300 && i < 500 )
            oneSpell( a, QUICKSAND + ( i - 300 ) % 60, i < 360 ? 1 : 3 );
        else
            screen( a, i );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
