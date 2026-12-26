/*
 * pico-heroes - the computer players on the PC: h3rivals DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS]. The person only ends his days
 * and defends himself; the others play. After each day the world has to be in order; saved in the middle and loaded, the game
 * goes on the same. What each of them came to is printed. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/battle.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/towns.h"
#include "platform.h"
#include "ways.h"
#include "zlib.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], band[GAME_W * BAND_H];
    std::string where;
    int bad, attacked, won, fled, sold, hisRuns;
    void check( const bool good, const char * what, const long a = 0, const long b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: day %d: %s (%ld, %ld) %s\n", world().day + 1, what, a, b, lastError ? lastError : "" );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        show();
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what )
    {
        static uint8_t before[sizeof out];
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( before, out, sizeof out ), what );
    }

    /* the person is attacked: his side is played by the computer, or he runs */
    bool strong; /* H3_STRONG in the environment: the person's creatures are a hundred times as many */
    void defend( const Battle & b )
    {
        static Fight f;
        ++attacked;
        check( b.mine == 1 && b.left && b.left->owner != world().player, "it is he who is attacked", b.mine );
        FightSide s[2] = { fightSide( *b.left ), b.hero ? fightSide( *b.hero ) : FightSide{} };
        worldAtHome( s[1], b );
        for ( int i = 0; i < 2; ++i )
            memcpy( s[i].army, b.army[i], sizeof s[i].army );
        if ( strong )
            for ( Force & k : s[1].army ) /* so that he wins for once */
                k.many = k.who < CREATURES ? static_cast<uint16_t>( std::min( 60000, k.many * 100 ) ) : 0;
        f.begin( s[0], s[1], b.ground, b.field, b.seed, b.siege );
        const bool may = b.hero && !b.siege.fort, runs = may && ( getenv( "H3_FLEE" ) || attacked % 3 == 0 ), sells = may && !runs && attacked % 3 == 1;
        int price = 0;
        ponderBegin( f, false );
        for ( int i = 0; f.winner < 0 && i < 5000; ++i ) {
            f.tells = 0;
            if ( sells && i == 5 ) {
                Force now[ARMY];
                f.remains( 1, now );
                price = worldRansom( *b.hero, now );
                if ( price <= world().have[GOLD] )
                    f.flee( 1, true );
                else
                    f.act( f.think() );
            }
            else if ( runs && i == 5 )
                f.flee( 1 );
            else if ( hopeless( f, 0 ) )
                f.flee( 0 );
            else
                f.act( f.think() );
        }
        check( f.winner >= 0, "the battle ends" );
        Force left[2][ARMY];
        for ( int i = 0; i < 2; ++i )
            f.remains( i, left[i] );
        won += f.winner == 1;
        fled += f.fled;
        const int gold = world().have[GOLD], id = b.hero ? b.hero->id : 255;
        sold += f.sold;
        hisRuns += f.fled && f.winner == 1;
        worldMana( f.side[1].mana, f.side[0].mana );
        worldMachines( 0 );
        const Outcome lost = f.sold ? BATTLE_SOLD : f.fled ? BATTLE_FLED : BATTLE_LOST;
        worldFought( f.winner == 1 ? BATTLE_WON : lost, left[1], left[0], 100, f.winner == 1 ? lost : BATTLE_WON );
        check( world().have[GOLD] == gold - ( f.sold ? price : 0 ) || f.winner == 1, "what was paid", gold - world().have[GOLD], price );
        if ( f.winner == 0 && f.fled ) {
            bool waits = false;
            for ( int i = 0; i < OFFERS; ++i )
                waits |= world().offered[i] && world().offer[i].id == id && ( !f.sold || !memcmp( world().offer[i].army, left[1], sizeof left[1] ) );
            check( waits, "he waits in the tavern", id, f.sold );
        }
    }

    std::vector<uint8_t> file;
    MapHead head;
    std::vector<uint8_t> keep()
    {
        file.clear();
        check( worldSave( head, 0x5B975E80, []( const void * p, const uint32_t n ) {
                   file.insert( file.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        return file;
    }

    double longest, spent;
    Ways ways;
    int shares, walks;
    void settle( const Archives & a ) /* whatever is asked is answered */
    {
        static Ask q;
        static Stall stall;
        for ( int i = 0; !worldCalm() && i < 200; ++i ) { /* what the new day says */
            if ( worldAsks( a.pictures, q ) )
                worldAnswer( 0 );
            worldStall( stall );
            worldEntered();
            worldMet();
            if ( const Rise * const n = worldRise() )
                worldRose( n->choices ? 0 : -1 );
        }
    }
    /* a day of all the others; false: it does not end */
    bool turn( const Archives & a, const bool look )
    {
        static Ask q;
        static Stall stall;
        ways.give();
        worldEndTurn();
        for ( int i = 0; worldTurning(); ++i ) {
            if ( i > 400000 )
                return check( false, "the turn never ends" ), false;
            const int what = worldAsks( a.pictures, q ) ? 1 : worldStall( stall ) ? 2 : worldEntered() >= 0 ? 3 : worldMet() >= 0 ? 4 : worldRise() ? 5 : worldCalm() ? 6 : 0;
            check( !what, "nothing is asked in it", what, i );
            if ( what == 1 )
                printf( "  %s\n", q.text );
            const auto t = std::chrono::steady_clock::now();
            if ( look ) {
                screenStep( 40 );
                if ( worldMover() && ++walks % 7 == 0 )
                    same( "the picture while they walk" );
                if ( walks == 21 )
                    save( "walks" ), ++walks;
            }
            else
                worldStep( 1000 );
            const double ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t ).count();
            longest = std::max( longest, ms );
            spent += ms;
            ++shares;
            if ( const Battle * const b = worldBattle() )
                defend( *b );
        }
        settle( a );
        ways.check();
        return true;
    }

    void order()
    {
        const Map & m = map();
        static Stranger s[STRANGERS];
        std::vector<int> at;
        const auto stands = [&]( const Hero & h ) {
            if ( h.z == NOWHERE )
                return;
            check( h.x < m.size && h.y < m.size && h.z < m.levels, "he is on the map", h.x, h.y );
            check( m.at( h.x, h.y, h.z ).terrain != 9 && ( m.at( h.x, h.y, h.z ).terrain == 8 ) == ( h.boat != 0 ), "on the ground, or in a boat", h.x * 1000 + h.y, m.at( h.x, h.y, h.z ).terrain );
            at.push_back( ( h.z * m.size + h.y ) * m.size + h.x );
        };
        for ( int i = 0; i < world().heroes; ++i )
            stands( world().list[i] );
        for ( int i = 0, n = worldStrangers( s ); i < n; ++i ) {
            check( s[i].owner < 8 && s[i].owner != world().player && !s[i].walking && worldSeen( s[i].x, s[i].y, s[i].z ), "a stranger", s[i].owner, s[i].walking );
            Hero h = {};
            h.x = s[i].x;
            h.y = s[i].y;
            h.z = s[i].z;
            h.boat = s[i].boat;
            stands( h );
        }
        std::sort( at.begin(), at.end() );
        check( std::adjacent_find( at.begin(), at.end() ) == at.end(), "one on a tile" );
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            check( t.z == NOWHERE || t.owner == 255 || t.owner < 8, "an owner", i, t.owner );
            if ( t.z != NOWHERE && ( m.kind[t.kind].id == 34 || m.kind[t.kind].id == 70 ) )
                check( t.owner != world().player, "the person's heroes are themselves again", i );
        }
        static int most[8]; /* capitols a player: one, or what the map gave him */
        int capitols[8] = {};
        for ( int i = 0; i < worldTowns(); ++i )
            if ( worldTown( i ).owner < 8 )
                capitols[worldTown( i ).owner] += worldTown( i ).has >> CAPITOL & 1;
        for ( int p = 0; p < 8; ++p ) {
            if ( !world().day )
                most[p] = std::max( 1, capitols[p] );
            check( capitols[p] <= most[p], "capitols", p, capitols[p] );
        }
        for ( int i = 0; i < worldTowns(); ++i ) {
            const Town & t = worldTown( i );
            check( t.owner == m.thing[t.thing].owner, "a town's owner", t.owner, m.thing[t.thing].owner );
            for ( const Force & f : t.guard )
                check( ( f.who == NOBODY ) == !f.many, "a garrison", f.who, f.many );
        }
    }

    struct SeatSaved
    {
        int32_t have[RESOURCES];
        uint8_t keys;
    };
    void tellAll()
    {
        const std::vector<uint8_t> all = keep();
        int towns[8] = {}, mines[8] = {}, built[8] = {};
        double guard[8] = {};
        for ( int i = 0; i < worldTowns(); ++i )
            if ( const Town & t = worldTown( i ); t.owner < 8 ) {
                ++towns[t.owner];
                built[t.owner] += __builtin_popcountll( t.has );
                guard[t.owner] += armyStrength( t.guard );
            }
        for ( int i = 0; i < map().things; ++i )
            if ( const Thing & t = map().thing[i]; t.owner < 8 && t.z != NOWHERE && map().kind[t.kind].id == 53 )
                ++mines[t.owner];
        for ( int p = 0; p < 8; ++p ) {
            int heroes = 0, level = 0, gold = 0;
            double power = 0;
            uint32_t seen = 0;
            for ( size_t i = 0; i + 12 < all.size(); ++i ) {
                uint32_t each, count;
                memcpy( &each, &all[i + 4], 4 );
                memcpy( &count, &all[i + 8], 4 );
                if ( !memcmp( &all[i], "KEPT", 4 ) && count >= 48 )
                    for ( uint32_t k = 0; k < count; ++k ) {
                        const uint8_t * const at = &all[i + 12 + k * each];
                        if ( *at != p )
                            continue;
                        static Hero h;
                        memcpy( &h, at + 4, offsetof( Hero, path ) );
                        ++heroes;
                        level = std::max<int>( level, h.level );
                        power += armyStrength( h.army );
                    }
                if ( !memcmp( &all[i], "SEAT", 4 ) && count == 8 )
                    memcpy( &gold, &all[i + 12 + p * each + GOLD * 4], 4 );
                if ( !memcmp( &all[i], "EYE", 3 ) && all[i + 3] == '0' + p && each == 1 )
                    for ( uint32_t k = 0; k < count; ++k )
                        seen += __builtin_popcount( all[i + 12 + k] );
            }
            check( gold >= 0, "gold", gold );
            if ( seen )
                printf( "  %d: towns %d (%d built), mines %d, heroes %d (level %d), army %.0f + %.0f, gold %d, seen %.0f%%\n", p, towns[p], built[p], mines[p], heroes, level, power, guard[p], gold,
                        100.0 * seen / ( map().size * map().size * map().levels ) );
        }
    }

    /* H3_MAGES in the environment: the heroes of the others know all the spells for the map, with much mana; its value: how well,
     * and behind a comma the only spell, if it is not all of them */
    void mages( std::vector<uint8_t> & all, const int well, const int only )
    {
        for ( size_t i = 0; i + 12 < all.size(); ++i ) {
            uint32_t each, count;
            memcpy( &each, &all[i + 4], 4 );
            memcpy( &count, &all[i + 8], 4 );
            if ( memcmp( &all[i], "KEPT", 4 ) || count < 48 )
                continue;
            for ( uint32_t k = 0; k < count; ++k ) {
                uint8_t * const at = &all[i + 12 + k * each];
                if ( *at >= 8 )
                    continue;
                static Hero h;
                memcpy( &h, at + 4, offsetof( Hero, path ) );
                h.book = true;
                h.mana = 300;
                for ( int id = SUMMON_BOAT; id <= TOWN_PORTAL; ++id )
                    if ( !only || id == only )
                        h.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                for ( int n = 0; n < 3 && well; ++n ) { /* the schools: air, water, earth */
                    static const uint8_t school[3] = { AIR_MAGIC, WATER_MAGIC, EARTH_MAGIC };
                    h.able[ABLE - 1 - n] = {};
                    h.able[ABLE - 1 - n].what = school[n];
                    h.able[ABLE - 1 - n].level = static_cast<uint8_t>( well );
                }
                memcpy( at + 4, &h, offsetof( Hero, path ) );
            }
            const uint32_t sum = crc32( crc32( 0, nullptr, 0 ), all.data(), static_cast<uInt>( all.size() - 4 ) );
            memcpy( &all[all.size() - 4], &sum, 4 );
            return;
        }
    }

    /* the person comes to a cover of darkness: the others, who know all, forget what is around it */
    void covers( const Archives & a )
    {
        const Map & m = map();
        Hero & h = const_cast<Hero &>( world().hero() );
        const auto known = [] {
            const std::vector<uint8_t> all = keep();
            long sum = 0;
            for ( size_t i = 0; i + 12 < all.size(); ++i )
                if ( uint32_t n; !memcmp( &all[i], "EYE", 3 ) && all[i + 3] < '8' && all[i + 3] >= '0' && all[i + 4] == 1 && !all[i + 5] ) {
                    memcpy( &n, &all[i + 8], 4 );
                    for ( uint32_t k = 0; k < n; ++k )
                        sum += __builtin_popcount( all[i + 12 + k] );
                }
            return sum;
        };
        for ( int i = 0; i < m.things && world().now < MOST_HEROES; ++i )
            if ( const Thing t = m.thing[i]; m.kind[t.kind].id == 15 && t.z != NOWHERE ) {
                const long before = known();
                for ( int n = 0; n < 9; ++n ) {
                    const int x = t.x - n % 3, y = t.y - n / 3;
                    if ( x < 1 || y < 0 || y + 1 >= m.size )
                        continue;
                    h.x = static_cast<uint8_t>( x );
                    h.y = static_cast<uint8_t>( y + 1 );
                    h.z = t.z;
                    h.steps = h.at = h.boat = 0;
                    h.points = h.most;
                    worldLookAround();
                    worldClick( x, y, t.z );
                    worldGo();
                    for ( int k = 0; k < 100 && h.walking; ++k )
                        worldStep( 50 );
                    const bool said = !worldCalm();
                    settle( a );
                    if ( said )
                        break;
                }
                if ( !worldCalm() ) /* somebody beside it wants to fight */
                    return;
                printf( "a cover of darkness: the others knew %ld tiles, now %ld\n", before, known() );
                return;
            }
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 5 )
        return printf( "h3rivals DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS]\n" ), 1;
    where = argv[4];
    strong = getenv( "H3_STRONG" );
    const int days = argc > 5 ? atoi( argv[5] ) : 28;
    const std::string file = std::string( argv[2] ) + "/" + argv[3];
    memoryBoard();
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !mapHead( file.c_str(), head ) )
        return printf( "%s\n", lastError ), 1;
    snprintf( head.file, sizeof head.file, "%s", argv[3] );
    const auto load = [&]( const std::vector<uint8_t> * from ) {
        cacheSize( 0 );
        sceneSaved( from ? from->data() : nullptr, from ? static_cast<uint32_t>( from->size() ) : 0 );
        const bool ok = screenLoad( a, ADVENTURE, file.c_str(), true );
        sceneSaved( nullptr, 0 );
        if ( ok )
            cacheGive( 2048 * 1024 );
        return ok;
    };
    worldDifficulty( 1 );
    worldRivals( true );
    if ( !load( nullptr ) )
        return printf( "%s\n", lastError ), 1;
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    static Ask q;
    while ( worldAsks( a.pictures, q ) )
        worldAnswer( 0 );
    worldEntered();
    printf( "memory %zu KB\n", memoryNow / 1024 );
    order();
    const char * const magic = getenv( "H3_MAGES" );
    if ( magic ) {
        std::vector<uint8_t> all = keep();
        const char * const only = strchr( magic, ',' );
        mages( all, atoi( magic ), only ? atoi( only + 1 ) : 0 );
        check( load( &all ), "with the spells it is loaded" );
    }
    std::vector<uint8_t> middle;
    for ( int time = 0; time < 2; ++time ) {
        for ( int day = time ? days / 2 : 0; day < days; ++day ) {
            if ( day == days / 2 && !time )
                middle = keep();
            if ( !turn( a, !time && day % 5 == 1 ) || worldEnding() != GOES_ON )
                break;
            order();
            if ( !time && ( day == 6 || day == 13 || day + 1 == days ) ) {
                printf( "day %d: attacked %d times, won %d, fled %d; paid %d, the other fled %d; %d shares, %.1f ms in all, the longest %.1f\n", world().day + 1, attacked, won, fled, sold, hisRuns, shares, spent, longest );
                tellAll();
            }
        }
        if ( !time ) {
            printf( "casts: boat %d, fly %d, water %d, door %d, portal %d\n", worldTheirCasts( SUMMON_BOAT ), worldTheirCasts( FLY ), worldTheirCasts( WATER_WALK ), worldTheirCasts( DIMENSION_DOOR ), worldTheirCasts( TOWN_PORTAL ) );
            save( "last" );
            if ( middle.empty() )
                break;
            attacked = 0; /* who runs is counted from it */
            check( load( &middle ), "the game is loaded" );
            check( keep() == middle, "and saved again the same" );
        }
    }
    if ( worldEnding() == GOES_ON && worldCalm() )
        covers( a );
    bad += ways.bad;
    printf( "ways: %d given, %d kept, %d shut\n", ways.set, ways.kept, ways.shut );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
