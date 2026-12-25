/*
 * pico-heroes3 - magic on the PC: h3magic DATA-DIR MAP OUT-DIR. What the guilds of the map got, by the rules; then in the
 * player's towns the guild is built level by level, a book is bought, spells are learnt, and all pages of the book are looked at.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/heroes3/core/book.h"
#include "../src/heroes3/core/guild.h"
#include "../src/heroes3/core/town.h"
#include "hold.h"
#include "platform.h"

namespace
{
    using namespace h3;
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;

    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good )
            printf( "WRONG: %s (%d, %d)\n", what, a, b ), ++bad;
    }
    void same( const char * what, const int step )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( out, before, sizeof out ), what, step );
    }
    int known( const Hero & h )
    {
        int n = 0;
        for ( int i = 0; i < SPELLS; ++i )
            n += worldKnows( h, i );
        return n;
    }

    void guilds()
    {
        for ( int i = 0; i < worldTowns(); ++i ) {
            const Town & t = worldTown( i );
            uint8_t seen[SPELLS] = {};
            for ( int l = 0; l < GUILD; ++l )
                for ( int k = 0; k < SCROLLS; ++k ) {
                    const int id = t.spells[l][k];
                    if ( id == 255 )
                        continue;
                    check( id < SPELLS && worldSpell( id ).level == l + 1 && !seen[id]++, "a guild's spell", i, id );
                    check( !( map().noSpells[id / 8] >> id % 8 & 1 ) || map().thing[t.thing].extra != NO_EXTRA, "a forbidden spell", i, id );
                }
        }
    }

    void look( const Archives & a, const int number, const std::string & name )
    {
        const size_t memory = wordless();
        memoryPeak = 0;
        if ( !guildOpen( a, number ) ) {
            check( false, lastError, number );
            return;
        }
        const size_t peak = memoryPeak;
        show();
        save( name );
        const Town & t = worldTown( number );
        int says = 0, want = 0;
        for ( int l = 0; l < worldGuild( t ); ++l )
            for ( int k = 0; k < worldScrolls( t, l ); ++k )
                want += t.spells[l][k] < SPELLS;
        uint8_t told[SPELLS] = {};
        for ( int y = 60; y < 550; y += 15 )
            for ( int x = 20; x < 800; x += 20 ) {
                static Ask said;
                guildMouse( x, y, true, true );
                guildMouse( x, y, false, false );
                if ( guildSays( said ) )
                    for ( int i = 0; i < SPELLS; ++i )
                        if ( !strcmp( said.option[0], worldSpell( i ).name ) && !told[i]++ )
                            check( strlen( said.text ) > 20 && !strchr( said.text, '{' ), "a spell's text", i ), ++says;
            }
        same( "the guild's picture", number );
        bad += hold( a, out, "guild", 60, [&]( const int x, const int y, h3::Tip & t ) { return guildTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
        check( says == want, "the spells one can click on", says, want );
        guildMouse( 770, 570, true, true );
        guildMouse( 770, 570, false, false );
        check( guildDone(), "the guild's button" );
        printf( "%s: guild %d, %d spells, palette %.1f dB, memory %zu KB at most\n", t.name, worldGuild( t ), says, palettePsnr(), peak / 1024 );
        guildClose();
        check( wordless() == memory, "the guild's memory", int( memoryNow - memory ) );
    }

    void pages( const Archives & a, const std::string & name )
    {
        const size_t memory = wordless();
        static uint8_t map[sizeof out];
        touchAll();
        show();
        memcpy( map, out, sizeof out );
        memoryPeak = 0;
        if ( !bookOpen( a ) ) {
            check( false, lastError );
            return;
        }
        const size_t peak = memoryPeak;
        int n = 0;
        for ( const bool battle : { false, true } ) {
            bookBattle( battle );
            for ( int s = 0; s < 5; ++s ) {
                bookSchool( 1 ); /* the last one: all of them */
                uint8_t told[SPELLS] = {};
                for ( int p = 0; p < 6; ++p ) {
                    same( "the book", s * 10 + p );
                    if ( !p )
                        bad += hold( a, out, "book", 12, [&]( const int x, const int y, h3::Tip & t ) { return bookTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
                    if ( !p && ( s == 4 || s == 0 ) )
                        save( name + ( battle ? "-battle" : "-map" ) + ( s ? "-all" : "-air" ) );
                    for ( int y = 100; y < 380; y += 30 )
                        for ( int x = 210; x < 600; x += 20 ) {
                            static Ask said;
                            if ( ( y < 118 && ( x < 222 || x > 576 ) ) )
                                continue; /* the corners turn the page */
                            bookMouse( x, y, true, 0 );
                            if ( bookChosen() >= 0 ) { /* one for the map is cast at once */
                                const int page = p, id = bookChosen();
                                check( bookDone() && !battle && !worldSpell( id ).battle, "a spell is chosen", id );
                                n += !told[id]++ && s == 4;
                                bookClose();
                                if ( !bookOpen( a ) )
                                    return check( false, "the book again" );
                                bookBattle( battle );
                                for ( int k = 0; k <= s; ++k )
                                    bookSchool( 1 );
                                bookTurn( page );
                                continue;
                            }
                            if ( bookSays( said ) )
                                for ( int i = 0; i < SPELLS; ++i )
                                    if ( !strcmp( said.option[0], worldSpell( i ).name ) && !told[i]++ && s == 4 )
                                        ++n;
                        }
                    bookTurn( 1 );
                }
            }
        }
        check( n == known( world().hero() ), "the spells in the book", n, known( world().hero() ) );
        bookMouse( 90 + 490, 2 + 420, true, 0 );
        check( bookDone(), "the book's mark to close it" );
        bookClose();
        show();
        check( !memcmp( map, out, sizeof out ), "the map after the book" );
        check( wordless() == memory, "the book's memory", int( memoryNow - memory ) );
        printf( "%s: a book with %d spells, memory %zu KB at most\n", world().hero().name, n, peak / 1024 );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3magic DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures )
         || !screenLoad( a, ADVENTURE, argv[2], true ) || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    check( !strcmp( worldSpell( 0 ).name, "Summon Boat" ) && !strcmp( worldSpell( 69 ).name, "Air Elemental" ) && worldSpell( 15 ).schools == 15
               && worldSpell( 8 ).cost[0] == 25 && worldSpell( 8 ).cost[1] == 20 && worldSpell( 57 ).effect[0] == 600 && !worldSpell( 9 ).battle && worldSpell( 10 ).battle && worldSpell( 24 ).chance[4] == 50, "the table of spells (English)" );
    guilds();
    if ( !worldPlays() )
        return printf( "nobody to play for\n%d wrong\n", bad ), bad;
    World & w = const_cast<World &>( world() ); /* the test is rich */
    int seen = 0;
    for ( int i = 0; i < worldTowns() && seen < 2; ++i ) {
        const Town & t = worldTown( i );
        if ( t.owner != w.player )
            continue;
        ++seen;
        const std::string n = "g" + std::to_string( i );
        if ( !townOpen( a, i ) ) {
            check( false, lastError, i );
            continue;
        }
        show();
        for ( int day = 0; day < 8; ++day ) {
            for ( int & r : w.have )
                r = 90000;
            touchAll();
            show();
            const int level = worldGuild( t ), visitor = worldVisitor( t );
            if ( level )
                look( a, i, n + "-" + std::to_string( level ) );
            else
                check( !worldBuyBook( visitor ), "a book without a guild" );
            same( "the town after the guild", day );
            if ( level && visitor >= 0 ) {
                Hero & h = w.list[visitor];
                const int before = known( h );
                if ( !h.book ) {
                    check( worldBuyBook( visitor ) && w.have[GOLD] == 90000 - BOOK_COST && h.book, "a book is bought" );
                    printf( "%s bought a book: %d spells, had %d\n", h.name, known( h ), before );
                }
                check( !worldBuyBook( visitor ), "a second book" );
                for ( int l = 0; l < GUILD; ++l )
                    for ( int k = 0; k < SCROLLS; ++k )
                        if ( const int id = t.spells[l][k]; id < SPELLS && ( worldKnows( h, id ) != ( l < level && l < 2 + h.can( WISDOM ) && k < worldScrolls( t, l ) ) ) && id != HEROES[h.id].spell )
                            check( false, "what the hero learnt", l, id );
                h.mana = 0;
            }
            worldEndTurn();
            if ( level && visitor >= 0 )
                check( w.list[visitor].mana == worldManaMost( w.list[visitor] ), "the spell points after a night", w.list[visitor].mana, worldManaMost( w.list[visitor] ) );
            if ( t.type == 2 && level == 3 && !( t.has >> SPECIAL_3 & 1 ) ) { /* the Tower's library: one more on each level */
                const int was = worldScrolls( t, 0 );
                if ( worldBuild( i, SPECIAL_3 ) )
                    check( worldScrolls( t, 0 ) == was + 1, "the library" ), printf( "%s: the library\n", t.name );
            }
            else if ( level < GUILD )
                worldBuild( i, MAGE_GUILD + level );
        }
        townClose();
        show();
        save( "map" );
        if ( worldVisitor( t ) >= 0 ) {
            worldSelect( worldVisitor( t ) );
            pages( a, n + "-book" );
            Hero & h = w.list[w.now]; /* all there are, for the pages */
            memset( h.spells, 255, sizeof h.spells );
            pages( a, n + "-full" );
        }
    }
    screenDrop();
    printf( "%d wrong\n", bad );
    return bad;
}
