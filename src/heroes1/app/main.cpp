/*
 * pico-heroes - Heroes I on the board, as far as it is: the menu, games against the computer and by turns at one board, saved games.
 *
 * From the card: /heroes1/data/HEROES.AGG and /heroes1/maps/ *.map of the original game; the music of its CD, /heroes1/sound/ *.82m, may be missing.
 * It writes to /pico-heroes/heroes1: the saved games, the options, the best players.
 *   the mouse at the sides, the arrows or a pad: scroll; a click on the small map goes there
 *   a click on the map: the way there, a second one: go; while he walks: stop
 *   a click on the chosen hero, a second one in the list or Enter: his screen; a click on another one of mine: the way to him, they meet
 *   a click on a ship beside the water, or on the shore from aboard: there, and the day is over for him; new ships: the dock of a town
 *   the lists: a hero, a town, a second click on it or on its walls on the map, or a hero who comes there: into the town; the head or H: the next hero that can go; the horse or Space: he goes on; the status: army, funds, date
 *   the hourglass or E: the others' turns and the next day; the disk or Esc: the game's options, with new, load, save and quit; V: the fog off and on
 *   a battle: a click goes, strikes or shoots; the tent or H: the general, who can retreat; the right button or T: a creature;
 *   AUTO or A: the computer plays on; SKIP, S or Space: this one waits
 *   the right button held on the map or on a button: what it is; a window: Enter or Y, Esc or N
 *   the flag or O: the options, M: the whole world as it is known, C: the hero's book; a click on a spell casts it, Page Up and Page Down turn the pages
 *   in a battle C is the book too; then a click on whom it is for, the right button or Esc: not now
 *   F figures, R measure
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "../../heroes3/app/input.h"
#include "../../heroes3/board/receive.h"
#include "../../heroes3/board/screen.h"
#include "../../heroes3/board/speaker.h"
#include "../../heroes3/two/two.h"
#include "../core/battle.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "h2shared.h"
#include "h2speed.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

/* for flash.cpp: core 1 reads neither the flash nor the PSRAM while it is on */
void h2displayHold( const bool on )
{
    speakerHold( on );
}

namespace
{
    constexpr const char * AGG = "/heroes1/data/HEROES.AGG";
    constexpr const char * MAPS = "/heroes1/maps", * SONGS = "/heroes1/sound", * OWN = "/pico-heroes", * FILES = "/pico-heroes/heroes1", * AUTOSAVE = "AUTOSAVE";
    constexpr int MOST_MAPS = 120, MOST_SAVES = 200;
    constexpr int ROWS = SCREEN_H / 16, WATER_MS = 171, SAYS_MS = 5000, DATE_MS = 3000;

    uint8_t band[h1::Show::VIEW * h1::Show::BAND];
    uint8_t rgb[256][3];
    h1::Agg agg;
    h1::Map map;
    h1::World world;
    h1::View view;
    h1::Show show;
    bool ready, figures;
    int row, waterAt;
    h1::MapCard cards[MOST_MAPS] FRANK_PSRAM_BSS;
    h1::SaveCard games[MOST_SAVES] FRANK_PSRAM_BSS;
    h1::Desk desk; /* the menu, the lists, the options */
    h1::Battle battle;
    h1::Arena arena;
    h1::Message message;
    h1::Hire hiring;
    h1::Papers papers; /* a hero's screen, or two heroes meet */
    h1::Street street; /* a town */
    h1::Rival rival;   /* the computer's players */
    int rivalOf = -1;  /* whose turn it is; -1: that of a human */
    int turnAt;        /* the place among world.order */
    uint32_t rivalSince;
    struct
    {
        int id = -1, goal = -1; /* whom he had chosen, and where to he was going */
    } mine[h1::PLAYERS];
    int defender = -1; /* the hero who was attacked by the computer */
    h1::Sorcery sorcery; /* the options, the book on the map, the view of the world */
    enum Asked { NOTHING_ASKED, JOIN, REFUSED, GROWN, TALE, END_DAY, NEWS, FATE, MORNING, HANDS, THE_END } asked = NOTHING_ASKED;
    bool fighting;
    struct /* what a window covers */
    {
        uint8_t * px;
        h1::Box box;
    } under;
    bool looking; /* the right button is held: a window without buttons */
    int button = -1; /* of the message, that is held */
    h1::Icn pointers, swords, charms;
    int drained; /* what Armageddon has done to the colours */
    h1::Font letters; /* the small ones */
    uint32_t steps, stepUs, stepWorst; /* what a battle costs */
    uint32_t aimWorst; /* ms: which pointer it is to be */
    uint32_t noteUntil; /* what the status says goes then; 0: it stays */
    char figure[54];

    /* ---- plain text: while something is loaded, and what was measured ---- */
    void plain()
    {
        screenPointerShape( nullptr );
        static uint8_t white[256][3];
        memset( white[255], 255, 3 );
        screenPointer( false );
        screenClear( 0 );
        screenPalette( white );
        row = 0;
    }

    __attribute__( ( format( printf, 1, 2 ) ) ) void say( const char * fmt, ... )
    {
        char s[200];
        va_list ap;
        va_start( ap, fmt );
        vsnprintf( s, sizeof s, fmt, ap );
        va_end( ap );
        printf( "h1: %s\n", s );
        s[53] = 0;
        if ( row < ROWS )
            screenText( 0, row++, s, 255 );
    }

    uint32_t since( const uint64_t t )
    {
        return static_cast<uint32_t>( ( time_us_64() - t ) / 1000 );
    }

    /* ---- the card ---- */
    template <class F>
    void files( const char * const dir, const char * const end, F each )
    {
        static FFDIR d;
        static FILINFO i;
        if ( f_opendir( &d, dir ) != FR_OK )
            return;
        while ( f_readdir( &d, &i ) == FR_OK && i.fname[0] )
            if ( const size_t len = strlen( i.fname ); len > 4 && !strcasecmp( i.fname + len - 4, end ) )
                each( i.fname, len - 4 );
        f_closedir( &d );
    }
    void listMaps()
    {
        desk.mapCount = 0;
        files( MAPS, ".map", []( const char * const name, const size_t ) {
            if ( desk.mapCount < MOST_MAPS && strlen( name ) < sizeof cards[0].file )
                snprintf( cards[desk.mapCount++].file, sizeof cards[0].file, "%s", name );
        } );
        int n = 0;
        for ( int i = 0; i < desk.mapCount; ++i ) {
            char path[80], file[sizeof cards[0].file];
            memcpy( file, cards[i].file, sizeof file );
            snprintf( path, sizeof path, "%s/%s", MAPS, file );
            n += h1::mapCard( path, file, cards[n] );
            h3::alive();
        }
        desk.mapCount = n;
        std::sort( cards, cards + n, []( const h1::MapCard & a, const h1::MapCard & b ) { return a.order != b.order ? a.order < b.order : strcasecmp( a.file, b.file ) < 0; } );
        desk.maps = cards;
        desk.folder = MAPS;
    }
    void savePath( const char * const name, char * const to, const size_t size )
    {
        snprintf( to, size, "%s/%s.h1s", FILES, name );
    }
    bool headRead( const char * const path, h1::SaveHead & h )
    {
        h3::File * const f = h3::fileOpen( path, false );
        const bool ok = f && h3::fileRead( f, 0, &h, sizeof h ) && h1::saveRight( h );
        if ( f )
            h3::fileClose( f );
        return ok;
    }
    /* the map's file of these settings */
    const char * mapFile( const h1::Setup & s )
    {
        static char file[16];
        if ( s.mission )
            snprintf( file, sizeof file, "CAMP%d.CMP", s.mission );
        else
            snprintf( file, sizeof file, "%s", desk.map < desk.mapCount ? cards[desk.map].file : "" );
        return file;
    }
    /* the newest first */
    void listSaves()
    {
        desk.saveCount = 0;
        files( FILES, ".h1s", []( const char * const name, const size_t len ) {
            if ( desk.saveCount < MOST_SAVES && len < h1::SaveCard::NAME )
                snprintf( games[desk.saveCount++].name, h1::SaveCard::NAME, "%.*s", static_cast<int>( len ), name );
        } );
        int n = 0;
        for ( int i = 0; i < desk.saveCount; ++i ) {
            char path[80];
            h1::SaveHead h;
            savePath( games[i].name, path, sizeof path );
            if ( headRead( path, h ) ) {
                games[n] = games[i];
                games[n++].when = h.when;
            }
            else
                printf( "h1: %s is no saved game\n", path );
            h3::alive();
        }
        desk.saveCount = n;
        std::sort( games, games + n, []( const h1::SaveCard & a, const h1::SaveCard & b ) { return a.when > b.when; } );
        desk.saves = games;
    }
    /* beside the old one first: a card pulled out leaves one of the two */
    bool fileKeep( const char * const path, const void * const from, const uint32_t n )
    {
        char part[80];
        snprintf( part, sizeof part, "%s/file.new", FILES );
        f_mkdir( OWN );
        f_mkdir( FILES );
        static FIL f FRANK_PSRAM_BSS; /* h3::fileOpen() creates only the swap file, at its full size */
        UINT done = 0;
        screenCard( true );
        bool ok = f_open( &f, part, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = f_write( &f, from, n, &done ) == FR_OK && done == n;
            ok = f_close( &f ) == FR_OK && ok;
        }
        if ( ok )
            f_unlink( path );
        return ok && f_rename( part, path ) == FR_OK;
    }
    /* the options and the best players: a word that says whose it is, how long it is, and so it lies */
    constexpr uint32_t OWN_MAGIC = 0x31483148, OWN_ROOM = 1024;
    uint32_t kept[OWN_ROOM / 4] FRANK_PSRAM_BSS;
    template <class T>
    bool ownRead( const char * const name, T & to )
    {
        static_assert( sizeof( T ) + 8 <= OWN_ROOM );
        char path[80];
        snprintf( path, sizeof path, "%s/%s", FILES, name );
        h3::File * const f = h3::fileOpen( path, false );
        const bool ok = f && h3::fileSize( f ) == sizeof( T ) + 8 && h3::fileRead( f, 0, kept, sizeof( T ) + 8 ) && kept[0] == OWN_MAGIC && kept[1] == sizeof( T );
        if ( f )
            h3::fileClose( f );
        if ( ok )
            memcpy( &to, kept + 2, sizeof( T ) );
        return ok;
    }
    template <class T>
    void ownKeep( const char * const name, const T & from )
    {
        char path[80];
        snprintf( path, sizeof path, "%s/%s", FILES, name );
        kept[0] = OWN_MAGIC;
        kept[1] = sizeof( T );
        memcpy( kept + 2, &from, sizeof( T ) );
        if ( !fileKeep( path, kept, sizeof( T ) + 8 ) )
            printf( "h1: %s is not kept\n", path );
    }
    bool gameKeep( const char * const name )
    {
        const uint64_t t = time_us_64();
        uint32_t when = 1;
        listSaves();
        if ( desk.saveCount )
            when = games[0].when + 1;
        uint8_t * const room = static_cast<uint8_t *>( h1::bigAlloc( h1::SAVE_ROOM ) );
        h3::lastError = "no memory for the saved game";
        const uint32_t n = room ? h1::gameSave( room, h1::SAVE_ROOM, mapFile( world.setup ), when, map, world, rival ) : 0;
        char path[80];
        savePath( name, path, sizeof path );
        const bool ok = n && fileKeep( path, room, n );
        if ( n && !ok )
            h3::lastError = "The card does not take the saved game.";
        h1::bigFree( room );
        printf( "h1: %s, day %d: %s, %lu bytes in %lu ms\n", path, world.day, ok ? "saved" : h3::lastError, n, static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
        return ok;
    }

    /* the water's colours go round, and those of the foam, in its own time */
    void water( const int at )
    {
        static uint8_t now[256][3];
        waterAt = at;
        memcpy( now, rgb, sizeof now );
        for ( int i = 0; i < h1::WATERS; ++i )
            memcpy( now[h1::WATER + ( i + at ) % h1::WATERS], rgb[h1::WATER + i], 3 );
        for ( int i = 0; i < h1::FOAMS; ++i )
            memcpy( now[h1::FOAM + ( i + at ) % h1::FOAMS], rgb[h1::FOAM + i], 3 );
        screenPalette( now );
    }

    /* green and blue go out of a battle, and come back */
    void drain( const int n )
    {
        static uint8_t now[256][3];
        drained = n;
        memcpy( now, rgb, sizeof now );
        for ( auto & c : now )
            for ( int k = 1; k < 3; ++k )
                c[k] = static_cast<uint8_t>( std::max( c[k] - 4 * n, 0 ) );
        screenPalette( now );
    }

    void mapShow()
    {
        static const uint8_t black[256][3] = {};
        screenPointer( false );
        screenPalette( black );
        show.all();
        water( waterAt );
    }

    /* the point of each picture that points: of advmice.icn, those with a number of days as those without */
    constexpr uint8_t TIP[10][2] = { { 2, 3 }, { 2, 3 }, { 12, 11 }, { 12, 13 }, { 15, 11 }, { 10, 10 }, { 12, 13 }, { 9, 12 }, { 7, 9 }, { 15, 15 } };
    /* the game's own pointers: of advmice.icn on the map, from 100 on of cmbtmous.icn, from 100 + CHARM on a spell */
    void pointer( const int which )
    {
        static PointerShape shapes[2];
        static int now = -1, last;
        if ( which == last && now >= 0 )
            return;
        constexpr int SPELLS_FROM = 100 + h1::Arena::CHARM;
        const h1::Icn & icn = which < 100 ? pointers : which < SPELLS_FROM ? swords : charms;
        const int frame = which < 100 ? which : which < SPELLS_FROM ? which - 100 : which - SPELLS_FROM;
        if ( frame >= icn.count() ) {
            screenPointerShape( nullptr );
            return;
        }
        now = now == 0; /* the other one, for this one may just be drawn */
        last = which;
        PointerShape & s = shapes[now];
        h1::Frame f = icn.frame( frame );
        memset( s.px, PointerShape::NONE, sizeof s.px );
        h1::draw( { s.px[0], PointerShape::W, { 0, 0, PointerShape::W, PointerShape::H } }, f, -f.x, -f.y );
        s.w = static_cast<uint8_t>( std::min<int>( f.w, PointerShape::W ) );
        s.h = static_cast<uint8_t>( std::min<int>( f.h, PointerShape::H ) );
        const uint8_t * const tip = TIP[which < 10 ? which : 4 + ( which - 10 ) % 6];
        s.x = static_cast<uint8_t>( which < 28 ? tip[0] : which < 100 ? 12 : f.w / 2 );
        s.y = static_cast<uint8_t>( which < 28 ? tip[1] : which < 100 ? 12 : f.h / 2 );
        screenPointerShape( &s );
    }

    void centre( const int x, const int y )
    {
        show.go( x * h1::TILE + h1::TILE / 2 - h1::Show::VIEW / 2, y * h1::TILE + h1::TILE / 2 - h1::Show::VIEW / 2 );
    }

    /* what is another in the world is drawn */
    void update()
    {
        world.tell( view.scene );
        if ( world.walking() ) { /* the window goes with him */
            const h1::Actor & a = view.scene.actor[world.chosen];
            show.go( a.x + h1::TILE / 2 - h1::Show::VIEW / 2, a.y + h1::TILE / 2 - h1::Show::VIEW / 2 );
        }
        h1::Box b;
        while ( world.dirty( b ) )
            show.repaint( b );
    }

    void status( const h1::Show::Status s, const int ms = 0, const int what = 0, const int much = 0, const char * const text = nullptr )
    {
        show.status( s, what, much, text );
        noteUntil = ms ? static_cast<uint32_t>( time_us_64() / 1000 ) + ms : 0;
    }

    void choose( const int hero )
    {
        if ( hero < 0 || world.walking() )
            return;
        world.choose( hero );
        update();
        centre( world.hero( hero ).x, world.hero( hero ).y );
        show.tell();
        status( h1::Show::AUTO );
    }

    /* his screen, or with another one the window where they meet */
    void papersOpen( const int hero, const int other = -1 )
    {
        if ( hero < 0 || world.walking() )
            return;
        const uint64_t t = time_us_64();
        screenPointer( false );
        const bool ok = other < 0 ? papers.open( agg, world, hero, h3screen, band, sizeof band ) : papers.meet( agg, world, hero, other, h3screen, band, sizeof band );
        printf( "h1: %s in %lu ms, PSRAM free %u KB\n", ok ? "a hero's papers" : h3::lastError, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void came( h1::World::Event e );
    void papersDone()
    {
        came( world.next() ); /* a hero may be gone, his army is another */
        status( h1::Show::AUTO );
    }

    /* the options, his book or the world; he is in the middle then, for the spells are his */
    void sorceryOpen( const h1::Sorcery::Way way )
    {
        if ( world.walking() )
            return;
        choose( world.chosen );
        const uint64_t t = time_us_64();
        screenPointer( false );
        const bool ok = sorcery.open( agg, world, map, view, way, h3screen, band, sizeof band );
        printf( "h1: %s in %lu ms, PSRAM free %u KB\n", ok ? "a window of the map" : h3::lastError, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }

    /* a town of mine; false: the map stays */
    bool streetOpen( const int town )
    {
        if ( town < 0 || world.walking() || world.ownerOf( map.town[town] ) != world.me )
            return false;
        const uint64_t t = time_us_64();
        static const uint8_t black[256][3] = {};
        screenPointer( false );
        screenPalette( black );
        const bool ok = street.open( agg, world, map, town, papers, h3screen, band, sizeof band );
        ok ? water( waterAt ) : mapShow();
        printf( "h1: %s: %s in %lu ms, PSRAM free %u KB\n", world.nameOf( map.town[town] ), ok ? "a town" : h3::lastError, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ) );
        return ok;
    }
    void streetDone()
    {
        world.tell( view.scene );
        h1::Box b;
        while ( world.dirty( b ) ) /* all of it is drawn below */
            ;
        mapShow();
        status( h1::Show::AUTO );
        came( world.next() );
    }

    void go()
    {
        if ( world.chosen >= 0 && world.steps() && !world.go( static_cast<uint32_t>( time_us_64() / 1000 ) ) )
            status( h1::Show::NOTE, SAYS_MS, 0, 0, "No movement left today." );
    }

    /* ---- a window with a text, over the map ---- */
    const h1::Canvas WHOLE_SCREEN = { h3screen, SCREEN_W, { 0, 0, SCREEN_W, SCREEN_H } };
    void came( h1::World::Event e );
    void fight();
    void act( int button );
    void deskOpen( h1::Desk::Pane p );
    bool gameOver;       /* THE_END: won by the only human */
    bool missionOver = false; /* it is won: the main loop goes on with the next one */
    void rivalStatus( bool anew );
    bool fates();
    void deskWish( h1::Desk::Wish w );
    void morning( bool first );
    void turnNext();
    void turnsBegin();
    bool others = true;  /* there were some when the game began */
    bool rivalDone;
    uint8_t weekFor;     /* who has not been told yet what week it is */
    h1::Tale weekTale;

    /* what is under a window is kept, and is back at once when it goes */
    void cover( const h1::Box & b )
    {
        const h1::Box on = b.cut( WHOLE_SCREEN.box );
        h1::bigFree( under.px );
        under.box = on;
        under.px = static_cast<uint8_t *>( h1::bigAlloc( ( on.x1 - on.x0 ) * ( on.y1 - on.y0 ) ) );
        for ( int y = on.y0; y < on.y1 && under.px; ++y )
            memcpy( under.px + ( y - on.y0 ) * ( on.x1 - on.x0 ), h3screen + y * SCREEN_W + on.x0, on.x1 - on.x0 );
    }
    void uncover()
    {
        const h1::Box & b = under.box;
        for ( int y = b.y0; y < b.y1 && under.px; ++y )
            memcpy( h3screen + y * SCREEN_W + b.x0, under.px + ( y - b.y0 ) * ( b.x1 - b.x0 ), b.x1 - b.x0 );
        if ( !under.px && !b.empty() )
            show.all();
        h1::bigFree( under.px );
        under.px = nullptr;
        under.box = {};
    }

    bool ask( const Asked what, const h1::Tale & tale )
    {
        button = -1;
        if ( !message.open( agg, tale, h1::Message::ON_MAP ) ) {
            printf( "h1: %s\n", h3::lastError );
            return false;
        }
        asked = what;
        cover( message.box() );
        message.draw( WHOLE_SCREEN );
        return true;
    }
    void answered( const bool yes )
    {
        const auto was = asked;
        message.close();
        asked = NOTHING_ASKED;
        uncover();
        if ( was == TALE )
            world.answer( yes );
        if ( was == JOIN && yes ) {
            world.join();
            update();
            status( h1::Show::ARMY, SAYS_MS );
        }
        if ( was == JOIN && !yes ) {
            h1::Tale t;
            t.say( false, "Followers\n\nInsulted by your refusal of their offer, the monsters attack!" );
            if ( !ask( REFUSED, t ) )
                fight();
        }
        else if ( was == REFUSED )
            fight();
        else if ( was == END_DAY ) {
            if ( yes )
                act( -h1::Show::BUTTONS );
        }
        else if ( was == THE_END && world.setup.mission ) { /* lost: once more? */
            const h1::Setup again = world.setup;
            if ( yes ) {
                desk.setup = again;
                deskWish( h1::Desk::BEGIN );
            }
            else
                deskOpen( h1::Desk::MAIN );
        }
        else if ( was == THE_END )
            deskOpen( gameOver ? h1::Desk::TRIUMPH : h1::Desk::MAIN );
        else if ( was == HANDS ) {
            mapShow();
            show.tell();
            status( h1::Show::DATE, DATE_MS );
            morning( true );
        }
        else if ( was == MORNING )
            morning( false );
        else if ( rivalOf >= 0 ) /* his turn goes on */
            fates();
        else
            came( world.next() );
    }

    /* the window to hire in is done with */
    void hired()
    {
        const int many = hiring.many;
        hiring.close();
        uncover();
        world.hire( many );
        came( world.next() );
    }

    /* what the right button says, as long as it is held */
    void look( const int px, const int py )
    {
        h1::Tale t;
        t.say( false, "%s", "" );
        t.held = true;
        static const char * const BUTTONS[h1::Show::BUTTONS] = { "Next Hero\n\nSelect the next Hero.",
                                                                 "Continue Movement\n\nContinue the Hero's movement along his current path.",
                                                                 "Kingdom Summary\n\nView a summary of your kingdom.",
                                                                 "End Turn\n\nEnd your turn and let the computer take its turn.",
                                                                 "Adventure Options\n\nBring up the adventure options menu.",
                                                                 "Game Options\n\nBring up the game options menu." };
        const auto in = [px, py]( const h1::Box & b ) { return px >= b.x0 && py >= b.y0 && px < b.x1 && py < b.y1; };
        if ( const int b = h1::Show::buttonAt( px, py ); b != h1::Show::NONE )
            t.say( false, "%s", BUTTONS[b] );
        else if ( in( h1::Show::SMALL ) )
            t.say( false, "World Map (Left click to move viewing area)." );
        else if ( in( h1::Show::STATUS ) )
            t.say( false, "Status Window\n\nThis window provides information on the status of your hero or kingdom, and shows the date.  Left click here to cycle through these windows." );
        t.held = true;
        if ( *t.text ) {
            if ( message.open( agg, t, h1::Message::ON_MAP ) ) {
                cover( message.box() );
                message.draw( WHOLE_SCREEN );
                message.close();
                looking = true;
            }
            return;
        }
        char name[48];
        if ( h1::Show::inWindow( px, py ) )
            world.nameAt( ( px - h1::Show::WINDOW.x0 + show.x() ) / h1::TILE, ( py - h1::Show::WINDOW.y0 + show.y() ) / h1::TILE, name );
        else if ( const int line = h1::Show::heroAt( px, py ); line >= 0 && show.heroOf( line ) >= 0 )
            snprintf( name, sizeof name, "%s", h1::HERO_NAMES[world.hero( show.heroOf( line ) ).id] );
        else if ( const int at = h1::Show::townAt( px, py ); at >= 0 && show.townOf( at ) >= 0 )
            snprintf( name, sizeof name, "%s", world.nameOf( map.town[show.townOf( at )] ) );
        else
            return;
        constexpr int INFO_W = 146, INFO_H = 82;
        uint8_t * const plate = h1::pictureLoad( agg, "qwikinfo.bmp", INFO_W, INFO_H );
        if ( !plate )
            return;
        const h1::Box & w = h1::Show::WINDOW;
        const bool on = px < w.x1;
        const int x = std::clamp( px - INFO_W / 2, w.x0, ( on ? w.x1 : 624 ) - INFO_W ), y = std::clamp( py - INFO_H / 2, w.y0, w.y1 - INFO_H );
        cover( { x, y, x + INFO_W, y + INFO_H } );
        for ( int r = 0; r < INFO_H; ++r )
            for ( int c = 0; c < INFO_W; ++c )
                if ( const uint8_t p = plate[6 + r * INFO_W + c] )
                    h3screen[( y + r ) * SCREEN_W + x + c] = p;
        h1::bigFree( plate );
        letters.middle( WHOLE_SCREEN, x + INFO_W / 2, y + INFO_H / 2 + 4, name );
        looking = true;
    }

    void grownTale( const h1::Hero & h, h1::Tale & t )
    {
        static const char * const SKILLS[4] = { "Attack Skill", "Defense Skill", "Spell Power", "Knowledge" };
        char text[200];
        int n = world.levels == 1 ? snprintf( text, sizeof text, "%s has gained a level.\n", h1::HERO_NAMES[h.id] ) : snprintf( text, sizeof text, "%s has gained %d levels.\n", h1::HERO_NAMES[h.id], world.levels );
        for ( int k = 0; k < 4; ++k )
            if ( world.more[k] )
                n += snprintf( text + n, sizeof text - n, "\n%s +%d", SKILLS[k], world.more[k] );
        t.say( false, "%s", text );
        t.show( h1::Tale::PORTRAIT, h.id );
    }

    /* ---- battles ---- */
    void meet()
    {
        h1::Tale t;
        t.say( true, "Followers\n\nA group of %s with a desire for greater glory wish to join you. Do you accept?", h1::BREED[world.what].names );
        if ( world.who >= 0 || !world.offers() || !ask( JOIN, t ) )
            fight();
    }

    void fought()
    {
        fighting = false;
        const bool won = battle.winner() == 0;
        const bool mine = rivalOf >= 0 && battle.army( 1 ).hero && !won && !battle.fled() && battle.winner() == 1;
        h1::Stack left[h1::STACKS], theirs[h1::STACKS];
        battle.survivors( 0, left );
        battle.survivors( 1, theirs );
        arena.close();
        world.fought( won, left, theirs, battle.winner() == h1::Battle::NOBODY_WINS ? 0 : battle.experienceFor( battle.winner() ), battle.fled(), battle.sold() ? battle.ransom( 1 - battle.winner() ) : 0 );
        printf( "h1: the battle is %s after %d rounds, %d levels more; %lu steps, %.2f ms each, the worst %.1f\n", won ? "won" : battle.fled() ? "fled" : battle.winner() == h1::Battle::NOBODY_WINS ? "the end of both" : "lost", battle.rounds(), world.levels, steps,
                stepUs / 1000.0 / std::max<uint32_t>( steps, 1 ), stepWorst / 1000.0 );
        steps = stepUs = stepWorst = 0;
        world.tell( view.scene );
        h1::Box b;
        while ( world.dirty( b ) ) /* all of it is drawn below */
            ;
        if ( world.chosen >= 0 )
            centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
        mapShow();
        show.tell();
        if ( rivalOf >= 0 ) {
            rivalStatus( true );
            for ( int i = 0; mine && world.levels && i < world.heroes(); ++i )
                if ( world.hero( i ).id == defender ) {
                    h1::Tale t;
                    grownTale( world.hero( i ), t );
                    if ( ask( FATE, t ) )
                        return;
                }
            fates();
            return;
        }
        status( h1::Show::AUTO );
        came( world.next() );
    }

    void fight()
    {
        h1::Hero & h = world.papers( world.chosen ); /* the spells he casts are gone from his book */
        h1::Battle::Army one, two;
        one.hero = &h;
        const int foe = world.who >= 0 ? world.hero( world.who ).owner : world.besieged() >= 0 ? world.ownerOf( map.town[world.besieged()] ) : -1;
        one.computer = rivalOf >= 0;
        two.computer = foe < 0 || !world.kingdom( foe ).human;
        one.flees = one.computer && world.townsOf( h.owner );
        two.flees = two.computer && world.who >= 0 && world.townsOf( world.hero( world.who ).owner );
        defender = world.who >= 0 ? world.hero( world.who ).id : -1;
        two.hero = world.who >= 0 ? &world.papers( world.who ) : nullptr;
        one.purse = world.kingdom( h.owner ).funds[h1::GOLD];
        two.purse = foe >= 0 ? world.kingdom( foe ).funds[h1::GOLD] : 0;
        two.kind = static_cast<uint8_t>( world.what );
        two.many = world.much;
        int x = h.x, y = h.y; /* the field is that of who is attacked */
        if ( const int town = world.besieged(); town >= 0 ) {
            two.keep = world.keep( town );
            two.guards = world.guard( town ).army;
            x = map.town[town].x;
            y = map.town[town].y;
        }
        else if ( two.hero ) {
            x = two.hero->x;
            y = two.hero->y;
        }
        const uint64_t t = time_us_64();
        battle.open( one, two, time_us_32() );
        fighting = true;
        if ( arena.open( agg, battle, h1::Arena::fieldAt( map, x, y ), time_us_32(), h3screen, band, sizeof band ) ) {
            const uint32_t loaded = since( t );
            static const uint8_t black[256][3] = {};
            screenPointer( false );
            screenPalette( black );
            const uint64_t t2 = time_us_64();
            arena.all();
            drain( 0 );
            printf( "h1: a %s, %d units: loaded in %lu ms, drawn in %lu, PSRAM free %u KB, SRAM free %u KB\n", battle.siege() ? "siege" : "battle", battle.units(), loaded, since( t2 ), static_cast<unsigned>( frank_psram_free() / 1024 ),
                    static_cast<unsigned>( frank_sram_free() / 1024 ) );
            return;
        }
        printf( "h1: no picture of the battle: %s\n", h3::lastError );
        h1::Script nobody;
        for ( int who; ( who = battle.next( nobody ) ) != h1::Battle::OVER; )
            if ( who >= 0 )
                battle.play( who, nobody );
        fought();
    }

    /* what is heard where one is: the music, and what lies near the hero */
    void listen()
    {
        static uint32_t was;
        const uint32_t clock = static_cast<uint32_t>( time_us_64() / 1000 );
        h1::soundFeed();
        if ( clock - was < 150 )
            return;
        was = clock;
        static int fightSong = -1;
        h1::Around near[4];
        const bool onMap = ready && !fighting && !street.isOpen();
        h1::soundAround( near, onMap && rivalOf < 0 ? world.around( near, 4 ) : 0 );
        if ( fighting ) {
            static const uint8_t SONGS_OF_WAR[4] = { 41, 42, 40, 53 };
            if ( fightSong < 0 )
                fightSong = SONGS_OF_WAR[time_us_32() / 64 % 4];
            h1::musicPlay( arena.ended() < 0 ? fightSong : arena.ended() ? h1::WON_SONG : h1::LOST_SONG );
            return;
        }
        fightSong = -1;
        if ( street.isOpen() ) {
            static const uint8_t SIDE[4] = { 0, 2, 1, 3 }; /* the CD has the barbarian before the sorceress */
            h1::musicPlay( street.inTavern() ? static_cast<int>( h1::TAVERN_SONG ) : h1::TOWN_SONG + SIDE[street.side() & 3] );
        }
        else if ( onMap && rivalOf >= 0 )
            h1::musicPlay( h1::RIVALS_SONG );
        else if ( onMap ) {
            if ( const int s = world.song(); s >= 0 )
                h1::musicPlay( s );
        }
        else if ( desk.isOpen() )
            h1::musicPlay( desk.pane() >= h1::Desk::TRIUMPH ? h1::TRIUMPH_SONG : h1::MENU_SONG );
    }

    /* what a step has led to, one after another: a window lets go on when it is closed */
    void came( h1::World::Event e )
    {
        using h1::World;
        for ( int i = 0; e != World::STOPPED && e != World::NOTHING && i < 20; ++i, e = world.next() ) {
            update();
            show.tell();
            h1::Tale t;
            switch ( e ) {
            case World::TOOK:
                status( h1::Show::FIND, SAYS_MS, world.what, world.much );
                break;
            case World::OWNED:
            case World::TOLD:
                if ( ask( TALE, world.tale ) )
                    return;
                world.answer( true );
                break;
            case World::GREW: {
                grownTale( world.hero( world.chosen ), t );
                if ( ask( GROWN, t ) )
                    return;
                break;
            }
            case World::HIRE: {
                int32_t cost[h1::STUFFS];
                world.costOf( world.what, cost );
                if ( !hiring.open( agg, world.what, world.much, cost, world.mostToHire() ) )
                    break;
                button = -1;
                cover( h1::Hire::box() );
                hiring.shade( WHOLE_SCREEN );
                hiring.draw( WHOLE_SCREEN );
                return;
            }
            case World::MET_MONSTER:
                meet();
                return;
            case World::MET_TOWN:
                fight();
                return;
            case World::MET_GUARD:
                fight();
                return;
            case World::MET_HERO:
                if ( world.hero( world.who ).owner != world.hero( world.chosen ).owner ) {
                    fight();
                    return;
                }
                papersOpen( world.chosen, world.who );
                if ( papers.isOpen() )
                    return;
                break;
            case World::CAME:
                if ( streetOpen( world.what ) )
                    return;
                break;
            case World::MOVED:
                centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
                break;
            case World::LOST:
                status( h1::Show::AUTO );
                if ( world.chosen >= 0 )
                    centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
                break;
            default:
                break;
            }
        }
        update();
        show.tell();
        if ( world.puzzled >= 0 ) { /* an obelisk has told him something: he looks at it */
            sorceryOpen( h1::Sorcery::PUZZLE_FIRST );
            if ( sorcery.isOpen() )
                return;
            world.puzzled = -1;
        }
        if ( world.advised ) { /* and a seer */
            sorceryOpen( h1::Sorcery::SEER_FIRST );
            if ( sorcery.isOpen() )
                return;
            world.advised = false;
        }
        if ( !fates() && !world.kingdom( world.me ).plays ) /* the last of his is gone in his own turn, and others play on */
            turnsBegin();
    }

    /* ---- the turns of the others ---- */
    void rivalStatus( const bool anew )
    {
        const uint32_t clock = static_cast<uint32_t>( time_us_64() / 1000 );
        if ( anew )
            rivalSince = clock;
        static int shown;
        const int sand = std::min<int>( 1 + ( clock - rivalSince ) / 125, h1::Show::SAND );
        if ( anew || sand != shown )
            status( h1::Show::RIVAL, 0, rivalOf, sand );
        shown = sand;
    }
    int humansLeft()
    {
        int n = 0;
        for ( int p = 0; p < h1::PLAYERS; ++p )
            n += world.kingdom( p ).plays && world.kingdom( p ).human;
        return n;
    }
    bool oneSide() /* those who are left hold together */
    {
        int first = -1;
        for ( int p = 0; p < h1::PLAYERS; ++p )
            if ( world.kingdom( p ).plays ) {
                if ( first >= 0 && !world.allies( first, p ) )
                    return false;
                first = first < 0 ? p : first;
            }
        return true;
    }
    /* who is out of the game now is told; true: a window is there */
    bool fates()
    {
        const bool alone = world.setup.humans < 2;
        for ( int p = 0; p < h1::PLAYERS; ++p )
            if ( world.falls( p ) ) {
                update();
                show.tell();
                if ( !( alone && p == world.me ) && ask( FATE, world.tale ) )
                    return true;
            }
        h1::Tale t;
        gameOver = false;
        if ( world.setup.mission ) {
            const auto o = world.outcome();
            missionOver = o == h1::World::WON;
            if ( o != h1::World::LOST_IT )
                return missionOver;
            world.lament();
            return ask( THE_END, world.tale );
        }
        if ( !humansLeft() )
            t.say( false, alone ? "You have been defeated!" : "All human players have been defeated!" );
        else if ( others && oneSide() && alone ) {
            t.say( false, "Victory! Your enemies are vanquished." );
            gameOver = true;
            desk.days = world.day;
        }
        else if ( others && oneSide() ) {
            int p = 0;
            while ( !world.kingdom( p ).plays )
                ++p;
            t.say( false, "%s Player is victorious!", h1::World::COLOURS[p] );
        }
        else
            return false;
        others = false;
        return ask( THE_END, t );
    }
    void turnsBegin()
    {
        mine[world.me] = { world.chosen >= 0 ? world.hero( world.chosen ).id : -1, world.goal() };
        world.ended( world.me );
        turnAt = static_cast<int>( std::find( world.order, world.order + world.players, world.me ) - world.order );
        turnNext();
    }
    /* a human's turn: whom he had chosen is chosen again. Another one before the board first says that he is there */
    void turnMine( const int player )
    {
        rivalOf = -1;
        world.me = player;
        world.choose( -1 );
        for ( int i = 0; i < world.heroes(); ++i )
            if ( world.hero( i ).id == mine[player].id && world.hero( i ).owner == player )
                world.choose( i );
        if ( world.chosen >= 0 && mine[player].goal >= 0 )
            world.plan( mine[player].goal / h1::SIZE, mine[player].goal % h1::SIZE );
        if ( world.chosen < 0 )
            world.choose( world.nextHero( -1 ) );
        const auto middle = [player] {
            if ( world.chosen >= 0 )
                centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
            else if ( world.kingdom( player ).home >= 0 )
                centre( map.town[world.kingdom( player ).home].x, map.town[world.kingdom( player ).home].y );
        };
        if ( desk.taste.saves && turnAt == 0 && !gameKeep( AUTOSAVE ) )
            status( h1::Show::NOTE, SAYS_MS, 0, 0, "Autosave failed." );
        if ( humansLeft() < 2 ) {
            middle();
            update();
            show.tell();
            status( h1::Show::DATE, DATE_MS );
            morning( true );
            return;
        }
        world.tell( view.scene );
        h1::Box b;
        while ( world.dirty( b ) )
            ;
        middle();
        screenClear( 0 );
        h1::Tale t;
        t.say( false, "%s player turn.", h1::World::COLOURS[player] );
        t.show( h1::Tale::SHIELD, player );
        if ( !ask( HANDS, t ) ) {
            mapShow();
            morning( true );
        }
    }
    /* the next one, after the last one the next day */
    void turnNext()
    {
        rivalDone = false;
        for ( int i = 0; i < 2 * h1::PLAYERS; ++i ) {
            if ( ++turnAt >= world.players ) {
                turnAt = -1;
                world.choose( -1 );
                printf( "h1: the end of day %d, a pointer took %lu ms at most\n", world.day, aimWorst );
                aimWorst = 0;
                if ( world.endDay() ) {
                    weekTale = world.tale;
                    weekFor = 15;
                }
                continue;
            }
            const int p = world.order[turnAt];
            if ( !world.kingdom( p ).plays )
                continue;
            if ( world.kingdom( p ).human ) {
                turnMine( p );
                return;
            }
            rivalOf = p;
            rivalStatus( true );
            const bool news = world.begun( p );
            rival.begin( p ); /* done at once if he has just been banished */
            if ( news ) {
                update();
                show.tell();
                ask( FATE, world.tale );
            }
            return;
        }
    }
    /* what is told before the day: how long he has to find a town, and what week it is */
    void morning( const bool first )
    {
        if ( first && world.begun( world.me ) && ask( MORNING, world.tale ) )
            return;
        if ( fates() )
            return;
        if ( !world.kingdom( world.me ).plays ) { /* banished just now, and others play on */
            turnNext();
            return;
        }
        if ( !( weekFor >> world.me & 1 ) )
            return;
        weekFor &= static_cast<uint8_t>( ~( 1 << world.me ) );
        ask( NEWS, weekTale );
    }
    void rivalStep( const uint32_t clock )
    {
        if ( rivalDone ) {
            rivalStatus( false );
            if ( clock - rivalSince < 400 ) /* his crest is to be seen at least */
                return;
            if ( !fates() )
                turnNext();
            return;
        }
        rivalStatus( false );
        const h1::Rival::Doing d = rival.step( clock );
        if ( d == h1::Rival::WALKS && world.chosen >= 0 && !world.walking() ) /* between two steps */
            centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
        if ( d != h1::Rival::WORKS )
            update();
        if ( rival.ultimate ) {
            rival.ultimate = false;
            if ( world.setup.mission == h1::THE_EYE ) /* that is told at the end of his turn */
                return;
            h1::Tale t;
            t.say( false, "The enemy has captured the ultimate artifact!!" );
            if ( ask( FATE, t ) )
                return;
        }
        if ( rival.dragons ) {
            rival.dragons = false;
            h1::Tale t;
            t.say( false, "The enemy has captured the dragon city!!" );
            if ( ask( FATE, t ) )
                return;
        }
        if ( d == h1::Rival::FIGHTS )
            fight();
        else if ( d == h1::Rival::DONE ) {
            world.ended( rivalOf );
            rivalDone = true;
            printf( "h1: day %d, the turn of %s: %lu ms; %lu plans, %lu steps, %lu battles so far\n", world.day, h1::World::COLOURS[rivalOf], clock - rivalSince, rival.count.plans, rival.count.steps, rival.count.battles );
            show.tell();
        }
    }

    /* a cell of the map was clicked */
    /* a town of mine is clicked, in the list or its walls on the map: it is chosen instead of a hero, and with the next click entered */
    void townClicked( const int town, const bool middle )
    {
        if ( town == world.chosenTown && world.chosen < 0 ) {
            streetOpen( town );
            return;
        }
        world.chooseTown( town );
        update();
        if ( middle )
            centre( map.town[town].x, map.town[town].y );
        show.tell();
        status( h1::Show::AUTO );
    }

    void cellAt( const int x, const int y )
    {
        if ( !h1::Map::in( x, y ) )
            return;
        if ( const int walls = view.scene.dark( x, y ) ? -1 : world.wallsOf( x, y ); walls >= 0 && world.ownerOf( map.town[walls] ) == world.me ) {
            townClicked( walls, false );
            return;
        }
        const int who = view.scene.dark( x, y ) ? -1 : world.heroAt( x, y );
        const bool mine = who >= 0 && world.hero( who ).owner == world.me;
        if ( mine && who == world.chosen )
            papersOpen( who );
        else if ( mine && world.chosen < 0 )
            choose( who );
        else if ( world.chosen < 0 ) {
            for ( int i = 0; i < map.towns && !view.scene.dark( x, y ); ++i )
                if ( map.town[i].x == x && map.town[i].y == y )
                    streetOpen( i );
        }
        else if ( world.chosen >= 0 && world.planned( x, y ) )
            go();
        else if ( world.chosen >= 0 && !world.plan( x, y ) ) {
            if ( mine ) /* there is no way to him */
                choose( who );
        }
        else if ( !desk.taste.path )
            go();
    }

    void gameClose()
    {
        papers.close();
        street.close();
        sorcery.close();
        message.close();
        hiring.close();
        h1::bigFree( under.px );
        under = {};
        looking = false;
        asked = NOTHING_ASKED;
        show.close();
        view.close();
        rival.close();
        rivalOf = -1;
        world.close();
        map.close();
        ready = false;
        weekFor = 0;
        for ( auto & m : mine )
            m = {};
    }
    /* the menu, or the options over the map */
    void deskOpen( const h1::Desk::Pane p )
    {
        using h1::Desk;
        const bool over = p == Desk::SYSTEM || p == Desk::SAVE || p == Desk::INFO || p == Desk::MISSION;
        const uint64_t t = time_us_64();
        screenPointer( false );
        if ( over ) {
            desk.setup = world.setup;
            desk.percent = world.setup.rating( map );
        }
        else {
            static const uint8_t black[256][3] = {};
            if ( p == Desk::TRIUMPH )
                desk.percent = world.setup.rating( map );
            gameClose();
            screenPalette( black );
        }
        listSaves();
        if ( !desk.open( agg, p, h3screen ) ) {
            if ( !over )
                plain();
            say( "%s", h3::lastError );
        }
        else if ( !over )
            water( waterAt );
        printf( "h1: a pane of the menu in %lu ms, PSRAM free %u KB, SRAM free %u KB\n", since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ), static_cast<unsigned>( frank_sram_free() / 1024 ) );
    }

    /* on the map desk.map with desk.setup, or a saved game. false: lastError, and nothing is there */
    bool gameOpen( const char * const saved )
    {
        uint8_t * save = nullptr;
        uint32_t size = 0;
        char path[80];
        static char why[80];
        const auto fail = [&]( const char * const text ) {
            snprintf( why, sizeof why, "%s", text );
            h1::bigFree( save );
            gameClose();
            h3::lastError = why;
            return false;
        };
        gameClose();
        h1::Setup setup = desk.setup;
        if ( saved ) {
            h1::SaveHead h;
            savePath( saved, path, sizeof path );
            h3::File * const f = h3::fileOpen( path, false );
            size = f ? h3::fileSize( f ) : 0;
            save = size && size <= h1::SAVE_ROOM ? static_cast<uint8_t *>( h1::bigAlloc( size ) ) : nullptr;
            const bool ok = save && size >= sizeof h && h3::fileRead( f, 0, save, size );
            if ( f )
                h3::fileClose( f );
            if ( !ok )
                return fail( "The saved game cannot be read." );
            memcpy( &h, save, sizeof h );
            if ( !h1::saveRight( h ) )
                return fail( "This is not a saved game." );
            setup = {}; /* the saved one follows */
            int i = 0;
            if ( h.mission ) {
                setup.mission = h.mission;
                i = desk.map;
            }
            while ( !h.mission && i < desk.mapCount && strcasecmp( cards[i].file, h.map ) )
                ++i;
            if ( !h.mission && i == desk.mapCount ) {
                snprintf( path, sizeof path, "The map %s is not on the card.", h.map );
                return fail( path );
            }
            desk.map = i;
        }
        uint64_t t = time_us_64();
        char file[80];
        snprintf( file, sizeof file, "%s/%s", MAPS, mapFile( setup ) );
        if ( !map.open( file ) )
            return fail( setup.mission && f_stat( file, nullptr ) != FR_OK ? "The campaign's maps, CAMP1.CMP to CAMP9.CMP, are not on the card." : h3::lastError );
        map.begin( time_us_32() );
        const uint32_t read = since( t );
        t = time_us_64();
        if ( !world.open( map, setup ) || !rival.open( world, map ) || ( saved && !h1::gameLoad( save, size, map, world, rival ) ) || !view.open( agg, map ) || !show.open( agg, view, map, world, h3screen, band ) )
            return fail( h3::lastError );
        h1::bigFree( save );
        save = nullptr;
        world.stepMs = desk.taste.stepMs();
        rival.shows = desk.taste.sees;
        const uint32_t loaded = since( t );
        others = !oneSide();
        ready = true;
        noteUntil = 0;
        turnAt = static_cast<int>( std::find( world.order, world.order + world.players, world.me ) - world.order );
        world.tell( view.scene );
        h1::Box b;
        while ( world.dirty( b ) ) /* all of it is drawn below */
            ;
        if ( world.chosen >= 0 )
            centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
        else if ( world.kingdom( world.me ).home >= 0 )
            centre( map.town[world.kingdom( world.me ).home].x, map.town[world.kingdom( world.me ).home].y );
        t = time_us_64();
        mapShow();
        printf( "h1: %s, %s, day %d: map %lu ms, pictures %lu ms, the screen %lu ms, PSRAM free %u KB, SRAM free %u KB, missing %lu\n", file, map.name, world.day, read, loaded, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ),
                static_cast<unsigned>( frank_sram_free() / 1024 ), view.missing );
        if ( world.setup.humans > 1 && !saved ) { /* who begins */
            h1::Tale tale;
            tale.say( false, "%s player turn.", h1::World::COLOURS[world.me] );
            tale.show( h1::Tale::SHIELD, world.me );
            screenClear( 0 );
            ask( HANDS, tale );
        }
        return true;
    }

    /* what the menu or the options want */
    void deskWish( const h1::Desk::Wish w )
    {
        using h1::Desk;
        const Desk::Pane pane = desk.pane();
        const auto game = [&]( const char * const saved ) {
            desk.close();
            static const uint8_t black[256][3] = {};
            screenPointer( false );
            screenPalette( black );
            if ( gameOpen( saved ) )
                return;
            char why[80];
            snprintf( why, sizeof why, "%s", h3::lastError );
            printf( "h1: %s\n", why );
            deskOpen( pane == Desk::LOAD ? Desk::LOAD : desk.setup.mission ? Desk::LORD : Desk::SETUP );
            if ( desk.isOpen() )
                desk.say( why );
        };
        switch ( w ) {
        case Desk::BEGIN:
            game( nullptr );
            break;
        case Desk::LOADS: {
            char name[sizeof desk.name];
            memcpy( name, desk.name, sizeof name );
            game( name );
            break;
        }
        case Desk::SAVES: {
            screenPointer( false );
            if ( gameKeep( desk.name ) ) {
                desk.close();
                status( h1::Show::NOTE, SAYS_MS, 0, 0, "The game is saved." );
            }
            else
                desk.say( h3::lastError );
            break;
        }
        case Desk::NEW:
        case Desk::QUIT:
            if ( pane == Desk::MAIN )
                startPageStart();
            desk.close();
            deskOpen( w == Desk::NEW ? Desk::NEW_GAME : Desk::MAIN );
            break;
        case Desk::OLD:
            desk.close();
            deskOpen( Desk::LOAD );
            break;
        case Desk::TASTE:
            world.stepMs = desk.taste.stepMs();
            rival.shows = desk.taste.sees;
            h1::soundLevel( desk.taste.effects, desk.taste.music );
            ownKeep( "options.bin", desk.taste );
            break;
        case Desk::TOLD: {
            h1::Scores::Line l = {};
            snprintf( l.who, sizeof l.who, "%s", desk.name );
            const bool campaign = desk.setup.mission;
            snprintf( l.land, sizeof l.land, "%s", desk.map < desk.mapCount && !campaign ? cards[desk.map].name : "" );
            l.lord = desk.setup.lord;
            l.value = static_cast<int16_t>( campaign ? desk.days : h1::Scores::points( desk.days ) * desk.percent / 100 );
            desk.scores.add( campaign, l );
            ownKeep( "scores.bin", desk.scores );
            desk.close();
            desk.campaigns = campaign;
            deskOpen( Desk::SCORES );
            break;
        }
        case Desk::CLOSED:
            desk.close();
            if ( !ready )
                deskOpen( Desk::MAIN );
            break;
        default:
            break;
        }
    }

    /* a mission is won: the next one is made and saved at once, then all is told */
    void missionWon()
    {
        using h1::Desk;
        missionOver = false;
        const h1::Setup was = world.setup;
        const int day = world.day, next = h1::missionAfter( was.lord, was.mission );
        desk.ended = was.mission;
        desk.days = day;
        desk.setup = was;
        desk.name[0] = 0;
        printf( "h1: mission %d is won on day %d, next %d\n", was.mission, day, next );
        if ( next ) {
            gameClose();
            desk.setup.campaign( was.lord, next, day + 1 );
            char file[80], name[16];
            snprintf( file, sizeof file, "%s/%s", MAPS, mapFile( desk.setup ) );
            snprintf( name, sizeof name, "SCENWN%02d", h1::missionNumber( was.lord, was.mission ) );
            bool ok = map.open( file );
            if ( ok )
                map.begin( time_us_32() );
            ok = ok && world.open( map, desk.setup ) && rival.open( world, map ) && gameKeep( name );
            printf( "h1: %s: %s\n", name, ok ? "ready" : h3::lastError );
            snprintf( desk.name, sizeof desk.name, "%s", name );
        }
        deskOpen( next ? Desk::ENDING : Desk::KING );
    }

    /* scrolled as a hand does it, and what it costs */
    void measure()
    {
        const int x0 = show.x(), y0 = show.y();
        static const struct
        {
            const char * name;
            int dx, dy;
        } ways[5] = { { "right 8", 8, 0 }, { "down 8", 0, 8 }, { "aslant 16", 16, 16 }, { "far", 700, 450 }, { "standing", 0, 0 } };
        char lines[5][54];
        int n = 0;
        uint32_t tick = 0;
        for ( const auto & w : ways ) {
            int dx = w.dx, dy = w.dy;
            uint64_t go = 0, step = 0;
            uint32_t worst = 0, slowest = 0;
            constexpr int FRAMES = 200;
            for ( int i = 0; i < FRAMES; ++i ) {
                const int x = show.x(), y = show.y();
                uint64_t t = time_us_64();
                show.go( x + dx, y + dy );
                uint32_t us = static_cast<uint32_t>( time_us_64() - t );
                go += us;
                worst = std::max( worst, us );
                if ( dx && show.x() != x + dx )
                    dx = -dx;
                if ( dy && show.y() != y + dy )
                    dy = -dy;
                t = time_us_64();
                show.step( ++tick );
                us = static_cast<uint32_t>( time_us_64() - t );
                step += us;
                slowest = std::max( slowest, us );
                h3::alive();
                screenAlive();
            }
            snprintf( lines[n++], sizeof lines[0], "%s: %.2f ms, worst %.1f; moving %.2f, worst %.1f", w.name, go / 1000.0 / FRAMES, worst / 1000.0, step / 1000.0 / FRAMES, slowest / 1000.0 );
        }
        plain();
        say( "%s %s, %lu MHz: %s", FW_VERSION, FW_BOARD, clock_get_hz( clk_sys ) / 1000000, map.name );
        for ( int i = 0; i < n; ++i )
            say( "%s", lines[i] );
        const uint64_t t = time_us_64();
        while ( time_us_64() - t < 15000000 ) {
            inputPoll( false );
            if ( input.click || input.keyCount )
                break;
            h3::alive();
            screenAlive();
            sleep_ms( 5 );
        }
        show.go( x0, y0 );
        mapShow();
        printf( "h1: DONE\n" );
    }

    void act( const int button )
    {
        if ( world.walking() || rivalOf >= 0 )
            return;
        if ( button == h1::Show::SYSTEM )
            deskOpen( h1::Desk::SYSTEM );
        if ( button == h1::Show::END_TURN && world.nextHero( -1 ) >= 0 ) {
            h1::Tale t;
            t.say( true, "One or more Heroes may still move, are you sure you want to end your turn?" );
            if ( ask( END_DAY, t ) )
                return;
        }
        if ( button == h1::Show::END_TURN || button == -h1::Show::BUTTONS ) { /* the other one: he is sure */
            turnsBegin();
            return;
        }
        if ( button == h1::Show::NEXT_HERO )
            choose( world.nextHero( world.chosen ) );
        if ( button == h1::Show::MOVE )
            go();
        if ( button == h1::Show::OPTIONS )
            sorceryOpen( h1::Sorcery::OPTIONS_FIRST );
        if ( button == h1::Show::KINGDOM )
            sorceryOpen( h1::Sorcery::KINGDOM_FIRST );
    }

    void key( const uint8_t k )
    {
        if ( fighting ) {
            const char c = k == KEY_ENTER ? 13 : k == KEY_ESC ? 27 : k == KEY_SPACE ? ' ' : k == KEY_PAGE_UP ? h1::Papers::EARLIER : k == KEY_PAGE_DOWN ? h1::Papers::LATER
                                                                                                       : k >= KEY_A && k <= KEY_Z ? static_cast<char>( 'A' + k - KEY_A ) : 0;
            if ( c )
                arena.key( static_cast<uint8_t>( c ) );
            return;
        }
        if ( looking )
            return;
        if ( desk.isOpen() || papers.isOpen() || street.isOpen() || sorcery.isOpen() ) {
            using h1::Papers;
            const uint8_t c = k == KEY_ENTER ? Papers::ENTER : k == KEY_ESC ? Papers::ESC : k == KEY_BACKSPACE ? Papers::BACK : k == KEY_UP ? Papers::UP : k == KEY_DOWN ? Papers::DOWN : k == KEY_PAGE_UP ? Papers::EARLIER : k == KEY_PAGE_DOWN ? Papers::LATER
                              : k == KEY_SPACE ? ' ' : k >= KEY_1 && k <= KEY_0 ? '0' + ( k - KEY_1 + 1 ) % 10 : k >= KEY_A && k <= KEY_Z ? 'A' + k - KEY_A : 0;
            if ( desk.isOpen() ) {
                if ( c )
                    deskWish( desk.key( c ) );
            }
            else if ( c && street.isOpen() ) {
                if ( !street.key( c ) )
                    streetDone();
            }
            else if ( sorcery.isOpen() ) {
                if ( c && !sorcery.key( c ) )
                    papersDone();
            }
            else if ( c && !papers.key( c ) )
                papersDone();
            return;
        }
        if ( hiring.isOpen() ) {
            const int b = k == KEY_UP ? h1::Hire::MORE : k == KEY_DOWN ? h1::Hire::LESS : k == KEY_ENTER ? h1::Hire::OKAY : k == KEY_ESC ? h1::Hire::CANCEL : h1::Hire::NONE;
            if ( b != h1::Hire::NONE && hiring.press( b ) )
                hired();
            else
                hiring.draw( WHOLE_SCREEN );
            return;
        }
        if ( message.isOpen() ) {
            if ( k == KEY_ENTER || k == KEY_Y || k == KEY_SPACE )
                answered( true );
            else if ( k == KEY_N || k == KEY_ESC )
                answered( false );
            return;
        }
        if ( !ready ) {
            if ( k == KEY_ESC )
                startPageStart();
            return;
        }
        if ( rivalOf >= 0 )
            return;
        if ( k == KEY_ESC )
            act( h1::Show::SYSTEM );
        else if ( k == KEY_E )
            act( h1::Show::END_TURN );
        else if ( k == KEY_H )
            act( h1::Show::NEXT_HERO );
        else if ( k == KEY_SPACE )
            act( h1::Show::MOVE );
        else if ( k == KEY_O )
            act( h1::Show::OPTIONS );
        else if ( k == KEY_M )
            sorceryOpen( h1::Sorcery::WORLD_FIRST );
        else if ( k == KEY_K )
            act( h1::Show::KINGDOM );
        else if ( k == KEY_P )
            sorceryOpen( h1::Sorcery::PUZZLE_FIRST );
        else if ( k == KEY_D && world.chosen >= 0 )
            sorceryOpen( h1::Sorcery::DIG_FIRST );
        else if ( k == KEY_C && world.chosen >= 0 )
            sorceryOpen( h1::Sorcery::BOOK_FIRST );
        else if ( k == KEY_ENTER )
            papersOpen( world.chosen );
        else if ( k == KEY_V ) {
            world.lifted = !world.lifted;
            update();
            show.tell();
        }
        else if ( k == KEY_F ) {
            figures = !figures;
            if ( !figures )
                mapShow(); /* the frame is whole again */
        }
        else if ( k == KEY_R )
            measure();
    }
}

int main()
{
    frank_init( FW_NAME, FW_VERSION );
    h2speedStart(); /* the clocks chosen on the start page; before the picture and the card take theirs */
    screenStart();
    frank_input_init();
    plain();
    say( "Heroes I, %s %s, %lu MHz, %s", FW_VERSION, FW_BOARD, clock_get_hz( clk_sys ) / 1000000, frank_video_backend() );
    bool opened = false;
    if ( frank_sd_mount() != FR_OK )
        say( "no card" );
    else {
        int icon = 1, brightness = 5, mouse = 5, hdmi = 0; /* as they are set on the start page */
        const h2sharedLine options[] = { { "card icon", &icon, 0, 1 }, { "brightness", &brightness, 1, 9 }, { "mouse speed", &mouse, 1, 9 }, { "hdmi sound", &hdmi, 0, 1 } };
        h2sharedRead( options, std::size( options ) );
        screenIcon( icon );
        screenBrightness( brightness );
        inputMouseSpeed( mouse );
        if ( !agg.open( AGG ) || !h1::paletteRead( agg, rgb ) || !pointers.load( agg, "advmice.icn" ) || !swords.load( agg, "cmbtmous.icn" ) || !charms.load( agg, "spells.icn" ) || !letters.load( agg, "smalfont.icn" ) )
            say( "%s: %s", AGG, h3::lastError );
        else {
            opened = true;
            listMaps();
            desk.scores.begin();
            if ( h1::Scores s; ownRead( "scores.bin", s ) && s.right() )
                desk.scores = s;
            ownRead( "options.bin", desk.taste );
            if ( h1::soundOpen( agg, SONGS ) ) {
                h1::soundLevel( desk.taste.effects, desk.taste.music );
                speakerStart( hdmi, h1::soundMix );
            }
            if ( !desk.mapCount )
                say( "no maps in %s", MAPS );
        }
        if ( !opened || !desk.mapCount ) {
            say( "Copy from the original game to the card:" );
            say( " DATA/HEROES.AGG to /heroes1/data" );
            say( " MAPS/*.MAP to %s", MAPS );
            say( "Esc: back" );
        }
    }
    frank_watchdog_start( 8000 );
    frank_boot_ok();
    if ( opened && desk.mapCount )
        deskOpen( h1::Desk::MAIN );

    uint64_t last = time_us_64(), second = last;
    uint32_t frames = 0, busy = 0, worst = 0;
    int pressed = h1::Show::NONE;
    for ( ;; ) {
        frank_crumb( 100, 0 );
        h3::alive();
        screenAlive();
        listen();
        const bool anew = receive();
        if ( anew && desk.isOpen() )
            desk.all();
        else if ( anew && ready ) {
            fighting ? arena.all() : street.isOpen() ? street.all() : papers.isOpen() ? papers.all() : sorcery.isOpen() && !sorcery.choosing() ? water( waterAt ) : mapShow();
            if ( sorcery.isOpen() ) /* its map lies under the panel of the door */
                sorcery.all();
            if ( message.isOpen() && !fighting && !papers.isOpen() && !street.isOpen() )
                message.draw( WHOLE_SCREEN );
            if ( hiring.isOpen() ) {
                hiring.shade( WHOLE_SCREEN );
                hiring.draw( WHOLE_SCREEN );
            }
        }
        const uint64_t now = time_us_64();
        const int ms = static_cast<int>( std::min<uint64_t>( ( now - last ) / 1000, 60 ) );
        last = now;
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i )
            key( input.keys[i] );
        if ( !ready && !desk.isOpen() ) {
            sleep_ms( 5 );
            continue;
        }
        const int px = input.x * 4 / 5, py = input.y * 4 / 5;
        screenPointer( true, px, py );
        const uint64_t t = time_us_64();
        const auto spent = [&]() {
            const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
            busy += us;
            worst = std::max( worst, us );
            ++frames;
            if ( now - second > 1000000 ) {
                snprintf( figure, sizeof figure, "%lu fps, %.2f ms, worst %.1f, %u KB free", static_cast<uint32_t>( frames * 1000000ull / ( now - second ) ), busy / 1000.0 / frames, worst / 1000.0,
                          static_cast<unsigned>( frank_psram_free() / 1024 ) );
                frames = busy = worst = 0;
                second = now;
                if ( figures ) {
                    screenText( 0, 0, figure, h1::Font::WHITE );
                    printf( "h1: %s\n", figure );
                }
            }
            if ( us < 8000 )
                sleep_us( 8000 - us );
        };
        if ( fighting ) {
            arena.step( static_cast<uint32_t>( now / 1000 ) );
            if ( arena.drained() != drained )
                drain( arena.drained() );
            const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
            ++steps;
            stepUs += us;
            stepWorst = std::max( stepWorst, us );
            const int p = arena.pointer( px, py );
            pointer( p < 0 ? 0 : 100 + p );
            if ( input.click || input.ask )
                arena.click( px, py, input.ask );
            arena.asks( input.asks );
            if ( input.held )
                arena.hold( px, py );
            else
                arena.let( px, py );
            if ( arena.over() )
                fought();
            spent();
            continue;
        }
        const uint32_t clock = static_cast<uint32_t>( now / 1000 );
        if ( desk.isOpen() || missionOver || street.isOpen() || papers.isOpen() || sorcery.isOpen() || looking || hiring.isOpen() || message.isOpen() || rivalOf >= 0 || world.walking() ) {
            world.unaim(); /* what is on the map may be another afterwards */
            pointer( rivalOf >= 0 && !desk.isOpen() && !message.isOpen() );
        }
        else if ( pressed == h1::Show::NONE && h1::Show::inWindow( px, py ) ) {
            const uint64_t t = time_us_64();
            pointer( world.pointer( ( px - h1::Show::WINDOW.x0 + show.x() ) / h1::TILE, ( py - h1::Show::WINDOW.y0 + show.y() ) / h1::TILE ) );
            aimWorst = std::max( aimWorst, since( t ) );
        }
        else
            pointer( 0 );
        if ( desk.isOpen() ) {
            desk.step( clock );
            deskWish( desk.mouse( px, py, input.click, input.held, input.ask, input.asks ) );
            spent();
            continue;
        }
        if ( missionOver ) {
            missionWon();
            continue;
        }
        if ( const int at = static_cast<int>( clock / WATER_MS % ( h1::WATERS * h1::FOAMS ) ); at != waterAt )
            water( at );
        if ( street.isOpen() ) {
            street.step( clock );
            if ( !street.mouse( px, py, input.click, input.held, input.ask, input.asks, input.shift ) )
                streetDone();
            spent();
            continue;
        }
        if ( papers.isOpen() ) {
            papers.step( static_cast<uint32_t>( now / 1000 ) );
            if ( !papers.mouse( px, py, input.click, input.held, input.ask, input.asks, input.shift ) )
                papersDone();
            spent();
            continue;
        }
        if ( sorcery.isOpen() ) {
            sorcery.step( clock );
            if ( sorcery.choosing() ) { /* the map lives on, and a cell of it is chosen */
                show.step( clock / h1::View::TICK );
                update();
            }
            const bool there = sorcery.choosing() && input.click && h1::Show::inWindow( px, py );
            if ( there ? !sorcery.door( ( px - h1::Show::WINDOW.x0 + show.x() ) / h1::TILE, ( py - h1::Show::WINDOW.y0 + show.y() ) / h1::TILE )
                       : !sorcery.mouse( px, py, input.click, input.held, input.ask, input.asks ) )
                papersDone();
            spent();
            continue;
        }
        if ( looking ) {
            if ( !input.asks ) {
                looking = false;
                uncover();
            }
            spent();
            continue;
        }
        if ( hiring.isOpen() ) {
            const int under_ = hiring.buttonAt( px, py );
            if ( input.click )
                button = under_;
            const int looks = input.held && under_ == button ? button : -1;
            const bool let = button >= 0 && !input.held, in = let && under_ == button;
            const bool over = in && hiring.press( button );
            if ( let )
                button = -1;
            if ( over )
                hired();
            else if ( looks != hiring.pressed || in ) {
                hiring.pressed = looks;
                hiring.draw( WHOLE_SCREEN );
            }
            spent();
            continue;
        }
        if ( message.isOpen() ) {
            const int under = message.buttonAt( px, py );
            if ( input.click )
                button = under;
            const int looks = input.held && under == button ? button : -1;
            const bool let = button >= 0 && !input.held;
            if ( looks != message.pressed ) {
                message.pressed = looks;
                for ( int i = 0; i < 2; ++i ) /* only the buttons: the shadow would grow darker */
                    if ( const h1::Box b = message.buttonBox( i ); i <= message.buttonLast() )
                        message.draw( { h3screen + b.y0 * SCREEN_W + b.x0, SCREEN_W, b } );
            }
            if ( let ) {
                const int b = under == button ? button : -1;
                button = -1;
                if ( b >= 0 )
                    answered( b == 0 );
            }
            spent();
            continue;
        }
        const int dx = ( input.arrows & 2 || px >= SCREEN_W - 3 ? ms : 0 ) - ( input.arrows & 1 || px < 3 ? ms : 0 );
        const int dy = ( input.arrows & 8 || py >= SCREEN_H - 3 ? ms : 0 ) - ( input.arrows & 4 || py < 3 ? ms : 0 );
        show.go( show.x() + dx, show.y() + dy );
        show.step( clock / h1::View::TICK );
        if ( rivalOf >= 0 ) {
            rivalStep( clock );
            spent();
            continue;
        }
        if ( world.walking() ) {
            const h1::World::Event e = world.walk( clock );
            update();
            if ( e != h1::World::NOTHING )
                came( e );
        }
        else
            update();
        if ( noteUntil && static_cast<int32_t>( clock - noteUntil ) >= 0 )
            status( h1::Show::AUTO );
        if ( input.ask && !world.walking() && pressed == h1::Show::NONE )
            look( px, py );
        if ( looking ) {
            spent();
            continue;
        }
        int x, y;
        if ( ( input.click || input.held ) && pressed == h1::Show::NONE && h1::Show::smallAt( px, py, x, y ) )
            show.go( x, y );
        const int under = h1::Show::buttonAt( px, py );
        if ( input.click ) {
            pressed = under;
            if ( world.walking() )
                world.halt();
            else if ( h1::Show::inWindow( px, py ) )
                cellAt( ( px - h1::Show::WINDOW.x0 + show.x() ) / h1::TILE, ( py - h1::Show::WINDOW.y0 + show.y() ) / h1::TILE );
            else if ( const int line = h1::Show::heroAt( px, py ); line >= 0 ) {
                const int hero = show.heroOf( line );
                hero >= 0 && hero == world.chosen ? papersOpen( hero ) : choose( hero );
            }
            else if ( const int at = h1::Show::townAt( px, py ); at >= 0 && show.townOf( at ) >= 0 ) {
                townClicked( show.townOf( at ), true );
            }
            else if ( show.scroll( px, py ) )
                ;
            else if ( const h1::Box & b = h1::Show::STATUS; px >= b.x0 && py >= b.y0 && px < b.x1 && py < b.y1 ) {
                const h1::Show::Status s = show.shows();
                status( s == h1::Show::AUTO || s == h1::Show::ARMY ? h1::Show::FUNDS : s == h1::Show::FUNDS ? h1::Show::DATE : h1::Show::AUTO );
            }
        }
        show.press( pressed == under ? pressed : h1::Show::NONE ); /* moved away it is let go */
        if ( pressed != h1::Show::NONE && !input.held ) {
            const int button = pressed == under ? pressed : h1::Show::NONE;
            pressed = h1::Show::NONE;
            show.press( pressed );
            act( button );
        }
        spent();
    }
}
