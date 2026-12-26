/*
 * pico-heroes - the first screen and the windows on the PC. h3start HEROES2.AGG H3-DATA-DIR OUT-DIR [HEROES1.AGG HEROES4.H4R]
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <string>

#include "../src/heroes3/core/dialog.h"
#include "../src/heroes3/core/loading.h"
#include "../src/heroes3/core/mainmenu.h"
#include "../src/heroes3/core/paint.h"
#include "../src/heroes3/core/start.h"
#include "platform.h"

static uint8_t out[640 * 480];

static void save( const std::string & name )
{
    FILE * f = fopen( ( name + ".ppm" ).c_str(), "wb" );
    fprintf( f, "P6\n640 480\n255\n" );
    for ( const uint8_t p : out )
        fwrite( h3::palette[p], 1, 3, f );
    fclose( f );
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3start HEROES2.AGG H3-DATA-DIR OUT-DIR\n" ), 1;
    const std::string dir = argv[3];
    h3::Lod lod;
    const bool three = lod.open( ( std::string( argv[2] ) + "/H3bitmap.lod" ).c_str() );
    h3::Lod sprites;
    const bool all = three && sprites.open( ( std::string( argv[2] ) + "/H3sprite.lod" ).c_str() );
    h3::File * two = h3::fileOpen( argv[1], false );
    if ( two )
        h3::fileClose( two );
    if ( !h3::paint::skinLoad( three ? &lod : nullptr, argv[1], all ? &sprites : nullptr ) )
        return printf( "no letters\n" ), 1;
    h3::StartFacts facts = { argv[1], three ? &lod : nullptr, two ? nullptr : "/heroes2/data/HEROES2.AGG", three ? nullptr : "/heroes3/data/H3bitmap.lod", 142, 157, "0.01", argc > 4 ? argv[4] : nullptr, argc > 5 ? argv[5] : nullptr, 36, 105, nullptr };
    if ( !h3::startLoad( facts ) )
        return printf( "%s\n", h3::lastError ), 1;
    printf( "memory %zu KB at most, palette %.1f dB\n", memoryPeak / 1024, h3::palettePsnr() );
    for ( int i = 0; i < h3::START_ITEMS; ++i ) {
        h3::startDraw( out, static_cast<h3::StartItem>( i ) );
        save( dir + "/start" + std::to_string( i ) );
    }
    /* kept and read back it is the same; with other facts it is made anew, and so when the file is cut short */
    static std::string pageFile;
    static size_t pageFrom;
    static uint8_t pageOut[sizeof out];
    const auto read = []( void * const to, const uint32_t n ) {
        if ( pageFrom + n > pageFile.size() )
            return false;
        memcpy( to, pageFile.data() + pageFrom, n );
        pageFrom += n;
        return true;
    };
    h3::startDraw( out, h3::START_HEROES3 );
    memcpy( pageOut, out, sizeof out );
    bool has[h3::START_ITEMS];
    for ( int i = 0; i < h3::START_ITEMS; ++i )
        has[i] = h3::startHas( static_cast<h3::StartItem>( i ) );
    const uint8_t dark = h3::shade[1][77];
    if ( !h3::startNew() || !h3::startKeep( []( const void * const p, const uint32_t n ) { return pageFile.append( static_cast<const char *>( p ), n ), true; } ) )
        return printf( "WRONG: the page is not kept\n" ), 1;
    facts.read = read;
    for ( int way = 0; way < 4; ++way ) { /* the same; cut short; another number of maps; the same again */
        const std::string whole = pageFile;
        if ( way == 1 )
            pageFile.resize( pageFile.size() - 1 );
        facts.maps4 += way == 2 ? 1 : way == 3 ? -1 : 0;
        pageFrom = 0;
        memset( h3::palette, 0, sizeof h3::palette );
        if ( !h3::startLoad( facts ) || h3::startNew() != ( way == 1 || way == 2 ) )
            return printf( "WRONG: the kept page, %d\n", way ), 1;
        pageFile = whole;
        h3::startDraw( out, h3::START_HEROES3 );
        for ( int i = 0; i < h3::START_ITEMS; ++i )
            if ( has[i] != h3::startHas( static_cast<h3::StartItem>( i ) ) )
                return printf( "WRONG: the kept page has other games\n" ), 1;
        if ( ( way != 2 || !facts.heroes4 ) && ( memcmp( pageOut, out, sizeof out ) || dark != h3::shade[1][77] ) )
            return printf( "WRONG: the kept page is another, %d\n", way ), 1;
    }
    printf( "the page is kept in %zu KB\n", pageFile.size() / 1024 );

    h3::DialogLook board;
    board.title = "Board settings";
    board.rows = board.visible = 9;
    board.row = []( const int i, h3::DialogRow & to ) {
        static const char * const names[9] = { "FPS Line", "Card Icon", "Brightness", "Mouse Speed", "Frequency", "Date", "Information", "Restart", "USB Update" };
        static const char * const values[9] = { "Off", "On", "5", "5", "252 MHz", "23.12.2026", "", "", "" };
        strcpy( to.name, names[i] );
        strcpy( to.value, values[i] );
    };
    board.help = "Set the date and time that saved games are marked with. The board has no clock of its own: after power off the time goes on from the last save.";
    board.helpLines = 4;
    board.focus = 5;
    board.buttons[0] = "Okay";
    h3::Dialog a, b, c;
    a.open( board, out );
    save( dir + "/board" );
    h3::DialogLook ask;
    ask.title = "Restart";
    ask.text = "Processor: 378 MHz\nFlash: 94 MHz, PSRAM: 94 MHz\n\nKeep these clocks? 20";
    ask.buttons[0] = "Yes";
    ask.buttons[1] = "No";
    ask.focus = 1;
    b.open( ask, out );
    save( dir + "/ask" );
    b.close( out );
    a.close( out );
    h3::DialogLook maps;
    maps.w = 520;
    maps.title = "Choose a map";
    maps.rows = 157;
    maps.visible = 14;
    maps.first = 40;
    maps.focus = 45;
    maps.row = []( const int i, h3::DialogRow & to ) { snprintf( to.name, sizeof to.name, "%s %d", i % 7 ? "Myth and Legend" : "A map with a name that is much too long for the line", i ); };
    maps.buttons[0] = "Play";
    maps.buttons[1] = "Back";
    c.open( maps, out );
    save( dir + "/maps" );
    printf( "with a window %zu KB at most\n", memoryPeak / 1024 );
    c.close( out );
    h3::startDrop();

    if ( !all )
        return 0;
    memoryPeak = memoryNow;
    if ( !h3::menuLoad( sprites, lod ) )
        return printf( "%s\n", h3::lastError ), 1;
    printf( "the main menu: %zu KB, %zu at most, palette %.1f dB\n", memoryNow / 1024, memoryPeak / 1024, h3::palettePsnr() );
    static uint8_t kept[sizeof out], begun[sizeof out];
    for ( int p = 0; p <= h3::MENU_PAGES; ++p ) { /* and the first one again */
        h3::menuShow( static_cast<h3::MenuPage>( p % h3::MENU_PAGES ) );
        for ( int i = 0; i < h3::MENU_ITEMS; ++i ) { /* drawn on is what is drawn anew */
            h3::menuDraw( out, i, i & 1 );
            memcpy( kept, out, sizeof out );
            h3::menuTouch();
            h3::menuDraw( out, i, i & 1 );
            if ( memcmp( kept, out, sizeof out ) )
                return printf( "WRONG: the kept menu differs, page %d, button %d\n", p, i ), 1;
            save( dir + "/menu" + std::to_string( p ) + std::to_string( i ) );
            if ( !p && !i )
                memcpy( begun, out, sizeof out );
            if ( p == h3::MENU_PAGES && !i && memcmp( begun, out, sizeof out ) )
                return printf( "WRONG: the first page is another after the others\n" ), 1;
        }
    }
    c.open( maps, out );
    save( dir + "/menumaps" );
    c.close( out );
    /* the credits: they come and go, and leave the menu as it was */
    h3::menuShow( h3::PAGE_MAIN );
    h3::menuDraw( out, 0, false );
    memcpy( begun, out, sizeof out );
    const size_t menus = memoryNow;
    if ( !h3::creditsOpen( lod, "{pico-heroes}\non murr-sdk\n\n" ) )
        return printf( "WRONG: no credits\n" ), 1;
    uint32_t ms = 0;
    for ( ; h3::creditsDraw( out, ms ) && ms < 1000000; ms += 1000 ) {
        if ( ms == 5000 || ms == 60000 )
            save( dir + "/credits" + std::to_string( ms / 1000 ) );
        for ( int y = 0; y < 480; ++y )
            if ( memcmp( out + y * 640, begun + y * 640, 360 ) )
                return printf( "WRONG: the credits are too wide\n" ), 1;
    }
    printf( "the credits: %u s\n", ms / 1000 );
    h3::creditsClose();
    h3::menuDraw( out, 0, false );
    if ( memcmp( begun, out, sizeof out ) || memoryNow != menus || ms < 60000 || ms >= 1000000 )
        return printf( "WRONG: after the credits\n" ), 1;
    h3::menuDrop();
    /* the loading: the bar grows; made, then out of the swap file, without one and with one */
    if ( !h3::loadingShow( sprites, lod, out ) )
        return printf( "WRONG: %s\n", h3::lastError ), 1;
    memcpy( begun, out, sizeof out );
    h3::loadingDrop();
    const std::string file = dir + "/swap";
    remove( file.c_str() );
    if ( !h3::swapOpen( file.c_str(), sprites ) )
        return printf( "%s\n", h3::lastError ), 1;
    static uint8_t colours[2][sizeof h3::palette + sizeof h3::shade + sizeof h3::blendTo], full[2][sizeof out];
    const uint32_t empty = h3::swapUsed();
    uint32_t used = 0;
    for ( int i = 0; i < 3; ++i ) {
        const size_t now = memoryNow;
        memoryPeak = memoryNow;
        memset( out, 0, sizeof out );
        if ( !h3::loadingShow( sprites, lod, out ) || !h3::loadingOn() || h3::lastError )
            return printf( "WRONG: %s\n", h3::lastError ? h3::lastError : "no loading" ), 1;
        printf( "the loading, %s: %zu KB at most\n", i ? "kept" : "made", ( memoryPeak - now ) / 1024 );
        void * const p = h3::paletteKeep();
        memcpy( colours[i > 0], p, sizeof colours[0] );
        h3::bigFree( p );
        const bool same = !memcmp( begun, out, sizeof out );
        h3::loadingStep( 1, 1 );
        memcpy( full[i > 0], out, sizeof out );
        h3::loadingDrop();
        if ( !same || h3::swapUsed() == empty || ( i && ( h3::swapUsed() != used || memcmp( full[0], full[1], sizeof out ) || memcmp( colours[0], colours[1], sizeof colours[0] ) ) )
             || memoryNow != now )
            return printf( "WRONG: the kept loading differs\n" ), 1;
        used = h3::swapUsed();
        if ( i && !h3::swapOpen( file.c_str(), sprites ) )
            return printf( "WRONG: %s\n", h3::lastError ), 1;
    }
    const size_t before = memoryNow;
    memoryPeak = memoryNow;
    if ( !h3::loadingShow( sprites, lod, out ) || !h3::loadingOn() )
        return printf( "WRONG: %s\n", h3::lastError ? h3::lastError : "no loading" ), 1;
    for ( int i = 0; i <= 10; ++i ) {
        memcpy( kept, out, sizeof out );
        h3::loadingStep( i, 10 );
        if ( ( memcmp( kept, out, sizeof out ) != 0 ) != ( i > 0 ) )
            return printf( "WRONG: the bar at %d\n", i ), 1;
        if ( i % 5 == 0 )
            save( dir + "/loading" + std::to_string( i ) );
    }
    printf( "the loading: %zu KB, %zu at most, palette %.1f dB\n", ( memoryNow - before ) / 1024, ( memoryPeak - before ) / 1024, h3::palettePsnr() );
    h3::loadingDrop();
    if ( memoryNow != before || h3::loadingOn() )
        return printf( "WRONG: the loading keeps memory\n" ), 1;
}
