/*
 * pico-heroes - the first image: the start screen with the two games, and HoMM3 itself.
 *
 * From the card: /heroes3/data/H3sprite.lod, H3bitmap.lod and /heroes3/maps/ *.h3m of the
 * original game, data/Heroes3.snd and mp3/ *.mp3 for the sound; HoMM2 is an image of its own (src/heroes3/two). In the game a click on the map shows
 * the way, the second one goes; the sides of the screen and the arrows scroll. E the day's end,
 * H the next hero, U the level under, V the world from above, Enter goes, F or F12 figures, Esc the menu (save, load); in a town T the
 * tavern, B the market, G the guild of magic, S the blacksmith, H the shipyard; C the hero's spells; a click on
 * the chosen hero's box: his screen, there up, down and H the other heroes, D dismisses; in a battle
 * W waits, D or the space defends, C opens the book of spells (Esc: no spell), A lets the computer
 * play, R retreats; before it, with the skill of tactics, N another stack, Enter begins.
 * Tab on the map, in a town or in a battle: a line for the codes (core/cheats.inc), Enter does it. In the list
 * of scenarios: up, down, pages and letters choose, left and right the difficulty, Enter begins.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "../board/receive.h"
#include "../board/screen.h"
#include "../board/speaker.h"
#include "../core/ask.h"
#include "../core/battle.h"
#include "../core/atlas.h"
#include "../core/book.h"
#include "../core/campaign.h"
#include "../core/cues.h"
#include "../core/gate.h"
#include "../core/guild.h"
#include "../core/doll.h"
#include "../core/hero.h"
#include "../core/journey.h"
#include "../core/loading.h"
#include "../core/kingdom.h"
#include "../core/mainmenu.h"
#include "../core/meet.h"
#include "../core/options.h"
#include "../core/paint.h"
#include "../core/puzzle.h"
#include "../core/quests.h"
#include "../core/save.h"
#include "../core/scenario.h"
#include "../core/scene.h"
#include "../core/scores.h"
#include "../core/world.h"
#include "../core/panel.h"
#include "../core/prefs.h"
#include "../core/stall.h"
#include "../core/thieves.h"
#include "../core/sound.h"
#include "../core/split.h"
#include "../core/start.h"
#include "../core/town.h"
#include "../two/two.h"
#include "board.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "h2clock.h"
#include "h2flash.h"
#include "h2speed.h"
#include "input.h"
#include "menu.h"
#include "pico/stdlib.h"

/* murr-sdk's PIO and HSTX back-ends count core 1's time in the line interrupt */
extern "C" volatile uint32_t psxv_irq_us __attribute__( ( weak ) );

namespace
{
    constexpr const char * AGG = "/heroes2/data/HEROES2.AGG";
    constexpr const char * AGG1 = "/heroes1/data/HEROES.AGG";
    constexpr const char * PAGE = "/pico-heroes/start.page"; /* the start page as it was the last time */
    constexpr const char * H4R = "/heroes4/data/heroes4.h4r";
    constexpr const char * EXTRA2 = "/heroes2/files/data/resurrection.h2d"; /* fheroes2's own: the original has none, HoMM2 ends at once without it */
    constexpr const char * DATA = "/heroes3/data";
    constexpr const char * SPRITES = "/heroes3/data/H3sprite.lod";
    constexpr const char * PICTURES = "/heroes3/data/H3bitmap.lod";
    constexpr const char * FILMS = "/heroes3/data";
    constexpr const char * SCORES = "/pico-heroes/scores.bin";
    constexpr const char * TRIUMPHS = "/pico-heroes/triumphs.bin"; /* the same for campaigns */
    constexpr const char * CRUSADES = "/pico-heroes/campaigns";    /* their maps, and how far each has come */
    constexpr const char * MUSIC = "/heroes3/mp3";
    constexpr const char * MAPS = "/heroes3/maps";
    constexpr const char * OWN = "/pico-heroes";
    constexpr const char * SAVES = "/pico-heroes/saves";
    constexpr const char * AUTOSAVE = "Autosave";

    uint8_t band[h3::GAME_W * h3::BAND_H] __attribute__( ( aligned( 4 ) ) );
    h3::Archives archives;
    bool card, opened, swapReady;
    h3::Sprite *cursor, *wand; /* wand: when a spell is aimed */
    int pointing; /* its frame */
    bool figures;
    uint32_t sleptUs;

    constexpr int MAX_MAPS = 400;
    h3::MapHead heads[MAX_MAPS] FRANK_PSRAM_BSS; /* by their files' names; the rest is there after readHeads() */
    int mapCount;
    uint32_t mapStamp; /* changes with the files */
    bool headsRead;

    bool there( const char * name )
    {
        return card && f_stat( name, nullptr ) == FR_OK;
    }

    /* each( file, length of its name ) for the files with one of the two endings */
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
                each( i, len );
        }
        f_closedir( &d );
    }

    void listMaps()
    {
        mapCount = 0;
        mapStamp = 0;
        headsRead = false;
        files( MAPS, ".h3m", ".h3m", []( const FILINFO & i, const size_t len ) {
            if ( len >= sizeof heads[0].file || mapCount == MAX_MAPS )
                return;
            strcpy( heads[mapCount++].file, i.fname );
            uint32_t h = 2166136261u;
            const auto add = [&h]( const uint32_t v ) { h = ( h ^ v ) * 16777619u; };
            for ( const char * p = i.fname; *p; ++p )
                add( static_cast<uint8_t>( *p ) );
            add( static_cast<uint32_t>( i.fsize ) );
            add( static_cast<uint32_t>( i.fdate ) << 16 | i.ftime );
            mapStamp += h; /* in any order */
        } );
        qsort( heads, mapCount, sizeof heads[0], []( const void * a, const void * b ) {
            return strcasecmp( static_cast<const h3::MapHead *>( a )->file, static_cast<const h3::MapHead *>( b )->file );
        } );
    }

    /* the random maps made here, after the others: they are few */
    void readMade()
    {
        char dir[40];
        snprintf( dir, sizeof dir, "%s/%.*s", MAPS, static_cast<int>( strlen( h3::RANDOM_MAPS ) ) - 1, h3::RANDOM_MAPS );
        const int from = mapCount;
        files( dir, ".h3m", ".h3m", []( const FILINFO & i, const size_t len ) {
            if ( mapCount < MAX_MAPS && len + strlen( h3::RANDOM_MAPS ) < sizeof heads[0].file )
                snprintf( heads[mapCount++].file, sizeof heads[0].file, "%s%.40s", h3::RANDOM_MAPS, i.fname );
        } );
        int good = from;
        for ( int i = from; i < mapCount; ++i ) {
            char path[120];
            snprintf( path, sizeof path, "%s/%s", MAPS, heads[i].file );
            h3::MapHead h;
            if ( h3::mapHead( path, h ) ) {
                memcpy( h.file, heads[i].file, sizeof h.file );
                heads[good++] = h;
            }
            h3::alive();
        }
        mapCount = good;
    }

    /* What the list of scenarios shows of each map: kept in a file, read from the maps when they are others.
     * told() is called before the long way. Files that are no maps leave the list */
    template <class F>
    void readOwnHeads( F told )
    {
        headsRead = true;
        static FIL f FRANK_PSRAM_BSS;
        char name[40];
        snprintf( name, sizeof name, "%s/maps.bin", OWN );
        const uint32_t magic = 0x324D3348 + ( sizeof heads[0] << 24 ); /* H3M2 */
        uint32_t top[4] = {}; /* magic, stamp, files, maps */
        const int count = mapCount;
        const uint64_t t = time_us_64();
        UINT n = 0;
        if ( f_open( &f, name, FA_READ ) == FR_OK ) {
            bool same = f_read( &f, top, sizeof top, &n ) == FR_OK && n == sizeof top && top[0] == magic && top[1] == mapStamp
                        && top[2] == static_cast<uint32_t>( count ) && top[3] <= top[2] && f_size( &f ) == sizeof top + top[3] * sizeof heads[0];
            if ( same ) {
                const UINT bytes = top[3] * sizeof heads[0];
                same = f_read( &f, heads, bytes, &n ) == FR_OK && n == bytes;
                if ( !same ) { /* the names may be spoiled */
                    f_close( &f );
                    f_unlink( name );
                    listMaps();
                    headsRead = true;
                }
            }
            if ( same ) {
                f_close( &f );
                mapCount = static_cast<int>( top[3] );
                printf( "h3: the heads of %d maps: %lu ms\n", mapCount, static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
                return;
            }
            f_close( &f );
        }
        told();
        int good = 0;
        for ( int i = 0; i < count; ++i ) {
            char path[120];
            snprintf( path, sizeof path, "%s/%s", MAPS, heads[i].file );
            h3::MapHead h;
            if ( h3::mapHead( path, h ) )
                heads[good++] = h;
            else
                printf( "h3: %s: %s\n", path, h3::lastError );
            h3::alive();
        }
        mapCount = good;
        top[0] = magic;
        top[1] = mapStamp;
        top[2] = static_cast<uint32_t>( count );
        top[3] = static_cast<uint32_t>( good );
        screenCard( true );
        bool kept = f_open( &f, name, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( kept ) {
            kept = f_write( &f, top, sizeof top, &n ) == FR_OK && n == sizeof top && f_write( &f, heads, good * sizeof heads[0], &n ) == FR_OK;
            kept = f_close( &f ) == FR_OK && kept;
        }
        printf( "h3: the heads of %d maps of %d files read: %lu ms%s\n", good, count, static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), kept ? "" : ", not kept" );
    }

    template <class F>
    void readHeads( F told )
    {
        if ( headsRead )
            return;
        readOwnHeads( told );
        readMade();
    }

    /* ---- the game ---- */
    int inTown = -1; /* its number; -1: on the map */
    bool meeting;    /* two heroes, over the map */
    bool inGuild;    /* over the town */
    bool reading;    /* the book of spells, over the map */
    bool fighting;   /* a battle, over the map */
    bool inHero;     /* the hero's screen, over the map */
    bool rising;     /* a new level, over the map */
    bool asking;     /* a place on the map */
    bool dealing;    /* a market, a dwelling and the like, over the map */
    bool choosing;   /* the game's menu */
    bool gating;     /* the towns a spell can go to, over the map */
    bool viewing;    /* the world from above, over the map */
    enum Realm : uint8_t /* the screens about the kingdom, over the map; that of the thieves also over a town, or a tavern */
    {
        NO_REALM,
        REALM_KINGDOM,
        REALM_QUESTS,
        REALM_PUZZLE,
        REALM_THIEVES
    } ruling;
    bool returns;    /* out of a town or a hero's screen to the overview they were chosen in */
    int aiming = -1; /* a spell that wants a place on the map */
    bool dayBegan;   /* it is saved as soon as nothing waits */
    h3::Figure strip[] = { { "FPS", "", 80 }, { "Processor", "", 126 }, { "Picture", "", 110 }, { "Memory", "", 126 }, { "Card", "", 118 }, { "", "", 80 } };
    bool stripNew;

    bool onField() /* a battle with all that is to be seen of it */
    {
        return fighting && !h3::battleQuick();
    }

    /* the pointer's picture now; an artifact hangs at it */
    h3::Sprite * pointerSprite( int & frame )
    {
        h3::Sprite * things = nullptr;
        if ( ( inHero || meeting || dealing || ruling == REALM_KINGDOM ) && ( frame = h3::dollHeld( things ) ) )
            return things;
        frame = pointing % h3::SPELL_POINTER;
        return pointing >= h3::SPELL_POINTER ? wand : cursor;
    }

    void pointerPoint( int & x, int & y )
    {
        int frame;
        h3::Sprite * const s = pointerSprite( frame );
        if ( s && s != cursor && s != wand ) {
            x = s->fullW / 2;
            y = s->fullH / 2;
        }
        else if ( onField() && !reading )
            h3::battlePointer( x, y );
        else
            h3::pointerSpot( pointing, x, y );
    }

    void over( const h3::Band & b )
    {
        if ( figures && !meeting && !inGuild && !fighting && ( !ruling || ruling == REALM_QUESTS ) )
            h3::stripDraw( b, inTown >= 0 ? h3::townBar() : h3::sceneBar(), strip, sizeof strip / sizeof strip[0] );
        if ( cursor ) {
            int x, y, frame;
            pointerPoint( x, y );
            h3::Sprite * const s = pointerSprite( frame );
            h3::draw( b, *s, frame, input.x * 4 / 5 - x, input.y * 4 / 5 - y );
        }
    }

    /* where the spell may be cast */
    bool aimed( int & x, int & y )
    {
        return h3::tileAt( input.x, input.y, x, y ) && h3::viewZ() == h3::world().hero().z && h3::worldCastMay( aiming, x, y );
    }
    int aimPointer()
    {
        const int edge = h3::pointerFrame( input.x, input.y );
        int x, y;
        return edge >= 32 && edge < 40 ? edge : aimed( x, y ) ? ( aiming == h3::DIMENSION_DOOR ? 41 : 42 ) : 0;
    }

    void show()
    {
        static bool had;
        h3::Over o[2];
        int n = 0;
        if ( cursor ) {
            static int was, wasFrame;
            int x, y, frame;
            pointing = inTown >= 0 || ruling || meeting || reading || inHero || rising || asking || dealing || choosing || gating || viewing || h3::battleQuick() ? 0 : fighting ? h3::battlePointer( x, y ) : aiming >= 0 ? aimPointer() : h3::pointerFrame( input.x, input.y );
            pointerPoint( x, y );
            h3::Sprite * const s = pointerSprite( frame );
            const h3::Frame & f = s->frame[frame];
            o[n++] = { static_cast<int16_t>( input.x * 4 / 5 + f.x - x ), static_cast<int16_t>( input.y * 4 / 5 + f.y - y ), static_cast<int16_t>( f.w ),
                       static_cast<int16_t>( f.h ), pointing != was || frame != wasFrame };
            was = pointing;
            wasFrame = frame;
        }
        const bool strips = figures && !meeting && !inGuild && !fighting && ( !ruling || ruling == REALM_QUESTS ); /* there it would need the other palette's bar */
        if ( strips || had )
            o[n++] = { 0, 0, SCREEN_W, h3::STRIP_H, stripNew || had != strips };
        had = strips;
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

    /* the game's own window over whatever screen there is; the option chosen */
    h3::Ask question FRANK_PSRAM_BSS;
    int askNow( const h3::Ask & q );

    void say( const char * text )
    {
        memset( &question, 0, sizeof question );
        snprintf( question.text, sizeof question.text, "%s", text );
        askNow( question );
    }
    void say( const int line, const std::initializer_list<h3::Word> with = {} )
    {
        memset( &question, 0, sizeof question );
        h3::said( question.text, sizeof question.text, line, with );
        askNow( question );
    }
    /* something could not be opened */
    void fails()
    {
        h3::lastError ? say( h3::lastError ) : say( 223 );
    }
    bool sure( const int line, const std::initializer_list<h3::Word> with = {} )
    {
        memset( &question, 0, sizeof question );
        h3::said( question.text, sizeof question.text, line, with );
        h3::askOr( question );
        return askNow( question ) == 0;
    }

    void notice( const char * text )
    {
        h3::DialogLook l;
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
        cursor = h3::spriteLoad( archives.sprites, onField() ? "crcombat.def" : "cradvntr.def" ); /* loaded already: this finds it */
        if ( onField() )
            wand = h3::spriteLoad( archives.sprites, "crspell.def" );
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
        cursor = nullptr;
        show();
        if ( !( been >> t.type & 1 ) ) {
            char s[64];
            snprintf( s, sizeof s, "Entering %s...", t.name );
            notice( s );
        }
        if ( inTown >= 0 ) { /* its picture stays with its palette till the other one is there: showNew() changes both */
            inTown = -1;
            h3::townClose();
        }
        const uint64_t from = time_us_64();
        const bool ok = h3::townOpen( archives, number );
        printf( "h3: the town %s: %lu ms, cache %lu KB, memory left %lu KB%s%s\n", t.name, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), h3::cacheSize() / 1024,
                static_cast<uint32_t>( frank_psram_free() / 1024 ),
                ok ? "" : ", ", ok ? "" : h3::lastError );
        if ( ok ) {
            been = static_cast<uint16_t>( been | 1 << t.type );
            inTown = number;
            h3::panelChoose( number );
        }
        h3::touchAll();
        showNew();
        if ( !ok )
            fails();
    }

    enum Leave
    {
        STAY,
        MAIN_MENU,
        RESTART,
        LOAD, /* the game named in wanted */
        HAND, /* to another person at this board: the game is in passed */
        OVER, /* won or lost: outcome */
        QUIT  /* to the choice of the two games */
    };

    char trouble[160]; /* told once the start screen is back */
    void refuse( const char * what )
    {
        snprintf( trouble, sizeof trouble, "%s", what ? what : "No memory" );
    }

    /* ---- saved games ---- */
    constexpr int MAX_SAVES = 200;
    h3::SavedGame games[MAX_SAVES] FRANK_PSRAM_BSS;
    int gameCount;
    h3::SavedGame playing; /* its name: what it was saved as last */
    char wanted[h3::SAVE_NAME];
    h3::Setup planned FRANK_PSRAM_BSS; /* who plays whom in playing, */
    bool isPlanned;                    /* if it was chosen */
    bool many;                         /* several persons: their names are asked for */
    struct
    {
        uint8_t * p;
        uint32_t n, room;
    } passed; /* a game kept in the memory while the board changes hands */

    void savePath( const char * name, char * to, const size_t size )
    {
        snprintf( to, size, "%s/%s.h3s", SAVES, name );
    }

    /* the newest first */
    void listSaves()
    {
        static FIL f FRANK_PSRAM_BSS;
        gameCount = 0;
        files( SAVES, ".h3s", ".h3s", []( const FILINFO & i, const size_t len ) {
            if ( len - 4 >= h3::SAVE_NAME || gameCount == MAX_SAVES )
                return;
            memcpy( games[gameCount].name, i.fname, len - 4 );
            games[gameCount++].name[len - 4] = 0;
        } );
        int n = 0;
        for ( int i = 0; i < gameCount; ++i ) {
            char path[80];
            savePath( games[i].name, path, sizeof path );
            UINT done = 0;
            if ( f_open( &f, path, FA_READ ) != FR_OK )
                continue;
            screenCard( false );
            const bool ok = f_read( &f, &games[i].head, sizeof games[i].head, &done ) == FR_OK && done == sizeof games[i].head && h3::saveRight( games[i].head );
            f_close( &f );
            if ( ok )
                games[n++] = games[i];
            else
                printf( "h3: %s is no saved game\n", path );
            h3::alive();
        }
        gameCount = n;
        std::sort( games, games + n, []( const h3::SavedGame & a, const h3::SavedGame & b ) { return a.head.when > b.head.when; } );
    }

    /* as FAT keeps it. Without a clock at least the order is right */
    uint32_t timeNow()
    {
        const tm t = h2clockGet();
        uint32_t now = t.tm_year < 80 ? 0 : static_cast<uint32_t>( t.tm_year - 80 ) << 25 | static_cast<uint32_t>( t.tm_mon + 1 ) << 21 | static_cast<uint32_t>( t.tm_mday ) << 16
                                                | static_cast<uint32_t>( t.tm_hour ) << 11 | static_cast<uint32_t>( t.tm_min ) << 5 | static_cast<uint32_t>( t.tm_sec / 2 );
        /* one that is ahead by more than a day is from before the date was put back */
        const auto after = [&now]( const uint32_t when ) {
            if ( when >= now && when - now < 1u << 16 )
                now = when + 1;
        };
        after( playing.head.when );
        for ( int i = gameCount - 1; i >= 0; --i )
            after( games[i].head.when );
        return now;
    }

    /* first beside the old file: a card pulled out leaves one of the two. false: it is told why */
    FIL saving FRANK_PSRAM_BSS;
    bool saveGame( const char * name )
    {
        const uint64_t from = time_us_64();
        char path[80], part[80];
        savePath( name, path, sizeof path );
        snprintf( part, sizeof part, "%s/save.new", SAVES );
        f_mkdir( SAVES );
        screenCard( true );
        playing.head.when = timeNow();
        const char * why = "the card does not take it";
        bool ok = f_open( &saving, part, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            if ( !h3::worldCalm() ) {
                ok = false;
                why = "the hero is on his way";
            }
            ok = ok && h3::worldSave( playing.head.map, playing.head.when, []( const void * p, const uint32_t n ) {
                h3::alive();
                UINT done = 0;
                return f_write( &saving, p, n, &done ) == FR_OK && done == n;
            } );
            const uint32_t bytes = static_cast<uint32_t>( f_size( &saving ) );
            ok = f_close( &saving ) == FR_OK && ok;
            if ( ok ) {
                f_unlink( path );
                ok = f_rename( part, path ) == FR_OK;
                settingsSave(); /* the time, for the next start */
            }
            else
                f_unlink( part );
            printf( "h3: %s %s: %lu KB, %lu ms\n", path, ok ? "saved" : "NOT saved", bytes / 1024, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ) );
        }
        if ( !ok ) {
            char s[160];
            h3::said( s, sizeof s, 10, { name } );
            const size_t n = strlen( s );
            snprintf( s + n, sizeof s - n, "\n\n(%s)", why );
            say( s );
        }
        return ok;
    }

    /* what lies there, for as long as the right button is down */
    bool tipping;
    h3::Tip tip FRANK_PSRAM_BSS;
    void tipShow( const bool there )
    {
        if ( !there )
            return;
        const uint64_t from = time_us_64();
        tipping = h3::tipOpen( archives, tip, input.x, input.y );
        printf( "h3: the right button at %d,%d: %lu ms%s%s\n", input.x, input.y, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), tipping ? "" : ", ", tipping ? "" : h3::lastError );
    }
    /* a stack is divided in a window over whatever there is */
    bool splitting;
    void splitBegins()
    {
        if ( !h3::splitWanted() )
            return;
        const uint64_t from = time_us_64();
        splitting = h3::splitOpen( archives );
        printf( "h3: a stack is divided: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), splitting ? "" : ", ", splitting ? "" : h3::lastError );
    }
    void splitControl()
    {
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_LEFT || k == KEY_RIGHT )
                h3::splitKey( k == KEY_LEFT ? 'l' : 'r' );
            else if ( k == KEY_ENTER || k == 0x58 || k == KEY_ESC )
                h3::splitKey( k == KEY_ESC ? 27 : '\r' );
            else if ( k >= KEY_1 && k <= KEY_0 )
                h3::splitKey( static_cast<char>( k == KEY_0 ? '0' : '1' + k - KEY_1 ) );
            else if ( k == KEY_BACKSPACE )
                h3::splitKey( '\b' );
        }
        h3::splitMouse( input.x, input.y, input.click, input.held, input.wheel );
        if ( !h3::splitDone() )
            return;
        h3::splitClose();
        splitting = false;
    }
    /* a window about a stack, with what can be done with it */
    bool drilling;
    h3::Troop troop;
    void troopBegins()
    {
        new ( &tip ) h3::Tip();
        if ( !h3::troopWanted( troop, tip ) )
            return;
        drilling = h3::tipOpen( archives, tip, h3::GAME_W / 2, h3::GAME_H / 2 );
        if ( !drilling )
            printf( "h3: about a stack: %s\n", h3::lastError );
    }
    void troopControl()
    {
        inputPoll( false );
        h3::TipDo what = h3::tipMouse( input.x, input.y, input.click, input.held );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            what = k == KEY_ESC || k == KEY_ENTER || k == 0x58 ? h3::TIP_OKAY : k == KEY_D ? h3::TIP_DISMISS : k == KEY_U ? h3::TIP_BETTER : what;
        }
        if ( what == h3::TIP_NOTHING || !h3::tipMay( what ) )
            return;
        h3::tipClose();
        drilling = false;
        if ( what == h3::TIP_OKAY )
            return;
        const bool better = what == h3::TIP_BETTER;
        h3::troopQuestion( troop, better, question );
        if ( askNow( question ) == 0 && question.refusal )
            h3::troopDo( troop, better );
    }
    /* the rest of the game waits for the button; menu: as inputPoll() has it */
    void tipControl( const bool menu )
    {
        inputPoll( menu );
        input.keyCount = 0;
        if ( input.asks )
            return;
        h3::tipClose();
        tipping = false;
    }

    /* true: something is chosen */
    bool askInput( int & option )
    {
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_LEFT || k == KEY_RIGHT )
                h3::askKey( k == KEY_LEFT ? 'l' : 'r' );
            else if ( k == KEY_UP || k == KEY_DOWN )
                h3::askKey( k == KEY_UP ? 'u' : 'd' );
            else if ( k == KEY_ENTER || k == 0x58 || k == KEY_ESC )
                h3::askKey( k == KEY_ESC ? 27 : '\r' );
        }
        h3::askMouse( input.x, input.y, input.click, input.held, input.wheel );
        return h3::askDone( option );
    }

    /* a window over whatever there is has the board for itself, till step() says that it is done; the pointer is gone then */
    template <class Step, class Hint>
    void overAll( Step step, Hint hint )
    {
        asking = true;
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        for ( bool done = false; !done; ) {
            frank_crumb( 103, 0 );
            h3::alive();
            screenAlive();
            frank_console_poll( nullptr, nullptr );
            const uint64_t now = time_us_64();
            if ( tipping )
                tipControl( false );
            else {
                inputPoll( false );
                done = step();
                if ( !done && input.ask ) {
                    input.ask = false;
                    new ( &tip ) h3::Tip();
                    tipShow( hint( input.x, input.y, tip, archives ) );
                }
            }
            show();
            const uint32_t took = static_cast<uint32_t>( time_us_64() - now );
            if ( took < 8000 )
                sleep_us( 8000 - took );
        }
        input.click = false;
        input.keyCount = 0;
        cursor = nullptr;
        show();
    }

    int askNow( const h3::Ask & q )
    {
        h3::Sprite * const kept = cursor;
        const bool had = asking;
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        const bool ok = h3::askOpen( archives, q );
        printf( "h3: the game asks: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), ok ? "" : ", ", ok ? "" : h3::lastError );
        int option = std::max( q.options - 1, 0 );
        if ( ok ) {
            overAll( [&] { return askInput( option ); }, h3::askTip );
            h3::askClose();
        }
        else
            windowed( [&] { option = menuAsk( "", q.text, "Yes", q.refusal ? "No" : nullptr ) ? option : 0; } );
        asking = had;
        cursor = kept;
        return option;
    }

    /* the original's menu of what else there is on the map; a More */
    int moreNow()
    {
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        const bool ok = h3::moreOpen( archives, h3::world().now < h3::MOST_HEROES && !h3::world().hero().boat, h3::worldPast() );
        printf( "h3: the other menu: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), ok ? "" : ", ", ok ? "" : h3::lastError );
        int chosen = h3::MORE_BACK;
        if ( ok ) {
            overAll( [&] {
                for ( int i = 0; i < input.keyCount; ++i )
                    if ( const uint8_t k = input.keys[i]; k == KEY_ESC || k == KEY_ENTER || k == 0x58 )
                        h3::moreEnd();
                h3::moreMouse( input.x, input.y, input.click, input.held );
                chosen = h3::moreDone();
                return chosen >= 0;
            }, h3::moreTip );
            h3::moreClose();
        }
        asking = false;
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( !ok )
            fails();
        return chosen;
    }

    /* a list of scenarios or of games is on the screen, till something is chosen */
    h3::ScenarioDo listRun( const bool toSave )
    {
        h3::ScenarioDo to = h3::SCENARIO_STAY;
        uint64_t last = time_us_64();
        while ( to == h3::SCENARIO_STAY ) {
            frank_crumb( 101, 0 );
            h3::alive();
            screenAlive();
            frank_console_poll( nullptr, nullptr );
            const uint64_t now = time_us_64();
            if ( tipping ) {
                tipControl( true );
                last = now;
                show();
                sleep_us( 8000 );
                continue;
            }
            inputPoll( true );
            for ( int i = 0; i < input.keyCount; ++i ) {
                const uint8_t k = input.keys[i];
                const bool letter = k >= KEY_A && k <= KEY_Z, digit = k >= KEY_1 && k <= KEY_0, names = h3::scenarioNames(), types = toSave || names;
                switch ( k ) {
                case KEY_TAB:
                    if ( names )
                        h3::scenarioMove( 1 );
                    break;
                case KEY_UP:
                case KEY_DOWN:
                    h3::scenarioMove( k == KEY_UP ? -1 : 1 );
                    break;
                case KEY_PAGE_UP:
                case KEY_PAGE_DOWN:
                    h3::scenarioMove( k == KEY_PAGE_UP ? -17 : 17 );
                    break;
                case KEY_HOME:
                case KEY_END:
                    h3::scenarioMove( k == KEY_HOME ? -MAX_MAPS : MAX_MAPS );
                    break;
                case KEY_LEFT:
                case KEY_RIGHT:
                    h3::scenarioHarder( k == KEY_LEFT ? -1 : 1 );
                    break;
                case KEY_ENTER:
                case 0x58:
                    if ( names )
                        h3::scenarioAccept();
                    else if ( toSave ? h3::scenarioName()[0] != 0 : h3::scenarioReady() )
                        to = h3::SCENARIO_BEGIN;
                    break;
                case KEY_ESC:
                    to = h3::SCENARIO_BACK;
                    break;
                default:
                    if ( types && ( letter || digit || k == KEY_SPACE || k == KEY_MINUS || k == KEY_BACKSPACE ) ) {
                        const char * const s = h3::scenarioName();
                        const bool first = !s[0] || s[strlen( s ) - 1] == ' '; /* of a word */
                        h3::scenarioType( static_cast<char>( letter ? ( first ? 'A' : 'a' ) + k - KEY_A : k == KEY_0 ? '0' : digit ? '1' + k - KEY_1 : k == KEY_SPACE ? ' ' : k == KEY_MINUS ? '-' : 8 ) );
                    }
                    else if ( letter && !names )
                        h3::scenarioLetter( static_cast<char>( 'a' + k - KEY_A ) );
                    else if ( k == KEY_DELETE && !names )
                        to = h3::SCENARIO_DELETE;
                    break;
                }
            }
            h3::scenarioMouse( input.x, input.y, input.click, input.held, input.wheel );
            h3::scenarioStep( static_cast<uint32_t>( ( now - last ) / 1000 ) );
            last += ( now - last ) / 1000 * 1000;
            if ( input.ask && to == h3::SCENARIO_STAY ) {
                input.ask = false;
                new ( &tip ) h3::Tip();
                tipShow( h3::scenarioTip( input.x, input.y, tip, archives ) );
            }
            if ( const h3::ScenarioDo next = h3::scenarioNext(); to == h3::SCENARIO_STAY )
                to = next;
            show();
            const uint32_t took = static_cast<uint32_t>( time_us_64() - now );
            if ( took < 8000 )
                sleep_us( 8000 - took );
        }
        return to;
    }

    /* the list of games, to load one (the name is in wanted then) or to save this one; false: Back */
    bool chooseGame( const bool toSave, const bool over )
    {
        cursor = nullptr;
        if ( over )
            show();
        listSaves();
        if ( !toSave && !gameCount ) {
            if ( over )
                cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
            return false;
        }
        h3::SavedGame now = playing;
        now.head.day = h3::world().day;
        now.head.when = 0;
        const uint64_t from = time_us_64();
        const bool shown = toSave ? h3::saveOpen( archives, MAPS, games, gameCount, now ) : h3::savesOpen( archives, MAPS, games, gameCount, 0, over );
        printf( "h3: the list of %d games: %lu ms%s%s\n", gameCount, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), shown ? "" : ", ", shown ? "" : h3::lastError );
        bool chosen = false;
        if ( shown ) {
            showNew();
            for ( ;; ) {
                const h3::ScenarioDo to = listRun( toSave );
                const int at = h3::scenarioChosen();
                if ( to == h3::SCENARIO_DELETE ) {
                    char path[80];
                    if ( at < 0 || !sure( 688, { games[at].name } ) )
                        continue;
                    savePath( games[at].name, path, sizeof path );
                    f_unlink( path );
                    listSaves();
                    h3::scenarioCount( gameCount );
                    if ( gameCount || toSave )
                        continue;
                }
                if ( to != h3::SCENARIO_BEGIN )
                    break;
                snprintf( wanted, sizeof wanted, "%s", toSave ? h3::scenarioName() : games[at].name );
                for ( size_t n = strlen( wanted ); toSave && n && ( wanted[n - 1] == ' ' || wanted[n - 1] == '.' ); --n )
                    wanted[n - 1] = 0; /* FAT would leave them out */
                chosen = wanted[0] && ( !toSave || at < 0 || sure( 494, { wanted } ) );
                if ( chosen )
                    break;
            }
            cursor = nullptr;
            show(); /* without the pointer */
            h3::scenarioClose();
        }
        if ( over ) {
            h3::touchAll();
            showNew();
        }
        if ( !shown ) {
            if ( over )
                fails();
            else
                refuse( h3::lastError );
        }
        return chosen;
    }

    bool menuNew;
    void gameMenu()
    {
        menuNew = true;
        h3::prefs.hdmiThere = speakerHasHdmi();
        const int day = h3::world().day;
        char s[64];
        snprintf( s, sizeof s, "Month %d, Week %d, Day %d", day / 28 + 1, day / 7 % 4 + 1, day % 7 + 1 );
        cursor = nullptr;
        show();
        choosing = h3::optionsOpen( archives, s );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( !choosing )
            fails();
    }

    Leave menuControl()
    {
        inputPoll( true );
        bool back = false;
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k >= KEY_RIGHT && k <= KEY_UP )
                h3::optionsKey( ( k == KEY_RIGHT ) - ( k == KEY_LEFT ), ( k == KEY_DOWN ) - ( k == KEY_UP ), false );
            else if ( k == KEY_ENTER || k == 0x58 )
                h3::optionsKey( 0, 0, true );
            else if ( k == KEY_ESC )
                back = true;
        }
        static h3::Preferences had; /* as they are kept */
        if ( menuNew )
            had = h3::prefs;
        menuNew = false;
        h3::optionsMouse( input.x, input.y, input.click, input.held );
        if ( h3::prefs.hdmi != had.hdmi ) {
            speakerStart( h3::prefs.hdmi );
            had.hdmi = h3::prefs.hdmi;
            settingsSave();
        }
        const int what = back ? static_cast<int>( h3::OPTION_BACK ) : h3::optionsDone();
        if ( what < 0 )
            return STAY;
        if ( what == h3::OPTION_BOARD ) {
            windowed( [] { boardDialog(); } );
            menuNew = true; /* it has kept them */
            return STAY;
        }
        cursor = nullptr;
        choosing = false;
        h3::optionsClose();
        if ( memcmp( &had, &h3::prefs, sizeof had ) )
            settingsSave();
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        switch ( what ) {
        case h3::OPTION_LOAD:
            if ( chooseGame( false, true ) )
                return LOAD;
            if ( !gameCount )
                say( 686 );
            break;
        case h3::OPTION_SAVE:
            if ( !h3::worldCalm() )
                say( 10, { playing.name } );
            else if ( chooseGame( true, true ) && saveGame( wanted ) ) {
                strcpy( playing.name, wanted );
                char s[96];
                h3::said( s, sizeof s, 351, { wanted } );
                h3::screenHint( s );
            }
            break;
        case h3::OPTION_RESTART:
            if ( sure( 68 ) )
                return RESTART;
            break;
        case h3::OPTION_MENU:
        case h3::OPTION_QUIT:
            if ( sure( what == h3::OPTION_MENU ? 579 : 70 ) )
                return what == h3::OPTION_MENU ? MAIN_MENU : QUIT;
            break;
        default:
            break;
        }
        return STAY;
    }

    char playedMap[120]; /* the file */
    void scenario()
    {
        static h3::SavedGame now FRANK_PSRAM_BSS;
        now = playing;
        now.head.day = h3::world().day;
        now.head.when = 0;
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        const bool shown = h3::scenarioInfo( archives, MAPS, playedMap, now, h3::worldCame() );
        printf( "h3: the scenario: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), shown ? "" : ", ", shown ? "" : h3::lastError );
        if ( shown ) {
            showNew();
            while ( listRun( false ) != h3::SCENARIO_BACK )
                ;
            cursor = nullptr;
            show();
            h3::scenarioClose();
        }
        h3::touchAll();
        showNew();
        if ( !shown )
            fails();
    }

    void chooseHero( const int number )
    {
        h3::worldSelect( number );
        h3::panelChoose( -1 );
        h3::viewHero();
    }

    /* the hero's screen, or a level's window: both in the map's palette */
    void overMap( bool & on, const bool ok, const char * what, const uint64_t from )
    {
        on = ok;
        printf( "h3: %s: %lu ms%s%s\n", what, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), ok ? "" : ", ", ok ? "" : h3::lastError );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( !ok )
            fails();
    }

    void heroWindow( const int number )
    {
        if ( number == h3::MOST_HEROES )
            return;
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        overMap( inHero, h3::heroOpen( archives, number ), "the hero's screen", from );
    }

    /* ---- the screens about the kingdom ---- */
    void openRealm( const Realm which, const int taverns = 0 )
    {
        static const char * const names[] = { "", "Kingdom overview", "Quest log", "Puzzle map", "Thieves' guild" };
        cursor = nullptr;
        if ( which == REALM_KINGDOM )
            returns = false;
        show();
        const uint64_t from = time_us_64();
        const bool ok = which == REALM_KINGDOM ? h3::kingdomOpen( archives )
                        : which == REALM_QUESTS ? h3::questsOpen( archives )
                        : which == REALM_PUZZLE ? h3::puzzleOpen( archives )
                                                : h3::thievesOpen( archives, taverns );
        printf( "h3: %s: %lu ms, cache %lu KB%s%s\n", names[which], static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), h3::cacheSize() / 1024, ok ? "" : ", ", ok ? "" : h3::lastError );
        ruling = ok ? which : NO_REALM;
        h3::touchAll();
        showNew();
        if ( !ok )
            fails();
    }

    /* what an artifact has to say, and to ask */
    void dollTalk()
    {
        if ( !h3::dollSays( question ) )
            return;
        const bool yes = askNow( question ) == 0;
        if ( question.refusal ) {
            h3::dollAnswer( yes );
            h3::touchAll();
        }
    }

    void realmControl( const uint32_t ms )
    {
        inputPoll( false );
        const Realm is = ruling;
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            const int by = k == KEY_UP ? -1 : k == KEY_DOWN ? 1 : k == KEY_PAGE_UP ? -4 : k == KEY_PAGE_DOWN ? 4 : k == KEY_HOME ? -99 : k == KEY_END ? 99 : 0;
            if ( k == KEY_ESC || k == KEY_ENTER || k == 0x58 )
                is == REALM_KINGDOM ? h3::kingdomEnd() : is == REALM_QUESTS ? h3::questsEnd() : is == REALM_PUZZLE ? h3::puzzleEnd() : h3::thievesEnd();
            else if ( by && is == REALM_KINGDOM )
                h3::kingdomMove( by );
            else if ( by && is == REALM_QUESTS )
                h3::questsMove( by );
            else if ( is == REALM_KINGDOM && ( k == KEY_TAB || k == KEY_LEFT || k == KEY_RIGHT ) )
                h3::kingdomTab( -1 );
        }
        bool done;
        int number = 0, x = 0, y = 0, z = -1;
        h3::KingdomTo to = h3::KINGDOM_MAP;
        switch ( is ) {
        case REALM_KINGDOM: {
            h3::kingdomMouse( input.x, input.y, input.click, input.held, input.wheel );
            if ( h3::kingdomSays( question ) )
                askNow( question );
            dollTalk();
            done = h3::kingdomDone( to, number );
            break;
        }
        case REALM_QUESTS:
            h3::questsMouse( input.x, input.y, input.click, input.held, input.wheel );
            done = h3::questsDone( x, y, z );
            break;
        case REALM_PUZZLE:
            h3::puzzleMouse( input.x, input.y, input.click, input.held );
            h3::puzzleStep( ms );
            done = h3::puzzleDone();
            break;
        default:
            h3::thievesMouse( input.x, input.y, input.click, input.held );
            done = h3::thievesDone();
            break;
        }
        if ( !done )
            return;
        cursor = nullptr;
        ruling = NO_REALM;
        is == REALM_KINGDOM ? h3::kingdomClose() : is == REALM_QUESTS ? h3::questsClose() : is == REALM_PUZZLE ? h3::puzzleClose() : h3::thievesClose();
        if ( z >= 0 )
            h3::viewSet( x * 32 - 297, y * 32 - 273, z );
        h3::touchAll();
        showNew();
        if ( to == h3::KINGDOM_HERO )
            heroWindow( number );
        else if ( to == h3::KINGDOM_TOWN )
            enterTown( number );
        if ( is == REALM_KINGDOM )
            returns = to == h3::KINGDOM_HERO ? inHero : to == h3::KINGDOM_TOWN && inTown >= 0;
    }

    /* MAIN_MENU: the player has nothing left */
    Leave heroControl()
    {
        inputPoll( false );
        bool done = false, dismiss = false;
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            done |= k == KEY_ESC || k == KEY_ENTER || k == 0x58;
            dismiss |= k == KEY_D;
            if ( k == KEY_UP || k == KEY_DOWN || k == KEY_H )
                h3::heroNext( k == KEY_UP ? -1 : 1 );
        }
        h3::heroMouse( input.x, input.y, input.click, input.held );
        if ( h3::heroSays( question ) )
            askNow( question );
        dollTalk();
        const int who = h3::heroShown();
        if ( ( h3::heroDismissed() || dismiss ) && h3::worldMayDismiss() )
            dismiss = done = sure( 23 );
        else
            dismiss = false;
        if ( !done && !h3::heroDone() )
            return STAY;
        cursor = nullptr;
        inHero = false;
        h3::heroClose();
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( inTown >= 0 ) { /* it was over the town: the map, its chosen hero and the way back stay */
            if ( dismiss )
                h3::worldDismiss( who );
            h3::townAnew();
            return STAY;
        }
        const bool from = returns;
        returns = false;
        if ( who != h3::world().now && !from )
            chooseHero( who );
        if ( dismiss && h3::worldDismiss( who ) )
            h3::panelChoose( -1 );
        if ( from )
            openRealm( REALM_KINGDOM );
        return STAY;
    }

    void newLevel( const h3::Rise & r )
    {
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        overMap( rising, h3::levelOpen( archives, r ), "a new level", from );
        if ( !rising )
            h3::worldRose( 0 );
    }

    void levelControl()
    {
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_LEFT || k == KEY_RIGHT )
                h3::levelKey( k == KEY_LEFT ? 'l' : 'r' );
            else if ( k == KEY_ENTER || k == 0x58 )
                h3::levelKey( '\r' );
        }
        h3::levelMouse( input.x, input.y, input.click, input.held );
        int choice;
        if ( !h3::levelDone( choice ) )
            return;
        cursor = nullptr;
        rising = false;
        h3::levelClose();
        h3::worldRose( choice );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
    }

    /* a place on the map says something, or asks */
    void placeAsks( const h3::Ask & q )
    {
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        overMap( asking, h3::askOpen( archives, q ), "a place asks", from );
        if ( !asking )
            h3::worldAnswer( std::max( q.options - 1, 0 ) );
    }

    void askControl()
    {
        inputPoll( false );
        int option;
        if ( !askInput( option ) )
            return;
        cursor = nullptr;
        asking = false;
        h3::askClose();
        h3::worldAnswer( option );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
    }

    /* a place on the map with a window of its own */
    void placeOpens( const h3::Stall & s )
    {
        if ( s.kind == h3::STALL_THIEVES || s.kind == h3::STALL_PUZZLE )
            return openRealm( s.kind == h3::STALL_PUZZLE ? REALM_PUZZLE : REALM_THIEVES, h3::DEN_KNOWS );
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        overMap( dealing, h3::stallOpen( archives, s ), s.name, from );
    }

    void stallControl()
    {
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_LEFT || k == KEY_RIGHT )
                h3::stallKey( k == KEY_LEFT ? 'l' : 'r' );
            else if ( k == KEY_ENTER || k == 0x58 || k == KEY_ESC )
                h3::stallKey( k == KEY_ESC ? 27 : '\r' );
        }
        h3::stallMouse( input.x, input.y, input.click, input.held, input.wheel );
        if ( h3::stallSays( question ) )
            askNow( question );
        if ( h3::stallThieves() )
            return openRealm( REALM_THIEVES, h3::worldTaverns() );
        dollTalk();
        if ( !h3::stallDone() )
            return;
        cursor = nullptr;
        dealing = false;
        h3::stallClose();
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
    }

    /* a hero came to another one of the player's, or both are in a town */
    void meet( const int who, const int other )
    {
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        meeting = h3::meetOpen( archives, who, other );
        printf( "h3: two heroes meet: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), meeting ? "" : ", ", meeting ? "" : h3::lastError );
        h3::touchAll();
        showNew();
        if ( !meeting )
            fails();
    }

    void enterGuild()
    {
        const h3::Town & t = h3::worldTown( inTown );
        const h3::World & w = h3::world();
        int who = h3::worldVisitor( t );
        if ( who < 0 || w.list[who].book )
            who = h3::worldKeeper( t );
        if ( who >= 0 && !w.list[who].book ) {
            const bool never = h3::worldNoMagic( w.list[who] );
            const int line = never ? 737 : w.have[h3::GOLD] < h3::BOOK_COST ? 214 : 215;
            memset( &question, 0, sizeof question );
            h3::said( question.text, sizeof question.text, line );
            if ( !never )
                h3::askShow( question, h3::ASK_ART, 0, "" );
            if ( line == 215 )
                h3::askOr( question );
            if ( askNow( question ) == 0 && line == 215 )
                h3::worldBuyBook( who );
        }
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        inGuild = h3::guildOpen( archives, inTown );
        printf( "h3: the guild of magic: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), inGuild ? "" : ", ", inGuild ? "" : h3::lastError );
        h3::touchAll();
        showNew();
        if ( !inGuild )
            fails();
    }

    void guildControl()
    {
        inputPoll( false );
        bool done = false;
        for ( int i = 0; i < input.keyCount; ++i )
            done |= input.keys[i] == KEY_ESC || input.keys[i] == KEY_ENTER || input.keys[i] == 0x58;
        h3::guildMouse( input.x, input.y, input.click, input.held );
        if ( h3::guildSays( question ) )
            askNow( question );
        if ( !done && !h3::guildDone() )
            return;
        cursor = nullptr;
        inGuild = false;
        h3::guildClose();
        showNew();
    }

    void openBook()
    {
        const h3::Hero & h = h3::world().hero();
        if ( !h.book )
            return;
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        reading = h3::bookOpen( archives, fighting ? &h3::battleFight() : nullptr );
        printf( "h3: the book of spells: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), reading ? "" : ", ", reading ? "" : h3::lastError );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( !reading )
            fails();
    }

    /* the world from above; spell: with what it shows, -1 */
    void openAtlas( const int spell )
    {
        cursor = nullptr;
        show();
        const uint64_t from = time_us_64();
        overMap( viewing, h3::atlasOpen( archives, spell ), "the world from above", from );
    }

    void atlasControl( const uint32_t ms )
    {
        static uint32_t rest;
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_ESC || k == KEY_ENTER || k == 0x58 || k == KEY_V )
                h3::atlasEnd();
            else if ( k == KEY_U )
                h3::atlasLevel();
            else if ( k == KEY_1 || k == KEY_1 + 1 || k == KEY_1 + 3 )
                h3::atlasZoom( k == KEY_1 ? 0 : k == KEY_1 + 1 ? 1 : 2 );
        }
        const int dx = ( input.arrows & 2 || input.x > h3::GAME_W - 5 ) - ( input.arrows & 1 || input.x < 4 );
        const int dy = ( input.arrows & 8 || input.y > h3::GAME_H - 5 ) - ( input.arrows & 4 || input.y < 4 );
        rest = dx || dy ? rest + ms : 40;
        if ( const int n = static_cast<int>( rest / 40 ) ) {
            rest %= 40;
            if ( dx || dy )
                h3::atlasMove( dx * n, dy * n );
        }
        h3::atlasMouse( input.x, input.y, input.click, input.held, input.wheel );
        if ( !h3::atlasDone() )
            return;
        cursor = nullptr;
        viewing = false;
        const bool puzzle = h3::atlasPuzzle();
        h3::atlasClose();
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( puzzle )
            openRealm( REALM_PUZZLE );
    }

    int gateFrom = -1; /* the town whose Castle Gate it is */
    void openGate( const int from ) /* out of the town, over the map */
    {
        leaveTown();
        cursor = nullptr;
        show();
        const uint64_t us = time_us_64();
        overMap( gating, h3::gateOpen( archives, from ), "the castle gates", us );
        gateFrom = gating ? from : -1;
        if ( !gating )
            enterTown( from );
    }
    void gateControl()
    {
        inputPoll( false );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_UP || k == KEY_DOWN )
                h3::gateMove( k == KEY_UP ? -1 : 1 );
            else if ( k == KEY_ENTER || k == 0x58 || k == KEY_ESC )
                h3::gateEnd( k != KEY_ESC );
        }
        h3::gateMouse( input.x, input.y, input.click, input.held, input.wheel );
        int town;
        if ( !h3::gateDone( town ) )
            return;
        cursor = nullptr;
        gating = false;
        h3::gateClose();
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" );
        if ( gateFrom >= 0 ) {
            const int from = gateFrom;
            gateFrom = -1;
            if ( town < 0 || !h3::worldGate( from, town ) )
                enterTown( from );
        }
        else if ( town >= 0 )
            h3::worldPortal( town );
    }

    /* the hero casts a spell from the book on the map */
    void castOnMap( const int spell )
    {
        switch ( h3::worldCast( spell ) ) {
        case h3::CAST_AIM:
            aiming = spell;
            h3::viewHero();
            break;
        case h3::CAST_TOWN: {
            cursor = nullptr;
            show();
            const uint64_t from = time_us_64();
            overMap( gating, h3::gateOpen( archives ), "the towns to go to", from );
            break;
        }
        case h3::CAST_VIEW:
            openAtlas( spell );
            break;
        default:
            break;
        }
    }

    void bookControl()
    {
        inputPoll( false );
        bool done = false;
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            done |= k == KEY_ESC || k == KEY_ENTER || k == 0x58 || k == KEY_C;
            if ( k == KEY_LEFT || k == KEY_RIGHT )
                h3::bookTurn( k == KEY_LEFT ? -1 : 1 );
            else if ( k == KEY_UP || k == KEY_DOWN )
                h3::bookSchool( k == KEY_UP ? -1 : 1 );
        }
        h3::bookMouse( input.x, input.y, input.click, input.wheel );
        if ( h3::bookSays( question ) )
            askNow( question );
        if ( !done && !h3::bookDone() )
            return;
        cursor = nullptr;
        reading = false;
        const int spell = done ? -1 : h3::bookChosen();
        h3::bookClose();
        cursor = h3::spriteLoad( archives.sprites, onField() ? "crcombat.def" : "cradvntr.def" );
        if ( fighting && spell >= 0 )
            h3::battleCast( spell );
        else if ( spell >= 0 )
            castOnMap( spell );
    }

    void fight( const h3::Battle & b )
    {
        if ( h3::worldSeveral() && b.mine && !b.both ) /* another person than the one before the board may be meant */
            say( 14, { h3::worldPersonName( h3::world().player ) } );
        cursor = nullptr;
        show();
        h3::cuesStep( h3::prefs.quick && !b.both ? h3::CUE_QUICK : h3::CUE_BATTLE );
        const uint64_t from = time_us_64();
        fighting = h3::battleOpen( archives, b );
        printf( "h3: a%s battle with %s: %lu ms, cache %lu KB, memory left %lu KB%s%s\n", h3::battleQuick() ? " quick" : "", b.name, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), h3::cacheSize() / 1024,
                static_cast<uint32_t>( frank_psram_free() / 1024 ), fighting ? "" : ", ", fighting ? "" : h3::lastError );
        h3::touchAll();
        showNew();
        if ( fighting )
            return;
        fails();
        h3::worldFought( h3::BATTLE_FLED, b.army[b.mine], b.army[!b.mine], 0 );
    }

    /* ---- codes ---- */
    struct
    {
        bool on;
        char s[44];
        uint64_t till; /* the answer in a town or a battle is seen, 0: there is none */
    } typed;

    void typeEnd()
    {
        typed.on = false;
        typed.till = 0;
        h3::typeLine( "" );
    }
    /* the pointer's tile; false: it is beside the map */
    bool typeTile( int & x, int & y )
    {
        return !fighting && inTown < 0 && h3::tileAt( input.x, input.y, x, y );
    }
    void typeDone()
    {
        const int town = inTown;
        typeEnd();
        if ( !typed.s[0] )
            return;
        int x = -1, y = -1;
        if ( !typeTile( x, y ) )
            x = y = -1;
        const h3::Cheat did = h3::worldCheat( typed.s, town >= 0 ? town : h3::panelChosen(), x, y );
        printf( "h3: the code %s: %s\n", typed.s, did == h3::CHEAT_BATTLE ? "for a battle" : h3::world().message );
        const char * answer = h3::world().message;
        if ( did == h3::CHEAT_BATTLE ) {
            answer = fighting && h3::battleCheat() ? "" : "This is for a battle, when it is your turn";
            if ( !answer[0] )
                h3::worldCheats();
        }
        else if ( town >= 0 && did == h3::CHEAT_DONE )
            enterTown( town ); /* all of it is drawn anew */
        else if ( town < 0 && !fighting && did == h3::CHEAT_DONE )
            h3::touchAll();
        if ( answer[0] && ( did == h3::CHEAT_BATTLE || town >= 0 || fighting ) ) { /* the map shows the message itself */
            h3::typeLine( answer );
            typed.till = time_us_64() + 4000000;
        }
    }
    /* after inputPoll(): while a code is typed the keys and the clicks are not for the game */
    void typeKeys( const bool may )
    {
        if ( typed.till && time_us_64() > typed.till )
            typeEnd();
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( !typed.on ) {
                if ( k != KEY_TAB || !may || h3::worldSeveral() )
                    continue;
                typeEnd();
                typed.on = true;
                typed.s[0] = 0;
                input.keyCount = i; /* those before it are the game's */
                input.click = false;
                break;
            }
            const size_t n = strlen( typed.s );
            const char c = static_cast<char>( k >= KEY_A && k <= KEY_Z ? 'a' + k - KEY_A : k == KEY_0 ? '0' : k >= KEY_1 && k < KEY_0 ? '1' + k - KEY_1 : k == KEY_SPACE ? ' ' : 0 );
            if ( k == KEY_ESC || k == KEY_TAB )
                typeEnd();
            else if ( k == KEY_ENTER || k == 0x58 )
                typeDone();
            else if ( k == KEY_BACKSPACE && n )
                typed.s[n - 1] = 0;
            else if ( c && n + 1 < sizeof typed.s && ( n || c != ' ' ) ) {
                typed.s[n] = c;
                typed.s[n + 1] = 0;
            }
            if ( !typed.on ) { /* the rest is not for the game either */
                input.keyCount = 0;
                input.click = false;
                return;
            }
        }
        if ( !typed.on )
            return;
        if ( input.click )
            typeEnd();
        else {
            char s[80];
            int x, y;
            if ( typeTile( x, y ) )
                snprintf( s, sizeof s, "> %s_   (%d, %d)", typed.s, x, y );
            else
                snprintf( s, sizeof s, "> %s_", typed.s );
            h3::typeLine( s );
        }
        input.keyCount = 0;
        input.click = false;
    }

    Leave battleControl( const uint32_t ms )
    {
        inputPoll( false );
        typeKeys( !h3::battleQuick() && h3::battleWaits() && !h3::battleFight().arranging ); /* the tactics have buttons in the line's place */
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_W )
                h3::battleKey( 'w' );
            else if ( k == KEY_D || k == KEY_SPACE )
                h3::battleKey( 'd' );
            else if ( k == KEY_A )
                h3::battleKey( 'a' );
            else if ( k == KEY_R )
                h3::battleKey( 'r' );
            else if ( k == KEY_S )
                h3::battleKey( 's' );
            else if ( k == KEY_C )
                h3::battleKey( 'c' );
            else if ( k == KEY_N )
                h3::battleKey( 'n' );
            else if ( k == KEY_F )
                h3::battleKey( 'f' );
            else if ( k == KEY_ENTER || k == KEY_ESC || k == 0x58 )
                h3::battleKey( k == KEY_ESC ? 27 : '\r' );
        }
        h3::battleMouse( input.x, input.y, input.click, input.held );
        const char * text;
        if ( h3::battleSays( text ) )
            say( text );
        if ( new ( &tip ) h3::Tip(); h3::battleAbout( tip ) ) {
            const uint64_t from = time_us_64();
            drilling = h3::tipOpen( archives, tip, h3::GAME_W / 2, h3::GAME_H / 2 );
            printf( "h3: about a stack: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ), drilling ? "" : ", ", drilling ? "" : h3::lastError );
            return STAY;
        }
        if ( h3::battleAsks( text ) ) {
            memset( &question, 0, sizeof question );
            snprintf( question.text, sizeof question.text, "%s", text );
            h3::askOr( question );
            h3::battleAnswer( askNow( question ) == 0 );
        }
        if ( h3::battleBook() ) {
            openBook();
            return STAY;
        }
        h3::battleStep( ms );
        h3::Outcome how, theirHow;
        static h3::Force mine[h3::ARMY], theirs[h3::ARMY];
        int experience;
        if ( !h3::battleDone( how, theirHow, mine, theirs, experience ) )
            return STAY;
        cursor = nullptr;
        fighting = false;
        const uint8_t * learnt;
        const int spells = h3::battleLearnt( learnt );
        h3::worldSide( h3::battleSide() );
        h3::worldMana( h3::battleMana(), h3::battleMana( true ), learnt, spells );
        h3::worldMachines( h3::battleMachines() );
        h3::battleClose();
        h3::worldFought( how, mine, theirs, experience, theirHow );
        h3::panelChoose( -1 );
        h3::viewHero();
        h3::touchAll();
        showNew();
        while ( h3::battleAfter( question ) )
            askNow( question );
        return STAY;
    }

    /* ---- the end of a game ---- */
    struct
    {
        bool won, ofCampaign, cheated;
        h3::Result result;
        char land[48];
    } outcome;
    h3::Scores scores FRANK_PSRAM_BSS, triumphs FRANK_PSRAM_BSS; /* triumphs: the campaigns' */

    void readScores( h3::Scores & scores, const char * const name )
    {
        static FIL f FRANK_PSRAM_BSS;
        UINT n = 0;
        memset( &scores, 0, sizeof scores );
        if ( card && f_open( &f, name, FA_READ ) == FR_OK ) {
            if ( f_read( &f, &scores, sizeof scores, &n ) != FR_OK || n != sizeof scores )
                scores.magic = 0;
            f_close( &f );
        }
        if ( !scores.right() )
            scores.clear();
        for ( h3::Score & s : scores.row ) /* whatever is in the file, the texts end */
            s.player[sizeof s.player - 1] = s.land[sizeof s.land - 1] = 0;
        scores.last[sizeof scores.last - 1] = 0;
    }
    void readScores()
    {
        readScores( scores, SCORES );
        readScores( triumphs, TRIUMPHS );
    }
    void writeScores( const bool ofCampaigns )
    {
        static FIL f FRANK_PSRAM_BSS;
        UINT n = 0;
        const h3::Scores & scores = ofCampaigns ? triumphs : ::scores;
        screenCard( true );
        bool ok = f_open( &f, ofCampaigns ? TRIUMPHS : SCORES, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = f_write( &f, &scores, sizeof scores, &n ) == FR_OK && n == sizeof scores;
            ok = f_close( &f ) == FR_OK && ok;
        }
        printf( "h3: %d high scores %s\n", static_cast<int>( scores.count ), ok ? "saved" : "NOT saved" );
    }

    /* the ending or the table is on the screen, till something is chosen there */
    h3::ScoresDo scoresRun()
    {
        h3::ScoresDo to = h3::SCORES_STAY;
        uint64_t last = time_us_64(), second = last;
        uint32_t frames = 0, worst = 0;
        while ( to == h3::SCORES_STAY ) {
            frank_crumb( 102, 0 );
            h3::alive();
            screenAlive();
            frank_console_poll( nullptr, nullptr );
            const uint64_t now = time_us_64();
            inputPoll( true );
            for ( int i = 0; i < input.keyCount; ++i ) {
                const uint8_t k = input.keys[i];
                const bool letter = k >= KEY_A && k <= KEY_Z, digit = k >= KEY_1 && k <= KEY_0;
                const char * const s = h3::scoresName();
                const bool first = !s[0] || s[strlen( s ) - 1] == ' '; /* of a word */
                if ( letter || digit || k == KEY_SPACE || k == KEY_MINUS || k == KEY_BACKSPACE )
                    h3::scoresKey( static_cast<char>( letter ? ( first ? 'A' : 'a' ) + k - KEY_A : k == KEY_0 ? '0' : digit ? '1' + k - KEY_1 : k == KEY_SPACE ? ' ' : k == KEY_MINUS ? '-' : 8 ) );
                else if ( k == KEY_ENTER || k == 0x58 || k == KEY_ESC )
                    h3::scoresKey( k == KEY_ESC ? 27 : 13 );
            }
            h3::scoresMouse( input.x, input.y, input.click, input.held );
            h3::scoresStep( static_cast<uint32_t>( ( now - last ) / 1000 ) );
            last += ( now - last ) / 1000 * 1000;
            to = h3::scoresNext();
            show();
            const uint32_t took = static_cast<uint32_t>( time_us_64() - now );
            worst = std::max( worst, took );
            ++frames;
            if ( now - second > 5000000 ) {
                printf( "h3: the end of a game: %lu turns in 5 s, the longest %lu ms\n", frames, worst / 1000 );
                frames = worst = 0;
                second = now;
            }
            if ( took < 8000 )
                sleep_us( 8000 - took );
        }
        return to;
    }

    /* no other screen is there. highlighted: a row, -1 none */
    void showScores( const int highlighted, const bool ofCampaigns = false )
    {
        figures = false;
        inTown = -1;
        cursor = nullptr;
        const uint64_t from = time_us_64();
        if ( !h3::scoresOpen( archives, scores, triumphs, highlighted, ofCampaigns ) ) {
            refuse( h3::lastError );
            return;
        }
        showNew();
        h3::musicPlay( "MainMenu" );
        printf( "h3: the high scores: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ) );
        while ( scoresRun() == h3::SCORES_RESET ) {
            if ( !sure( 667 ) )
                continue;
            const bool campaigns = h3::scoresCampaigns();
            ( campaigns ? triumphs : scores ).clear();
            writeScores( campaigns );
            h3::scoresTouch();
        }
        cursor = nullptr;
        show();
        h3::scoresClose();
    }

    /* the film, the name, the table */
    void theEnd()
    {
        readScores();
        figures = false;
        cursor = nullptr;
        h3::musicPlay( outcome.won ? "Win Scenario" : outcome.ofCampaign ? "Lose Campain" : "UltimateLose", outcome.won );
        const uint64_t from = time_us_64();
        if ( !h3::endingOpen( archives, FILMS, outcome.won, outcome.result, scores.last[0] ? scores.last : "Player" ) ) {
            printf( "h3: no film of the end: %s\n", h3::lastError ? h3::lastError : "?" );
            return;
        }
        showNew();
        printf( "h3: %s, %d days, %d points: %lu ms\n", outcome.won ? "won" : "lost", outcome.result.days, outcome.result.points,
                static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ) );
        const bool named = scoresRun() == h3::SCORES_NAMED;
        h3::Score s = {};
        snprintf( s.player, sizeof s.player, "%s", h3::scoresName() );
        cursor = nullptr;
        show();
        h3::scoresClose();
        if ( outcome.cheated )
            printf( "h3: codes were used: not for the high scores\n" );
        if ( !named || outcome.cheated )
            return;
        snprintf( s.land, sizeof s.land, "%s", outcome.land );
        s.days = static_cast<uint16_t>( std::min( outcome.result.days, 9999 ) );
        s.points = static_cast<uint16_t>( outcome.result.points );
        s.when = timeNow();
        if ( strcmp( scores.last, s.player ) ) {
            snprintf( scores.last, sizeof scores.last, "%s", s.player );
            if ( outcome.ofCampaign )
                writeScores( false );
        }
        const int at = ( outcome.ofCampaign ? triumphs : scores ).add( s );
        writeScores( outcome.ofCampaign );
        showScores( at, outcome.ofCampaign );
    }

    void meetControl()
    {
        inputPoll( false );
        bool done = false;
        for ( int i = 0; i < input.keyCount; ++i )
            done |= input.keys[i] == KEY_ESC || input.keys[i] == KEY_ENTER || input.keys[i] == 0x58;
        h3::meetMouse( input.x, input.y, input.click, input.held );
        dollTalk();
        if ( !done && !h3::meetDone() )
            return;
        cursor = nullptr;
        meeting = false;
        h3::meetClose();
        if ( inTown >= 0 )
            h3::townAnew();
        showNew();
    }

    /* a button of the panel, or its key */
    Leave key( uint8_t k );
    Leave press( const int item )
    {
        if ( !h3::panelWorks( item ) || ( h3::world().hero().walking && item != h3::PANEL_SYSTEM ) )
            return STAY;
        switch ( item ) {
        case h3::PANEL_KINGDOM:
            openRealm( REALM_KINGDOM );
            break;
        case h3::PANEL_LEVEL:
            h3::viewSet( h3::viewX(), h3::viewY(), !h3::viewZ() );
            break;
        case h3::PANEL_QUESTS:
            openRealm( REALM_QUESTS );
            break;
        case h3::PANEL_SLEEP:
            h3::worldSleep( !h3::world().hero().sleeps );
            break;
        case h3::PANEL_MOVE:
            h3::worldGo();
            break;
        case h3::PANEL_SPELLS:
            openBook();
            break;
        case h3::PANEL_SCENARIO:
            switch ( moreNow() ) {
            case h3::MORE_WORLD:
                return key( KEY_V );
            case h3::MORE_PUZZLE:
                return key( KEY_P );
            case h3::MORE_DIG:
                return key( KEY_D );
            case h3::MORE_SCENARIO:
                scenario();
                break;
            case h3::MORE_REPLAY:
                h3::worldReplay();
                break;
            default:
                break;
            }
            break;
        case h3::PANEL_SYSTEM:
            return gameMenu(), STAY;
        case h3::PANEL_NEXT:
            chooseHero( h3::worldNext() );
            break;
        case h3::PANEL_HERO_UP:
        case h3::PANEL_HERO_DOWN:
            h3::panelScroll( item == h3::PANEL_HERO_UP ? -1 : 1, true );
            break;
        case h3::PANEL_END:
            if ( h3::prefs.reminder && h3::worldNext() >= 0 && !sure( 56 ) )
                break;
            h3::worldEndTurn();
            dayBegan = true;
            break;
        case h3::PANEL_TOWN_UP:
        case h3::PANEL_TOWN_DOWN:
            h3::panelScroll( item == h3::PANEL_TOWN_UP ? -1 : 1, false );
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
            return gameMenu(), STAY;
        case KEY_E:
            return press( h3::PANEL_END );
        case KEY_H:
            return press( h3::PANEL_NEXT );
        case KEY_C:
            return press( h3::PANEL_SPELLS );
        case KEY_U:
            return press( h3::PANEL_LEVEL );
        case KEY_Z:
            return press( h3::PANEL_SLEEP );
        case KEY_ENTER:
        case 0x58:
            return press( h3::PANEL_MOVE );
        case KEY_SPACE: /* the town the hero stands in */
            for ( int i = 0; i < h3::worldTowns(); ++i )
                if ( h3::worldPlays() && !h3::world().hero().walking && h3::world().now < h3::MOST_HEROES && h3::worldVisitor( h3::worldTown( i ) ) == h3::world().now )
                    h3::worldEnter( i );
            break;
        case KEY_D:
            h3::worldDig();
            break;
        case KEY_V:
            if ( h3::worldPlays() && h3::worldCalm() )
                openAtlas( -1 );
            break;
        case KEY_K:
            return press( h3::PANEL_KINGDOM );
        case KEY_Q:
            return press( h3::PANEL_QUESTS );
        case KEY_P:
            if ( h3::worldPlays() && h3::worldCalm() )
                openRealm( REALM_PUZZLE );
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
            if ( h3::worldPlays() )
                h3::worldClick( x, y, h3::viewZ() );
            return;
        }
        const int item = h3::panelAt( input.x, input.y );
        if ( item == h3::PANEL_BOX && h3::panelNewsEnd() )
            return;
        if ( item < 0 || ( h3::world().hero().walking && item != h3::PANEL_SYSTEM ) )
            return;
        if ( item < h3::PANEL_BUTTONS )
            armed = item, h3::buttonSound();
        else if ( ( item >= h3::PANEL_HERO && item < h3::PANEL_TOWN ) || ( item == h3::PANEL_BOX && h3::panelChosen() < 0 ) ) {
            const int number = item == h3::PANEL_BOX ? h3::world().now : item - h3::PANEL_HERO;
            if ( h3::panelChosen() < 0 && number == h3::world().now ) /* once chooses, again shows */
                heroWindow( number );
            else
                chooseHero( number );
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
        const int state = ( w.now * 2 + h3::viewZ() ) * 2 + w.hero().sleeps;
        if ( x == wasX && y == wasY && item == wasItem && state == wasState && w.hero().walking == wasWalking && w.day == wasDay )
            return;
        wasX = x;
        wasY = y;
        wasItem = item;
        wasState = state;
        wasWalking = w.hero().walking;
        wasDay = w.day;
        char s[96] = "";
        if ( x >= 0 && !w.hero().walking )
            h3::worldName( x, y, h3::viewZ(), s, sizeof s );
        else if ( item >= 0 && !w.hero().walking )
            h3::panelHint( item, s, sizeof s );
        h3::screenHint( s );
    }

    void townControl()
    {
        inputPoll( false );
        typeKeys( true );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_ESC )
                h3::townBack();
            else if ( k == KEY_ENTER || k == 0x58 )
                h3::townEnter();
            else if ( k == KEY_T )
                h3::townTavern();
            else if ( k == KEY_B )
                h3::townMarket();
            else if ( k == KEY_G )
                h3::townGuild();
            else if ( k == KEY_S )
                h3::townSmith();
            else if ( k == KEY_H )
                h3::townHarbour();
            else if ( k == KEY_F || k == KEY_F12 )
                figures = !figures;
        }
        h3::townMouse( input.x, input.y, input.click, input.held, input.wheel );
        if ( h3::townSays( question ) )
            askNow( question );
        const int next = h3::townNext();
        if ( next == -2 ) {
            leaveTown();
            if ( returns )
                openRealm( REALM_KINGDOM );
        }
        else if ( next == -3 )
            enterGuild();
        else if ( next == -4 )
            returns = false, openGate( inTown );
        else if ( next == -5 )
            openRealm( REALM_THIEVES, h3::worldTaverns() );
        else if ( next <= h3::TOWN_HERO ) { /* the original's: with two here they meet */
            const h3::Town & t = h3::worldTown( inTown );
            const int who = h3::TOWN_HERO - next, guest = h3::worldVisitor( t ), other = guest == who ? h3::worldKeeper( t ) : guest;
            if ( other >= 0 )
                meet( who, other );
            else
                heroWindow( who );
        }
        else if ( next >= 0 )
            enterTown( next );
    }

    Leave control( const uint32_t ms )
    {
        inputPoll( false );
        if ( h3::worldTurning() ) { /* the others play */
            armed = -1;
            h3::panelPress( -1 );
            h3::screenHint( "" );
            return STAY;
        }
        if ( h3::worldReplaying() ) { /* their last turn once more: till he has seen enough */
            armed = -1;
            h3::panelPress( -1 );
            h3::screenHint( "" );
            if ( input.keyCount || input.click )
                h3::worldReplayEnd();
            return STAY;
        }
        typeKeys( aiming < 0 && h3::worldPlays() && h3::worldCalm() );
        Leave to = STAY;
        for ( int i = 0, n = input.keyCount; i < n && to == STAY; ++i ) {
            const uint8_t k = input.keys[i];
            if ( aiming >= 0 ) { /* any key takes the spell back */
                aiming = -1;
                continue;
            }
            to = key( k );
            if ( k == KEY_ESC ) /* the menu had the input meanwhile */
                return to;
        }
        if ( input.click && to == STAY && aiming >= 0 ) {
            int x, y;
            const bool may = aimed( x, y );
            if ( may )
                h3::worldCastAt( aiming, x, y );
            if ( may || !h3::tileAt( input.x, input.y, x, y ) ) /* beside the map: he thinks better of it */
                aiming = -1;
        }
        else if ( input.click && to == STAY )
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
        if ( !h3::world().hero().walking ) {
            const int go = h3::prefs.scrolled( static_cast<int>( ms ) );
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

    void soundTold( const uint32_t seconds )
    {
        uint32_t us, late;
        speakerStats( us, late );
        const h3::SoundStats s = h3::soundStats();
        printf( "h3: the sound: %s, %s, %d channels, %.1f%% of core 1, late %lu, music late %lu; %lu loads, %lu KB, the longest %lu ms\n", speakerName(), h3::musicNow(), s.channels, us / 10000.0 / seconds, late,
                s.dry, s.loads, s.loadBytes / 1024, s.loadWorst / 1000 );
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
        if ( seconds % 10 == 0 )
            soundTold( 10 );
        irq = irqUs;
        bytes = h3::stats.pageBytes;
    }

    /* what the game is saved as unless something else is typed: what a file may be called */
    void nameByMap()
    {
        int n = 0;
        for ( const char * c = playing.head.map.name; *c && n + 1 < h3::SAVE_NAME; ++c )
            if ( isalnum( static_cast<uint8_t>( *c ) ) || *c == '-' || *c == '(' || *c == ')' || ( *c == ' ' && n ) )
                playing.name[n++] = *c;
        while ( n && playing.name[n - 1] == ' ' )
            --n;
        playing.name[n] = 0;
    }

    /* the map of playing; game: its name, nullptr: from the beginning. false: lastError */
    bool passKeep()
    {
        h3::cacheSize( 0 );
        passed = {};
        const auto count = []( const void *, const uint32_t n ) {
            passed.room += n;
            return true;
        };
        if ( !h3::worldSave( playing.head.map, playing.head.when, count ) || !( passed.p = static_cast<uint8_t *>( h3::bigAlloc( passed.room ) ) ) )
            return false;
        return h3::worldSave( playing.head.map, playing.head.when, []( const void * p, const uint32_t n ) {
            if ( passed.n + n > passed.room )
                return false;
            memcpy( passed.p + passed.n, p, n );
            passed.n += n;
            return true;
        } );
    }

    /* "@GOOD1:0" of a campaign's scenario: its map, brought out of the archive when it is not there yet. false: lastError */
    bool crusadeMap( const char * const name, char * const to, const size_t size )
    {
        static h3::Campaign c FRANK_PSRAM_BSS;
        char file[12];
        const char * const colon = strchr( name, ':' );
        const int which = colon ? atoi( colon + 1 ) : -1;
        snprintf( file, sizeof file, "%.*s", static_cast<int>( colon ? colon - name - 1 : 0 ), name + 1 );
        snprintf( to, size, "%s/%s-%d.h3m", CRUSADES, file, which );
        if ( !c.load( archives, h3::campaignNumber( file ) ) )
            return false;
        FILINFO i;
        bool ok = which >= 0 && which < c.stages;
        if ( ok && ( f_stat( to, &i ) != FR_OK || i.fsize != c.stage[which].size ) ) {
            const uint64_t t = time_us_64();
            screenCard( true );
            f_mkdir( CRUSADES );
            ok = f_open( &saving, to, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
            ok = ok && c.write( archives, which, []( const void * const p, const uint32_t n ) {
                UINT done = 0;
                return f_write( &saving, p, n, &done ) == FR_OK && done == n;
            } );
            ok = f_close( &saving ) == FR_OK && ok;
            if ( !ok )
                h3::lastError = "The scenario's map cannot be written to the card.";
            printf( "h3: %s written: %lu ms%s\n", to, static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), ok ? "" : ", NOT done" );
        }
        c.drop();
        return ok;
    }

    /* the original's picture with the bar, till loadingDrop(); without it the loading goes on as well */
    void loading()
    {
        static const uint8_t black[256][3] = {};
        const uint64_t t = time_us_64();
        screenPalette( black );
        screenPointer( false );
        const bool ok = h3::loadingShow( archives.sprites, archives.pictures, h3screen );
        if ( ok )
            screenPalette( h3::palette );
        printf( "h3: the picture for the loading: %lu ms%s%s\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), ok ? "" : ", ", ok ? "" : h3::lastError );
        h3::lastError = nullptr;
    }

    bool loadMap( const char * game )
    {
        char file[120];
        uint8_t * saved = nullptr;
        uint32_t bytes = 0;
        cursor = nullptr;
        h3::cacheSize( 0 ); /* its memory is lent to the loading */
        h3::stats = {};
        const uint64_t t = time_us_64();
        const bool handed = passed.p;
        h3::worldPastHold( handed ); /* what the next one is shown of the others' turns */
        if ( handed ) {
            saved = passed.p;
            bytes = passed.n;
            passed = {};
            memcpy( &playing.head, saved, sizeof playing.head );
        }
        else if ( game ) {
            savePath( game, file, sizeof file );
            UINT done = 0;
            bool ok = f_open( &saving, file, FA_READ ) == FR_OK;
            if ( ok ) {
                bytes = static_cast<uint32_t>( f_size( &saving ) );
                screenCard( false );
                ok = bytes > sizeof( h3::SaveHead ) && bytes < 1024 * 1024 && ( saved = static_cast<uint8_t *>( h3::bigAlloc( bytes ) ) ) && f_read( &saving, saved, bytes, &done ) == FR_OK
                     && done == bytes;
                f_close( &saving );
            }
            if ( ok )
                memcpy( &playing.head, saved, sizeof playing.head );
            if ( !ok || !h3::saveRight( playing.head ) ) {
                h3::bigFree( saved );
                h3::lastError = "The saved game cannot be read.";
                return false;
            }
            if ( strcasecmp( game, AUTOSAVE ) )
                snprintf( playing.name, sizeof playing.name, "%s", game );
            else
                nameByMap(); /* the next day would write over it */
        }
        const bool marches = playing.head.map.file[0] == '@'; /* a campaign's */
        if ( marches && saved && !h3::saveCrusade( saved, bytes ) ) {
            h3::bigFree( saved );
            h3::lastError = "The saved game cannot be read.";
            return false;
        }
        if ( marches ? !crusadeMap( playing.head.map.file, file, sizeof file ) : ( snprintf( file, sizeof file, "%s/%s", MAPS, playing.head.map.file ), !there( file ) ) ) {
            h3::bigFree( saved );
            if ( !marches )
                h3::lastError = "The map of this game is not on the card.";
            return false;
        }
        if ( marches && !saved ) {
            if ( !h3::campaignSetup( h3::worldCrusade(), file, planned ) )
                return false;
            isPlanned = true;
        }
        strcpy( playedMap, file );
        if ( !handed && !h3::loadingOn() ) {
            h3::screenDrop();
            loading();
        }
        h3::worldMarch( marches );
        int first = 0;
        if ( saved )
            isPlanned = h3::saveSetup( saved, bytes, planned, first );
        else
            while ( isPlanned && first < 7 && !planned.who[first] )
                ++first;
        h3::worldSetup( isPlanned ? &planned : nullptr, first );
        h3::sceneSaved( saved, bytes );
        const bool ok = h3::screenLoad( archives, h3::ADVENTURE, file, true );
        h3::sceneSaved( nullptr, 0 );
        h3::bigFree( saved );
        if ( !ok )
            return false;
        printf( "h3: %s%s%s: %lu ms, %s\n", playing.head.map.file, game ? ", saved as " : "", game ? game : "", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), h3::worldPlays() ? "a hero" : "nobody to play for" );
        /* a megabyte is left for the windows */
        uint32_t kb = 3072;
        while ( kb > 512 && ( frank_psram_free() < ( kb + 1024 ) * 1024 || !h3::cacheSize( kb * 1024 ) ) )
            kb -= 256;
        if ( !h3::cacheSize() )
            h3::cacheSize( 512 * 1024 );
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" ); /* loaded already: this finds it */
        return true;
    }

    void ask()
    {
        input.ask = false;
        const int x = input.x, y = input.y;
        new ( &tip ) h3::Tip();
        tipShow( reading       ? h3::bookTip( x, y, tip )
                 : fighting    ? h3::battleTip( x, y, tip )
                 : ruling      ? ruling == REALM_KINGDOM ? h3::kingdomTip( x, y, tip ) : ruling == REALM_THIEVES && h3::thievesTip( x, y, tip )
                 : meeting     ? h3::meetTip( x, y, tip )
                 : inHero      ? h3::heroTip( x, y, tip )
                 : rising      ? h3::levelTip( x, y, tip )
                 : asking      ? h3::askTip( x, y, tip, archives )
                 : dealing     ? h3::stallTip( x, y, tip )
                 : choosing    ? h3::optionsTip( x, y, tip, archives )
                 : gating      ? false
                 : viewing     ? false
                 : inGuild     ? h3::guildTip( x, y, tip )
                 : inTown >= 0 ? h3::townTip( x, y, tip )
                               : !h3::worldTurning() && !h3::worldReplaying() && !h3::world().hero().walking && h3::mapTip( tip, archives, x, y ) );
    }
    h3::Campaign campaign FRANK_PSRAM_BSS; /* the one whose screen is seen, or whose scenario was won */
    /* a scenario is won and the world still there: what goes on from it */
    void triumph()
    {
        h3::Crusade & c = h3::worldCrusade();
        cursor = nullptr;
        h3::cacheSize( 0 );
        if ( !campaign.load( archives, h3::campaignNumber( c.file ) ) )
            return refuse( h3::lastError );
        c.of[c.now] = { static_cast<uint16_t>( std::min( outcome.result.days, 9999 ) ), static_cast<uint16_t>( outcome.result.points ) };
        c.spare |= outcome.cheated; /* the whole campaign */
        if ( !c.has( c.now ) && c.wins < h3::STAGES )
            c.won[c.wins++] = c.now;
        uint8_t awaited[20];
        campaign.awaited( c, awaited );
        h3::worldVeterans( c.now, awaited );
        printf( "h3: %s %d is won: %d heroes go on\n", c.file, c.now, h3::worldVeteransOf( c.now ) + h3::worldVeteransOf( h3::NO_STAGE ) );
        h3::cacheSize( 512 * 1024 ); /* the map is drawn once more */
    }

    Leave game( const bool came ) /* came: the board was handed on */
    {
        static const uint8_t black[256][3] = {};
        screenPalette( black );
        screenPointer( false );
        figures = settings.figures;
        inTown = armed = -1;
        meeting = inGuild = reading = fighting = inHero = rising = asking = dealing = choosing = gating = viewing = splitting = drilling = dayBegan = returns = false;
        ruling = NO_REALM;
        h3::kingdomForget();
        aiming = -1;
        typeEnd();
        if ( h3::worldSeveral() ) { /* nothing is shown till he sits there */
            char s[80];
            h3::said( s, sizeof s, 14, { h3::worldPersonName( h3::world().player ) } );
            memset( h3screen, h3::PAL_BLACK, h3::OUT_W * h3::OUT_H );
            screenPalette( h3::palette );
            menuAsk( "", s );
            screenPointer( false );
            screenPalette( black );
            h3::touchAll();
        }
        dayBegan = h3::worldMorning() && came;
        show();
        screenPalette( h3::palette );
        uint32_t spentMs = 0; /* of his turn */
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
            const bool waits = tipping || splitting || drilling;
            spentMs += fighting ? 0 : ms;
            if ( const uint32_t limit = h3::worldSetup().limit * 60000u; limit > 60000 && spentMs >= limit - 60000 && spentMs - ms < limit - 60000 )
                h3::screenHint( "One minute is left of this turn" );
            if ( tipping )
                tipControl( false );
            else if ( splitting )
                splitControl();
            else if ( drilling )
                troopControl();
            else if ( reading )
                bookControl();
            else if ( fighting )
                to = battleControl( ms );
            else if ( ruling )
                realmControl( ms );
            else if ( meeting )
                meetControl();
            else if ( inHero )
                to = heroControl();
            else if ( rising )
                levelControl();
            else if ( asking )
                askControl();
            else if ( dealing )
                stallControl();
            else if ( choosing )
                to = menuControl();
            else if ( gating )
                gateControl();
            else if ( viewing )
                atlasControl( ms );
            else if ( inGuild )
                guildControl();
            else if ( inTown >= 0 ) {
                townControl();
                static h3::Stall yard;
                if ( inTown >= 0 && h3::worldStall( yard ) )
                    placeOpens( yard );
                else if ( inTown >= 0 && !inGuild && !gating && !ruling && !inHero && !meeting ) {
                    if ( const h3::Rise * const n = h3::worldRise() ) /* what a building taught him: it told so before */
                        newLevel( *n );
                    else
                        h3::townStep( ms ); /* the last: what it gives is told at the next turn, by townControl() */
                }
            }
            else {
                to = control( ms );
                if ( inTown < 0 ) {
                    static uint64_t since; /* the others' turn, 0: it is his */
                    static uint32_t most;
                    const uint64_t t = time_us_64();
                    if ( !since && h3::worldTurning() )
                        since = t, most = 0;
                    h3::screenStep( ms );
                    if ( since )
                        most = std::max( most, static_cast<uint32_t>( time_us_64() - t ) );
                    if ( h3::worldTurning() )
                        spentMs = 0;
                    if ( since && !h3::worldTurning() ) {
                        printf( "h3: the others' turn: %lu ms, the longest share %lu ms\n", static_cast<uint32_t>( ( time_us_64() - since ) / 1000 ), most / 1000 );
                        since = 0;
                    }
                }
                static h3::Ask q;
                static h3::Stall s;
                if ( h3::worldHanded() ) {
                    cursor = nullptr;
                    if ( passKeep() )
                        to = HAND;
                    else {
                        h3::bigFree( passed.p );
                        passed = {};
                        refuse( "No memory to hand the board on. The game is in the list as it was at the turn's beginning." );
                        to = MAIN_MENU;
                    }
                }
                if ( to != STAY || inTown >= 0 || inHero || reading || choosing || viewing || ruling )
                    ;
                else if ( const h3::Battle * const b = h3::worldBattle() )
                    fight( *b );
                else if ( h3::worldAsks( archives.pictures, q ) ) {
                    if ( !q.text[0] && !q.options )
                        printf( "h3: a window without its text, the last trouble: %s\n", h3::lastError );
                    if ( q.news && h3::prefs.corner && h3::panelNews( archives, q ) )
                        h3::worldAnswer( 0 );
                    else
                        placeAsks( q );
                }
                else if ( h3::worldFound( q ) )
                    h3::panelNews( archives, q );
                else if ( h3::worldStall( s ) )
                    placeOpens( s );
                else if ( const h3::Rise * const n = h3::worldRise() )
                    newLevel( *n );
                else if ( h3::worldJudge() )
                    ; /* it is told the next time */
                else if ( h3::worldLeaves() ) {
                    h3::worldEndTurn();
                    dayBegan = true;
                    continue;
                }
                else if ( const h3::Ending e = h3::worldEnding(); e != h3::GOES_ON ) {
                    outcome.won = e == h3::WON;
                    outcome.ofCampaign = h3::worldMarches();
                    outcome.cheated = h3::worldCheated();
                    outcome.result = h3::worldResult();
                    snprintf( outcome.land, sizeof outcome.land, "%s", h3::worldMapName() );
                    if ( outcome.won && outcome.ofCampaign )
                        triumph();
                    to = OVER;
                }
                else {
                    const int gate = h3::worldEntered(), other = h3::worldMet();
                    if ( gate >= 0 )
                        enterTown( gate );
                    else if ( other >= 0 )
                        meet( h3::world().now, other );
                    else if ( dayBegan && h3::worldCalm() ) {
                        dayBegan = false;
                        saveGame( AUTOSAVE );
                    }
                    else if ( const uint32_t limit = h3::worldSetup().limit * 60000u; limit && spentMs >= limit && h3::worldCalm() ) {
                        say( 202 );
                        spentMs = 0;
                        h3::worldEndTurn();
                        dayBegan = true;
                        continue;
                    }
                }
            }
            if ( to == STAY && !waits && ( meeting || inHero || dealing || inTown >= 0 || ruling == REALM_KINGDOM ) )
                splitBegins(), troopBegins();
            if ( input.ask && to == STAY && !waits && !splitting && !drilling )
                ask();
            if ( to == STAY )
                h3::cuesStep( fighting ? h3::battleQuick() ? h3::CUE_QUICK : h3::CUE_BATTLE : inTown >= 0 ? h3::CUE_TOWN : h3::CUE_MAP, inTown );
            const uint64_t t = time_us_64();
            if ( to != HAND ) /* what the next one sees is not for this one */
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
        h3::cuesStep( h3::CUE_NOTHING );
        h3::soundStopAll();
        h3::screenDrop();
        h3::cacheSize( 0 );
        return to;
    }

    /* ---- the start screen ---- */
    bool again; /* the list of scenarios comes, not the main menu */
    bool goesOn; /* or the game in wanted */
    bool crusading; /* or the campaigns' screens */
    bool taught; /* or the tutorial, its head is in playing */
    h3::Wish wish = h3::WISH_USUAL; /* the random map the person asked for last */
    h3::Made made FRANK_PSRAM_BSS;
    /* makes it, and it is the last in the list; false: lastError */
    bool makeMap( const h3::Wish & as )
    {
        if ( mapCount >= MAX_MAPS )
            return h3::lastError = "There are too many maps on the card.", false;
        char path[120], file[24];
        snprintf( file, sizeof file, "%s%08lX.h3m", h3::RANDOM_MAPS, static_cast<unsigned long>( as.seed ) );
        snprintf( path, sizeof path, "%s/%.*s", MAPS, static_cast<int>( strlen( h3::RANDOM_MAPS ) ) - 1, h3::RANDOM_MAPS );
        f_mkdir( path );
        snprintf( path, sizeof path, "%s/%s", MAPS, file );
        const uint64_t t = time_us_64();
        screenCard( true );
        bool ok = f_open( &saving, path, FA_CREATE_NEW | FA_WRITE ) == FR_OK;
        if ( !ok )
            return h3::lastError = "The random map cannot be written to the card.", false;
        ok = h3::mapMake( archives.pictures, as, []( const void * const p, const uint32_t n ) {
            UINT done = 0;
            return f_write( &saving, p, n, &done ) == FR_OK && done == n;
        }, made );
        const bool closed = f_close( &saving ) == FR_OK;
        if ( ok && !closed )
            h3::lastError = "The random map cannot be written to the card.";
        ok = ok && closed;
        printf( "h3: a random map %s, %s: %d zones, %d things, %d guards, %d KB, %d tries, %lu ms%s%s\n", file, made.pattern, made.zones, made.things, made.guards, made.bytes / 1024, made.tries,
                static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ), ok ? "" : ", NOT done: ", ok ? "" : made.wrong ? made.wrong : h3::lastError );
        h3::MapHead & h = heads[mapCount];
        if ( ok )
            ok = h3::mapHead( path, h );
        if ( !ok ) {
            f_unlink( path );
            return false;
        }
        snprintf( h.file, sizeof h.file, "%s", file );
        settings.map = mapCount++;
        return true;
    }

    /* the game's own list of scenarios; false: Back, or trouble */
    bool chooseMap()
    {
        const uint64_t t = time_us_64();
        cursor = nullptr;
        figures = false;
        inTown = -1;
        if ( !many )
            memset( planned.name, 0, sizeof planned.name );
        planned.limit = 0;
        wish.seed = static_cast<uint32_t>( time_us_64() ) | 1; /* another map each time */
        if ( !planned.name[0][0] )
            snprintf( planned.name[0], sizeof planned.name[0], "%.15s", scores.last[0] ? scores.last : "Player" );
        if ( !h3::scenarioOpen( archives, MAPS, heads, mapCount, std::min( settings.map, mapCount - 1 ), settings.difficulty, &planned, many, &wish ) ) {
            refuse( h3::lastError );
            return false;
        }
        showNew();
        h3::musicPlay( "MainMenu" );
        h3::Wish asked;
        bool random = false;
        printf( "h3: the list of scenarios: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
        h3::ScenarioDo to;
        while ( ( to = listRun( false ) ) == h3::SCENARIO_DELETE ) {
            const int at = h3::scenarioChosen(); /* only of the random ones */
            if ( at < 0 || strncmp( heads[at].file, h3::RANDOM_MAPS, strlen( h3::RANDOM_MAPS ) ) || !sure( 688, { heads[at].name } ) )
                continue;
            char path[120];
            snprintf( path, sizeof path, "%s/%s", MAPS, heads[at].file );
            f_unlink( path );
            memmove( heads + at, heads + at + 1, static_cast<size_t>( --mapCount - at ) * sizeof heads[0] );
            h3::scenarioCount( mapCount );
        }
        if ( to == h3::SCENARIO_BEGIN ) {
            h3::scenarioSeat();
            random = h3::scenarioMade( asked );
        }
        isPlanned = to == h3::SCENARIO_BEGIN && h3::setupPersons( planned );
        if ( h3::scenarioChosen() >= 0 )
            settings.map = h3::scenarioChosen();
        settings.difficulty = h3::scenarioDifficulty();
        settingsSave();
        cursor = nullptr;
        show(); /* without the pointer */
        h3::scenarioClose();
        h3::cacheSize( 0 );
        if ( to == h3::SCENARIO_BEGIN )
            loading();
        if ( random && !makeMap( asked ) ) {
            refuse( h3::lastError );
            h3::loadingDrop();
            return false;
        }
        return to == h3::SCENARIO_BEGIN;
    }

    template <class F>
    bool prepare( F menuBack )
    {
        if ( !swapReady ) {
            notice( "Preparing the card..." );
            char swap[40];
            snprintf( swap, sizeof swap, "%s/swap.bin", OWN );
            frank_watchdog_stop();
            swapReady = h3::swapOpen( swap, archives.sprites );
            frank_watchdog_start( 8000 );
            menuBack();
            if ( !swapReady ) {
                menuAsk( "", h3::lastError ? h3::lastError : "The card has no room: 96 MB are needed." );
                return false;
            }
        }
        return true;
    }

    /* what the game says of a button while the right one is held: "{Title}\n\ntext" */
    void menuHelp( const int row )
    {
        char s[200];
        if ( row < 0 ) {
            const int line = -row;
            h3::worldLine( archives.pictures, &line, 1, s, sizeof s );
        }
        else
            h3::worldCell( archives.pictures, "help.txt", row, 1, s, sizeof s );
        if ( !s[0] )
            return;
        char * const end = s[0] == '{' ? strchr( s, '}' ) : nullptr;
        h3::DialogLook l;
        l.text = s;
        if ( end ) {
            *end = 0;
            l.title = s + 1;
            for ( l.text = end + 1; *l.text == '\n'; ++l.text )
                ;
        }
        h3::Dialog d;
        if ( !d.open( l, h3screen ) )
            return;
        do
            menuPump();
        while ( input.asks );
        d.close( h3screen );
    }

    /* they go up over the main menu, till the end or a click */
    void creditsRun()
    {
        if ( !h3::creditsOpen( archives.pictures, "{pico-heroes " FW_VERSION "}\non murr-sdk\nThe rules follow VCMI\n\n\n\n{Heroes of Might\nand Magic III}\n\n\n" ) )
            return;
        const uint64_t from = time_us_64();
        do
            menuPump();
        while ( h3::creditsDraw( h3screen, static_cast<uint32_t>( ( time_us_64() - from ) / 1000 ) ) && !input.click && !input.keyCount );
        h3::creditsClose();
    }

    /* over the main menu */
    void menuSays( const int line )
    {
        char s[300];
        h3::said( s, sizeof s, line );
        menuAsk( "", s );
    }

    /* the main menu is on. false: it still is; true: it is gone, and the list of scenarios comes */
    bool newGame( const bool several )
    {
        many = several;
        if ( !mapCount ) {
            menuSays( 530 );
            return false;
        }
        const auto menuBack = [] {
            h3::menuTouch();
            h3::menuDraw( h3screen, many ? h3::KIND_MULTI : h3::KIND_SINGLE, false );
        };
        if ( !prepare( menuBack ) )
            return false;
        readHeads( [] { notice( "Reading the maps...\nThis is done once." ); } );
        menuBack();
        if ( !mapCount ) {
            menuSays( 530 );
            return false;
        }
        h3::menuDrop();
        again = true;
        return true;
    }

    /* the original's map for a beginner; what it teaches is said by its own events */
    bool tutorial()
    {
        static const char * const file = "Tutorial.tut";
        char path[64];
        snprintf( path, sizeof path, "%s/%s", MAPS, file );
        h3::MapHead head;
        if ( !there( path ) || !h3::mapHead( path, head ) ) {
            menuSays( 743 );
            return false;
        }
        const auto menuBack = [] {
            h3::menuTouch();
            h3::menuDraw( h3screen, h3::KIND_TUTORIAL, false );
        };
        if ( !prepare( menuBack ) )
            return false;
        h3::menuDrop();
        memset( &playing, 0, sizeof playing );
        playing.head.map = head;
        strcpy( playing.head.map.file, file );
        taught = true;
        isPlanned = false;
        return true;
    }

    /* the same with the list of saved games */
    bool oldGame()
    {
        const auto menuBack = [] {
            h3::menuTouch();
            h3::menuDraw( h3screen, h3::KIND_SINGLE, false );
        };
        listSaves();
        if ( !gameCount ) {
            menuSays( 686 );
            return false;
        }
        if ( !prepare( menuBack ) )
            return false;
        h3::menuDrop();
        figures = false;
        inTown = -1;
        goesOn = chooseGame( false, false );
        h3::cacheSize( 0 );
        return true;
    }

    /* ---- the campaigns ---- */
    int crusadeSet = -1;             /* the set to choose from; -1: the campaign loaded goes on */
    uint32_t crusadesWon;            /* bits */
    constexpr const char * CRUSADES_WON = "/pico-heroes/campaigns/won.bin";

    void crusadesRead()
    {
        UINT n = 0;
        crusadesWon = 0;
        if ( f_open( &saving, CRUSADES_WON, FA_READ ) != FR_OK )
            return;
        if ( f_read( &saving, &crusadesWon, sizeof crusadesWon, &n ) != FR_OK || n != sizeof crusadesWon )
            crusadesWon = 0;
        f_close( &saving );
    }

    bool journeyRun() /* false: Back */
    {
        h3::JourneyDo to = h3::JOURNEY_STAY;
        uint64_t last = time_us_64(), second = last;
        uint32_t frames = 0, worst = 0;
        while ( to == h3::JOURNEY_STAY ) {
            frank_crumb( 103, 0 );
            h3::alive();
            screenAlive();
            frank_console_poll( nullptr, nullptr );
            const uint64_t now = time_us_64();
            if ( tipping ) {
                tipControl( true );
                last = now;
                show();
                sleep_us( 8000 );
                continue;
            }
            inputPoll( true );
            for ( int i = 0; i < input.keyCount; ++i ) {
                const uint8_t k = input.keys[i];
                if ( k == KEY_ESC )
                    h3::journeyBack();
                else if ( k == KEY_ENTER || k == 0x58 || k == KEY_SPACE )
                    h3::journeyDone();
                else if ( k == KEY_LEFT || k == KEY_RIGHT )
                    h3::journeyGift( k == KEY_LEFT ? -1 : 1 );
                else if ( k == KEY_PAGE_UP || k == KEY_PAGE_DOWN )
                    h3::journeyHarder( k == KEY_PAGE_UP ? 1 : -1 );
                if ( k == KEY_UP || k == KEY_DOWN || k == KEY_TAB || ( crusadeSet >= 0 && ( k == KEY_LEFT || k == KEY_RIGHT ) ) )
                    h3::journeyMove( k == KEY_UP || k == KEY_LEFT ? -1 : 1 );
            }
            h3::journeyMouse( input.x, input.y, input.click, input.held, input.wheel );
            h3::journeyStep( static_cast<uint32_t>( ( now - last ) / 1000 ) );
            last += ( now - last ) / 1000 * 1000;
            to = h3::journeyNext();
            if ( input.ask && to == h3::JOURNEY_STAY ) {
                input.ask = false;
                new ( &tip ) h3::Tip();
                tipShow( h3::journeyTip( input.x, input.y, tip, archives ) );
            }
            show();
            const uint32_t took = static_cast<uint32_t>( time_us_64() - now );
            worst = std::max( worst, took );
            ++frames;
            if ( now - second > 5000000 ) {
                printf( "h3: a campaign: %lu turns in 5 s, the longest %lu ms\n", frames, worst / 1000 );
                frames = worst = 0;
                second = now;
            }
            if ( took < 8000 )
                sleep_us( 8000 - took );
        }
        return to == h3::JOURNEY_GOES;
    }
    void journeyLeave()
    {
        cursor = nullptr;
        show();
        h3::journeyClose();
    }

    /* a film with what is told in it; without one nothing */
    void crusadeTells( const h3::Telling & told )
    {
        cursor = nullptr;
        h3::musicStop();
        const uint64_t t = time_us_64();
        const uint32_t speaks = told.voice[0] ? h3::soundSpeak( told.voice ) : 0;
        if ( h3::journeyTell( archives, FILMS, campaign, told, speaks ) ) {
            h3::soundLevel( h3::prefs.sounds, ( h3::prefs.music + 1 ) / 2 ); /* the voice is to be heard */
            h3::musicPlay( h3::journeyMusic( told.music ) );
            showNew();
            printf( "h3: told: the voice %lu ms, ready in %lu ms\n", speaks, static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
            journeyRun();
            journeyLeave();
        }
        h3::soundSilent();
        h3::musicStop();
        h3::soundLevel( h3::prefs.sounds, h3::prefs.music );
    }
    void crusadeFilm( const char * const name, const char * const rim )
    {
        cursor = nullptr;
        h3::musicStop();
        if ( !h3::journeyFilm( archives, FILMS, name, rim ) )
            return;
        showNew();
        journeyRun();
        journeyLeave();
    }

    void crusadeFile( const char * const file, char * const to, const size_t size )
    {
        snprintf( to, size, "%s/%s.bin", CRUSADES, file );
    }
    bool crusadeKeep() /* how far this one has come */
    {
        char name[60];
        crusadeFile( h3::worldCrusade().file, name, sizeof name );
        screenCard( true );
        f_mkdir( CRUSADES );
        bool ok = f_open( &saving, name, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = h3::crusadeWrite( []( const void * const p, const uint32_t n ) {
                UINT done = 0;
                return f_write( &saving, p, n, &done ) == FR_OK && done == n;
            } );
            ok = f_close( &saving ) == FR_OK && ok;
        }
        printf( "h3: how far %s has come: %s\n", h3::worldCrusade().file, ok ? "saved" : "NOT saved" );
        return ok;
    }
    bool crusadeKept( const char * const file ) /* into worldCrusade(); false: nothing of it */
    {
        char name[60];
        crusadeFile( file, name, sizeof name );
        UINT n = 0;
        if ( f_open( &saving, name, FA_READ ) != FR_OK )
            return false;
        const uint32_t bytes = static_cast<uint32_t>( f_size( &saving ) );
        uint8_t * const p = bytes < 1024 * 1024 ? static_cast<uint8_t *>( h3::bigAlloc( bytes + 1 ) ) : nullptr;
        const bool ok = p && f_read( &saving, p, bytes, &n ) == FR_OK && n == bytes && h3::crusadeRead( p, bytes ) && !strcmp( h3::worldCrusade().file, file );
        f_close( &saving );
        h3::bigFree( p );
        return ok;
    }

    /* the campaigns' screens up to a scenario that is to begin: its head is in playing. false: back to the menu */
    bool crusade()
    {
        figures = false;
        inTown = -1;
        for ( ;; ) {
            h3::Crusade & c = h3::worldCrusade();
            const uint64_t t = time_us_64();
            cursor = nullptr;
            if ( crusadeSet >= 0 ) {
                crusadesRead();
                if ( !h3::journeySet( archives, crusadeSet, crusadesWon ) )
                    return refuse( h3::lastError ), false;
                showNew();
                h3::musicPlay( "MainMenu" );
                printf( "h3: the campaigns: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
                const bool goes = journeyRun();
                bool ok = goes && campaign.load( archives, h3::journeyChosen() );
                if ( goes && !ok )
                    refuse( h3::lastError );
                if ( ok ) {
                    const char * const file = h3::campaignPlace( campaign.number ).file;
                    bool on = crusadeKept( file ) && !campaign.over( c );
                    if ( on ) {
                        int all = 0;
                        for ( int i = 0; i < campaign.stages; ++i )
                            all += campaign.stage[i].size != 0;
                        memset( &question, 0, sizeof question );
                        snprintf( question.text, sizeof question.text, "{%s}\n\nYou have won %d of the %d scenarios. Do you want to go on from there? If not, the campaign begins anew.", campaign.name, c.wins, all );
                        h3::askOr( question );
                        on = askNow( question ) == 0;
                    }
                    if ( !on ) {
                        h3::worldCrusadeClear();
                        snprintf( c.file, sizeof c.file, "%s", file );
                        c.now = h3::NO_STAGE;
                        c.difficulty = static_cast<uint8_t>( settings.difficulty );
                        snprintf( c.player, sizeof c.player, "%s", scores.last[0] ? scores.last : "Player" );
                    }
                }
                journeyLeave();
                if ( !ok )
                    return false;
            }
            const uint64_t t2 = time_us_64();
            if ( !h3::journeyStage( archives, campaign, c ) ) {
                refuse( h3::lastError );
                campaign.drop();
                return false;
            }
            const int set = crusadeSet;
            crusadeSet = -1; /* the arrows are for the bonuses */
            showNew();
            h3::musicPlay( h3::journeyMusic( campaign.music ) );
            printf( "h3: the campaign %s: %lu ms\n", c.file, static_cast<uint32_t>( ( time_us_64() - t2 ) / 1000 ) );
            const bool goes = journeyRun();
            const int which = h3::journeyChosen(), gift = h3::journeyTaken();
            if ( goes )
                c.difficulty = static_cast<uint8_t>( h3::journeyLevel() );
            journeyLeave();
            if ( goes ) {
                campaign.march( c, which, gift );
                crusadeTells( campaign.stage[which].before );
                memset( &playing, 0, sizeof playing );
                playing.head.map = campaign.stage[which].head;
                playing.head.difficulty = c.difficulty;
                campaign.drop();
                return true;
            }
            crusadeSet = set >= 0 ? set : h3::campaignPlace( campaign.number ).set;
            campaign.drop();
        }
    }

    /* after triumph(): what is told, the next scenario or the end of it all. true: the campaigns' screens come */
    bool crusadeWon()
    {
        if ( !campaign.text )
            return false;
        h3::Crusade & c = h3::worldCrusade();
        crusadeKeep();
        crusadeTells( campaign.stage[c.now].then );
        crusadeSet = -1;
        if ( !campaign.over( c ) )
            return true;
        const int number = campaign.number;
        if ( !strcmp( c.file, "GOOD3" ) )
            crusadeFilm( "ENDGAME.SMK", "introrim.pcx" );
        UINT n = 0;
        crusadesRead();
        crusadesWon |= 1u << number;
        screenCard( true );
        if ( f_open( &saving, CRUSADES_WON, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK ) {
            f_write( &saving, &crusadesWon, sizeof crusadesWon, &n );
            f_close( &saving );
        }
        /* as in the original: the mean of the scenarios' points, five times */
        static const uint8_t part[5] = { 8, 10, 13, 16, 20 };
        int points = 0;
        outcome.result.days = 0;
        for ( int i = 0; i < c.wins; ++i ) {
            points += c.of[c.won[i]].points;
            outcome.result.days += c.of[c.won[i]].days;
        }
        points = points * 5 / std::max<int>( c.wins, 1 );
        outcome.cheated = c.spare;
        outcome.result.points = points;
        outcome.result.base = points * 10 / part[c.difficulty];
        outcome.result.difficulty = c.difficulty;
        h3::worldWord( archives.pictures, h3::WORD_CREATURES, h3::scoreCreature( points / 5 ), outcome.result.rank, sizeof outcome.result.rank );
        snprintf( outcome.land, sizeof outcome.land, "%s", campaign.name );
        campaign.drop();
        theEnd();
        crusadeSet = h3::campaignPlace( number ).set;
        return true;
    }

    /* the menu is on. true: it is gone, and the campaigns come */
    bool chooseSet( const int set )
    {
        const auto menuBack = [] {
            h3::menuTouch();
            h3::menuDraw( h3screen, h3::SET_FIRST, false );
        };
        if ( !h3::campaignThere( archives, h3::campaignFirst( set ) ) ) {
            menuAsk( "", set == 1 ? "Copy Data/H3ab_bmp.lod of the original game to /heroes3/data" : "The archives on the card have no campaigns." );
            return false;
        }
        if ( !prepare( menuBack ) )
            return false;
        h3::menuDrop();
        readScores();
        if ( set == 1 )
            crusadeFilm( "H3X1intr.smk", "introrm2.pcx" );
        crusadeSet = set;
        crusading = true;
        return true;
    }

    bool bestOnes()
    {
        const auto menuBack = [] {
            h3::menuTouch();
            h3::menuDraw( h3screen, h3::MENU_SCORES, false );
        };
        if ( !prepare( menuBack ) )
            return false;
        h3::menuDrop();
        readScores();
        showScores( -1 );
        return true;
    }

    void soundBegin()
    {
        const uint64_t t = time_us_64();
        const bool there = h3::soundOpen( DATA, MUSIC );
        speakerStart( h3::prefs.hdmi );
        printf( "h3: %s: %lu ms, memory left %lu KB, SRAM free %u KB\n", there ? "the sounds" : "no sounds on the card", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ),
                static_cast<uint32_t>( frank_psram_free() / 1024 ), static_cast<unsigned>( frank_sram_free() / 1024 ) );
    }

    /* HoMM3's main menu, till Quit; the start screen is gone after it */
    void playHeroes3()
    {
        static const uint8_t black[256][3] = {};
        settings.game = 3;
        settingsSave();
        h3::startDrop();
        soundBegin();
        for ( ;; ) {
            bool toSets = false; /* back from the campaigns: to the page they were chosen at */
            screenPointer( false );
            while ( again || goesOn || taught || crusading ) { /* the list of scenarios, or a game goes on */
                Leave to = goesOn ? LOAD : RESTART;
                goesOn = false;
                if ( taught ) {
                    taught = false;
                    listSaves();
                    nameByMap();
                }
                else if ( crusading && to != LOAD ) {
                    crusading = false;
                    if ( !crusade() ) {
                        toSets = true;
                        break;
                    }
                    listSaves();
                    nameByMap();
                }
                else if ( again ) {
                    again = false;
                    if ( !chooseMap() )
                        break;
                    memset( &playing, 0, sizeof playing );
                    playing.head.map = heads[settings.map];
                    playing.head.difficulty = static_cast<uint8_t>( settings.difficulty );
                    listSaves(); /* the newest one's time */
                    nameByMap();
                }
                while ( to == LOAD || to == RESTART || to == HAND ) {
                    const bool came = to == HAND;
                    h3::worldDifficulty( playing.head.difficulty );
                    h3::worldRivals( true );
                    const bool loaded = loadMap( to == LOAD ? wanted : nullptr );
                    h3::loadingDrop();
                    if ( loaded )
                        to = game( came );
                    else {
                        refuse( h3::lastError ? h3::lastError : "The map could not be loaded." );
                        to = MAIN_MENU;
                    }
                }
                if ( to == QUIT ) {
                    h3::musicStop();
                    return;
                }
                if ( to == OVER && outcome.won && outcome.ofCampaign )
                    crusading = crusadeWon();
                else if ( to == OVER )
                    theEnd();
            }
            const uint64_t t = time_us_64();
            if ( !h3::menuLoad( archives.sprites, archives.pictures ) ) {
                if ( !trouble[0] )
                    refuse( h3::lastError );
                return;
            }
            int item = h3::MENU_NEW, armed = -1;
            if ( toSets ) {
                h3::menuShow( h3::PAGE_SETS );
                item = crusadeSet == 0 ? h3::SET_FIRST : crusadeSet == 1 ? h3::SET_SECOND : h3::SET_THIRD;
            }
            screenPalette( black );
            h3::menuDraw( h3screen, item, false );
            screenPalette( h3::palette );
            h3::musicPlay( "MainMenu" );
            printf( "h3: the main menu: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
            if ( trouble[0] ) {
                menuAsk( "", trouble );
                trouble[0] = 0;
            }
            const auto page = [&item]( const h3::MenuPage to ) {
                item = to == h3::PAGE_NEW && h3::menuPage() == h3::PAGE_SETS ? +h3::KIND_CAMPAIGN : to != h3::PAGE_MAIN ? 0 : h3::menuPage() == h3::PAGE_LOAD ? h3::MENU_LOAD : h3::MENU_NEW;
                h3::menuShow( to );
            };
            for ( bool gone = false; !gone; ) {
                bool go = false;
                const bool first = h3::menuPage() == h3::PAGE_MAIN;
                menuPump();
                const int under = h3::menuAt( input.x * 4 / 5, input.y * 4 / 5 );
                if ( input.moved && under >= 0 && armed < 0 )
                    item = under;
                if ( input.click && under >= 0 )
                    item = armed = under, h3::buttonSound();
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
                        item = first ? +h3::MENU_QUIT : +h3::KIND_BACK;
                        go = true;
                        break;
                    default:
                        break;
                    }
                if ( input.ask && under >= 0 )
                    menuHelp( h3::menuHelp( under ) );
                h3::menuDraw( h3screen, item, armed >= 0 && under == armed );
                if ( !go )
                    continue;
                if ( h3::menuPage() == h3::PAGE_SETS ) {
                    if ( item == h3::SET_BACK )
                        page( h3::PAGE_NEW );
                    else if ( item == h3::SET_OTHERS )
                        menuAsk( "", "Campaigns by other authors cannot be played yet." );
                    else
                        gone = chooseSet( item == h3::SET_FIRST ? 0 : item == h3::SET_SECOND ? 1 : 2 );
                    continue;
                }
                if ( !first ) {
                    switch ( item ) {
                    case h3::KIND_SINGLE:
                        gone = h3::menuPage() == h3::PAGE_NEW ? newGame( false ) : oldGame();
                        break;
                    case h3::KIND_MULTI:
                        gone = h3::menuPage() == h3::PAGE_NEW ? newGame( true ) : oldGame();
                        break;
                    case h3::KIND_BACK:
                        page( h3::PAGE_MAIN );
                        break;
                    case h3::KIND_TUTORIAL:
                        gone = h3::menuPage() == h3::PAGE_NEW ? tutorial() : oldGame(); /* all the games are in one list */
                        break;
                    default:
                        if ( h3::menuPage() == h3::PAGE_NEW )
                            page( h3::PAGE_SETS );
                        else
                            gone = oldGame();
                    }
                    continue;
                }
                switch ( item ) {
                case h3::MENU_NEW:
                    page( h3::PAGE_NEW );
                    break;
                case h3::MENU_LOAD:
                    page( h3::PAGE_LOAD );
                    break;
                case h3::MENU_SCORES:
                    gone = bestOnes();
                    break;
                case h3::MENU_CREDITS:
                    creditsRun();
                    break;
                default:
                    h3::menuDrop();
                    h3::musicStop();
                    return;
                }
            }
        }
    }

    /* there are no letters for the start page; two: Heroes I and IV are there, and a line of this page is chosen */
    constexpr int LINE_1 = 3, LINE_4 = 5;
    void noFiles( const bool two )
    {
        static uint8_t rgb[256][3] FRANK_PSRAM_BSS;
        rgb[1][0] = 255;
        rgb[1][1] = 210;
        rgb[1][2] = 90;
        memset( rgb[255], 255, 3 );
        screenClear( 0 );
        screenPalette( rgb );
        static const char * const text[] = { "HEROES " FW_VERSION " " FW_BOARD, "", nullptr, "", "Copy from the original games:", "", "Heroes I: DATA/HEROES.AGG to /heroes1/data", " MAPS/*.MAP to /heroes1/maps", "", "Heroes II: DATA/HEROES2.AGG",
                                             "  to /heroes2/data", " MAPS/*.* to /heroes2/maps", " and from fheroes2 1.1.18:", "  resurrection.h2d", "  to /heroes2/files/data", "", "Heroes III: Data/H3sprite.lod,", "  Data/H3bitmap.lod to /heroes3/data",
                                             " Maps/*.h3m to /heroes3/maps", "  Data/Heroes3.snd to /heroes3/data", " Mp3/*.mp3 to /heroes3/mp3", "", "Heroes IV: Data/*.h4r to /heroes4/data",
                                             " Maps/*.h4c to /heroes4/maps" };
        if ( two ) {
            screenText( 0, 0, "HEROES " FW_VERSION " " FW_BOARD, 1 );
            screenText( 0, LINE_1, "1  Heroes of Might and Magic I", 255 );
            screenText( 0, LINE_4, "4  Heroes of Might and Magic IV", 255 );
            screenText( 0, 8, "The page with pictures needs files of II or III.", 1 );
            return;
        }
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
            h3::campaignsOpen( DATA );
        const bool two = there( AGG );
        listMaps();
        int maps2 = 0;
        files( "/heroes2/maps", ".mp2", ".mx2", [&]( const FILINFO &, size_t ) { ++maps2; } );
        const bool one = there( AGG1 ), four = there( H4R );
        int maps1 = 0, maps4 = 0;
        if ( one )
            files( "/heroes1/maps", ".map", ".map", [&]( const FILINFO &, size_t ) { ++maps1; } );
        if ( four )
            files( "/heroes4/maps", ".h4c", ".h4c", [&]( const FILINFO &, size_t ) { ++maps4; } );
        printf( "h3: HoMM1 %s, %d maps; HoMM4 %s, %d maps\n", one ? "there" : "not there", maps1, four ? "there" : "not there", maps4 );
        printf( "h3: HoMM2 %s, %d maps; HoMM3 %s, %d maps; SRAM free %u KB\n", two ? "there" : "not there", maps2, opened ? "there" : "not there", mapCount,
                static_cast<unsigned>( frank_sram_free() / 1024 ) );
        const uint64_t t = time_us_64();
        screenPointer( false );
        const bool shown = h3::paint::skinLoad( opened ? &archives.pictures : nullptr, AGG, opened ? &archives.sprites : nullptr )
                           && h3::startLoad( { AGG, opened ? &archives.pictures : nullptr, two ? nullptr : AGG,
                                               opened ? nullptr : there( SPRITES ) ? PICTURES : SPRITES, maps2, mapCount, FW_VERSION, one ? AGG1 : nullptr, four ? H4R : nullptr, maps1, maps4, card && f_open( &saving, PAGE, FA_READ ) == FR_OK ? []( void * const to, const uint32_t n ) {
                                                   UINT done = 0;
                                                   return f_read( &saving, to, n, &done ) == FR_OK && done == n;
                                               } : static_cast<bool ( * )( void *, uint32_t )>( nullptr ) } );
        f_close( &saving );
        /* the game played last, or one that is there */
        h3::StartItem item = settings.game >= 1 ? static_cast<h3::StartItem>( h3::START_HEROES1 + settings.game - 1 ) : h3::START_HEROES2;
        for ( const h3::StartItem i : { h3::START_HEROES2, h3::START_HEROES3, h3::START_HEROES4, h3::START_HEROES1 } )
            if ( !h3::startHas( item ) && h3::startHas( i ) )
                item = i;
        h3::StartItem above = item; /* of the board's button */
        bool plainPage = false;
        if ( shown ) {
            screenPalette( black );
            h3::startTouch();
            h3::startDraw( h3screen, item );
            screenPalette( h3::palette );
            printf( "h3: the start screen: %lu ms\n", static_cast<uint32_t>( ( time_us_64() - t ) / 1000 ) );
            if ( card && h3::startNew() ) {
                bool ok = f_open( &saving, PAGE, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
                ok = ok && h3::startKeep( []( const void * const p, const uint32_t n ) {
                         UINT done = 0;
                         return f_write( &saving, p, n, &done ) == FR_OK && done == n;
                     } );
                ok = f_close( &saving ) == FR_OK && ok;
                if ( !ok )
                    f_unlink( PAGE );
                printf( "h3: the start screen kept: %d\n", ok );
            }
            boardAfterStart();
            if ( trouble[0] ) {
                menuAsk( "", trouble );
                trouble[0] = 0;
            }
        }
        else if ( const bool go1 = one && !two && !opened && heroes1There(), go4 = four && !two && !opened && heroes4There(); go1 != go4 ) { /* there are no letters for this page, and nothing to choose */
            if ( go1 )
                heroes1Start();
            heroes4Start();
        }
        else
            noFiles( plainPage = go1 );

        uint64_t received = 0;
        for ( ;; ) {
            bool go = false;
            if ( plainPage ) {
                screenPointer( true, input.x * 4 / 5, input.y * 4 / 5 );
                const int line = input.click ? input.y * 4 / 5 / 16 : -1;
                const auto pressed = []( const uint8_t k ) { return std::find( input.keys, input.keys + input.keyCount, k ) != input.keys + input.keyCount; };
                if ( line == LINE_1 || pressed( KEY_1 ) )
                    heroes1Start();
                if ( line == LINE_4 || pressed( KEY_1 + 3 ) )
                    heroes4Start();
            }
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
                case KEY_RIGHT:
                    if ( item != h3::START_BOARD )
                        item = static_cast<h3::StartItem>( ( item & ~1 ) | ( input.keys[i] == KEY_RIGHT ) );
                    break;
                case KEY_DOWN:
                    if ( item >= h3::START_HEROES3 && item != h3::START_BOARD )
                        above = item;
                    item = item >= h3::START_HEROES3 ? h3::START_BOARD : static_cast<h3::StartItem>( item + 2 );
                    break;
                case KEY_UP:
                    if ( item == h3::START_BOARD )
                        item = above >= h3::START_HEROES3 ? above : h3::START_HEROES3;
                    else if ( item >= h3::START_HEROES3 )
                        item = static_cast<h3::StartItem>( item - 2 );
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
                snprintf( s, sizeof s, "%s of the original game is not on the card, or cannot be read.", item == h3::START_HEROES2 ? AGG : item == h3::START_HEROES4 ? H4R : item == h3::START_HEROES1 ? AGG1 : there( SPRITES ) ? PICTURES : SPRITES );
                menuAsk( "", s );
            }
            else if ( item == h3::START_HEROES2 ) {
                if ( !heroes2There() ) {
                    menuAsk( "", "This firmware is without it: put the whole pico-heroes.uf2 on the board." );
                    continue;
                }
                if ( !there( EXTRA2 ) ) {
                    menuAsk( "", "Heroes II needs one more file, resurrection.h2d. The original game has none: take it from fheroes2 1.1.18 (github.com/ihhub/fheroes2, the folder files/data) and copy it to /heroes2/files/data." );
                    continue;
                }
                settings.game = 2;
                settingsSave();
                notice( "Loading Heroes II..." );
                heroes2Start();
            }
            else if ( item == h3::START_HEROES4 || item == h3::START_HEROES1 ) {
                const bool one = item == h3::START_HEROES1;
                if ( one ? !heroes1There() : !heroes4There() ) {
                    menuAsk( "", h2flashSize() < 16u << 20 ? ( one ? "Heroes I needs a board with 16 MB of flash." : "Heroes IV needs a board with 16 MB of flash." ) : "This firmware is without it: put the whole pico-heroes.uf2 on the board, not the one for 4 MB." );
                    continue;
                }
                settings.game = one ? 1 : 4;
                settingsSave();
                notice( one ? "Loading Heroes I..." : "Loading Heroes IV..." );
                if ( one )
                    heroes1Start();
                heroes4Start();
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
