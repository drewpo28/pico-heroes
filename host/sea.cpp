/*
 * pico-heroes3 - the sea and the spells for the map on the PC: h3sea DATA-DIR MAP OUT-DIR. Into boats and out of them, the ways
 * at sea, through the air and over the water take the days that were planned, the floating things, shipyards, all the spells,
 * the world from above and the list of towns under random clicks. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../src/core/ask.h"
#include "../src/core/atlas.h"
#include "../src/core/book.h"
#include "../src/core/gate.h"
#include "../src/core/stall.h"
#include "../src/core/town.h"
#include "fight.h"
#include "hear.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    constexpr int WATER = 8, ROCK = 9;
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    uint32_t r = 1;
    int roll( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const std::string & name )
    {
        show();
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what, const int n = 0 )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        for ( size_t i = 0; i < sizeof out; ++i )
            if ( out[i] != before[i] ) {
                if ( getenv( "SHOTS" ) ) {
                    save( "right" );
                    memcpy( out, before, sizeof out );
                    save( "wrong" );
                    exit( 1 );
                }
                check( false, what, static_cast<int>( i % OUT_W ), static_cast<int>( i / OUT_W ) );
                return check( false, "  there", n );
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
    int soldiers()
    {
        int n = 0;
        for ( const Force & f : me().army )
            n += f.who == NOBODY ? 0 : f.many;
        return n;
    }

    Ask q;
    const Archives * files;
    int asked;
    /* nothing waits any more; true: something did */
    bool calm()
    {
        bool some = false;
        for ( int i = 0; i < 40; ++i ) {
            static Stall s;
            if ( fightWaiting() )
                some = true;
            else if ( worldAsks( files->pictures, q ) ) {
                check( q.text[0] && !strchr( q.text, '%' ), "what it says" );
                ++asked;
                some = true;
                worldAnswer( std::max( q.options - 1, 0 ) );
            }
            else if ( worldStall( s ) )
                some = true;
            else if ( const Rise * const n = worldRise() )
                worldRose( n->choices ? 0 : -1 );
            else if ( worldEntered() < 0 && worldMet() < 0 )
                return some;
        }
        check( false, "it never gets calm" );
        return some;
    }
    void walk()
    {
        worldGo();
        for ( int i = 0; i < 40000 && me().walking; ++i )
            worldStep( 40 );
        check( !me().walking, "the walk ends" );
    }
    bool wet( const int x, const int y, const int z )
    {
        return x >= 0 && y >= 0 && x < map().size && y < map().size && map().at( x, y, z ).terrain == WATER;
    }
    /* by the things' masks: 1 blocked, 2 a place to come to */
    std::vector<uint8_t> taken;
    void masks()
    {
        const Map & m = map();
        taken.assign( m.size * m.size * m.levels, 0 );
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind & k = m.kind[t.kind];
            if ( t.z == NOWHERE || k.id == 26 )
                continue;
            for ( int row = 0; row < 6; ++row )
                for ( int c = 0; c < 8; ++c )
                    if ( t.x >= c && t.y >= row && t.x - c < m.size && t.y - row < m.size )
                        taken[( t.z * m.size + t.y - row ) * m.size + t.x - c] |= static_cast<uint8_t>( ( k.block[row] >> c & 1 ) | ( k.visit[row] >> c & 1 ) << 1 );
        }
        const WorldBoat * b;
        for ( int i = 0, n = worldBoats( b ); i < n; ++i )
            taken[( b[i].z * m.size + b[i].y ) * m.size + b[i].x] |= 2;
        for ( int i = 0; i < world().heroes; ++i )
            if ( const Hero & h = world().list[i]; h.z != NOWHERE && i != world().now )
                taken[( h.z * m.size + h.y ) * m.size + h.x] |= 2;
    }
    int takenAt( const int x, const int y, const int z )
    {
        const int s = map().size;
        return x < 0 || y < 0 || x >= s || y >= s ? 1 : taken[( z * s + y ) * s + x];
    }
    void put( const int x, const int y, const int z, const int boat )
    {
        Hero & h = me();
        h.x = static_cast<uint8_t>( x );
        h.y = static_cast<uint8_t>( y );
        h.z = static_cast<uint8_t>( z );
        h.boat = static_cast<uint8_t>( boat );
        h.steps = h.at = 0;
        h.walking = false;
        h.done = 0;
        h.fly = h.wade = h.doors = h.disguise = h.visions = 0;
        h.points = h.most = boat ? 1500 : 1700;
        h.sleeps = false;
        h.army[0] = { 13, 200 };
        for ( int i = 1; i < ARMY; ++i )
            h.army[i] = { NOBODY, 0 };
        worldLookAround();
        worldSleep( false );
    }
    void ready() /* he can cast everything */
    {
        Hero & h = me();
        h.book = true;
        memset( h.spells, 0xFF, sizeof h.spells );
        h.mana = 900;
        h.fly = h.wade = h.doors = h.disguise = h.visions = 0;
    }
    void school( const int what, const int level )
    {
        memset( me().able, 0, sizeof me().able );
        for ( int i = 0; i < 4 && level; ++i ) /* fire, air, water, earth */
            me().able[i] = { static_cast<uint8_t>( FIRE_MAGIC + i ), static_cast<uint8_t>( level ) };
        static_cast<void>( what );
    }
    void uncover() /* the whole map is seen */
    {
        const Hero kept = me();
        const int s = map().size;
        for ( int z = 0; z < map().levels; ++z )
            for ( int y = 2; y < s + 4; y += 6 )
                for ( int x = 2; x < s + 4; x += 6 ) {
                    me().x = static_cast<uint8_t>( std::min( x, s - 1 ) );
                    me().y = static_cast<uint8_t>( std::min( y, s - 1 ) );
                    me().z = static_cast<uint8_t>( z );
                    worldLookAround();
                }
        me() = kept;
        worldLookAround();
    }

    /* where he stands at a day's end */
    void stands( const char * what )
    {
        masks();
        const Hero & h = me();
        const int at = takenAt( h.x, h.y, h.z ), old = bad;
        check( wet( h.x, h.y, h.z ) == ( h.boat != 0 ), what, h.x, h.y );
        check( !at || at & 2, what, h.x, h.y );
        if ( bad != old )
            printf( "  terrain %d, taken %d, boat %d, points %d, day %d\n", map().at( h.x, h.y, h.z ).terrain, at, h.boat, h.points, world().day );
    }
    bool happens( const int x, const int y ) /* an event stops him */
    {
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i )
            if ( const Thing & t = m.thing[i]; m.kind[t.kind].id == 26 && t.x == x && t.y == y && ( t.z == me().z || t.z == NOWHERE ) )
                return true;
        return false;
    }
    int trips[4], days;
    /* to a tile: as long as the pointer said. How: 0 by land, 1 at sea, 2 through the air, 3 over the water */
    void trip( const int x, const int y, const int how )
    {
        int turn = 0;
        Aim aim = AIM_LATER;
        for ( int i = 0; i < 100000 && ( aim = worldLook( x, y, me().z, turn ) ) == AIM_LATER; ++i )
            ;
        worldClick( x, y, me().z );
        if ( aim == AIM_NOTHING || aim == AIM_HERO || aim == AIM_TOWN )
            return;
        check( me().steps > 0, "there is a way where the pointer says so", aim, how );
        if ( !me().steps || turn > 6 )
            return;
        const bool sails = me().boat != 0;
        const int z = me().z, endX = me().path[me().steps - 1].x, endY = me().path[me().steps - 1].y; /* of a town: its gate */
        check( me().path[me().steps - 1].turn == turn || me().steps == 256, "the way's days and the pointer's", me().path[me().steps - 1].turn, turn );
        for ( int day = 0; day <= turn; ++day ) {
            if ( day ) {
                worldEndTurn();
                if ( calm() )
                    return;
                if ( how == 2 )
                    me().mana = 900, worldCast( FLY );
                if ( how == 3 )
                    me().mana = 900, worldCast( WATER_WALK );
                if ( how > 1 )
                    calm();
                worldClick( x, y, me().z );
                if ( how > 1 && !me().steps ) /* the rest was planned without the spell */
                    return;
            }
            walk();
            if ( calm() )
                return;
            stands( how == 1 ? "he stays on the water" : how == 2 ? "he comes down" : "he comes ashore" );
            if ( me().x == x && me().y == y )
                break;
            if ( ( me().boat != 0 ) != sails )
                return;
        }
        ++trips[how];
        days += turn;
        const bool there = std::abs( me().x - endX ) <= 1 && std::abs( me().y - endY ) <= 1;
        if ( how < 2 && !there && !happens( me().x, me().y ) && !( takenAt( endX, endY, z ) & 2 ) ) { /* a monolith takes him away */
            check( false, "he is there on the day that was said", turn, how );
            char at[96];
            worldName( x, y, me().z, at, sizeof at );
            printf( "  he is at %d %d %d with %d points, goes to %d %d: %s, aim %d; %s\n", me().x, me().y, me().z, me().points, x, y, at, aim, world().message );
        }
    }

    void boatsOfMap()
    {
        const WorldBoat * b;
        const int n = worldBoats( b );
        printf( "%d boats, ", n );
        int in = 0, ashore = 0;
        for ( int i = 0; i < n && in < 12; ++i ) {
            worldBoats( b );
            const WorldBoat o = b[i % std::max( worldBoats( b ), 1 )];
            masks();
            for ( int d = 0; d < 9; ++d ) {
                const int x = o.x + d % 3 - 1, y = o.y + d / 3 - 1;
                if ( d == 4 || takenAt( x, y, o.z ) || wet( x, y, o.z ) || map().at( x, y, o.z ).terrain == ROCK )
                    continue;
                put( x, y, o.z, 0 );
                memset( me().worn, 0, sizeof me().worn );
                worldClick( o.x, o.y, o.z );
                if ( me().steps != 1 )
                    continue;
                walk();
                calm();
                if ( me().boat ) {
                    check( me().boat == 1 + o.type && worldBoats( b ) == n - 1 && !me().points && me().x == o.x && me().y == o.y, "into the boat", me().boat, me().points );
                    if ( !in++ ) {
                        for ( int k = 0; k < 4; ++k )
                            screenStep( 100 ), show();
                        viewHero();
                        save( "boat" );
                    }
                    worldEndTurn();
                    calm();
                    check( me().most >= 1500 && me().points == me().most, "a day at sea", me().most );
                    worldClick( x, y, o.z );
                    walk();
                    calm();
                    if ( !me().boat ) {
                        ++ashore;
                        check( worldBoats( b ) == n && !me().points, "out of the boat", worldBoats( b ), me().points );
                    }
                }
                break;
            }
        }
        printf( "into %d of them, %d times ashore\n", in, ashore );
    }

    void someTrips()
    {
        const int s = map().size;
        for ( int how = 0; how < 4; ++how )
            for ( int i = 0, done = 0; i < 4000 && done < 60; ++i ) {
                const int x = roll( s ), y = roll( s ), z = roll( map().levels );
                masks();
                if ( takenAt( x, y, z ) || wet( x, y, z ) != ( how == 1 ) || map().at( x, y, z ).terrain == ROCK )
                    continue;
                ++done;
                calm();
                put( x, y, z, how == 1 ? 1 + roll( 3 ) : 0 );
                ready();
                school( 0, roll( 4 ) );
                calm();
                if ( how > 1 ) {
                    const CastState c = worldCast( how == 2 ? FLY : WATER_WALK );
                    check( c == CAST_DONE || worldAsks( files->pictures, q ), "the spell for the way", how, c );
                    if ( c != CAST_DONE )
                        continue;
                }
                for ( int k = 0; k < 4 && me().z == z; ++k )
                    trip( std::clamp( me().x + roll( 41 ) - 20, 0, s - 1 ), std::clamp( me().y + roll( 41 ) - 20, 0, s - 1 ), how );
                calm();
            }
        printf( "ways: %d by land, %d at sea, %d through the air, %d over the water; %d nights\n", trips[0], trips[1], trips[2], trips[3], days );
    }

    std::map<int, int> been;
    void floating()
    {
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const int id = m.kind[t.kind].id;
            bool sea = false;
            for ( const int k : { 11, 24, 29, 42, 52, 59, 82, 85, 86, 87, 92, 111 } )
                sea |= id == k;
            if ( !sea || t.z == NOWHERE || been[id] > 30 )
                continue;
            int fights = 0; /* with those who watch it */
            for ( int time = 0; time < 2 && t.z != NOWHERE; ++time ) {
                const Kind & k = m.kind[t.kind];
                int x = -1, y = -1;
                for ( int row = 0; row < 6; ++row )
                    for ( int c = 0; c < 8; ++c )
                        if ( k.visit[row] >> c & 1 )
                            x = t.x - c, y = t.y - row;
                masks();
                const int z = t.z;
                bool come = false;
                for ( int d = 0; d < 9 && !come && x >= 0 && y >= 0; ++d ) {
                    const int fx = x + d % 3 - 1, fy = y + d / 3 - 1;
                    const bool floats = wet( x, y, z );
                    if ( d == 4 || takenAt( fx, fy, z ) || wet( fx, fy, z ) != floats || map().at( fx, fy, z ).terrain == ROCK )
                        continue;
                    calm();
                    put( fx, fy, z, floats ? 2 : 0 );
                    if ( time != 1 )
                        me().blessed = 0, me().cheer = me().fortune = 0;
                    me().packed = 0;
                    all().have[GOLD] = 50000;
                    all().have[WOOD] = 100;
                    worldClick( x, y, z );
                    come = me().steps == 1;
                }
                if ( !come )
                    break;
                const Hero was = me();
                const int gold = world().have[GOLD], army = soldiers();
                walk();
                if ( id != 85 && id != 24 && ++fights < 4 && fightWaiting() ) {
                    calm();
                    --time;
                    continue;
                }
                static Stall s;
                bool said = false, dock = false;
                if ( worldAsks( files->pictures, q ) ) {
                    said = true;
                    check( ( q.title[0] || id == 87 ) && strlen( q.text ) > 2 && !strchr( q.text, '%' ) && !strchr( q.text, '{' ), "what a thing says", id, time );
                    if ( been[id] < 2 ) {
                        printf( "  %d: %s: %.200s [%d]\n", id, q.title, q.text, q.options );
                        if ( askOpen( *files, q ) ) {
                            save( "float" + std::to_string( id ) + "_" + std::to_string( been[id] ) );
                            askClose();
                        }
                        else
                            check( false, "the window", id );
                    }
                    worldAnswer( 0 );
                }
                dock = worldStall( s );
                switch ( id ) {
                case 11:
                    check( me().cheer - was.cheer == ( time ? 0 : 1 ), "the buoy", me().cheer, time );
                    break;
                case 29:
                case 82:
                case 86:
                    check( said && ( id == 86 ? me().packed + 1 > 0 : true ) && t.z == NOWHERE, "it is taken", id, t.z );
                    check( id != 82 || world().have[GOLD] - gold == 0 || world().have[GOLD] - gold == 1500 || ( world().have[GOLD] - gold == 1000 ), "the sea chest", world().have[GOLD] - gold );
                    break;
                case 42:
                    check( t.owner == world().player, "the lighthouse is his", was.x - x, was.y - y );
                    break;
                case 52:
                    check( me().fortune - was.fortune == ( time ? 0 : 1 ), "the mermaids", me().fortune, time );
                    break;
                case 92:
                    check( soldiers() == ( time ? army : army * 7 / 10 ) && me().experience >= was.experience, "the sirens", soldiers(), army );
                    break;
                case 87:
                    check( said || dock, "the shipyard", me().x - x, me().y - y );
                    if ( dock ) {
                        const WorldBoat * b;
                        const int n = worldBoats( b ), wood = world().have[WOOD];
                        touchAll();
                        show();
                        const size_t memory = memoryNow;
                        check( stallOpen( *files, s ), "the shipyard's window" );
                        if ( !been[id] )
                            save( "dock" );
                        for ( int c = 0; c < 200 && !stallDone(); ++c ) {
                            const int cx = 250 + roll( 300 ), cy = 150 + roll( 300 );
                            stallMouse( cx, cy, true, true, 0 );
                            if ( !( c % 9 ) )
                                same( "the shipyard's window" );
                            stallMouse( cx, cy, false, false, 0 );
                        }
                        stallClose();
                        check( memoryNow == memory, "the shipyard's memory", int( memoryNow - memory ) );
                        const int now = worldBoats( b );
                        check( now - n == ( wood - world().have[WOOD] ) / 10 && now - n == ( gold - world().have[GOLD] ) / 1000 && now - n <= 1, "a boat for its price", now - n );
                        if ( now > n )
                            check( wet( b[now - 1].x, b[now - 1].y, b[now - 1].z ), "the boat is on the water" );
                    }
                    break;
                case 111:
                    check( me().boat && wet( me().x, me().y, me().z ), "out of the whirlpool", me().x, me().y );
                    break;
                default:
                    break;
                }
                calm();
                ++been[id];
            }
        }
        printf( "been:" );
        for ( const auto & n : been )
            if ( n.second )
                printf( " %d:%d", n.first, n.second );
        printf( "\n" );
    }

    /* a tile of land, or of water beside it */
    bool somewhere( const bool sea, const bool coast, int & x, int & y, int & z )
    {
        masks();
        for ( int i = 0; i < 60000; ++i ) {
            x = roll( map().size );
            y = roll( map().size );
            z = roll( map().levels );
            if ( takenAt( x, y, z ) || wet( x, y, z ) != sea || map().at( x, y, z ).terrain == ROCK )
                continue;
            if ( !coast )
                return true;
            for ( int d = 0; d < 9; ++d )
                if ( wet( x + d % 3 - 1, y + d / 3 - 1, z ) != sea && !takenAt( x + d % 3 - 1, y + d / 3 - 1, z ) )
                    return true;
        }
        return false;
    }

    void spells()
    {
        int x, y, z, casts[10] = {}, works[10] = {};
        const WorldBoat * b;
        for ( int time = 0; time < 240; ++time ) {
            const int id = time % 10, level = time / 10 % 4;
            calm();
            if ( !somewhere( false, id == SUMMON_BOAT || id == SCUTTLE_BOAT, x, y, z ) )
                continue;
            put( x, y, z, 0 );
            ready();
            school( id, level );
            calm();
            const Hero was = me();
            const int boats = worldBoats( b ), mastery = worldMastery( me(), id ), price = worldSpell( id ).cost[mastery];
            check( price > 0 && !worldSpell( id ).battle, "a spell for the map", id, price );
            if ( time > 200 )
                me().mana = price - 1;
            if ( id < 2 ) {
                for ( int k = 0; k < 40; ++k )
                    screenStep( 100 ), show(); /* what eyes and the like show is over */
                viewHero();
                show();
            }
            const CastState c = worldCast( id );
            if ( id < 2 ) {
                screenStep( 1 );
                same( "the map after a boat came", time );

            }
            if ( time > 200 ) {
                check( c == CAST_NOT && me().mana == price - 1 && worldAsks( files->pictures, q ), "not enough magic", id, c );
                if ( time == 201 )
                    printf( "  poor: %s\n", q.text );
                continue;
            }
            const int paid = was.mana - me().mana;
            if ( c == CAST_NOT ) {
                check( !paid && worldAsks( files->pictures, q ), "why not", id, paid );
                static int told[10];
                if ( !told[id]++ )
                    printf( "  not %s: %s\n", worldSpell( id ).name, q.text );
                continue;
            }
            ++casts[id];
            switch ( id ) {
            case SUMMON_BOAT:
                check( paid == price, "its price", id, paid );
                if ( !worldAsks( files->pictures, q ) ) {
                    ++works[id];
                    bool beside = false;
                    for ( int i = 0, n = worldBoats( b ); i < n; ++i )
                        beside |= b[i].z == z && std::abs( b[i].x - x ) <= 1 && std::abs( b[i].y - y ) <= 1 && wet( b[i].x, b[i].y, z );
                    if ( works[id] == 1 || works[id] == 9 ) {
                        const std::string name = "summoned" + std::to_string( works[id] );
                        save( name );
                    }
                    /* it is in the picture: without it there is another one */
                    static uint8_t with[sizeof out];
                    show();
                    memcpy( with, out, sizeof out );
                    const int last = worldBoats( b );
                    for ( int i = 0; i < last; ++i )
                        if ( b[i].z == z && std::abs( b[i].x - x ) <= 1 && std::abs( b[i].y - y ) <= 1 ) {
                            const_cast<WorldBoat &>( b[i] ).z = NOWHERE;
                            show();
                            check( memcmp( with, out, sizeof out ), "the boat is seen", b[i].x, b[i].y );
                            const_cast<WorldBoat &>( b[i] ).z = static_cast<uint8_t>( z );
                            show();
                            break;
                        }
                    check( beside && worldBoats( b ) - boats <= ( mastery > 1 ), "the boat comes", worldBoats( b ), boats );
                }
                break;
            case SCUTTLE_BOAT: {
                check( c == CAST_AIM && !paid, "it wants a boat", c );
                bool one = false;
                for ( int i = 0; i < boats; ++i )
                    if ( worldBoats( b ), worldCastMay( id, b[i].x, b[i].y ) && b[i].z == z ) {
                        worldCastAt( id, b[i].x, b[i].y );
                        one = true;
                        break;
                    }
                check( was.mana - me().mana == ( one ? price : 0 ), "its price", id );
                works[id] += one && worldBoats( b ) == boats - 1;
                break;
            }
            case VISIONS:
                check( paid == price && me().visions == 1 + mastery, "visions", me().visions );
                for ( int i = 0; i < map().things; ++i )
                    if ( const Thing & t = map().thing[i]; t.z == z && map().kind[t.kind].id == 54 && std::abs( t.x - x ) < 9 ) {
                        char s[96];
                        worldName( t.x, t.y, z, s, sizeof s );
                        if ( !works[id]++ )
                            printf( "  visions: %s\n", s );
                    }
                break;
            case VIEW_EARTH:
            case VIEW_AIR:
                check( c == CAST_VIEW && paid == price, "a view", c, paid );
                break;
            case DISGUISE:
                check( paid == price && me().disguise, "disguised" );
                break;
            case FLY:
            case WATER_WALK:
                check( paid == price && ( id == FLY ? me().fly : me().wade ), "another way to go", id );
                break;
            case DIMENSION_DOOR: {
                check( c == CAST_AIM && !paid, "it wants a tile", c );
                const int tx = std::clamp( x + roll( 17 ) - 8, 0, map().size - 1 ), ty = std::clamp( y + roll( 15 ) - 7, 0, map().size - 1 );
                if ( !worldCastMay( id, tx, ty ) ) {
                    check( tx == x && ty == y, "it reaches", tx - x, ty - y );
                    break;
                }
                worldCastAt( id, tx, ty );
                const bool moved = me().x == tx && me().y == ty;
                check( moved || ( me().x == x && me().y == y ), "through the door" );
                check( moved == ( !takenAt( tx, ty, z ) && !wet( tx, ty, z ) && map().at( tx, ty, z ).terrain != ROCK ), "where one can stand", tx, ty );
                check( was.mana - me().mana == price && was.points - me().points == ( mastery == 3 ? 200 : 300 ), "the door's price", was.points - me().points );
                works[id] += moved;
                calm();
                for ( int more = 0; more < 8; ++more )
                    if ( worldCast( id ) == CAST_AIM )
                        worldCastAt( id, std::clamp( x + 1, 0, map().size - 1 ), y ), calm();
                calm();
                const int now = std::max( mastery, worldMastery( me(), id ) ); /* the door may lead to magic plains */
                check( me().doors <= ( now == 3 ? 4 : now == 2 ? 3 : 2 ), "so many doors a day", me().doors, now );
                break;
            }
            case TOWN_PORTAL: {
                int list[64];
                const int n = worldPortals( list, 64 );
                check( n > 0 && ( mastery > 1 ) == ( c == CAST_TOWN ), "a choice for who knows it well", c, mastery );
                const int to = c == CAST_TOWN ? list[roll( n )] : list[0];
                if ( c == CAST_TOWN )
                    worldPortal( to );
                const Town & t = worldTown( to );
                const bool there = me().x == t.x && me().y == t.y && me().z == t.z;
                check( there == ( was.mana - me().mana == price ), "in the town", to );
                works[id] += there;
                break;
            }
            default:
                break;
            }
        }
        calm();
        printf( "spells:" );
        for ( int i = 0; i < 10; ++i )
            printf( " %s %d/%d", worldSpell( i ).name, works[i], casts[i] );
        printf( "\n" );
        /* a new day: nothing of them is left */
        ready();
        me().fly = me().wade = me().doors = 1;
        worldEndTurn();
        calm();
        check( !me().fly && !me().wade && !me().doors, "they last a day" );
    }

    void views()
    {
        using Clock = std::chrono::steady_clock;
        calm();
        for ( int time = 0; time < 5; ++time ) {
            int x, y, z;
            if ( !somewhere( false, false, x, y, z ) )
                return;
            put( x, y, z, 0 );
            ready();
            school( 0, time % 4 );
            viewHero();
            touchAll();
            show();
            const std::vector<uint8_t> was( out, out + sizeof out );
            const int spell = time == 4 ? -1 : time & 1 ? VIEW_EARTH : VIEW_AIR;
            const size_t memory = memoryNow;
            const auto from = Clock::now();
            if ( !atlasOpen( *files, spell ) )
                return check( false, lastError ? lastError : "the world from above" );
            if ( !time )
                printf( "the world from above: %d us\n", int( std::chrono::duration_cast<std::chrono::microseconds>( Clock::now() - from ).count() ) );
            same( "the world from above", time );
            save( "world" + std::to_string( time ) );
            atlasZoom( time % 3 );
            save( "world" + std::to_string( time ) + "b" );
            for ( int i = 0; i < 40; ++i ) {
                switch ( roll( 5 ) ) {
                case 0:
                    atlasMove( roll( 9 ) - 4, roll( 9 ) - 4 );
                    break;
                case 1:
                    atlasZoom( roll( 3 ) );
                    break;
                case 2:
                    atlasLevel();
                    break;
                case 3: {
                    const int cx = roll( 800 ), cy = roll( 520 );
                    atlasMouse( cx, cy, true, true, 0 );
                    atlasMouse( cx, cy, false, false, 0 );
                    break;
                }
                default:
                    atlasMouse( 630 + roll( 144 ), 26 + roll( 144 ), false, true, 0 );
                    atlasMouse( 700, 100, false, false, 0 );
                }
                /* what was moved is as what is made anew */
                if ( i % 5 )
                    continue;
                same( "the world from above, moved", i );
                atlasLevel();
                atlasLevel();
                show();
                check( !memcmp( before, out, sizeof out ), "what was moved and what is made anew", i );
            }
            atlasClose();
            check( memoryNow == memory, "its memory", int( memoryNow - memory ) );
            touchAll();
            show();
            check( !memcmp( was.data(), out, sizeof out ), "the map after it", time );
        }
        ready();
        const size_t memory = memoryNow;
        if ( !gateOpen( *files ) )
            return check( false, lastError ? lastError : "the towns" );
        int town = -1;
        same( "the towns" );
        save( "gate" );
        for ( int i = 0; i < 200 && !gateDone( town ); ++i ) {
            const int cx = 240 + roll( 320 ), cy = 60 + roll( 480 );
            gateMouse( cx, cy, true, true, 0 );
            same( "the towns, held" );
            gateMouse( cx, cy, false, false, roll( 5 ) ? 0 : 1 );
            gateMove( roll( 3 ) - 1 );
            same( "the towns" );
        }
        check( gateDone( town ) && ( town < 0 || worldTown( town ).owner < 8 ), "a town", town );
        gateClose();
        check( memoryNow == memory, "the towns' memory", int( memoryNow - memory ) );
        if ( !bookOpen( *files ) )
            return check( false, "the book" );
        bookBattle( false );
        save( "book" );
        bookMouse( 90 + 117 + 30, 2 + 90 + 30, true, 0 );
        check( bookDone() && bookChosen() >= 0 && !worldSpell( bookChosen() ).battle, "a spell out of the book", bookChosen() );
        bookClose();
    }

    /* the shipyards of the towns */
    void harbours()
    {
        calm();
        int n = 0, no = 0;
        for ( int i = 0; i < worldTowns() && n < 4; ++i ) {
            Town & t = const_cast<Town &>( worldTown( i ) );
            all().have[GOLD] = 5000;
            all().have[WOOD] = 25;
            const DockState can = worldDockState( i, -1 );
            const bool builds = worldBuildState( t, SHIPYARD ) != NEVER;
            check( !builds || can != DOCK_NONE, "a shipyard without water", i );
            if ( !builds || t.has >> SHIPYARD & 1 || can != DOCK_CAN ) {
                ++no;
                continue;
            }
            ++n;
            const uint8_t owner = t.owner;
            t.owner = world().player;
            t.has |= 1ull << SHIPYARD;
            touchAll();
            show();
            const size_t memory = memoryNow;
            if ( !townOpen( *files, i ) )
                return check( false, lastError ? lastError : "the town" );
            const std::string name = "harbour" + std::to_string( t.type );
            save( name + "a" );
            townHarbour();
            same( "the shipyard in a town" );
            save( name + "b" );
            const WorldBoat * b;
            const int boats = worldBoats( b );
            for ( int c = 0; c < 300 && worldBoats( b ) == boats; ++c ) {
                const int x = 250 + roll( 300 ), y = 340 + roll( 120 );
                townHarbour(); /* the other button closed it */
                townMouse( x, y, true, true, 0 );
                townMouse( x, y, false, false, 0 );
                const char *title, *text;
                townSays( title, text );
                same( "the shipyard under clicks", c );
            }
            check( worldBoats( b ) == boats + 1 && world().have[GOLD] == 4000 && world().have[WOOD] == 15, "a boat of the town", worldBoats( b ) - boats, world().have[GOLD] );
            check( worldDockState( i, -1 ) == DOCK_TAKEN && b[boats].type == worldDockBoat( i ) && wet( b[boats].x, b[boats].y, b[boats].z ), "it lies there" );
            touchAll();
            save( name + "c" );
            townHarbour();
            const char *title, *text;
            check( townSays( title, text ) && text[0], "one is there already" );
            townClose();
            check( memoryNow == memory, "the town's memory", int( memoryNow - memory ) );
            t.owner = owner;
        }
        printf( "%d harbours, %d towns without\n", n, no );
    }

    void magicGround()
    {
        /* on cursed ground only the first level's; on magic plains all are known the best way */
        calm();
        int n = 0, cursed = 0, plains = 0;
        const Map & m = map();
        for ( int i = 0; i < m.things && n < 12; ++i ) {
            const Thing & t = m.thing[i];
            const int id = m.kind[t.kind].id;
            const bool curse = id == 21 || id == 223;
            if ( t.z == NOWHERE || ( !curse && id != 46 && id != 230 ) )
                continue;
            ++n;
            int here = 0;
            for ( int k = 0; k < 48; ++k ) {
                const int x = t.x - k % 8, y = t.y - k / 8;
                if ( x < 0 || y < 0 || takenAt( x, y, t.z ) || wet( x, y, t.z ) )
                    continue;
                put( x, y, t.z, 0 );
                ready();
                school( 0, 0 );
                if ( !curse ) {
                    here += worldMastery( me(), FLY ) == 3;
                    continue;
                }
                calm();
                if ( worldCast( VISIONS ) != CAST_NOT )
                    continue;
                ++here;
                check( worldAsks( files->pictures, q ) && worldCast( VIEW_AIR ) == CAST_VIEW, "the first level is still cast" );
                if ( !cursed++ )
                    printf( "  cursed: %s\n", q.text );
            }
            plains += curse ? 0 : here;
        }
        printf( "%d magic grounds: tiles cursed %d, of magic %d\n", n, cursed, plains );
    }
    /* the water, the lava and the rivers move: what is drawn in pieces is what is drawn at once, while the view goes about, too */
    void flowing()
    {
        const int s = map().size;
        int seen = 0, moved = 0;
        for ( int tries = 0; tries < 400 && seen < 6; ++tries ) {
            const int x = roll( s ), y = roll( s ), z = roll( map().levels );
            const Tile & t = map().at( x, y, z );
            if ( ( t.terrain != WATER && t.terrain != 7 && t.river != 1 && t.river < 3 ) || !worldSeen( x, y, z ) )
                continue;
            ++seen;
            viewSet( x * 32 - 297, y * 32 - 273, z );
            screenStep( 8 );
            show();
            static uint8_t first[sizeof out];
            memcpy( first, out, sizeof out );
            for ( int i = 0; i < 60; ++i ) {
                screenStep( static_cast<uint32_t>( 8 + roll( 40 ) ) );
                if ( i > 30 )
                    viewMove( roll( 41 ) - 20, roll( 41 ) - 20 );
                if ( i % 4 == 3 || i > 45 )
                    same( "what flows", i );
                else
                    show();
                if ( i == 30 ) {
                    int n = 0;
                    for ( int v = -64; v < 64; ++v ) /* a tree or a rock may stand on the tile itself */
                        for ( int u = -64; u < 64; ++u )
                            n += first[( 240 + v ) * OUT_W + 245 + u] != out[( 240 + v ) * OUT_W + 245 + u];
                    moved += n > 8;
                }
            }
        }
        printf( "%d views of what flows, %d moved\n", seen, moved );
        check( !seen || moved, "it flows", seen, moved );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3sea DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives a;
    files = &a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !screenLoad( a, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    hearAll( a.pictures );
    show();
    const struct
    {
        void ( *run )();
        const char * name;
    } parts[] = { { views, "views" }, { uncover, "uncovered" }, { flowing, "flow" }, { boatsOfMap, "boats" }, { floating, "floating" }, { someTrips, "ways" }, { spells, "spells" }, { harbours, "harbours" }, { magicGround, "grounds" } };
    for ( const auto & p : parts ) { /* the views before all is seen */
        const auto from = std::chrono::steady_clock::now();
        p.run();
        printf( "[%s: %d ms]\n", p.name, int( std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() - from ).count() ) );
    }
    printf( "%d said; %d wrong\n", asked, bad );
    return bad != 0;
}
