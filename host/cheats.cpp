/*
 * pico-heroes - the codes on the PC: h3cheats DATA-DIR MAP OUT-DIR. Each one does what it is for, a wrong one does nothing,
 * a saved game keeps what lasts, and the line where they are typed is drawn as at once.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/arts.h"
#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/battle.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/town.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    const Archives * a;
    const char * file;
    void check( const bool good, const char * what, const int x = 0, const int y = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d) %s\n", what, x, y, world().message );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( before, out, sizeof out ), what );
    }
    void line( const char * what )
    {
        show();
        const std::vector<uint8_t> plain( out, out + sizeof out );
        typeLine( "> nwcneo_   (12, 34)" );
        same( "the typed line is drawn as at once" );
        check( memcmp( plain.data(), out, sizeof out ), "it is seen" );
        save( what );
        typeLine( "" );
        same( "it goes" );
    }
    World & w()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return w().list[world().now];
    }
    int seen()
    {
        int n = 0;
        for ( int z = 0; z < map().levels; ++z )
            for ( int y = 0; y < map().size; ++y )
                for ( int x = 0; x < map().size; ++x )
                    n += worldSeen( x, y, z );
        return n;
    }
    /* what is waited for is answered */
    int calm()
    {
        int levels = 0;
        static Ask q;
        for ( int i = 0; i < 500; ++i ) {
            if ( worldAsks( a->pictures, q ) )
                worldAnswer( 0 );
            else if ( worldRise() )
                worldRose( 0 ), ++levels;
            else if ( worldCalm() )
                break;
            else
                screenStep( 20 );
        }
        return levels;
    }
    bool does( const char * code, const int town = -1, const int x = -1, const int y = -1 )
    {
        calm();
        const Cheat c = worldCheat( code, town, x, y );
        check( c == CHEAT_DONE, code, c );
        return c == CHEAT_DONE;
    }
    Ending judged()
    {
        static Ask q;
        for ( int i = 0; i < 50; ++i ) {
            worldJudge();
            while ( worldAsks( a->pictures, q ) )
                worldAnswer( 0 );
            if ( worldEnding() != GOES_ON )
                break;
        }
        return worldEnding();
    }
    std::vector<uint8_t> kept;
    void reload()
    {
        MapHead head = {};
        kept.clear();
        check( worldSave( head, 1, []( const void * p, const uint32_t n ) {
                   kept.insert( kept.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        check( screenLoad( *a, ADVENTURE, file, true ), "the map again" );
        check( !worldCheated(), "a new game is clean" );
        check( worldLoad( kept.data(), static_cast<uint32_t>( kept.size() ) ), lastError ? lastError : "it is loaded" );
    }

    void battles()
    {
        for ( const int mine : { 0, 1 } ) {
            Battle b = {};
            for ( auto & s : b.army )
                for ( Force & f : s )
                    f = { NOBODY, 0 };
            for ( int i = 0; i < 4; ++i ) {
                b.army[0][i] = { static_cast<uint16_t>( 1 + 13 * i ), 20 };
                b.army[1][i] = { static_cast<uint16_t>( i ? 5 + 13 * i : 131 /* the phoenix: it may rise once more */ ), 40 };
            }
            b.ground = 2;
            b.seed = 5;
            b.mine = static_cast<uint8_t>( mine );
            ( mine ? b.hero : b.left ) = &me();
            snprintf( b.name, sizeof b.name, "somebody" );
            check( worldCheat( "vcmideathpunch", -1, -1, -1 ) == CHEAT_BATTLE, "it is for the battle" );
            if ( !battleOpen( *a, b ) )
                return check( false, lastError );
            touchAll();
            for ( int i = 0; i < 4000 && !battleWaits(); ++i )
                battleStep( 16 );
            if ( !battleFight().arranging ) /* the tactics have buttons there */
                line( mine ? "battle1" : "battle0" );
            Force now[ARMY];
            battleFight().remains( mine, now );
            check( battleCheat(), "the battle is won by a word" );
            check( !battleCheat(), "once" );
            Outcome how = BATTLE_LOST, theirs = BATTLE_LOST;
            static Force left[ARMY], others[ARMY];
            int experience = 0;
            bool done = false;
            for ( int i = 0; i < 2000 && !done; ++i ) {
                if ( i % 100 == 50 )
                    same( "the end of it" );
                if ( i == 600 )
                    save( mine ? "won1" : "won0" ), battleKey( '\r' );
                battleStep( 16 );
                done = battleDone( how, theirs, left, others, experience );
            }
            check( done && how == BATTLE_WON && experience > 0, "it is won", how, experience );
            for ( int i = 0; i < ARMY; ++i ) /* and the skeletons that rose */
                check( now[i].who == NOBODY || ( left[i].who == now[i].who && left[i].many == now[i].many ), "he has all that he had then", now[i].who * 1000 + now[i].many, left[i].who * 1000 + left[i].many );
            battleClose();
        }
        screenLoad( *a, ADVENTURE, file, true );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3cheats DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    file = argv[2];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives archives;
    a = &archives;
    if ( !archives.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), archives.sprites ) || !textLoad( archives.pictures ) || !screenLoad( archives, ADVENTURE, file, true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    calm();
    touchAll();
    line( "map" );
    check( worldCheat( "nwcnothing", -1, -1, -1 ) == CHEAT_NONE && worldCheat( "", -1, -1, -1 ) == CHEAT_NONE && !worldCheated(), "no such code" );
    const int gold = world().have[GOLD], wood = world().have[WOOD];
    does( "nwctheconstruct" );
    check( world().have[GOLD] == gold + 100000 && world().have[WOOD] == wood + 100 && worldCheated(), "riches" );

    const int was = seen(), all = map().size * map().size * map().levels;
    does( "vcmimap" );
    check( seen() == all, "all is seen", seen(), all );
    same( "the map is open" );
    does( "nwcignoranceisbliss" );
    check( seen() <= was, "it is hidden", was, seen() );
    same( "the map is hidden" );
    save( "hidden" );

    int built = 0;
    for ( int i = 0; i < worldTowns(); ++i ) {
        if ( worldTown( i ).owner != world().player ) {
            check( worldCheat( "nwczion", i, -1, -1 ) == CHEAT_NONE, "another's town", i );
            continue;
        }
        worldCheat( "nwczion", i, -1, -1 );
        ++built;
        for ( int id = 0; id < BUILDINGS; ++id ) {
            const BuildState s = worldBuildState( worldTown( i ), id );
            bool cannot = false; /* what it needs cannot be here: the lighthouse without the sea */
            for ( int k = 0; k < BUILDINGS && s == NEEDS; ++k )
                cannot |= worldMissing( worldTown( i ), id ) >> k & 1 && worldBuildState( worldTown( i ), k ) == NEVER;
            check( s == BUILT || s == NEVER || cannot || id == HORDE_1_UP || id == HORDE_2 + 1 || ( id >= HALL_EXTRA && id < HALL_EXTRA + 3 ), "all is built", i, id * 100 + s );
        }
        if ( built > 1 )
            continue;
        check( townOpen( archives, i ), "the town" );
        touchAll();
        line( "town" );
        townClose();
        touchAll();
    }

    if ( world().now < MOST_HEROES ) {
        does( "nwcthereisnospoon" );
        bool every = me().book && me().mana == 999;
        for ( int id = 0; id < SPELLS; ++id )
            every &= me().spells[id / 8] >> id % 8 & 1;
        check( every, "the spells" );
        does( "nwclotsofguns" );
        check( me().machines & machineBit( BALLISTA ) && me().machines & machineBit( TENT ) && me().machines & machineBit( CART ), "the machines" );
        const int level = me().level;
        if ( me().experience < worldExperience( level + 1 ) && ( !map().levelMost || level + 3 < map().levelMost ) ) {
            does( "nwcneo" );
            check( calm() == 1 && me().level == level + 1, "a level", level, me().level );
            does( "vcmilevel 2" );
            check( calm() == 2 && me().level == level + 3, "two more", level, me().level );
        }
        for ( int i = 1; i < ARMY; ++i )
            me().army[i] = { NOBODY, 0 };
        does( "vcmiarmy blackdragon 7" );
        check( me().army[1].who == 83 && me().army[1].many == 7 && me().army[6].who == 83, "the black dragons", me().army[1].who, me().army[1].many );
        check( worldCheat( "nwctrinity", -1, -1, -1 ) == CHEAT_NONE, "no room" );
        check( worldCheat( "vcmiarmy nobody 7", -1, -1, -1 ) == CHEAT_NONE && worldCheat( "vcmiarmy 9999", -1, -1, -1 ) == CHEAT_NONE, "no such creature" );
        me().army[2] = { NOBODY, 0 };
        does( "nwctrinity" );
        check( me().army[2].who == 13 && me().army[2].many == 5, "the archangels" );
        me().army[3] = { NOBODY, 0 };
        does( "nwcagents" );
        check( me().army[3].who == 66 && me().army[3].many == 10, "the black knights" );
        does( "nwcarchitect" );
        does( "nwcfollowthewhiterabbit" );
        does( "nwcmorpheus" );
        does( "nwcnebuchadnezzar" );
        me().points = me().fortune = me().cheer = 0;
        screenStep( 10 );
        check( me().points == 40000 && me().fortune >= 3 && me().cheer >= 3, "they last", me().points, me().fortune );

        int jumps = 0;
        for ( int y = 0; y < map().size && jumps < 5; y += 7 )
            for ( int x = 0; x < map().size && jumps < 5; x += 5 ) {
                char s[40];
                snprintf( s, sizeof s, "vcmiteleport %d %d", x, y );
                calm();
                const int fromX = me().x, fromY = me().y;
                const Cheat c = jumps % 2 ? worldCheat( "vcmiteleport", -1, x, y ) : worldCheat( s, -1, -1, -1 );
                jumps += c == CHEAT_DONE;
                check( c == CHEAT_DONE ? me().x == x && me().y == y : me().x == fromX && me().y == fromY, "the jump", x, y );
            }
        check( jumps, "he jumps" );
        same( "after the jumps" );

        calm();
        const Hero kept = me();
        reload();
        check( worldCheated() && me().tricks == kept.tricks && me().tricks == ( ENDLESS | LUCKY | BRAVE ), "a saved game knows of it", me().tricks );
        me().points = 0;
        screenStep( 10 );
        check( me().points == 40000, "and goes on with it" );
    }
    int obelisks = 0;
    for ( int i = 0; i < map().things; ++i )
        obelisks += map().kind[map().thing[i].kind].id == 57;
    calm();
    check( ( worldCheat( "nwcoracle", -1, -1, -1 ) == CHEAT_DONE ) == ( obelisks > 0 ), "the obelisks", obelisks );
    check( worldCheat( "nwcoracle", -1, -1, -1 ) == CHEAT_NONE, "once" );

    does( "nwcredpill" );
    check( judged() == WON, "it is won", judged() );
    check( screenLoad( archives, ADVENTURE, file, true ), "anew" );
    savages();
    calm();
    check( judged() == GOES_ON, "a new game goes on" );
    does( "nwcbluepill" );
    check( judged() == LOST, "it is lost", judged() );
    check( screenLoad( archives, ADVENTURE, file, true ), "anew" );
    calm();
    if ( world().now < MOST_HEROES )
        battles();
    screenDrop();
    printf( "%d towns, %d obelisks\n%d wrong\n", built, obelisks, bad );
    return bad != 0;
}
