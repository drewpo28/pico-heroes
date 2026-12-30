/*
 * pico-heroes - is there room for it? h3room DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS]. The computer players play some days with the
 * board's memory and its allocator (platform.cpp); then each kind of town is entered, all of it built, and its guild: the
 * first time, when the pictures are packed into an empty swap file, and the second. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/heroes3/core/battle.h"
#include "../src/heroes3/core/book.h"
#include "../src/heroes3/core/guild.h"
#include "../src/heroes3/core/dialog.h"
#include "../src/heroes3/core/hero.h"
#include "../src/heroes3/core/kingdom.h"
#include "../src/heroes3/core/options.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/stall.h"
#include "../src/heroes3/core/thieves.h"
#include "../src/heroes3/core/town.h"
#include "platform.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], band[GAME_W * BAND_H];
    int bad;
    bool check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 60 )
            printf( "WRONG: %s (%d, %d): %s; %zu KB free, in one piece %zu\n", what, a, b, lastError ? lastError : "", ( memoryLimit - memoryNow ) / 1024, memoryBlock() / 1024 );
        return good;
    }
    void show()
    {
        touchAll();
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void tell( const char * what )
    {
        printf( "%s: %zu KB free, in one piece %zu, cache %u, at most %zu\n", what, ( memoryLimit - memoryNow ) / 1024, memoryBlock() / 1024, cacheSize() / 1024, memoryPeak / 1024 );
        memoryPeak = memoryNow;
    }

    void settle( const Archives & a )
    {
        static Ask q;
        static Stall stall;
        for ( int i = 0; !worldCalm() && i < 400; ++i ) {
            if ( worldAsks( a.pictures, q ) )
                worldAnswer( 0 );
            worldStall( stall );
            worldEntered();
            worldMet();
            if ( worldRise() )
                worldRose( 0 );
            worldStep( 1000 );
        }
    }
    void windows( const Archives & a, const char * over, const int type )
    {
        struct
        {
            bool ( *open )( const Archives & );
            void ( *close )();
            const char * name;
        } const list[] = { { []( const Archives & x ) { return heroOpen( x, 0 ); }, heroClose, "the hero" }, { []( const Archives & x ) { return bookOpen( x ); }, bookClose, "the book" },
                           { kingdomOpen, kingdomClose, "the kingdom" }, { []( const Archives & x ) { return thievesOpen( x, 7 ); }, thievesClose, "the thieves" },
                           { []( const Archives & x ) {
                                static Rise r;
                                r = { 0, 2, 1, { { 7, 2 }, { 8, 1 } }, 2 };
                                return levelOpen( x, r );
                            }, levelClose, "a level" },
                           { []( const Archives & x ) {
                                static Ask q;
                                snprintf( q.text, sizeof q.text, "Something to tell." );
                                q.plain = true;
                                return askOpen( x, q );
                            }, askClose, "a question" } };
        for ( const auto & l : list ) {
            if ( ( l.close == heroClose || l.close == levelClose ) && !world().heroes )
                continue;
            lastError = nullptr;
            const std::string what = std::string( l.name ) + ' ' + over;
            if ( !check( l.open( a ), what.c_str(), type ) )
                continue;
            check( cacheSize() >= 512 * 1024, ( what + ": the cache" ).c_str(), type, int( cacheSize() / 1024 ) );
            show();
            if ( !type )
                tell( ( ' ' + what ).c_str() );
            l.close();
            show();
        }
    }
    void turn( const Archives & a )
    {
        worldEndTurn();
        for ( int i = 0; worldTurning() && i < 400000; ++i ) {
            worldStep( 1000 );
            if ( const Battle * const b = worldBattle() ) { /* the person always wins */
                Force left[2][ARMY];
                memcpy( left, b->army, sizeof left );
                for ( Force & f : left[0] )
                    f = { NOBODY, 0 };
                worldFought( BATTLE_WON, left[1], left[0], 100, BATTLE_LOST );
            }
        }
        settle( a );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 5 )
        return printf( "h3room DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS]\n" ), 1;
    const std::string file = std::string( argv[2] ) + "/" + argv[3], swap = std::string( argv[4] ) + "/room.bin";
    remove( swap.c_str() );
    memoryBoard();
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( swap.c_str(), a.sprites ) || !textLoad( a.pictures ) )
        return printf( "%s\n", lastError ), 1;
    worldDifficulty( 1 );
    worldRivals( true );
    if ( !screenLoad( a, ADVENTURE, file.c_str(), true ) )
        return printf( "the map: %s\n1 wrong\n", lastError ), 1;
    cacheGive( 3072 * 1024 );
    tell( "the map" );
    settle( a );
    if ( !worldPlays() || !worldTowns() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    for ( int day = argc > 5 ? atoi( argv[5] ) : 8; day-- && worldEnding() == GOES_ON; )
        turn( a );
    show();
    tell( "the days" );
    const World & w = world();
    if ( check( optionsOpen( a, "Month 1, Week 1, Day 1" ), "the settings" ) ) { /* and the board's own over them, as large as app/board.cpp has them */
        show();
        DialogLook board;
        board.title = "Board settings";
        board.rows = board.visible = 10;
        board.row = []( const int i, DialogRow & to ) { snprintf( to.name, sizeof to.name, "Row %d", i ); };
        board.help = "What the row is for.";
        board.helpLines = 4;
        board.buttons[0] = "Okay";
        Dialog d;
        if ( check( d.open( board, out ), "the settings of the board" ) ) {
            tell( " the settings of the board" );
            DialogLook more;
            more.text = "Restart the board now?";
            more.buttons[0] = "Yes";
            more.buttons[1] = "No";
            Dialog q;
            if ( check( q.open( more, out ), "a question over them" ) )
                q.close( out );
            d.close( out );
        }
        optionsClose();
        show();
    }
    int own = 0;
    for ( int i = 0; i < worldTowns(); ++i )
        if ( worldTown( i ).owner == w.player )
            own = i;
    Town & t = const_cast<Town &>( worldTown( own ) );
    t.owner = w.player;
    const uint32_t cache = cacheSize();
    for ( int time = 0; time < 2; ++time )
        for ( int type = 0; type < TOWN_TYPES; ++type ) {
            t.type = static_cast<uint8_t>( type );
            t.has = 0;
            for ( int pass = 0; pass < 12; ++pass )
                for ( int id = 0; id < 64; ++id ) {
                    for ( int & r : const_cast<World &>( w ).have )
                        r = 90000;
                    t.built = false;
                    worldBuild( own, id );
                }
            memoryPeak = memoryNow;
            const size_t memory = wordless() - cacheSize(); /* the map's own may have grown by what was built */
            lastError = nullptr;
            if ( !check( townOpen( a, own ), time ? "the town again" : "the town", type ) )
                continue;
            show();
            char s[64];
            snprintf( s, sizeof s, "town %d, guild %d", type, worldGuild( t ) );
            tell( s );
            if ( check( guildOpen( a, own ), time ? "the guild again" : "the guild", type ) ) {
                show();
                tell( " the guild" );
                guildClose();
            }
            show();
            windows( a, "over the town", type );
            townClose();
            show();
            check( cacheSize() + 512 * 1024 >= cache, "the map's cache", type, int( cacheSize() / 1024 ) );
            check( wordless() - cacheSize() == memory, "the memory after a town", type, int( wordless() - cacheSize() - memory ) );
        }
    const size_t memory = wordless() - cacheSize();
    windows( a, "over the map", 0 );
    check( wordless() - cacheSize() == memory, "the memory after all", int( wordless() - cacheSize() - memory ) );
    tell( "the end" );
    remove( swap.c_str() );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
