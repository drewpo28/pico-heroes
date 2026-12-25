/*
 * pico-heroes3 - wild creatures who fight, join, ask for gold or flee, on the PC: h3moods DATA-DIR MAP OUT-DIR. The hero is put
 * before each of them, or walks into their sight, with an army and a skill of diplomacy made up; every answer is given, and what
 * came out of it is counted. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/stall.h"
#include "platform.h"

using namespace h3;

namespace
{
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
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return all().list[world().now];
    }
    int soldiers( const Force * a )
    {
        int n = 0;
        for ( int i = 0; a && i < ARMY; ++i )
            n += a[i].who == NOBODY ? 0 : a[i].many;
        return n;
    }
    bool monster( const uint8_t id )
    {
        return id == 54 || ( id >= 71 && id <= 75 ) || ( id >= 162 && id <= 164 );
    }

    const Archives * a;
    Ask q;
    std::map<std::string, int> tally;
    std::map<std::string, bool> seen;
    /* the next thing that is said; false: nothing is */
    bool hear( const char * what )
    {
        if ( !worldAsks( a->pictures, q ) )
            return false;
        check( q.text[0] && !strstr( q.text, "%s" ) && !strstr( q.text, "%d" ), what );
        ++tally[what];
        if ( !seen[what] ) {
            seen[what] = true;
            printf( "  %s: %s: %.300s [%s|%s]\n", what, q.title, q.text, q.option[0], q.option[1] );
            if ( askOpen( *a, q ) ) {
                touchAll();
                save( std::string( "mood_" ) + what );
                askClose();
                touchAll();
            }
            else
                check( false, "the window opens" );
        }
        return true;
    }

    bool walk( const int x0, const int y0, const int x, const int y, const int z )
    {
        if ( x0 < 0 || y0 < 0 || x0 >= map().size || y0 >= map().size || x < 0 || y < 0 || x >= map().size || y >= map().size )
            return false;
        Hero & h = me();
        h.x = static_cast<uint8_t>( x0 );
        h.y = static_cast<uint8_t>( y0 );
        h.z = static_cast<uint8_t>( z );
        h.points = h.most = 2000;
        h.steps = h.at = 0;
        h.walking = false;
        worldSleep( false );
        worldLookAround();
        worldClick( x, y, z );
        if ( me().steps != 1 )
            return false;
        worldGo();
        for ( int s = 0; s < 60 && me().walking; ++s )
            worldStep( 50 );
        return true;
    }

    void one( const int i )
    {
        Map & m = const_cast<Map &>( map() );
        Thing & t = m.thing[i];
        const Kind & k = m.kind[t.kind];
        int x = -1, y = -1;
        for ( int row = 0; row < 6; ++row )
            for ( int c = 0; c < 8; ++c )
                if ( k.visit[row] >> c & 1 )
                    x = t.x - c, y = t.y - row;
        for ( int n = 0; n < m.things; ++n ) { /* others beside would step in */
            const Thing & o = m.thing[n];
            if ( n != i && o.z == t.z && monster( m.kind[o.kind].id ) && std::abs( o.x - t.x ) < 5 && std::abs( o.y - t.y ) < 5 )
                return;
        }
        const bool here = roll( 2 );
        Hero & h = me();
        const int who = k.sub, many = t.amount & ~SAME_AMOUNT, temper = roll( 5 ), tongue = roll( 4 ), ratio = roll( 6 );
        static const double times[6] = { 0.1, 0.4, 0.7, 2.6, 5, 20 };
        const bool kin = !roll( 3 ), stays = !roll( 4 ), rich = roll( 3 );
        t.temper = static_cast<uint8_t>( temper | ( stays ? STAYS_PUT : 0 ) );
        for ( Able & o : h.able )
            o = {};
        h.able[0] = { DIPLOMACY, static_cast<uint8_t>( tongue ) };
        for ( Force & f : h.army )
            f = { NOBODY, 0 };
        const int with = kin ? who : who == 100 ? 98 : 100;
        h.army[0] = { static_cast<uint16_t>( with ), static_cast<uint16_t>( std::max( 1.0, std::min( 60000.0, times[ratio] * many * worldCreature( who ).value / worldCreature( with ).value ) ) ) };
        const bool full = !kin && !roll( 4 );
        for ( int s = 1; s < ARMY && full; ++s )
            h.army[s] = { static_cast<uint16_t>( s * 14 + ( s * 14 == who ? 2 : 0 ) ), 1 };
        const int had = soldiers( h.army ), fee = worldCreature( who ).cost[GOLD] * many, gold = rich ? fee + 77 : fee / 2;
        all().have[GOLD] = gold;
        if ( here ? !walk( x, y + 2, x, y + 1, t.z ) : !walk( x, y + 1, x, y, t.z ) )
            return;
        const bool told = t.extra != NO_EXTRA && m.extra[t.extra].text;
        bool met = false;
        if ( told && ( met = hear( "message" ) ) )
            worldAnswer( 0 );
        const Battle * b = worldBattle();
        if ( b && b->thing != i )
            return; /* others were nearer */
        ++tally[here ? "seen by them" : "gone to"];
        const auto fights = [&]( const char * how ) {
            if ( !b )
                b = worldBattle();
            check( b && b->thing == i && soldiers( b->army[1] ) == many, how, i, many );
            ++tally[how];
            Force left[ARMY], none[ARMY];
            memcpy( left, me().army, sizeof left );
            for ( Force & f : none )
                f = { NOBODY, 0 };
            worldFought( BATTLE_WON, left, none, 0 );
            check( t.z == NOWHERE, "they are beaten" );
        };
        const auto flee = [&] { /* asked already */
            check( strstr( q.text, "scatter" ) != nullptr, "they scatter", i );
            check( !stays && ( ratio >= 3 || !temper || tongue || kin ), "who may flee", temper, ratio );
            const bool yes = roll( 2 );
            worldAnswer( !yes );
            if ( yes )
                fights( "pursued" );
            else {
                check( t.z == NOWHERE, "they are gone", i );
                ++tally["let go"];
            }
        };
        if ( b ) {
            check( temper != 0, "the compliant do not fight", ratio, tongue );
            fights( "fought" );
        }
        else if ( !hear( "asked" ) )
            check( met && t.z == NOWHERE, "they do something", i );
        else {
            const std::string text = q.text;
            const bool joins = text.find( "greater glory" ) != std::string::npos, sells = text.find( std::to_string( fee ) + " gold" ) != std::string::npos;
            if ( !joins && !sells )
                flee();
            else {
                check( joins != sells, "one of the two", i );
                check( temper < 4 || tongue || kin, "the savage do not join", tongue, ratio );
                check( !sells || tongue, "only a diplomat pays", tongue );
                seen[joins ? "joins" : "sells"] = true;
                const bool yes = roll( 3 );
                worldAnswer( !yes );
                if ( yes && ( joins || gold >= fee ) ) {
                    Stall s;
                    const bool waits = worldStall( s );
                    check( waits == full, "the garrison's window", waits, full );
                    check( t.z == NOWHERE && soldiers( me().army ) + ( waits ? soldiers( worldPost( s.thing ) ) : 0 ) == had + many, "they are his", soldiers( me().army ), had + many );
                    check( world().have[GOLD] >= gold - ( sells ? fee : 0 ), "the price", world().have[GOLD], gold );
                    ++tally[joins ? "joined" : "bought"];
                    if ( waits && stallOpen( *a, s ) ) {
                        if ( !seen["window"] ) {
                            seen["window"] = true;
                            touchAll();
                            save( "mood_window" );
                        }
                        stallClose();
                    }
                }
                else {
                    if ( yes ) {
                        check( hear( "poor" ) && strstr( q.text, "enough gold" ), "he has not enough" );
                        worldAnswer( 0 );
                    }
                    check( world().have[GOLD] == gold, "nothing is paid" );
                    if ( !hear( "refused" ) )
                        check( false, "what they say then" );
                    else if ( strstr( q.text, "nsulted" ) ) {
                        worldAnswer( 0 );
                        fights( "insulted" );
                    }
                    else
                        flee();
                }
            }
        }
        /* what they had with them, and who watched beside */
        for ( int n = 0; n < 20; ++n ) {
            if ( worldAsks( a->pictures, q ) )
                worldAnswer( std::max( q.options - 1, 0 ) );
            else if ( const Battle * const o = worldBattle() ) {
                Force left[ARMY], none[ARMY];
                memcpy( left, o->army[0], sizeof left );
                for ( Force & f : none )
                    f = { NOBODY, 0 };
                worldFought( BATTLE_WON, left, none, 0 );
            }
            else if ( Stall s; !worldStall( s ) )
                break;
        }
        while ( const Rise * const n = worldRise() )
            worldRose( n->choices ? 0 : -1 );
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( before, out, sizeof out ), "the map after them", i );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3moods DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives archives;
    a = &archives;
    if ( !archives.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), archives.sprites ) || !textLoad( archives.pictures ) || !screenLoad( archives, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    while ( worldAsks( a->pictures, q ) )
        worldAnswer( 0 );
    int tempers[5] = {}, put = 0, tried = 0;
    for ( int i = 0; i < map().things; ++i )
        if ( monster( map().kind[map().thing[i].kind].id ) ) {
            ++tempers[std::min<int>( map().thing[i].temper & 7, 4 )];
            put += ( map().thing[i].temper & STAYS_PUT ) != 0;
        }
    for ( int i = 0; i < map().things && tried < 400 && world().now < MOST_HEROES; ++i )
        if ( const Thing & t = map().thing[i]; t.z != NOWHERE && monster( map().kind[t.kind].id ) && map().kind[t.kind].sub < CREATURES ) {
            one( i );
            ++tried;
        }
    printf( "compliant %d, friendly %d, aggressive %d, hostile %d, savage %d; never flee %d\n", tempers[0], tempers[1], tempers[2], tempers[3], tempers[4], put );
    for ( const auto & n : tally )
        printf( "%s %d; ", n.first.c_str(), n.second );
    printf( "\n%d wrong\n", bad );
    return bad != 0;
}
