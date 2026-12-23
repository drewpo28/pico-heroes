/*
 * pico-heroes3 - the first image: the start screen with the two games, and HoMM3 itself.
 *
 * From the card: /heroes3/data/H3sprite.lod, H3bitmap.lod and /heroes3/maps/ *.h3m of the
 * original game; HoMM2 is an image of its own (src/two). In the game a click on the map shows
 * the way, the second one goes; the sides of the screen and the arrows scroll. E the day's end,
 * H the hero, U the level under, Enter goes, F or F12 figures, Esc the menu.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../board/receive.h"
#include "../board/screen.h"
#include "../core/mainmenu.h"
#include "../core/paint.h"
#include "../core/scene.h"
#include "../core/panel.h"
#include "../core/start.h"
#include "../core/town.h"
#include "../two/two.h"
#include "board.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "h2clock.h"
#include "h2speed.h"
#include "input.h"
#include "menu.h"
#include "pico/stdlib.h"

/* murr-sdk's PIO and HSTX back-ends count core 1's time in the line interrupt */
extern "C" volatile uint32_t psxv_irq_us __attribute__( ( weak ) );

namespace
{
    constexpr const char * AGG = "/heroes2/data/HEROES2.AGG";
    constexpr const char * DATA = "/heroes3/data";
    constexpr const char * SPRITES = "/heroes3/data/H3sprite.lod";
    constexpr const char * PICTURES = "/heroes3/data/H3bitmap.lod";
    constexpr const char * MAPS = "/heroes3/maps";
    constexpr const char * OWN = "/pico-heroes3";

    uint8_t band[h3::GAME_W * h3::BAND_H] __attribute__( ( aligned( 4 ) ) );
    h3::Archives archives;
    bool card, opened, swapReady;
    h3::Sprite * cursor;
    int pointing; /* its frame */
    bool figures;
    uint32_t sleptUs;

    constexpr int MAX_MAPS = 400;
    char names[MAX_MAPS][64] FRANK_PSRAM_BSS;
    int mapCount, chosen;

    bool there( const char * name )
    {
        return card && f_stat( name, nullptr ) == FR_OK;
    }

    /* each( name ) for the files with one of the two endings */
    template <class F>
    void files( const char * dir, const char * end, const char * end2, F each )
    {
        static FFDIR d;
        static FILINFO i;
        if ( !card || f_opendir( &d, dir ) != FR_OK )
            return;
        while ( f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            if ( len > 4 && ( !strcasecmp( i.fname + len - 4, end ) || !strcasecmp( i.fname + len - 4, end2 ) ) )
                each( i.fname, len );
        }
        f_closedir( &d );
    }

    void listMaps()
    {
        mapCount = 0;
        files( MAPS, ".h3m", ".h3m", []( const char * name, const size_t len ) {
            if ( len < sizeof names[0] && mapCount < MAX_MAPS )
                strcpy( names[mapCount++], name );
        } );
        qsort( names, mapCount, sizeof names[0], []( const void * a, const void * b ) {
            return strcasecmp( static_cast<const char *>( a ), static_cast<const char *>( b ) );
        } );
        chosen = std::max( 0, std::min( chosen, mapCount - 1 ) );
    }

    /* ---- the game ---- */
    int inTown = -1; /* its number; -1: on the map */
    h3::Figure strip[] = { { "FPS", "", 80 }, { "Processor", "", 126 }, { "Picture", "", 110 }, { "Memory", "", 126 }, { "Card", "", 118 }, { "", "", 80 } };
    bool stripNew;

    void over( const h3::Band & b )
    {
        if ( figures )
            h3::stripDraw( b, inTown >= 0 ? h3::townBar() : h3::sceneBar(), strip, sizeof strip / sizeof strip[0] );
        if ( cursor ) {
            int x, y;
            h3::pointerSpot( pointing, x, y );
            h3::draw( b, *cursor, pointing, input.x * 4 / 5 - x, input.y * 4 / 5 - y );
        }
    }

    void show()
    {
        static bool had;
        h3::Over o[2];
        int n = 0;
        if ( cursor ) {
            static int was;
            int x, y;
            pointing = inTown >= 0 ? 0 : h3::pointerFrame( input.x, input.y );
            h3::pointerSpot( pointing, x, y );
            const h3::Frame & f = cursor->frame[pointing];
            o[n++] = { static_cast<int16_t>( input.x * 4 / 5 + f.x - x ), static_cast<int16_t>( input.y * 4 / 5 + f.y - y ), static_cast<int16_t>( f.w ),
                       static_cast<int16_t>( f.h ), pointing != was };
            was = pointing;
        }
        if ( figures || had )
            o[n++] = { 0, 0, SCREEN_W, h3::STRIP_H, stripNew || had != figures };
        had = figures;
        stripNew = false;
        h3::present( h3screen, band, h3::SCALED, 0, 0, over, o, n );
    }

    /* a window over the game: without the game's pointer in the picture, which has its own */
    template <class F>
    void windowed( F f )
    {
        h3::Sprite * const kept = cursor;
        const bool set = settings.figures;
        cursor = nullptr;
        show();
        f();
        screenPointer( false );
        if ( settings.figures != set ) /* in the Board window; else as the key left them */
            figures = settings.figures;
        cursor = kept;
    }

    void say( const char * title, const char * text )
    {
        windowed( [&] { menuAsk( title, text ); } );
    }

    void notice( const char * text )
    {
        h3::DialogLook l;
        l.w = 360;
        l.text = text;
        h3::Dialog d;
        d.open( l, h3screen );
        d.close( nullptr ); /* it stays in the picture till the next one */
    }

    /* the picture and its palette change together: black between them */
    void showNew()
    {
        static const uint8_t black[256][3] = {};
        screenPalette( black );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" ); /* loaded already: this finds it */
        show();
        screenPalette( h3::palette );
    }

    void leaveTown()
    {
        cursor = nullptr;
        inTown = -1;
        h3::townClose();
        showNew();
    }

    void enterTown( const int number )
    {
        static uint16_t been; /* the kinds loaded since the start: the first time takes longer */
        const h3::Town & t = h3::worldTown( number );
        if ( inTown >= 0 ) {
            cursor = nullptr;
            inTown = -1;
            h3::townClose();
            screenPalette( h3::palette );
        }
        cursor = nullptr;
        show();
        if ( !( been >> t.type & 1 ) ) {
            char s[64];
            snprintf( s, sizeof s, "Entering %s...", t.name );
            notice( s );
        }
        const uint64_t from = time_us_64();
        const bool ok = h3::townOpen( archives, number );
        printf( "h3: the town %s: %lu ms, cache %lu KB%s%s\n", t.name, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), h3::cacheSize() / 1024,
                ok ? "" : ", ", ok ? "" : h3::lastError );
        if ( ok ) {
            been = static_cast<uint16_t>( been | 1 << t.type );
            inTown = number;
            h3::panelChoose( number );
        }
        h3::touchAll();
        showNew();
        if ( !ok )
            say( t.name, h3::lastError ? h3::lastError : "The town could not be shown." );
    }

    enum Leave
    {
        STAY,
        ANOTHER_MAP,
        MAIN_MENU
    };

    Leave gameWindow()
    {
        h3::DialogLook l;
        l.w = 300;
        l.title = "Game menu";
        l.rows = l.visible = 4;
        l.row = []( const int i, h3::DialogRow & to ) {
            static const char * const rows[4] = { "Back to the game", "Board settings", "Choose another map", "Main menu" };
            strcpy( to.name, rows[i] );
        };
        Leave to = STAY;
        h3::Dialog d;
        if ( !d.open( l, h3screen ) )
            to = MAIN_MENU;
        else {
            for ( ;; ) {
                const MenuAct a = menuWait( d, l );
                if ( a.what == MenuAct::STEP )
                    continue;
                if ( a.what == MenuAct::PICK && a.item == 1 ) {
                    boardDialog();
                    continue;
                }
                if ( a.what == MenuAct::PICK && a.item > 1 )
                    to = a.item == 2 ? ANOTHER_MAP : MAIN_MENU;
                break;
            }
            d.close( h3screen );
        }
        return to;
    }

    Leave gameMenu()
    {
        Leave to = STAY;
        windowed( [&] { to = gameWindow(); } );
        return to;
    }

    int listTown( int i ) /* the player's i-th town; -1: no more */
    {
        for ( int k = 0; k < h3::worldTowns(); ++k )
            if ( h3::worldTown( k ).owner == h3::world().hero.owner && i-- == 0 )
                return k;
        return -1;
    }

    /* the towns and what they bring; a town is entered from here */
    void kingdom()
    {
        static const char * const names[h3::RESOURCES] = { "wood", "mercury", "ore", "sulfur", "crystal", "gems", "gold" };
        int sum[h3::RESOURCES], towns = 0, to = -1;
        while ( listTown( towns ) >= 0 )
            ++towns;
        h3::worldIncome( sum );
        char text[200];
        int n = snprintf( text, sizeof text, "%s\nA day brings %d gold", towns ? "Towns and their gold a day" : "There are no towns yet", sum[h3::GOLD] );
        for ( int i = 0; i < h3::GOLD; ++i )
            if ( sum[i] )
                n += snprintf( text + n, sizeof text - n, ", %d %s", sum[i], names[i] );
        windowed( [&] {
            h3::DialogLook l;
            l.w = 420;
            l.title = "Kingdom overview";
            l.text = text;
            l.rows = towns;
            l.visible = std::min( towns, 10 );
            l.row = []( const int i, h3::DialogRow & r ) {
                const h3::Town & t = h3::worldTown( listTown( i ) );
                snprintf( r.name, sizeof r.name, "%s%s", t.name, h3::worldVisiting( t ) ? " (the hero is here)" : "" );
                snprintf( r.value, sizeof r.value, "%d", h3::worldTownIncome( t ) );
            };
            l.buttons[0] = "Okay";
            l.focus = l.rows;
            h3::Dialog d;
            if ( !d.open( l, h3screen ) )
                return;
            MenuAct a;
            do
                a = menuWait( d, l );
            while ( a.what == MenuAct::STEP );
            if ( a.what == MenuAct::PICK && a.item < towns )
                to = listTown( a.item );
            d.close( h3screen );
        } );
        if ( to >= 0 )
            enterTown( to );
    }

    void heroWindow()
    {
        static uint8_t stack[h3::ARMY];
        static int stacks;
        stacks = 0;
        const h3::Hero & h = h3::world().hero;
        for ( int i = 0; i < h3::ARMY; ++i )
            if ( h.army[i].who != h3::NOBODY )
                stack[stacks++] = static_cast<uint8_t>( i );
        windowed( [&] {
            char title[64];
            snprintf( title, sizeof title, "%s, %s", h.name, h.rank );
            h3::DialogLook l;
            l.w = 340;
            l.title = title;
            l.rows = l.visible = 6 + stacks;
            l.row = []( const int i, h3::DialogRow & r ) {
                static const char * const names[6] = { "Attack", "Defense", "Power", "Knowledge", "Spell points", "Movement" };
                const h3::Hero & h = h3::world().hero;
                if ( i < 6 ) {
                    strcpy( r.name, names[i] );
                    if ( i < 4 )
                        snprintf( r.value, sizeof r.value, "%u", h.skill[i] );
                    else if ( i == 4 )
                        snprintf( r.value, sizeof r.value, "%d", h.mana );
                    else
                        snprintf( r.value, sizeof r.value, "%d of %d", h.points, h.most );
                    return;
                }
                const h3::Force & f = h.army[stack[i - 6]];
                const h3::Creature & c = h3::worldCreature( f.who );
                snprintf( r.name, sizeof r.name, "%s", f.many == 1 ? c.name : c.plural );
                snprintf( r.value, sizeof r.value, "%u", f.many );
            };
            l.buttons[0] = "Okay";
            l.focus = l.rows;
            h3::Dialog d;
            if ( !d.open( l, h3screen ) )
                return;
            while ( menuWait( d, l ).what == MenuAct::STEP )
                ;
            d.close( h3screen );
        } );
    }

    void scenario()
    {
        const int size = h3::map().size;
        const char * const about = h3::worldAbout();
        char s[700];
        snprintf( s, sizeof s, "%s map, %d x %d%s\n\n%.600s", size <= 36 ? "Small" : size <= 72 ? "Medium" : size <= 108 ? "Large" : "Extra large", size, size,
                  h3::map().levels > 1 ? ", with an underground" : "", about ? about : "" );
        say( h3::worldMapName(), s );
    }

    /* a button of the panel, or its key */
    Leave press( const int item )
    {
        if ( !h3::panelWorks( item ) || ( h3::world().hero.walking && item != h3::PANEL_SYSTEM ) )
            return STAY;
        switch ( item ) {
        case h3::PANEL_KINGDOM:
            kingdom();
            break;
        case h3::PANEL_LEVEL:
            h3::viewSet( h3::viewX(), h3::viewY(), !h3::viewZ() );
            break;
        case h3::PANEL_QUESTS:
            say( "Quest log", "There are no quests: this version has none yet." );
            break;
        case h3::PANEL_SLEEP:
            h3::worldSleep( !h3::world().hero.sleeps );
            break;
        case h3::PANEL_MOVE:
            h3::worldGo();
            break;
        case h3::PANEL_SPELLS:
            say( "Spell book", "The hero knows no spells: this version has none yet." );
            break;
        case h3::PANEL_SCENARIO:
            scenario();
            break;
        case h3::PANEL_SYSTEM:
            return gameMenu();
        case h3::PANEL_NEXT:
            h3::panelChoose( -1 );
            h3::viewHero();
            break;
        case h3::PANEL_END:
            h3::worldEndTurn();
            break;
        case h3::PANEL_TOWN_UP:
        case h3::PANEL_TOWN_DOWN:
            h3::panelScroll( item == h3::PANEL_TOWN_UP ? -1 : 1 );
            break;
        default:
            break;
        }
        return STAY;
    }

    Leave key( const uint8_t k )
    {
        switch ( k ) {
        case KEY_ESC:
            return gameMenu();
        case KEY_E:
            return press( h3::PANEL_END );
        case KEY_H:
            return press( h3::PANEL_NEXT );
        case KEY_U:
            return press( h3::PANEL_LEVEL );
        case KEY_Z:
            return press( h3::PANEL_SLEEP );
        case KEY_ENTER:
        case 0x58:
            return press( h3::PANEL_MOVE );
        case KEY_SPACE: /* the town the hero stands in */
            for ( int i = 0; i < h3::worldTowns(); ++i )
                if ( h3::worldPlays() && !h3::world().hero.walking && h3::worldTown( i ).owner == h3::world().hero.owner && h3::worldVisiting( h3::worldTown( i ) ) )
                    h3::worldEnter( i );
            break;
        case KEY_F:
        case KEY_F12:
            figures = !figures;
            break;
        default:
            break;
        }
        return STAY;
    }

    int armed = -1; /* the panel's button the mouse went down on */

    void click()
    {
        int x, y;
        if ( h3::tileAt( input.x, input.y, x, y ) ) {
            if ( h3::worldPlays() && ( h3::viewZ() == h3::world().hero.z || h3::world().hero.walking ) )
                h3::worldClick( x, y );
            return;
        }
        const int item = h3::panelAt( input.x, input.y );
        if ( item < 0 || ( h3::world().hero.walking && item != h3::PANEL_SYSTEM ) )
            return;
        if ( item < h3::PANEL_BUTTONS )
            armed = item;
        else if ( item == h3::PANEL_HERO || ( item == h3::PANEL_BOX && h3::panelChosen() < 0 ) ) {
            if ( h3::panelChosen() < 0 )
                heroWindow();
            h3::panelChoose( -1 );
            h3::viewHero();
        }
        else {
            const int town = item == h3::PANEL_BOX ? h3::panelChosen() : item - h3::PANEL_TOWN;
            if ( h3::panelChosen() == town )
                enterTown( town );
            else {
                const h3::Town & t = h3::worldTown( town );
                h3::panelChoose( town );
                h3::viewSet( t.x * 32 - 297, t.y * 32 - 273, t.z );
            }
        }
    }

    /* what is under the pointer */
    void hint()
    {
        static int wasX = -1, wasY, wasDay, wasItem, wasState;
        static bool wasWalking;
        const h3::World & w = h3::world();
        int x = -1, y = -1;
        const int item = h3::tileAt( input.x, input.y, x, y ) ? -1 : h3::panelAt( input.x, input.y );
        const int state = h3::viewZ() * 2 + w.hero.sleeps;
        if ( x == wasX && y == wasY && item == wasItem && state == wasState && w.hero.walking == wasWalking && w.day == wasDay )
            return;
        wasX = x;
        wasY = y;
        wasItem = item;
        wasState = state;
        wasWalking = w.hero.walking;
        wasDay = w.day;
        char s[64] = "";
        if ( x >= 0 && !w.hero.walking )
            h3::worldName( x, y, h3::viewZ(), s, sizeof s );
        else if ( item >= 0 && !w.hero.walking )
            h3::panelHint( item, s, sizeof s );
        h3::screenHint( s );
    }

    void townControl()
    {
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_ESC )
                h3::townBack();
            else if ( k == KEY_ENTER || k == 0x58 )
                h3::townEnter();
            else if ( k == KEY_F || k == KEY_F12 )
                figures = !figures;
        }
        h3::townMouse( input.x, input.y, input.click, input.held, input.wheel );
        const char *title, *text;
        if ( h3::townSays( title, text ) )
            say( title, text );
        const int next = h3::townNext();
        if ( next == -2 )
            leaveTown();
        else if ( next >= 0 )
            enterTown( next );
    }

    Leave control( const uint32_t ms )
    {
        inputPoll( false );
        Leave to = STAY;
        for ( int i = 0, n = input.keyCount; i < n && to == STAY; ++i ) {
            const uint8_t k = input.keys[i];
            to = key( k );
            if ( k == KEY_ESC ) /* the menu had the input meanwhile */
                return to;
        }
        if ( input.click && to == STAY )
            click();
        if ( inTown >= 0 || to != STAY )
            return to;
        const bool still = armed >= 0 && h3::panelAt( input.x, input.y ) == armed;
        h3::panelPress( still && input.held ? armed : -1 );
        if ( armed >= 0 && !input.held && !input.click ) {
            const int item = armed;
            armed = -1;
            if ( still )
                to = press( item );
            if ( to != STAY || inTown >= 0 )
                return to;
        }
        if ( !h3::world().hero.walking ) {
            const int go = static_cast<int>( ms );
            const int sx = ( input.arrows & 2 || input.x > h3::GAME_W - 5 ? go : 0 ) - ( input.arrows & 1 || input.x < 4 ? go : 0 );
            const int sy = ( input.arrows & 8 || input.y > h3::GAME_H - 5 ? go : 0 ) - ( input.arrows & 4 || input.y < 4 ? go : 0 );
            if ( sx || sy )
                h3::viewMove( sx, sy );
            if ( input.held && armed < 0 && input.x >= 630 && input.x < 774 && input.y >= 26 && input.y < 170 )
                h3::viewSet( ( input.x - 630 ) * h3::map().size * 32 / 144 - 297, ( input.y - 26 ) * h3::map().size * 32 / 144 - 273, h3::viewZ() );
        }
        hint();
        return STAY;
    }

    void count( const uint32_t frames, const uint32_t drawUs, const uint32_t worst, const uint32_t span )
    {
        static uint32_t irq, bytes;
        const uint32_t irqUs = &psxv_irq_us ? psxv_irq_us : 0;
        const tm t = h2clockGet();
        const auto put = [&]( const int i, const char * format, const auto... v ) { snprintf( strip[i].value, sizeof strip[i].value, format, v... ); };
        const uint32_t busy = 100 - static_cast<uint32_t>( std::min( sleptUs, span ) * 100ull / span );
        put( 0, "%lu", static_cast<uint32_t>( ( frames * 1000000ull + span / 2 ) / span ) );
        put( 1, "%lu%%", busy );
        put( 2, "%lu%%", static_cast<uint32_t>( ( irqUs - irq ) * 100ull / span ) );
        put( 3, "%.1f MB", ( frank_psram_size() - frank_psram_free() ) / 1048576.0 );
        put( 4, "%lu KB", ( h3::stats.pageBytes - bytes ) / 1024 );
        put( 5, "%02d:%02d", t.tm_hour, t.tm_min );
        stripNew = true;
        static uint32_t seconds;
        if ( ++seconds % 10 == 0 )
            printf( "h3: FPS %s, processor %s, picture %s, memory %s of %lu, card %s; %.1f ms a frame, worst %.1f\n", strip[0].value, strip[1].value,
                    strip[2].value, strip[3].value, static_cast<uint32_t>( frank_psram_size() >> 20 ), strip[4].value,
                    drawUs / 1000.0 / std::max<uint32_t>( frames, 1 ), worst / 1000.0 );
        irq = irqUs;
        bytes = h3::stats.pageBytes;
    }

    /* false: lastError */
    bool loadMap()
    {
        char file[120];
        snprintf( file, sizeof file, "%s/%s", MAPS, names[chosen] );
        cursor = nullptr;
        h3::cacheSize( 0 ); /* its memory is lent to the loading */
        h3::stats = {};
        const uint64_t t = time_us_64();
        if ( !h3::screenLoad( archives, h3::ADVENTURE, file, true ) )
            return false;
        printf( "h3: %s: %lu ms, %s\n", names[chosen], static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), h3::worldPlays() ? "a hero" : "nobody to play for" );
        /* a megabyte is left for the windows */
        uint32_t kb = 3072;
        while ( kb > 512 && ( frank_psram_free() < ( kb + 1024 ) * 1024 || !h3::cacheSize( kb * 1024 ) ) )
            kb -= 256;
        if ( !h3::cacheSize() )
            h3::cacheSize( 512 * 1024 );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" ); /* loaded already: this finds it */
        return true;
    }

    Leave game()
    {
        static const uint8_t black[256][3] = {};
        screenPalette( black );
        screenPointer( false );
        figures = settings.figures;
        inTown = armed = -1;
        show();
        screenPalette( h3::palette );
        uint64_t last = time_us_64(), second = last;
        uint32_t frames = 0, drawUs = 0, worst = 0;
        Leave to = STAY;
        while ( to == STAY ) {
            frank_crumb( 100, 0 );
            h3::alive();
            screenAlive();
            frank_console_poll( nullptr, nullptr );
            const uint64_t now = time_us_64();
            const uint32_t ms = static_cast<uint32_t>( std::min<uint64_t>( ( now - last ) / 1000, 100 ) );
            last += ( now - last ) / 1000 * 1000; /* the rest counts the next time */
            if ( inTown >= 0 ) {
                townControl();
                h3::townStep( ms );
            }
            else {
                to = control( ms );
                if ( inTown < 0 )
                    h3::screenStep( ms );
                const int gate = h3::worldEntered();
                if ( gate >= 0 && to == STAY && inTown < 0 )
                    enterTown( gate );
            }
            const uint64_t t = time_us_64();
            show();
            const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
            drawUs += us;
            worst = std::max( worst, us );
            ++frames;
            if ( now - second > 1000000 ) {
                count( frames, drawUs, worst, static_cast<uint32_t>( now - second ) );
                frames = drawUs = worst = sleptUs = 0;
                second = now;
            }
            const uint32_t took = static_cast<uint32_t>( time_us_64() - now );
            if ( took < 8000 ) {
                sleep_us( 8000 - took );
                sleptUs += 8000 - took;
            }
        }
        cursor = nullptr;
        inTown = -1;
        h3::screenDrop();
        h3::cacheSize( 0 );
        return to;
    }

    /* ---- the start screen ---- */
    bool again; /* the list of maps at once */
    char trouble[160]; /* told once the start screen is back */

    void refuse( const char * what )
    {
        snprintf( trouble, sizeof trouble, "%s", what );
    }

    /* the main menu is on; false: Back */
    bool chooseMap()
    {
        h3::DialogLook l;
        l.w = 520;
        l.title = "Choose a map";
        l.rows = mapCount;
        l.visible = 14;
        l.focus = chosen;
        l.first = std::max( 0, std::min( chosen - 6, mapCount - l.visible ) );
        l.buttons[0] = "Play";
        l.buttons[1] = "Back";
        l.row = []( const int i, h3::DialogRow & to ) { snprintf( to.name, sizeof to.name, "%.*s", static_cast<int>( strlen( names[i] ) ) - 4, names[i] ); };
        h3::Dialog d;
        if ( !d.open( l, h3screen ) )
            return false;
        const MenuAct a = menuWait( d, l, true );
        chosen = l.focus;
        d.close( h3screen );
        return a.what == MenuAct::PICK && a.item != l.rows + 1;
    }

    /* the main menu is on. false: it still is */
    bool newGame()
    {
        if ( !mapCount ) {
            menuAsk( "Heroes III", "There are no maps on the card. Copy Maps/*.h3m of the original game to /heroes3/maps" );
            return false;
        }
        if ( !chooseMap() )
            return false;
        settingsSave();
        if ( !swapReady ) {
            notice( "Preparing the card..." );
            char swap[40];
            snprintf( swap, sizeof swap, "%s/swap.bin", OWN );
            frank_watchdog_stop();
            swapReady = h3::swapOpen( swap, archives.sprites );
            frank_watchdog_start( 8000 );
            h3::menuTouch();
            h3::menuDraw( h3screen, h3::MENU_NEW, false );
            if ( !swapReady ) {
                menuAsk( "Heroes III", h3::lastError ? h3::lastError : "The card has no room: 96 MB are needed." );
                return false;
            }
        }
        notice( "Loading the map...\nThe first time takes longer." );
        h3::menuDrop();
        if ( loadMap() )
            again = game() == ANOTHER_MAP;
        else
            refuse( h3::lastError ? h3::lastError : "The map could not be loaded." );
        return true;
    }

    /* HoMM3's main menu, till Quit; the start screen is gone after it */
    void playHeroes3()
    {
        static const uint8_t black[256][3] = {};
        settings.game = 3;
        settingsSave();
        h3::startDrop();
        for ( ;; ) {
            const uint64_t t = time_us_64();
            screenPointer( false );
            if ( !h3::menuLoad( archives.sprites, archives.pictures ) ) {
                if ( !trouble[0] )
                    refuse( h3::lastError );
                return;
            }
            int item = h3::MENU_NEW, armed = -1;
            screenPalette( black );
            h3::menuDraw( h3screen, item, false );
            screenPalette( h3::palette );
            printf( "h3: the main menu: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
            if ( trouble[0] ) {
                menuAsk( "Heroes III", trouble );
                trouble[0] = 0;
            }
            for ( bool gone = false; !gone; ) {
                bool go = again;
                again = false;
                if ( !go )
                    menuPump();
                const int under = h3::menuAt( input.x * 4 / 5, input.y * 4 / 5 );
                if ( input.moved && under >= 0 && armed < 0 )
                    item = under;
                if ( input.click && !go && under >= 0 )
                    item = armed = under;
                else if ( armed >= 0 && !input.held ) { /* let go: on the button it counts */
                    go = under == armed;
                    armed = -1;
                }
                for ( int i = 0; i < input.keyCount && !go; ++i )
                    switch ( input.keys[i] ) {
                    case KEY_UP:
                        item = ( item + h3::MENU_ITEMS - 1 ) % h3::MENU_ITEMS;
                        break;
                    case KEY_DOWN:
                    case KEY_TAB:
                        item = ( item + 1 ) % h3::MENU_ITEMS;
                        break;
                    case KEY_ENTER:
                    case KEY_SPACE:
                    case 0x58:
                        go = true;
                        break;
                    case KEY_ESC:
                        item = h3::MENU_QUIT;
                        go = true;
                        break;
                    default:
                        break;
                    }
                h3::menuDraw( h3screen, item, armed >= 0 && under == armed );
                if ( !go )
                    continue;
                switch ( item ) {
                case h3::MENU_NEW:
                    gone = newGame();
                    break;
                case h3::MENU_LOAD:
                    menuAsk( "Load game", "Games cannot be saved yet, so there are none to load." );
                    break;
                case h3::MENU_SCORES:
                    menuAsk( "High scores", "There are none yet: a game cannot be won in this version." );
                    break;
                case h3::MENU_CREDITS:
                    menuAsk( "Credits", "Heroes of Might and Magic III: New World Computing, 1999.\n\nThis engine: pico-heroes3 " FW_VERSION ", on murr-sdk. Its rules follow VCMI." );
                    break;
                default:
                    h3::menuDrop();
                    return;
                }
            }
        }
    }

    void noFiles()
    {
        static uint8_t rgb[256][3] FRANK_PSRAM_BSS;
        rgb[1][0] = 255;
        rgb[1][1] = 210;
        rgb[1][2] = 90;
        memset( rgb[255], 255, 3 );
        screenClear( 0 );
        screenPalette( rgb );
        static const char * const text[] = { "HEROES " FW_VERSION " " FW_BOARD, "", nullptr, "", "Copy from the original games:", "", "Heroes II: DATA/HEROES2.AGG",
                                             "  to /heroes2/data", " MAPS/*.* to /heroes2/maps", "", "Heroes III: Data/H3sprite.lod,", "  Data/H3bitmap.lod to /heroes3/data",
                                             " Maps/*.h3m to /heroes3/maps" };
        int y = 0;
        for ( const char * s : text )
            screenText( 0, y++, s ? s : card ? "no games on the card" : "no card", y <= 1 ? 1 : 255 );
    }

    /* loads and shows it, and does what is chosen there; back when it is to be loaded anew */
    void startPage()
    {
        static const uint8_t black[256][3] = {};
        if ( !opened && there( SPRITES ) && there( PICTURES ) )
            opened = archives.open( DATA ) && h3::textLoad( archives.pictures );
        const bool two = there( AGG );
        listMaps();
        int maps2 = 0;
        files( "/heroes2/maps", ".mp2", ".mx2", [&]( const char *, size_t ) { ++maps2; } );
        printf( "h3: HoMM2 %s, %d maps; HoMM3 %s, %d maps; SRAM free %u KB\n", two ? "there" : "not there", maps2, opened ? "there" : "not there", mapCount,
                static_cast<unsigned>( frank_sram_free() / 1024 ) );
        const uint64_t t = time_us_64();
        screenPointer( false );
        const bool shown = h3::paint::skinLoad( opened ? &archives.pictures : nullptr, AGG )
                           && h3::startLoad( { AGG, opened ? &archives.pictures : nullptr, two ? nullptr : AGG,
                                               opened ? nullptr : there( SPRITES ) ? PICTURES : SPRITES, maps2, mapCount, FW_VERSION } );
        h3::StartItem item = settings.game == 3 || !two ? h3::START_HEROES3 : h3::START_HEROES2;
        if ( item == h3::START_HEROES3 && !opened && two )
            item = h3::START_HEROES2;
        if ( shown ) {
            screenPalette( black );
            h3::startTouch();
            h3::startDraw( h3screen, item );
            screenPalette( h3::palette );
            printf( "h3: the start screen: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
            boardAfterStart();
            if ( trouble[0] ) {
                menuAsk( "Heroes III", trouble );
                trouble[0] = 0;
            }
        }
        else
            noFiles();

        uint64_t received = 0;
        for ( ;; ) {
            bool go = false;
            if ( shown && !received )
                h3::startDraw( h3screen, item );
            menuPump();
            if ( receive() )
                received = time_us_64();
            if ( received ) {
                if ( time_us_64() - received > 1500000 )
                    return;
                continue;
            }
            if ( !shown )
                continue;
            const int under = h3::startAt( input.x * 4 / 5, input.y * 4 / 5 );
            if ( input.moved && under >= 0 )
                item = static_cast<h3::StartItem>( under );
            if ( input.click && under >= 0 ) {
                item = static_cast<h3::StartItem>( under );
                go = true;
            }
            for ( int i = 0; i < input.keyCount && !go; ++i )
                switch ( input.keys[i] ) {
                case KEY_LEFT:
                    item = h3::START_HEROES2;
                    break;
                case KEY_RIGHT:
                    item = h3::START_HEROES3;
                    break;
                case KEY_DOWN:
                    item = h3::START_BOARD;
                    break;
                case KEY_UP:
                    if ( item == h3::START_BOARD )
                        item = settings.game == 3 ? h3::START_HEROES3 : h3::START_HEROES2;
                    break;
                case KEY_TAB:
                    item = static_cast<h3::StartItem>( ( item + 1 ) % h3::START_ITEMS );
                    break;
                case KEY_ENTER:
                case KEY_SPACE:
                case 0x58:
                    go = true;
                    break;
                default:
                    break;
                }
            if ( !go )
                continue;
            h3::startDraw( h3screen, item );
            if ( item == h3::START_BOARD )
                boardDialog();
            else if ( !h3::startHas( item ) ) {
                char s[160];
                snprintf( s, sizeof s, "%s of the original game is not on the card, or cannot be read.", item == h3::START_HEROES2 ? AGG : there( SPRITES ) ? PICTURES : SPRITES );
                menuAsk( item == h3::START_HEROES2 ? "Heroes II" : "Heroes III", s );
            }
            else if ( item == h3::START_HEROES2 ) {
                if ( !heroes2There() ) {
                    menuAsk( "Heroes II", "This firmware is without it: put the whole heroes.uf2 on the board." );
                    continue;
                }
                settings.game = 2;
                settingsSave();
                notice( "Loading Heroes II..." );
                heroes2Start();
            }
            else {
                playHeroes3();
                return;
            }
        }
    }
}

int main()
{
    frank_init( FW_NAME, FW_VERSION );
    h2speedStart(); /* before the picture and the card take their clocks */
    screenStart();
    frank_input_init();
    card = frank_sd_mount() == FR_OK;
    if ( card ) {
        f_mkdir( OWN );
        h2clockStart( "/heroes2/files/save", OWN );
        settingsLoad();
    }
    frank_watchdog_start( 8000 );
    frank_boot_ok();
    for ( ;; )
        startPage();
}
