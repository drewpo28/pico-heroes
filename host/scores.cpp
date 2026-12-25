/*
 * pico-heroes3 - the end of a game and the table of the best on the PC: h3scores DATA-DIR OUT-DIR. Plays the three films, types
 * a name, puts scores into the table, clicks about at random and checks that the kept picture is the one drawn anew.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/heroes3/core/film.h"
#include "../src/heroes3/core/paint.h"
#include "../src/heroes3/core/scores.h"
#include "platform.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], kept[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    void check( const bool good, const char * what, const int n = 0, const int m = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, n, m );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void same( const char * what, const int n )
    {
        show();
        memcpy( kept, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( kept, out, sizeof out ), what, n );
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
    void click( const int x, const int y )
    {
        scoresMouse( x, y, true, true );
        scoresMouse( x, y, false, false );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h3scores DATA-DIR OUT-DIR\n" ), 1;
    where = argv[2];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !paint::skinLoad( &a.pictures, "", &a.sprites ) )
        return printf( "%s\n", lastError ), 1;
    /* a round film: its last frame leads to the first one nearly, and the round ends with the same picture */
    {
        static Film f;
        std::string last[2];
        if ( f.open( argv[1], "HSLOOP.SMK" ) )
            for ( int turn = 0; turn < 2; ++turn ) {
                int n = 0;
                while ( f.next() )
                    ++n;
                check( n == f.frames, "the round's length", turn, n );
                last[turn].assign( reinterpret_cast<const char *>( f.px ), f.w * f.h );
                last[turn].append( reinterpret_cast<const char *>( f.rgb ), sizeof f.rgb );
                f.again();
            }
        else
            printf( "no films there\n" );
        check( last[0] == last[1], "the round's end" );
        f.drop();
    }
    static Scores table;
    check( !table.right(), "an empty file is none" );
    table.clear();
    check( table.right() && !table.count, "a new table" );
    /* its order, to more than it holds */
    uint32_t r = 7;
    for ( int i = 0; i < 230; ++i ) {
        r = r * 1664525 + 1013904223;
        Score s = {};
        snprintf( s.player, sizeof s.player, "%s", i % 3 ? "Drake" : "Wwwwwwwwwwwwwwwwwwwwwww" );
        snprintf( s.land, sizeof s.land, "%s", i % 4 ? "Myth and Legend" : "The Mandate of Heaven and a very long name" );
        s.points = static_cast<uint16_t>( 1 + ( r >> 8 ) % 500 );
        s.days = static_cast<uint16_t>( 1 + ( r >> 20 ) % 300 );
        const int at = table.add( s );
        check( at >= 0 && at < table.count && table.row[at].points == s.points && table.row[at].days == s.days, "its place", i, at );
        for ( int k = 1; k < table.count; ++k )
            check( table.row[k - 1].points >= table.row[k].points || ( k == Scores::MOST - 1 && at == k ), "the order", i, k );
    }
    check( table.count == Scores::MOST, "how many" );
    check( scoreCreature( 0 ) == 42 && scoreCreature( 4 ) == 42 && scoreCreature( 5 ) == 28 && scoreCreature( 184 ) == 4 && scoreCreature( 185 ) == 112 && scoreCreature( 187 ) == 112
               && scoreCreature( 397 ) == 83 && scoreCreature( 398 ) == 13 && scoreCreature( 9999 ) == 13,
           "the ranks" );

    static Scores others;
    others.clear();
    for ( int i = 0; i < 14; ++i ) {
        Score s = {};
        snprintf( s.player, sizeof s.player, "Drake" );
        snprintf( s.land, sizeof s.land, "%s", i & 1 ? "Long Live the Queen" : "Rise of the Necromancer" );
        s.points = static_cast<uint16_t>( 300 + i * 97 );
        others.add( s );
    }

    /* once, for what stays: the tables of the colours and the sprites */
    if ( !scoresOpen( a, table, others, -1 ) )
        return printf( "%s\n", lastError ), 1;
    scoresClose();
    const size_t before = wordless();
    memoryPeak = before;
    check( scoresOpen( a, table, others, 3 ), "the table opens" );
    printf( "the table: %zu KB at most, palette %.1f dB\n", memoryPeak / 1024, palettePsnr() );
    save( "table" );
    click( 60, 200 );
    save( "table-campaigns" );
    click( 60, 420 );
    check( scoresNext() == SCORES_STAY, "it stays" );
    click( 750, 200 );
    check( scoresNext() == SCORES_RESET, "it is asked" );
    for ( int i = 0; i < 400; ++i ) {
        r = r * 1664525 + 1013904223;
        scoresMouse( ( r >> 8 ) % 800, ( r >> 18 ) % 600, r >> 28 & 1, r >> 29 & 1 );
        scoresNext();
        if ( i % 4 == 0 )
            same( "the table", i );
    }
    scoresMouse( 0, 0, false, false );
    scoresKey( 27 );
    check( scoresNext() == SCORES_BACK, "Esc" );
    scoresClose();
    check( scoresOpen( a, table, others, 57 ), "the table opens" );
    save( "table-57" );
    scoresClose();
    check( scoresOpen( a, table, others, 12, true ) && scoresCampaigns(), "the campaigns' table" );
    save( "table-12" );
    same( "the campaigns' table", 0 );
    scoresClose();

    Result res = { 143, 212, 339, 3, "Halberdier" };
    for ( int pass = 0; pass < 4; ++pass ) { /* a victory, a defeat, a victory left early, one without a film */
        const bool won = pass != 1;
        memoryPeak = memoryNow;
        if ( !endingOpen( a, pass == 3 ? "/nowhere" : argv[1], won, res, "Drake" ) )
            return printf( "WRONG: %s\n", lastError ), 1;
        printf( "%s: %zu KB at most, palette %.1f dB\n", won ? "victory" : "defeat", memoryPeak / 1024, palettePsnr() );
        int steps = 0;
        ScoresDo d = SCORES_STAY;
        for ( ; steps < ( pass == 2 ? 5 : 260 ) && d == SCORES_STAY; ++steps ) {
            scoresStep( 100 );
            if ( steps % 9 == 0 )
                same( "the film", steps );
            show();
            if ( steps == 60 || steps == 120 || steps == 200 )
                save( ( std::string( won ? "won" : "lost" ) + std::to_string( pass ) + "-" + std::to_string( steps ) ).c_str() );
            d = scoresNext();
        }
        check( won ? d == SCORES_STAY : d == SCORES_BACK && steps == 126, "how long it is", pass, steps );
        if ( won ) {
            scoresKey( ' ' );
            check( scoresNext() == SCORES_STAY, "the name is asked" );
            for ( int i = 0; i < 40; ++i )
                scoresKey( i < 3 ? 8 : 'a' + i % 26 ), same( "the name", i );
            check( strlen( scoresName() ) == 20 && !strncmp( scoresName(), "Drdef", 5 ), scoresName() );
            save( ( "name" + std::to_string( pass ) ).c_str() );
            for ( int i = 0; i < 200; ++i ) {
                r = r * 1664525 + 1013904223;
                scoresMouse( 280 + ( r >> 8 ) % 240, 190 + ( r >> 18 ) % 220, r >> 28 & 1, r >> 29 & 1 );
                scoresStep( ( r >> 4 ) % 60 );
                scoresNext();
                if ( i % 4 == 0 )
                    same( "the name's window", i );
            }
            scoresMouse( 0, 0, false, false );
            scoresNext();
            click( 340, 350 );
            check( scoresNext() == SCORES_NAMED, "OK" );
            scoresKey( 27 );
            check( scoresNext() == SCORES_BACK, "no" );
        }
        scoresClose();
        check( wordless() == before, "memory", pass, int( memoryNow - before ) );
    }
    check( !endingOpen( a, "/nowhere", false, res, "" ), "no film of a defeat" );
    check( wordless() == before, "memory", 9, int( memoryNow - before ) );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
