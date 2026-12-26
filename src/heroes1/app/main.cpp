/*
 * pico-heroes - Heroes I on the board, as far as it is: its maps in the game's own screen, heroes that walk there, days.
 *
 * From the card: /heroes1/data/HEROES.AGG and /heroes1/maps/ *.map of the original game.
 *   the mouse at the sides, the arrows or a pad: scroll; a click on the small map goes there
 *   a click on the map: the way there, a second one: go; while he walks: stop
 *   the lists: a hero, a town; the head or H: the next hero that can go; the horse or Space: he goes on; the status: army, funds, date
 *   the hourglass or E: the next day; the disk or Esc: back to the start page; V: the fog off and on
 *   a battle: a click goes, strikes or shoots; the tent or H: the general, who can retreat; the right button or T: a creature;
 *   AUTO or A: the computer plays on; SKIP, S or Space: this one waits
 *   N, P the next map and the one before, F figures, R measure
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

/* for flash.cpp: core 1 reads neither the flash nor the PSRAM here, there is no sound yet */
void h2displayHold( bool )
{
}

namespace
{
    constexpr const char * AGG = "/heroes1/data/HEROES.AGG";
    constexpr const char * MAPS = "/heroes1/maps";
    constexpr int ROWS = SCREEN_H / 16, WATER_MS = 171, SAYS_MS = 5000, DATE_MS = 3000;

    uint8_t band[h1::Show::VIEW * h1::Show::BAND];
    uint8_t rgb[256][3];
    h1::Agg agg;
    h1::Map map;
    h1::World world;
    h1::View view;
    h1::Show show;
    bool ready, figures;
    int mapNumber = -1, mapCount, row, waterAt;
    h1::Battle battle;
    h1::Arena arena;
    h1::Message message;
    enum { NOTHING_ASKED, JOIN, REFUSED, GROWN } asked = NOTHING_ASKED;
    bool fighting;
    h1::World::Event then; /* what comes after the message */
    int button = -1; /* of the message, that is held */
    h1::Icn pointers, swords;
    uint32_t steps, stepUs, stepWorst; /* what a battle costs */
    uint32_t noteUntil; /* what the status says goes then; 0: it stays */
    char mapFile[300], figure[54];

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

    /* the n-th map of the card, or how many there are */
    int maps( const int n )
    {
        static FFDIR d;
        static FILINFO i;
        if ( f_opendir( &d, MAPS ) != FR_OK )
            return 0;
        int k = 0;
        while ( f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            if ( len > 4 && !strcasecmp( i.fname + len - 4, ".map" ) && k++ == n )
                snprintf( mapFile, sizeof mapFile, "%s/%s", MAPS, i.fname );
        }
        f_closedir( &d );
        return k;
    }

    /* the water's colours go round */
    void water( const int at )
    {
        static uint8_t now[256][3];
        waterAt = at;
        memcpy( now, rgb, sizeof now );
        for ( int i = 0; i < h1::WATERS; ++i )
            memcpy( now[h1::WATER + ( i + at ) % h1::WATERS], rgb[h1::WATER + i], 3 );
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

    /* the game's own pointers: of advmice.icn on the map, from 100 on of cmbtmous.icn */
    void pointer( const int which )
    {
        static PointerShape shapes[2];
        static int now = -1, last;
        if ( which == last && now >= 0 )
            return;
        const h1::Icn & icn = which < 100 ? pointers : swords;
        if ( which % 100 >= icn.count() ) {
            screenPointerShape( nullptr );
            return;
        }
        now = now == 0; /* the other one, for this one may just be drawn */
        last = which;
        PointerShape & s = shapes[now];
        h1::Frame f = icn.frame( which % 100 );
        memset( s.px, PointerShape::NONE, sizeof s.px );
        h1::draw( { s.px[0], PointerShape::W, { 0, 0, PointerShape::W, PointerShape::H } }, f, -f.x, -f.y );
        s.w = static_cast<uint8_t>( std::min<int>( f.w, PointerShape::W ) );
        s.h = static_cast<uint8_t>( std::min<int>( f.h, PointerShape::H ) );
        s.x = static_cast<uint8_t>( which < 100 ? 2 : f.w / 2 );
        s.y = static_cast<uint8_t>( which < 100 ? 3 : f.h / 2 );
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

    void go()
    {
        if ( world.chosen >= 0 && world.steps() && !world.go( static_cast<uint32_t>( time_us_64() / 1000 ) ) )
            status( h1::Show::NOTE, SAYS_MS, 0, 0, "No movement left today." );
    }

    /* ---- a window with a text, over the map ---- */
    const h1::Canvas WHOLE_SCREEN = { h3screen, SCREEN_W, { 0, 0, SCREEN_W, SCREEN_H } };
    void came( h1::World::Event e );
    void fight();

    void ask( const int what, const char * const text, const bool asks, const int portrait = -1 )
    {
        asked = static_cast<decltype( asked )>( what );
        button = -1;
        if ( message.open( agg, text, asks, h1::Message::ON_MAP, -1, portrait ) )
            message.draw( WHOLE_SCREEN );
        else
            printf( "h1: %s\n", h3::lastError );
    }
    void answered( const bool yes )
    {
        const auto was = asked;
        message.close();
        asked = NOTHING_ASKED;
        show.all();
        if ( was == JOIN && yes ) {
            const h1::World::Event e = world.join();
            update();
            show.tell();
            status( h1::Show::ARMY, SAYS_MS );
            if ( e != h1::World::STOPPED )
                came( e );
        }
        else if ( was == JOIN )
            ask( REFUSED, "Followers\n\nInsulted by your refusal of their offer, the monsters attack!", false );
        else if ( was == REFUSED )
            fight();
        else if ( was == GROWN )
            came( then );
    }

    /* ---- battles ---- */
    void meet()
    {
        char text[160];
        if ( world.who >= 0 || !world.offers() ) {
            fight();
            return;
        }
        snprintf( text, sizeof text, "Followers\n\nA group of %s with a desire for greater glory wish to join you. Do you accept?", h1::BREED[world.what].names );
        ask( JOIN, text, true );
        if ( !message.isOpen() )
            answered( true );
    }

    void fought()
    {
        fighting = false;
        const bool won = battle.winner() == 0;
        const h1::Hero before = world.hero( world.chosen );
        h1::Stack left[h1::STACKS], theirs[h1::STACKS];
        battle.survivors( 0, left );
        battle.survivors( 1, theirs );
        arena.close();
        const h1::World::Event e = world.fought( won, left, theirs, won ? battle.experienceFor( 0 ) : 0 );
        printf( "h1: the battle is %s after %d rounds, %d levels more; %lu steps, %.2f ms each, the worst %.1f\n", won ? "won" : battle.fled() ? "fled" : "lost", battle.rounds(), world.levels, steps,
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
        status( h1::Show::AUTO );
        then = e;
        if ( won && world.levels ) {
            static const char * const SKILLS[4] = { "Attack Skill", "Defense Skill", "Spell Power", "Knowledge" };
            char text[200];
            int n = world.levels == 1 ? snprintf( text, sizeof text, "%s has gained a level.\n", h1::HERO_NAMES[before.id] ) : snprintf( text, sizeof text, "%s has gained %d levels.\n", h1::HERO_NAMES[before.id], world.levels );
            for ( int i = 0; i < 4; ++i )
                if ( world.more[i] )
                    n += snprintf( text + n, sizeof text - n, "\n%s +%d", SKILLS[i], world.more[i] );
            ask( GROWN, text, false, before.id );
        }
        if ( !message.isOpen() ) {
            asked = NOTHING_ASKED;
            came( e );
        }
    }

    void fight()
    {
        const h1::Hero & h = world.hero( world.chosen );
        h1::Battle::Army one, two;
        one.hero = &h;
        two.computer = true;
        two.hero = world.who >= 0 ? &world.hero( world.who ) : nullptr;
        two.kind = static_cast<uint8_t>( world.what );
        two.many = world.much;
        const uint64_t t = time_us_64();
        battle.open( one, two, time_us_32() );
        fighting = true;
        if ( arena.open( agg, battle, h1::Arena::fieldAt( map, h.x, h.y ), time_us_32(), h3screen, band, sizeof band ) ) {
            const uint32_t loaded = since( t );
            static const uint8_t black[256][3] = {};
            screenPointer( false );
            screenPalette( black );
            const uint64_t t2 = time_us_64();
            arena.all();
            water( 0 );
            printf( "h1: a battle, %d units: loaded in %lu ms, drawn in %lu, PSRAM free %u KB, SRAM free %u KB\n", battle.units(), loaded, since( t2 ), static_cast<unsigned>( frank_psram_free() / 1024 ),
                    static_cast<unsigned>( frank_sram_free() / 1024 ) );
            return;
        }
        printf( "h1: no picture of the battle: %s\n", h3::lastError );
        h1::Script nobody;
        for ( int who; ( who = battle.next( nobody ) ) != h1::Battle::OVER; )
            if ( who >= 0 )
                battle.act( who, battle.choose( who ), nobody );
        fought();
    }

    /* what a step has led to */
    void came( const h1::World::Event e )
    {
        if ( world.chosen < 0 )
            return;
        using h1::World;
        const h1::Hero & h = world.hero( world.chosen );
        show.tell();
        switch ( e ) {
        case World::TOOK:
            status( h1::Show::FIND, SAYS_MS, world.what, world.much );
            break;
        case World::OWNED:
            status( h1::Show::FUNDS, SAYS_MS );
            break;
        case World::MET_MONSTER:
            meet();
            break;
        case World::MET_HERO:
            if ( world.hero( world.who ).owner != h.owner )
                meet();
            else
                status( h1::Show::NOTE, SAYS_MS, 0, 0, "Another hero.\nNo meeting yet." );
            break;
        case World::CAME:
            status( h1::Show::NOTE, SAYS_MS, 0, 0, world.ownerOf( map.town[world.what] ) == world.me ? "Your town.\nNot entered yet." : "A town.\nNot entered yet." );
            break;
        case World::FOUND:
            status( h1::Show::NOTE, SAYS_MS, 0, 0, "Nothing happens\nhere yet." );
            break;
        default:
            break;
        }
    }

    /* a cell of the map was clicked */
    void cellAt( const int x, const int y )
    {
        if ( !h1::Map::in( x, y ) )
            return;
        const int who = view.scene.dark( x, y ) ? -1 : world.heroAt( x, y );
        if ( who >= 0 && who != world.chosen && world.hero( who ).owner == world.me && !world.planned( x, y ) ) {
            choose( who );
            return;
        }
        if ( world.chosen < 0 )
            return;
        if ( world.planned( x, y ) )
            go();
        else
            world.plan( x, y );
    }

    void mapLoad( const int by )
    {
        mapNumber = ( std::max( mapNumber, by < 0 ? 0 : -1 ) + by + mapCount ) % mapCount;
        maps( mapNumber );
        message.close();
        asked = NOTHING_ASKED;
        show.close();
        view.close();
        world.close();
        map.close();
        ready = false;
        plain();
        uint64_t t = time_us_64();
        if ( !map.open( mapFile ) ) {
            say( "%s: %s", mapFile, h3::lastError );
            return;
        }
        map.begin( time_us_32() );
        const uint32_t read = since( t );
        t = time_us_64();
        if ( !world.open( map, time_us_32() ) || !view.open( agg, map ) || !show.open( agg, view, map, world, h3screen, band ) ) {
            say( "%s", h3::lastError );
            return;
        }
        const uint32_t loaded = since( t );
        ready = true;
        noteUntil = 0;
        world.tell( view.scene );
        h1::Box b;
        while ( world.dirty( b ) ) /* all of it is drawn below */
            ;
        if ( world.chosen >= 0 )
            centre( world.hero( world.chosen ).x, world.hero( world.chosen ).y );
        else if ( map.towns )
            centre( map.town[0].x, map.town[0].y );
        t = time_us_64();
        mapShow();
        printf( "h1: %s, %s: map %lu ms, pictures %lu ms, the screen %lu ms, PSRAM free %u KB, SRAM free %u KB, missing %lu\n", mapFile, map.name, read, loaded, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ),
                static_cast<unsigned>( frank_sram_free() / 1024 ), view.missing );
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
        if ( button == h1::Show::SYSTEM )
            startPageStart();
        if ( world.walking() )
            return;
        if ( button == h1::Show::END_TURN ) {
            world.endDay();
            if ( world.chosen < 0 )
                world.choose( world.nextHero( -1 ) );
            update();
            show.tell();
            status( h1::Show::DATE, DATE_MS );
        }
        if ( button == h1::Show::NEXT_HERO )
            choose( world.nextHero( world.chosen ) );
        if ( button == h1::Show::MOVE )
            go();
    }

    void key( const uint8_t k )
    {
        if ( fighting ) {
            const char c = k == KEY_ENTER ? 13 : k == KEY_ESC ? 27 : k == KEY_SPACE ? ' ' : k >= KEY_A && k <= KEY_Z ? static_cast<char>( 'A' + k - KEY_A ) : 0;
            if ( c )
                arena.key( static_cast<uint8_t>( c ) );
            return;
        }
        if ( message.isOpen() ) {
            if ( k == KEY_ENTER || k == KEY_Y || k == KEY_SPACE )
                answered( true );
            else if ( k == KEY_N || k == KEY_ESC )
                answered( false );
            return;
        }
        if ( k == KEY_ESC )
            startPageStart();
        if ( mapCount && k == KEY_N )
            mapLoad( 1 );
        else if ( mapCount && k == KEY_P )
            mapLoad( -1 );
        else if ( !ready )
            return;
        else if ( k == KEY_E )
            act( h1::Show::END_TURN );
        else if ( k == KEY_H )
            act( h1::Show::NEXT_HERO );
        else if ( k == KEY_SPACE )
            act( h1::Show::MOVE );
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
    if ( frank_sd_mount() != FR_OK )
        say( "no card" );
    else {
        int icon = 1, brightness = 5, mouse = 5; /* as they are set on the start page */
        const h2sharedLine options[] = { { "card icon", &icon, 0, 1 }, { "brightness", &brightness, 1, 9 }, { "mouse speed", &mouse, 1, 9 } };
        h2sharedRead( options, std::size( options ) );
        screenIcon( icon );
        screenBrightness( brightness );
        inputMouseSpeed( mouse );
        if ( !agg.open( AGG ) || !h1::paletteRead( agg, rgb ) || !pointers.load( agg, "advmice.icn" ) || !swords.load( agg, "cmbtmous.icn" ) )
            say( "%s: %s", AGG, h3::lastError );
        else if ( mapCount = maps( -1 ); !mapCount )
            say( "no maps in %s", MAPS );
        if ( !mapCount ) {
            say( "Copy from the original game to the card:" );
            say( " DATA/HEROES.AGG to /heroes1/data" );
            say( " MAPS/*.MAP to %s", MAPS );
            say( "Esc: back" );
        }
    }
    frank_watchdog_start( 8000 );
    frank_boot_ok();
    if ( mapCount )
        mapLoad( 1 );

    uint64_t last = time_us_64(), second = last;
    uint32_t frames = 0, busy = 0, worst = 0;
    int pressed = h1::Show::NONE;
    for ( ;; ) {
        frank_crumb( 100, 0 );
        h3::alive();
        screenAlive();
        if ( receive() && ready ) {
            fighting ? arena.all() : mapShow();
            if ( message.isOpen() )
                message.draw( WHOLE_SCREEN );
        }
        const uint64_t now = time_us_64();
        const int ms = static_cast<int>( std::min<uint64_t>( ( now - last ) / 1000, 60 ) );
        last = now;
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i )
            key( input.keys[i] );
        if ( !ready ) {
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
            const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
            ++steps;
            stepUs += us;
            stepWorst = std::max( stepWorst, us );
            const int p = arena.pointer( px, py );
            pointer( p < 0 ? 0 : 100 + p );
            if ( input.click || input.ask )
                arena.click( px, py, input.ask );
            if ( input.held )
                arena.hold( px, py );
            else
                arena.let( px, py );
            if ( arena.over() )
                fought();
            spent();
            continue;
        }
        pointer( 0 );
        if ( message.isOpen() ) {
            const int under = message.buttonAt( px, py );
            if ( input.click )
                button = under;
            const int looks = input.held && under == button ? button : -1;
            const bool let = button >= 0 && !input.held;
            if ( looks != message.pressed ) {
                message.pressed = looks;
                for ( int i = 0; i < 2; ++i ) /* only the buttons: the shadow would grow darker */
                    if ( const h1::Box b = message.buttonBox( i ); i == 0 || asked == JOIN )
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
        const uint32_t clock = static_cast<uint32_t>( now / 1000 );
        show.step( clock / h1::View::TICK );
        if ( const int at = static_cast<int>( clock / WATER_MS % h1::WATERS ); at != waterAt )
            water( at );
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
            else if ( const int line = h1::Show::heroAt( px, py ); line >= 0 )
                choose( show.heroOf( line ) );
            else if ( const int at = h1::Show::townAt( px, py ); at >= 0 && show.townOf( at ) >= 0 )
                centre( map.town[show.townOf( at )].x, map.town[show.townOf( at )].y );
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
