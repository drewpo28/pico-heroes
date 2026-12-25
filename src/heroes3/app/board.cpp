/*
 * pico-heroes3 - the board's settings, see board.h. What they do and say is pico-heroes2's
 * (src/heroes2/src/port/board.cpp); the clocks and the date are its very code.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "board.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../board/screen.h"
#include "../board/speaker.h"
#include "../core/prefs.h"
#include "../core/sound.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "h2clock.h"
#include "h2display.h"
#include "h2speed.h"
#include "hardware/clocks.h"
#include "input.h"
#include "menu.h"
#include "pico/stdlib.h"

Settings settings;

/* core 1 reads the flash and the PSRAM only when it mixes the sound */
void h2displayHold( const bool on )
{
    speakerHold( on );
}

namespace
{
    constexpr const char * FILE_NAME = "/pico-heroes3/settings.cfg";
    const struct
    {
        const char * name;
        int * value;
        int min, max;
    } options[16] = { { "fps line", &settings.figures, 0, 1 },
                     { "card icon", &settings.icon, 0, 1 },
                     { "brightness", &settings.brightness, 1, 9 },
                     { "mouse speed", &settings.mouse, 1, 9 },
                     { "last game", &settings.game, 0, 3 },
                     { "last map", &settings.map, -1, 9999 },
                     { "difficulty", &settings.difficulty, 0, 4 },
                      { "music level", &h3::prefs.music, 0, h3::SOUND_LEVELS },
                      { "sound level", &h3::prefs.sounds, 0, h3::SOUND_LEVELS },
                      { "hdmi sound", &h3::prefs.hdmi, 0, 1 },
                      { "hero speed", &h3::prefs.hero, 0, 3 },
                      { "enemy speed", &h3::prefs.enemy, 0, 3 },
                      { "scroll speed", &h3::prefs.scroll, 0, 2 },
                      { "reminder", &h3::prefs.reminder, 0, 1 },
                      { "outlines", &h3::prefs.outlines, 0, 1 },
                      { "quick combat", &h3::prefs.quick, 0, 1 } };

    enum Item
    {
        FIGURES,
        CARD,
        BRIGHTNESS,
        MOUSE,
        SOUND,
        SPEED,
        DATE,
        INFORMATION,
        RESTART,
        FLASHING,
        ITEMS
    };
    const char * const names[ITEMS] = { "FPS Line", "Card Icon", "Brightness", "Mouse Speed", "Sound Output", "Frequency", "Date", "Information", "Restart", "USB Update" };
    const char * const helps[ITEMS] = {
        "Show frames per second, processor load and memory at the top of the screen. F12 does the same for a while.",
        "Show a memory card in the corner while the card is read (blue) or written (red), or the game is busy.",
        "Make the picture lighter or darker. The mouse wheel goes both ways.",
        "Make the mouse pointer faster or slower. The mouse wheel goes both ways.",
        "Where the sound goes: the board's own output, or the HDMI cable if the board can do it.",
        "Set the clocks of the processor, the flash and the PSRAM. The board restarts with them, and goes back to these if they do not work.",
        "Set the date and time that saved games are marked with. The board has no clock of its own: after power off the time goes on from the last save.",
        "Show the board, the firmware, the memory and the card.",
        "Start the board anew.",
        "Restart the board to take a new firmware over its USB cable, as with the BOOTSEL button.",
    };

    void apply()
    {
        screenIcon( settings.icon );
        screenBrightness( settings.brightness );
        inputMouseSpeed( settings.mouse );
        h3::soundLevel( h3::prefs.sounds, h3::prefs.music );
    }

    h2speed wanted;

    void selectSpeed()
    {
        if ( !h2speedCanKeep() ) {
            menuAsk( "Frequency", "There is no room in this board's flash to keep the choice." );
            return;
        }
        static const char * const about[3] = { "The clock of the processor: 252 MHz is the usual one. A faster one makes the game faster, and the board warmer.",
                                               "The clock of the flash, where the program and the small pictures are.",
                                               "The clock of the PSRAM, where the map and the big pictures are." };
        wanted = h2speedNow();
        h3::DialogLook l;
        l.w = 380;
        l.title = "Frequency";
        l.rows = l.visible = 3;
        l.helpLines = 4;
        l.buttons[0] = "Okay";
        l.buttons[1] = "Cancel";
        l.row = []( const int i, h3::DialogRow & to ) {
            static const char * const parts[3] = { "Processor", "Flash", "PSRAM" };
            const int mhz[3] = { wanted.cpu, wanted.cpu / wanted.flash, wanted.cpu / wanted.psram };
            strcpy( to.name, parts[i] );
            snprintf( to.value, sizeof to.value, "%d MHz", mhz[i] );
        };
        h3::Dialog d;
        if ( !d.open( l, h3screen ) )
            return;
        for ( ;; ) {
            l.help = l.focus < 3 ? about[l.focus] : "";
            const MenuAct a = menuWait( d, l, false, 50 );
            if ( a.what == MenuAct::TICK )
                continue;
            if ( a.what == MenuAct::CANCEL || a.item == 4 )
                break;
            if ( a.item == 3 ) {
                if ( wanted == h2speedNow() )
                    break;
                if ( menuAsk( "Frequency",
                              "Restart the board with these clocks now? You will be asked to confirm them. If you cannot, switch the board off and on: the clocks of now come back.",
                              "Yes", "No" ) )
                    continue;
                settingsSave();
                if ( h2speedTry( wanted ) )
                    frank_reboot_clean( false );
                menuAsk( "Frequency", "The choice could not be written to the flash." );
                break;
            }
            const bool click = a.what == MenuAct::PICK;
            const int step = click ? 1 : a.step;
            if ( a.item == 0 )
                wanted = h2speedNextCpu( wanted, step, click );
            else if ( a.item == 1 )
                wanted.flash = h2speedNextDivider( wanted, wanted.flash, step, click );
            else
                wanted.psram = h2speedNextDivider( wanted, wanted.psram, step, click );
        }
        d.close( h3screen );
    }

    struct Field
    {
        const char * name;
        int min, max, value;
    } fields[5] = { { "Day", 1, 31, 0 }, { "Month", 1, 12, 0 }, { "Year", 2000, 2099, 0 }, { "Hour", 0, 23, 0 }, { "Minute", 0, 59, 0 } };

    bool selectDate()
    {
        const tm now = h2clockGet();
        const int is[5] = { now.tm_mday, now.tm_mon + 1, now.tm_year + 1900, now.tm_hour, now.tm_min };
        for ( int i = 0; i < 5; ++i )
            fields[i].value = std::max( fields[i].min, std::min( is[i], fields[i].max ) );
        h3::DialogLook l;
        l.w = 320;
        l.title = "Date";
        l.rows = l.visible = 5;
        l.buttons[0] = "Okay";
        l.buttons[1] = "Cancel";
        l.row = []( const int i, h3::DialogRow & to ) {
            strcpy( to.name, fields[i].name );
            snprintf( to.value, sizeof to.value, i == 2 ? "%d" : "%02d", fields[i].value );
        };
        h3::Dialog d;
        if ( !d.open( l, h3screen ) )
            return false;
        bool set = false;
        for ( ;; ) {
            const MenuAct a = menuWait( d, l );
            if ( a.what == MenuAct::CANCEL || a.item == 6 )
                break;
            if ( a.item == 5 ) {
                h2clockSet( fields[2].value, fields[1].value, fields[0].value, fields[3].value, fields[4].value );
                set = true;
                break;
            }
            Field & f = fields[a.item];
            f.value += a.what == MenuAct::PICK ? 1 : a.step;
            f.value = f.value > f.max ? f.min : f.value < f.min ? f.max : f.value;
        }
        d.close( h3screen );
        return set;
    }

    void showInformation()
    {
        DWORD clusters = 0;
        FATFS * fs = nullptr;
        char card[48] = "?";
        if ( f_getfree( "", &clusters, &fs ) == FR_OK )
            snprintf( card, sizeof card, "%.1f of %.1f GB free", static_cast<double>( static_cast<uint64_t>( clusters ) * fs->csize ) / 2097152,
                      static_cast<double>( static_cast<uint64_t>( fs->n_fatent - 2 ) * fs->csize ) / 2097152 );
        const unsigned up = static_cast<unsigned>( time_us_64() / 1000000 );
        const h2speed s = h2speedNow();
        char text[400];
        snprintf( text, sizeof text,
                  FW_BOARD_NAME "\n\nFirmware " FW_VERSION ", " __DATE__ "\nProcessor: %u MHz\nFlash: %u MHz, PSRAM: %u MHz\nMemory: %.1f of %.1f MB\nCard: %s\nRunning for %u:%02u:%02u",
                  static_cast<unsigned>( clock_get_hz( clk_sys ) / 1000000 ), s.cpu / s.flash, s.cpu / s.psram, ( frank_psram_size() - frank_psram_free() ) / 1048576.0,
                  frank_psram_size() / 1048576.0, card, up / 3600, up / 60 % 60, up % 60 );
        menuAsk( "Information", text );
    }
}

void settingsLoad()
{
    static FIL f;
    char text[640];
    UINT n = 0;
    if ( f_open( &f, FILE_NAME, FA_READ ) == FR_OK ) {
        f_read( &f, text, sizeof text - 1, &n );
        f_close( &f );
        for ( const auto & o : options )
            if ( const char * p = strstr( text, o.name ) )
                if ( ( p = strchr( p, '=' ) ) )
                    *o.value = std::max( o.min, std::min( atoi( p + 1 ), o.max ) );
    }
    apply();
}

void settingsSave()
{
    static FIL f;
    char text[420];
    int n = 0;
    for ( const auto & o : options )
        n += snprintf( text + n, sizeof text - n, "%s = %d\n", o.name, *o.value );
    UINT done = 0;
    screenCard( true );
    if ( f_open( &f, FILE_NAME, FA_CREATE_ALWAYS | FA_WRITE ) != FR_OK ) {
        printf( "h3: the settings are not saved\n" );
        return;
    }
    if ( f_write( &f, text, n, &done ) != FR_OK || static_cast<int>( done ) != n )
        printf( "h3: the settings are not saved\n" );
    f_close( &f );
}

void boardAfterStart()
{
    if ( h2speedOnTrial() ) {
        const h2speed s = h2speedNow();
        const uint64_t until = time_us_64() + 20 * 1000000;
        char text[160];
        h3::DialogLook l;
        l.title = "Frequency";
        l.text = text;
        l.buttons[0] = "Yes";
        l.buttons[1] = "No";
        l.focus = 1;
        h3::Dialog d;
        bool keep = false, open = false;
        for ( ;; ) {
            const int left = static_cast<int>( ( static_cast<int64_t>( until - time_us_64() ) + 999999 ) / 1000000 );
            if ( left <= 0 )
                break;
            snprintf( text, sizeof text, "Processor: %u MHz\nFlash: %u MHz, PSRAM: %u MHz\n\nKeep these clocks? %d", s.cpu, s.cpu / s.flash, s.cpu / s.psram, left );
            if ( !open && !( open = d.open( l, h3screen ) ) )
                break;
            const MenuAct a = menuWait( d, l, false, 100 );
            if ( a.what == MenuAct::CANCEL )
                break;
            if ( a.what == MenuAct::PICK ) {
                keep = a.item == 0;
                break;
            }
        }
        if ( keep ) {
            h2speedKeep();
            d.close( h3screen );
            return;
        }
        h2speedDrop();
        frank_reboot_clean( false );
    }
    if ( h2speedWentBack() )
        menuAsk( "Frequency", "The board did not work at the chosen clocks, or they were not confirmed. The ones before are back." );
}

void boardDialog()
{
    h3::DialogLook l;
    l.title = "Board settings";
    l.rows = l.visible = ITEMS;
    l.helpLines = 4;
    l.buttons[0] = "Okay";
    l.row = []( const int i, h3::DialogRow & to ) {
        strcpy( to.name, names[i] );
        const tm now = h2clockGet();
        switch ( i ) {
        case FIGURES:
        case CARD:
            strcpy( to.value, ( i == CARD ? settings.icon : settings.figures ) ? "On" : "Off" );
            break;
        case BRIGHTNESS:
        case MOUSE:
            snprintf( to.value, sizeof to.value, "%d", i == MOUSE ? settings.mouse : settings.brightness );
            break;
        case SOUND:
            strcpy( to.value, h3::prefs.hdmi && speakerHasHdmi() ? "HDMI" : "Board" );
            break;
        case SPEED:
            snprintf( to.value, sizeof to.value, "%d MHz", h2speedNow().cpu );
            break;
        case DATE:
            snprintf( to.value, sizeof to.value, "%02d.%02d.%04d", now.tm_mday, now.tm_mon + 1, now.tm_year + 1900 );
            break;
        default:
            break;
        }
    };
    l.help = helps[0];
    h3::Dialog d;
    if ( !d.open( l, h3screen ) )
        return;
    bool save = false;
    for ( ;; ) {
        l.help = l.focus < ITEMS ? helps[l.focus] : "";
        const MenuAct a = menuWait( d, l, false, 50 );
        if ( a.what == MenuAct::TICK )
            continue;
        if ( a.what == MenuAct::CANCEL || a.item == ITEMS )
            break;
        /* a click goes round, the wheel stops at the ends */
        const bool click = a.what == MenuAct::PICK;
        const auto next = [&]( const int v ) { return click ? v % 9 + 1 : std::max( 1, std::min( v + a.step, 9 ) ); };
        switch ( a.item ) {
        case FIGURES:
            settings.figures = !settings.figures;
            save = true;
            break;
        case CARD:
            settings.icon = !settings.icon;
            save = true;
            break;
        case BRIGHTNESS:
            settings.brightness = next( settings.brightness );
            save = true;
            break;
        case MOUSE:
            settings.mouse = next( settings.mouse );
            save = true;
            break;
        case SOUND:
            if ( speakerHasHdmi() ) {
                h3::prefs.hdmi = !h3::prefs.hdmi;
                save = true;
                speakerStart( h3::prefs.hdmi );
            }
            break;
        case SPEED:
            if ( click )
                selectSpeed();
            break;
        case DATE:
            save = ( click && selectDate() ) || save;
            break;
        case INFORMATION:
            if ( click )
                showInformation();
            break;
        case RESTART:
        case FLASHING:
            if ( click
                 && !menuAsk( names[a.item],
                              a.item == RESTART ? "Restart the board now?"
                                                : "Restart the board as a USB disk now? Connect it to a computer and copy a new firmware (.uf2) to that disk.",
                              "Yes", "No" ) ) {
                if ( save )
                    settingsSave();
                frank_reboot_clean( a.item == FLASHING );
            }
            break;
        default:
            break;
        }
        apply();
    }
    d.close( h3screen );
    if ( save )
        settingsSave();
}
