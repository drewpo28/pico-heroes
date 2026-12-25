/*
 * pico-heroes3 - places without a fight on the PC: h3places DATA-DIR MAP OUT-DIR. The hero is put before each of them, twice
 * and a week later: what it says, what it gives; the windows of the markets, the altar, the university, the fort on a hill,
 * the dwellings and the taverns under random clicks. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/doll.h"
#include "../src/heroes3/core/stall.h"
#include "hear.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], map0[sizeof out], band[GAME_W * BAND_H];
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
                if ( getenv( "SHOTS" ) ) {
                    save( "right" );
                    memcpy( out, before, sizeof out );
                    save( "wrong" );
                    exit( 1 );
                }
                check( false, what, static_cast<int>( i % OUT_W ), static_cast<int>( i / OUT_W ) );
                return check( false, "  in the window", n );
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
    int soldiers( const Hero & h )
    {
        int n = 0;
        for ( const Force & f : h.army )
            n += f.who == NOBODY ? 0 : f.many;
        return n;
    }
    int spells( const Hero & h )
    {
        int n = 0;
        for ( const uint8_t b : h.spells )
            n += __builtin_popcount( b );
        return n;
    }
    int arts( const Hero & h )
    {
        int n = h.packed;
        for ( const uint16_t a : h.worn )
            n += a && !( a & ART_LOCK );
        return n;
    }
    int skills( const Hero & h )
    {
        int n = 0;
        for ( const uint8_t s : h.skill )
            n += s;
        for ( const Able & a : h.able )
            n += a.level;
        return n;
    }

    bool mine( const int id )
    {
        for ( const int k : { 2, 7, 14, 17, 20, 22, 28, 30, 31, 35, 38, 39, 43, 48, 49, 55, 56, 64, 78, 80, 81, 88, 89, 90, 91, 94, 95, 96, 99, 104, 105, 108, 109, 110, 112, 213, 221 } )
            if ( id == k )
                return true;
        return false;
    }

    std::map<int, int> asked, opened;
    static Ask q;

    void window( const Archives & a, const int id )
    {
        touchAll();
        show();
        const size_t memory = wordless();
        memcpy( map0, out, sizeof out );
        if ( !askOpen( a, q ) )
            return check( false, lastError ? lastError : "no window", id );
        touchAll();
        same( "the question", id );
        bad += hold( a, out, "place" + std::to_string( id ), 12, [&]( const int x, const int y, h3::Tip & t ) { return askTip( x, y, t, a ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
        save( "place" + std::to_string( id ) + "_" + std::to_string( asked[id] ) );
        int option = -1;
        askKey( '\r' );
        check( askDone( option ) && option == 0, "Enter", id, option );
        askClose();
        if ( q.refusal && askOpen( a, q ) ) {
            askKey( 27 );
            check( askDone( option ) && option == q.options - 1, "the refusal", id, option );
            askClose();
        }
        check( wordless() == memory, "the question's memory", id, int( memoryNow - memory ) );
        touchAll();
        show();
        check( !memcmp( map0, out, sizeof out ), "the map after the question", id );
    }

    /* random clicks: nothing is had for nothing, and what is drawn in pieces is as drawn at once */
    void stall( const Archives & a, const Stall & s, const int id )
    {
        const int number = opened[id]++;
        if ( number > 1 )
            return;
        for ( int i = 0; i < 6; ++i )
            artGive( me(), static_cast<uint16_t>( 10 + roll( 100 ) ) );
        if ( s.kind == STALL_FORT || s.kind == STALL_ALTAR || s.kind == STALL_FREELANCE )
            for ( int i = 0; i < ARMY; ++i )
                me().army[i] = { static_cast<uint16_t>( roll( 8 ) * 14 + i * 2 ), static_cast<uint16_t>( 1 + roll( 30 ) ) };
        if ( number & 1 ) /* the altar's other side */
            me().type = static_cast<uint8_t>( ( me().type + 6 ) % 18 );
        touchAll();
        show();
        const size_t memory = wordless();
        memcpy( map0, out, sizeof out );
        for ( int round = 0; round < 2; ++round ) {
            const Hero was = me();
            const int heroes = world().heroes, now = world().now, art = arts( was ), had = soldiers( was );
            memoryPeak = 0;
            if ( !stallOpen( a, s ) )
                return check( false, lastError ? lastError : "no window", id );
            touchAll();
            same( "a place's window", s.kind );
            bad += hold( a, out, "stall" + std::to_string( s.kind ), 40, [&]( const int x, const int y, h3::Tip & t ) { return stallTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
            if ( !round )
                save( "stall" + std::to_string( s.kind ) + "_" + std::to_string( number ) );
            static Ask said;
            for ( int i = 0; i < 400 && !stallDone(); ++i ) {
                int sum[RESOURCES], last[RESOURCES];
                memcpy( last, world().have, sizeof last );
                const int x = 100 + roll( 600 ), y = roll( GAME_H );
                stallMouse( x, y, false, false, 0 );
                stallMouse( x, y, true, true, 0 );
                if ( !( i % 9 ) )
                    same( "a place's window, held", s.kind );
                stallMouse( x + roll( 9 ), y, false, true, 0 );
                stallMouse( x, y, false, false, roll( 9 ) ? 0 : 1 );
                if ( !( i % 9 ) )
                    same( "a place's window after a click", s.kind );
                if ( stallSays( said ) )
                    bad += asks( a, out, "stall" + std::to_string( s.kind ), said, true, [] { show(); }, []( const std::string & s ) { save( s ); } );
                if ( dollSays( said ) && said.refusal )
                    dollAnswer( roll( 2 ) ), touchAll();
                for ( int k = 0; k < RESOURCES; ++k ) {
                    sum[k] = world().have[k];
                    check( sum[k] >= 0, "no resource below nothing", s.kind, k );
                }
                check( soldiers( world().list[now] ) > 0, "one creature stays", s.kind );
                if ( i == 60 && !round )
                    save( "stall" + std::to_string( s.kind ) + "_" + std::to_string( number ) + "b" );
                if ( stallDone() && s.kind != STALL_TAVERN && s.kind != STALL_DWELLING ) { /* on: nothing else would be tried */
                    stallClose();
                    if ( !stallOpen( a, s ) )
                        return check( false, lastError ? lastError : "no window", id );
                }
            }
            stallClose();
            check( memoryPeak < memoryLimit, "the memory", s.kind, int( memoryPeak / 1024 ) );
            const Hero & h = world().list[now];
            switch ( s.kind ) {
            case STALL_FORT:
                check( soldiers( h ) == had, "the fort keeps their number", soldiers( h ), had );
                break;
            case STALL_ALTAR:
                check( h.experience - was.experience >= 0 && ( h.experience > was.experience ? soldiers( h ) < had || arts( h ) < art : soldiers( h ) == had ), "the altar gives experience", h.experience - was.experience, arts( h ) - art );
                check( !worldGood( h ) || soldiers( h ) == had, "the good do not sacrifice the living" );
                check( !worldEvil( h ) || arts( h ) >= art || h.packed, "the evil keep their artifacts", arts( h ), art );
                break;
            case STALL_BLACK:
                check( arts( h ) >= art, "an artifact is bought" );
                break;
            case STALL_TAVERN:
                check( world().heroes >= heroes, "a hero more" );
                break;
            case STALL_DWELLING:
                check( soldiers( h ) >= had, "creatures come" );
                break;
            default:
                break;
            }
            check( wordless() == memory || s.kind == STALL_TAVERN, "the window's memory", s.kind, int( memoryNow - memory ) );
            while ( const Rise * const n = worldRise() )
                worldRose( n->choices ? 0 : -1 );
            all().now = now;
        }
    }

    void prices()
    {
        int gives, gets;
        for ( int who = 0; who < CREATURES; ++who )
            if ( const int gold = worldCreature( who ).cost[GOLD] )
                for ( int k = 0; k < RESOURCES; ++k ) {
                    check( worldHireling( who, k, gives, gets ) && gives > 0 && gets > 0 && ( gives == 1 || gets == 1 ), "a rate", who, k );
                    const int unit = k == GOLD ? 1 : k == WOOD || k == ORE ? 250 : 500;
                    check( gives > 1 ? unit * 10 <= gold * 7 * ( gives + 1 ) : ( gets - 1 ) * unit * 10 < gold * 7, "seven tenths of the price", who, k );
                }
        for ( int n = 7; n < ARTS; ++n )
            if ( artClass( n ) != 'S' && !artSet( n ) )
                check( worldWarePrice( n, GOLD ) > 1000 && worldWarePrice( n, WOOD ) >= worldWarePrice( n, GEMS ), "an artifact's price", n, worldWarePrice( n, GOLD ) );
        printf( "a pikeman for %d gold, an archangel for", worldHireling( 0, GOLD, gives, gets ) ? gets : 0 );
        printf( " %d; experience on the altar: %d and %d\n", worldHireling( 13, GOLD, gives, gets ) ? gets : 0, worldOffering( 0 ), worldOffering( 13 ) );
    }

    void places( const Archives & a )
    {
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind k = m.kind[t.kind];
            const int id = k.id;
            check( id < 216 || id > 218, "a random dwelling is none", i, id );
            if ( t.z == NOWHERE || !mine( id ) )
                continue;
            int x = -1, y = -1;
            for ( int row = 0; row < 6; ++row )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[row] >> c & 1 )
                        x = t.x - c, y = t.y - row;
            for ( int time = 0; time < 3 && x >= 0 && y >= 0 && y + 1 < m.size && t.z != NOWHERE; ++time ) {
                const Hero kept = me();
                Hero & h = me();
                if ( time == 2 && !( asked[id] % 5 ) )
                    do
                        worldEndTurn();
                    while ( world().day % 7 );
                hearAll( a.pictures );
                alone();
                h.x = static_cast<uint8_t>( x );
                h.y = static_cast<uint8_t>( y + 1 );
                h.z = t.z;
                h.points = h.most = 2000;
                h.steps = h.at = 0;
                h.walking = false;
                if ( time != 1 )
                    h.mana = 1, h.drank = false;
                h.book = true;
                for ( int & n : all().have )
                    n = 90000;
                worldSleep( false );
                worldLookAround();
                const Hero was = h;
                int had[RESOURCES];
                memcpy( had, world().have, sizeof had );
                const uint16_t amount = t.amount;
                worldClick( x, y, t.z );
                if ( me().steps != 1 ) {
                    me() = kept;
                    break;
                }
                worldGo();
                for ( int s = 0; s < 60 && me().walking; ++s )
                    worldStep( 50 );
                static Stall s;
                Hero met = was; /* as he comes there */
                while ( const Battle * const b = worldBattle() ) { /* it is won */
                    Force none[ARMY];
                    for ( Force & f : none )
                        f = { NOBODY, 0 };
                    Force left[ARMY];
                    memcpy( left, me().army, sizeof left );
                    static_cast<void>( b );
                    met.cheer = met.fortune = 0;
                    met.blessed = 0;
                    worldFought( BATTLE_WON, left, none, 0 );
                }
                const bool asks = worldAsks( a.pictures, q );
                if ( asks ) {
                    check( !q.title[0] && strlen( q.text ) > 2 && ( id == 91 || wellSaid( q.text ) ) && strlen( q.text ) + 1 < sizeof q.text, "what it says", id, time );
                    if ( asked[id] < 3 )
                        printf( "  %d: %s: %.300s [%s|%s|%s]\n", id, q.title, q.text, q.options > 0 ? q.option[0] : "", q.options > 1 ? q.option[1] : "", q.options > 2 ? q.option[2] : "" );
                    if ( asked[id] < 4 )
                        window( a, id );
                    ++asked[id];
                    worldAnswer( 0 );
                    while ( const Battle * const b = worldBattle() ) { /* the guards of a dwelling */
                        Force none[ARMY], left[ARMY];
                        for ( Force & f : none )
                            f = { NOBODY, 0 };
                        check( ( id == 17 || id == 20 ) && b->army[1][0].who != NOBODY && b->army[1][0].many, "whom he fights", id );
                        memcpy( left, me().army, sizeof left );
                        worldFought( BATTLE_WON, left, none, 0 );
                    }
                    for ( int more = 0; more < 5 && worldAsks( a.pictures, q ); ++more ) { /* the answer to the answer */
                        check( strlen( q.text ) > 5 && !strchr( q.text, '%' ), "what it says then", id );
                        if ( asked[id] < 3 )
                            window( a, id );
                        ++asked[id];
                        if ( ( id != 17 && id != 20 ) || t.owner == world().player )
                            break;
                        worldAnswer( 0 ); /* an event at its door spoke first */
                        while ( worldBattle() ) {
                            Force none[ARMY], left[ARMY];
                            for ( Force & f : none )
                                f = { NOBODY, 0 };
                            memcpy( left, me().army, sizeof left );
                            worldFought( BATTLE_WON, left, none, 0 );
                        }
                    }
                }
                const Hero & now = me();
                if ( id == 17 || id == 20 )
                    met = now;
                const auto got = [&] {
                    int n = 0;
                    for ( int k = 0; k < RESOURCES; ++k )
                        n += world().have[k] != had[k];
                    return n;
                };
                const bool first = time != 1, blessed = now.blessed != met.blessed;
                const int cheer = now.cheer - met.cheer, luck = now.fortune - met.fortune, points = now.points - was.points;
                const bool opens = worldStall( s );
                check( asks || opens || id == 43, "it says nothing", id, time );
                switch ( id ) {
                case 14:
                    check( blessed ? luck == 2 && !now.points : !luck, "the swans", luck, now.points );
                    break;
                case 28:
                    check( luck == blessed, "the fairies", luck );
                    break;
                case 30:
                    check( blessed ? luck >= -1 && luck <= 3 && luck : !luck, "the fountain of fortune", luck );
                    break;
                case 31:
                case 110:
                    check( cheer == blessed && ( points > 0 ) == blessed, "the fountain of youth", cheer, points );
                    break;
                case 38:
                    check( blessed ? cheer + luck == 1 + ( world().day % 7 == 6 ) : !( cheer + luck ), "the idol", cheer, luck );
                    break;
                case 56:
                    check( cheer == blessed && ( points > 400 ) == blessed, "the oasis", cheer, points );
                    break;
                case 64:
                    check( cheer == blessed && luck == blessed, "the flag", cheer, luck );
                    break;
                case 96:
                    check( cheer == ( blessed ? 1 + ( world().day % 7 == 6 ) : 0 ), "the temple", cheer );
                    break;
                case 48:
                    check( now.mana == ( amount & 1 ? was.mana : 2 * worldManaMost( now ) ) && t.amount & 1, "the spring", now.mana, was.mana );
                    break;
                case 49:
                    check( now.mana == std::max( was.mana, worldManaMost( now ) ) || ( was.drank && now.mana == was.mana ), "the well", now.mana, time );
                    break;
                case 39:
                case 55:
                case 109:
                case 112:
                    check( got() == !( amount & 1 ) && t.amount & 1, "resources", id, got() );
                    break;
                case 22:
                case 105:
                    check( got() + arts( now ) - arts( was ) <= ( amount & 1 ? 0 : 1 ) && t.amount & 1, "the wagon", id, got() );
                    break;
                case 108:
                    check( arts( now ) - arts( was ) == !( amount & 1 ) && ( cheer == -3 ) == ( met.blessed >> 31 == 0 ), "the tomb", arts( now ) - arts( was ), cheer );
                    break;
                case 81:
                    check( t.z == NOWHERE && spells( now ) - spells( was ) + skills( now ) - skills( was ) == 1, "the scholar", spells( now ) - spells( was ), skills( now ) - skills( was ) );
                    break;
                case 88:
                case 89:
                case 90:
                    check( spells( now ) - spells( was ) <= 1 && ( spells( now ) > spells( was ) || !first || was.spells[( amount - 1 ) / 8] >> ( amount - 1 ) % 8 & 1 || id == 90 ), "the shrine", id, amount );
                    break;
                case 94:
                    check( now.stables && ( points > 0 ) == !was.stables, "the stables", points );
                    break;
                case 17:
                case 20:
                    check( t.owner == world().player, "the dwelling is his", t.owner );
                    break;
                default:
                    break;
                }
                if ( opens )
                    stall( a, s, id );
                while ( const Rise * const n = worldRise() )
                    worldRose( n->choices ? 0 : -1 );
                Hero & end = me();
                if ( arts( end ) > 30 ) {
                    memset( end.worn, 0, sizeof end.worn );
                    memset( end.pack, 0, sizeof end.pack );
                    end.packed = 0;
                }
                if ( !roll( 6 ) ) { /* as after a battle */
                    end.blessed = 0;
                    end.cheer = end.fortune = 0;
                }
                memset( end.able, 0, sizeof end.able );
            }
        }
        printf( "said:" );
        for ( const auto & n : asked )
            printf( " %d:%d", n.first, n.second );
        printf( "\nopened:" );
        for ( const auto & n : opened )
            printf( " %d:%d", n.first, n.second );
        printf( "\n" );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3places DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !screenLoad( a, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    prices();
    places( a );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
