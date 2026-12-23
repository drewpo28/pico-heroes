/*
 * pico-heroes3 - the test firmware: can the board show Heroes III's screens fast enough with
 * the sprites in a swap file on the card and a small part of them in PSRAM?
 *
 * From the card: /heroes3/data/H3sprite.lod, H3bitmap.lod and /heroes3/maps/ *.h3m of the
 * original game. It measures, writes /pico-heroes3/test-<board>.txt and then lets one look:
 *   1-4 screens, V how 800x600 goes into 640x480, C the cache, N next map, U the level under,
 *   F figures, R measure again; the mouse, the arrows or a pad move the view.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "../core/scene.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"
#include "../board/receive.h"
#include "../board/screen.h"

/* a mouse and keys from the PC through the debug probe (tools/remote.sh) */
extern "C" {
volatile struct
{
    uint32_t x, y, buttons, key, seq;
} h3remote;
}

namespace
{
    constexpr const char * DATA = "/heroes3/data";
    constexpr const char * MAPS = "/heroes3/maps";
    constexpr const char * OWN = "/pico-heroes3";
    constexpr const char * FIRST_MAP = "/heroes3/maps/Myth and Legend.h3m"; /* a big one: 564 sprites */

    uint8_t band[h3::GAME_W * h3::BAND_H] __attribute__( ( aligned( 4 ) ) );
    h3::Archives archives;
    bool ready;
    char mapFile[300];
    int mapNumber;

    enum Look
    {
        FOLLOW, /* the window goes with the pointer all the time */
        EDGE,   /* the window moves when the pointer reaches its side */
        SCALE,
        LOOKS
    };
    const char * const lookNames[LOOKS] = { "window, follows", "window, at the edge", "scaled 0.8" };
    int look = SCALE;
    int pointX = 400, pointY = 300, winX = 80, winY = 60;
    h3::Sprite * cursor;
    bool figures = true;
    char figureLine[120];
    uint32_t cacheKb = 2048;

    bool touched;     /* somebody is here: the screens do not change by themselves */
    bool reading;     /* the report is on the screen */
    uint64_t changed; /* when the screen last changed */

    char report[6000] FRANK_PSRAM_BSS;
    size_t reportLen;
    char lines[30][54] FRANK_PSRAM_BSS;
    int reportRow;

    __attribute__( ( format( printf, 1, 2 ) ) ) void say( const char * fmt, ... )
    {
        char s[120];
        va_list ap;
        va_start( ap, fmt );
        vsnprintf( s, sizeof s, fmt, ap );
        va_end( ap );
        printf( "h3: %s\n", s );
        const int n = snprintf( report + reportLen, sizeof report - reportLen, "%s\r\n", s );
        if ( n > 0 && reportLen + n < sizeof report )
            reportLen += n;
        if ( reportRow == 30 ) {
            memmove( lines[0], lines[1], sizeof lines - sizeof lines[0] );
            --reportRow;
        }
        snprintf( lines[reportRow++], sizeof lines[0], "%s", s );
    }

    void showReport()
    {
        static uint8_t rgb[256][3];
        memset( rgb[h3::PAL_WHITE], 255, 3 );
        screenClear( 0 );
        h3::touchAll();
        screenPalette( rgb );
        for ( int i = 0; i < reportRow; ++i )
            screenText( 0, i, lines[i], h3::PAL_WHITE );
    }

    void saveReport()
    {
        char name[48];
        snprintf( name, sizeof name, "%s/test-%s.txt", OWN, FW_BOARD );
        static FIL f;
        UINT done = 0;
        bool ok = f_open( &f, name, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = f_write( &f, report, reportLen, &done ) == FR_OK && done == reportLen;
            ok = f_close( &f ) == FR_OK && ok;
        }
        printf( "h3: %s %s\n", name, ok ? "written" : "NOT written" );
    }

    /* the n-th map of the card; false: there are fewer */
    bool nameMap( const int n )
    {
        static FFDIR d;
        static FILINFO i;
        if ( f_opendir( &d, MAPS ) != FR_OK )
            return false;
        int k = 0;
        bool found = false;
        while ( !found && f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            if ( len > 4 && !strcasecmp( i.fname + len - 4, ".h3m" ) && k++ == n ) {
                snprintf( mapFile, sizeof mapFile, "%s/%s", MAPS, i.fname );
                found = true;
            }
        }
        f_closedir( &d );
        return found;
    }

    void over( const h3::Band & b )
    {
        if ( figures )
            h3::textDraw( b, 4, 2, figureLine, h3::PAL_WHITE );
        if ( cursor ) {
            const int x = look == SCALE ? pointX * 4 / 5 : pointX - winX;
            const int y = look == SCALE ? pointY * 4 / 5 : pointY - winY;
            h3::draw( b, *cursor, 0, x, y );
        }
    }

    int overs( h3::Over * o )
    {
        static bool had;
        static char was[sizeof figureLine];
        int n = 0;
        if ( cursor ) {
            const h3::Frame & f = cursor->frame[0];
            o[n++] = { static_cast<int16_t>( pointX * 4 / 5 + f.x ), static_cast<int16_t>( pointY * 4 / 5 + f.y ), static_cast<int16_t>( f.w ),
                       static_cast<int16_t>( f.h ), false };
        }
        if ( figures || had )
            o[n++] = { 0, 0, SCREEN_W, 16, strcmp( was, figureLine ) != 0 || had != figures };
        had = figures;
        strcpy( was, figureLine );
        return n;
    }

    void placeWindow()
    {
        constexpr int MX = h3::GAME_W - SCREEN_W, MY = h3::GAME_H - SCREEN_H, EDGE_PX = 24;
        if ( look == FOLLOW ) {
            winX = pointX * MX / ( h3::GAME_W - 1 );
            winY = pointY * MY / ( h3::GAME_H - 1 );
            return;
        }
        if ( pointX < winX + EDGE_PX )
            winX = pointX - EDGE_PX;
        if ( pointX > winX + SCREEN_W - EDGE_PX )
            winX = pointX - SCREEN_W + EDGE_PX;
        if ( pointY < winY + EDGE_PX )
            winY = pointY - EDGE_PX;
        if ( pointY > winY + SCREEN_H - EDGE_PX )
            winY = pointY - SCREEN_H + EDGE_PX;
        winX = winX < 0 ? 0 : winX > MX ? MX : winX;
        winY = winY < 0 ? 0 : winY > MY ? MY : winY;
    }

    void show()
    {
        placeWindow();
        h3::Over o[2];
        const int n = overs( o );
        h3::present( h3screen, band, look == SCALE ? h3::SCALED : h3::WINDOW, winX, winY, over, o, n );
    }

    /* the cache's memory is lent to the loading: whole DEFs are unpacked then */
    bool load( const h3::Screen s )
    {
        static const uint8_t black[256][3] = {};
        cursor = nullptr;
        screenPalette( black );
        h3::cacheSize( 0 );
        h3::stats = {};
        const uint64_t t = time_us_64();
        bool ok = h3::screenLoad( archives, s, mapFile, true );
        const uint32_t ms = static_cast<uint32_t>( ( time_us_64() - t ) / 1000 );
        if ( !ok ) {
            say( "%s: %s", h3::screenNames[s], h3::lastError );
            return false;
        }
        const h3::Stats & st = h3::stats;
        say( "%s: loaded in %lu ms", h3::screenNames[s], ms );
        say( " read %lu KB %lu ms, inflate %lu KB %lu ms", st.readBytes / 1024, static_cast<uint32_t>( st.readUs / 1000 ), st.inflatedBytes / 1024,
             static_cast<uint32_t>( st.inflateUs / 1000 ) );
        say( " pack %lu ms, swap %lu KB %lu ms, %d sprites", static_cast<uint32_t>( st.packUs / 1000 ), st.packedBytes / 1024,
             static_cast<uint32_t>( st.writeUs / 1000 ), h3::spriteCount() );
        say( " palette %lu ms, recolouring %lu ms", static_cast<uint32_t>( st.paletteUs / 1000 ), static_cast<uint32_t>( st.remapUs / 1000 ) );
        say( " PSRAM free %u KB, palette %.1f dB", static_cast<unsigned>( frank_psram_free() / 1024 ), h3::palettePsnr() );
        while ( !h3::cacheSize( cacheKb * 1024 ) && cacheKb > 256 )
            cacheKb /= 2;
        cursor = h3::spriteLoad( archives.sprites, "cradvntr.def" ); /* loaded already: this finds it */
        figureLine[0] = 0;
        show();
        screenPalette( h3::palette );
        return true;
    }

    struct Meter
    {
        uint32_t frames = 0, worst = 0, pages, bytes, px;
        uint64_t sum = 0, pageUs;
        Meter()
        {
            pages = h3::stats.pages;
            bytes = h3::stats.pageBytes;
            px = h3::stats.drawnPx;
            pageUs = h3::stats.pageUs;
        }
        void frame()
        {
            const uint64_t t = time_us_64();
            show();
            const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
            sum += us;
            worst = us > worst ? us : worst;
            ++frames;
            h3::alive();
        }
        void tell( const char * what ) const
        {
            say( " %s: %.1f ms a frame, worst %.0f", what, sum / 1000.0 / frames, worst / 1000.0 );
            say( "  drawn %.0f%%; card %.1f ms: %.1f sprites, %.1f KB", ( h3::stats.drawnPx - px ) / 4800.0 / frames, ( h3::stats.pageUs - pageUs ) / 1000.0 / frames,
                 static_cast<double>( h3::stats.pages - pages ) / frames, ( h3::stats.pageBytes - bytes ) / 1024.0 / frames );
        }
    };

    void cardTest()
    {
        h3::File * f = h3::fileOpen( "/heroes3/data/H3sprite.lod", false );
        uint8_t * p = static_cast<uint8_t *>( frank_psram_malloc( 65536 ) );
        if ( f && p ) {
            uint64_t t = time_us_64();
            bool ok = true;
            for ( uint32_t i = 0; i < 64; ++i )
                ok = h3::fileRead( f, i * 65536, p, 65536 ) && ok;
            const float mbs = 64 * 65536.0f / static_cast<float>( time_us_64() - t );
            uint32_t r = 1;
            t = time_us_64();
            for ( int i = 0; i < 200; ++i ) {
                r = r * 1664525 + 1013904223;
                ok = h3::fileRead( f, ( r >> 8 ) % ( h3::fileSize( f ) - 8192 ), p, 2500 ) && ok;
                h3::alive();
            }
            say( "card: %.2f MB/s, a sprite (2.5 KB) %.2f ms%s", mbs, static_cast<float>( time_us_64() - t ) / 200000, ok ? "" : " ERRORS" );
        }
        if ( f )
            h3::fileClose( f );
        free( p );
    }

    void run( const char * )
    {
        reportLen = 0;
        reportRow = 0;
        say( "%s %s %s, %lu MHz, %s", FW_NAME, FW_VERSION, FW_BOARD, clock_get_hz( clk_sys ) / 1000000, frank_video_backend() );
        if ( !ready ) {
            say( "%s: %s", DATA, h3::lastError );
            say( "Copy from the original game to the card:" );
            say( " Data/H3sprite.lod, Data/H3bitmap.lod to %s", DATA );
            say( " Maps/*.h3m to %s", MAPS );
            showReport();
            return;
        }
        const int lookWas = look;
        const uint32_t cacheWas = cacheKb;
        showReport();
        cardTest();
        figures = false;
        cacheKb = 1024;
        if ( load( h3::ADVENTURE ) ) {
            say( " %s: %dx%d, %d objects", h3::map().name, h3::map().size, h3::map().size, h3::map().things );
            static const uint16_t sizes[] = { 4096, 2048, 1024 };
            for ( const int l : { FOLLOW, SCALE } )
                for ( const uint32_t kb : sizes ) {
                    if ( l == FOLLOW && kb != 2048 )
                        continue;
                    look = l;
                    if ( !h3::cacheSize( kb * 1024 ) ) {
                        say( " no %lu KB for the cache", kb );
                        continue;
                    }
                    h3::viewSet( 0, h3::map().size * 16 - 273, 0 );
                    show();
                    Meter m;
                    for ( int i = 0; i < 300; ++i ) { /* a fast scroll: right, down and back, half a tile a frame */
                        const int right = h3::map().size * 32 - 594;
                        const int at = h3::viewX();
                        static int dir;
                        if ( !i || at == 0 )
                            dir = 16;
                        if ( at >= right )
                            dir = -16;
                        h3::viewMove( dir, i & 1 ? 8 : 0 );
                        h3::screenStep( 40 );
                        m.frame();
                    }
                    char what[40];
                    snprintf( what, sizeof what, "%s, cache %lu KB", l == SCALE ? "scaled" : "window", kb );
                    m.tell( what );
                }
            /* a walking hero's pace, a view that stands, and all of it drawn anew */
            static const char * const pace[] = { "a step of 5 px", "standing", "all anew" };
            for ( int k = 0; k < 3; ++k ) {
                h3::viewSet( 0, h3::map().size * 16 - 273, 0 );
                show();
                Meter m;
                for ( int i = 0; i < 200; ++i ) {
                    if ( k == 0 )
                        h3::viewMove( 5, 0 );
                    if ( k == 2 )
                        h3::touchAll();
                    h3::screenStep( 40 );
                    m.frame();
                }
                m.tell( pace[k] );
            }
        }
        cacheKb = 2048;
        for ( const h3::Screen s : { h3::TOWN, h3::BATTLE, h3::HERO } )
            if ( load( s ) )
                for ( const int l : { FOLLOW, SCALE } ) {
                    look = l;
                    show();
                    Meter m;
                    for ( int i = 0; i < 200; ++i ) {
                        h3::screenStep( 40 );
                        m.frame();
                    }
                    m.tell( l == SCALE ? "scaled" : "window" );
                }
        look = lookWas;
        cacheKb = cacheWas;
        figures = true;
        say( "SRAM free %u KB, core 1's stack %u", static_cast<unsigned>( frank_sram_free() / 1024 ), frank_core1_stack_used() );
        saveReport();
        showReport();
        reading = true;
        touched = false;
        changed = time_us_64();
        printf( "h3: DONE\n" );
    }

    uint32_t arrows;    /* held: 1 left 2 right 4 up 8 down */

    void go( const int s )
    {
        if ( !load( static_cast<h3::Screen>( s ) ) )
            showReport();
    }

    void key( const uint8_t k )
    {
        touched = true;
        const h3::Screen now = h3::screenNow();
        switch ( k ) {
        case 0x1E:
        case 0x1F:
        case 0x20:
        case 0x21:
            go( k - 0x1E );
            break;
        case 0x2B: /* Tab */
        case 0x2C: /* Space */
            go( ( now + 1 ) % h3::SCREENS );
            break;
        case 0x19: /* V */
            look = ( look + 1 ) % LOOKS;
            break;
        case 0x06: /* C */
            cacheKb = cacheKb >= 4096 ? 512 : cacheKb * 2;
            while ( !h3::cacheSize( cacheKb * 1024 ) && cacheKb > 256 )
                cacheKb /= 2;
            break;
        case 0x11: /* N */
            if ( !nameMap( ++mapNumber ) ) {
                mapNumber = 0;
                nameMap( 0 );
            }
            go( h3::ADVENTURE );
            break;
        case 0x18: /* U */
            if ( now == h3::ADVENTURE )
                h3::viewSet( h3::viewX(), h3::viewY(), !h3::viewZ() );
            break;
        case 0x09: /* F */
            figures = !figures;
            break;
        case 0x15: /* R */
            run( "" );
            break;
        default:
            break;
        }
    }

    void input( const uint32_t ms )
    {
        frank_input_poll();
        frank_key_t k;
        while ( frank_input_key( &k ) ) {
            if ( k.key >= 0x4F && k.key <= 0x52 ) {
                static const uint8_t bit[4] = { 2, 1, 8, 4 };
                touched = true;
                if ( k.down )
                    arrows |= bit[k.key - 0x4F];
                else
                    arrows &= ~bit[k.key - 0x4F];
            }
            else if ( k.down )
                key( k.key );
        }
        int dx = 0, dy = 0, wheel = 0;
        uint8_t buttons = 0;
        frank_input_mouse( &dx, &dy, &wheel, &buttons );
        if ( dx || dy || buttons )
            touched = true;
        pointX += dx;
        pointY -= dy;

        const uint32_t pad = frank_input_pad( 0 );
        static uint32_t padWas;
        if ( pad )
            touched = true;
        if ( pad & ~padWas & FRANK_PAD_START )
            key( 0x2B );
        if ( pad & ~padWas & FRANK_PAD_SELECT )
            key( 0x19 );
        padWas = pad;
        const int step = static_cast<int>( ms ) * 3 / 10;
        pointX += ( pad & FRANK_PAD_RIGHT ? step : 0 ) - ( pad & FRANK_PAD_LEFT ? step : 0 );
        pointY += ( pad & FRANK_PAD_DOWN ? step : 0 ) - ( pad & FRANK_PAD_UP ? step : 0 );
        if ( pad & FRANK_PAD_SOUTH )
            buttons |= 1;

        static uint32_t seen;
        static uint8_t remoteButtons;
        if ( h3remote.seq != seen ) {
            seen = h3remote.seq;
            touched = true;
            pointX = static_cast<int>( h3remote.x );
            pointY = static_cast<int>( h3remote.y );
            remoteButtons = static_cast<uint8_t>( h3remote.buttons );
            if ( h3remote.key )
                key( static_cast<uint8_t>( h3remote.key ) );
        }
        buttons |= remoteButtons;
        pointX = pointX < 0 ? 0 : pointX >= h3::GAME_W ? h3::GAME_W - 1 : pointX;
        pointY = pointY < 0 ? 0 : pointY >= h3::GAME_H ? h3::GAME_H - 1 : pointY;

        if ( h3::screenNow() == h3::ADVENTURE ) {
            const int go = static_cast<int>( ms );
            h3::viewMove( ( arrows & 2 || pointX > h3::GAME_W - 5 ? go : 0 ) - ( arrows & 1 || pointX < 4 ? go : 0 ),
                          ( arrows & 8 || pointY > h3::GAME_H - 5 ? go : 0 ) - ( arrows & 4 || pointY < 4 ? go : 0 ) );
            if ( buttons & 1 && pointX >= 630 && pointX < 774 && pointY >= 26 && pointY < 170 )
                h3::viewSet( ( pointX - 630 ) * h3::map().size * 32 / 144 - 297, ( pointY - 26 ) * h3::map().size * 32 / 144 - 273, h3::viewZ() );
        }
    }
}

int main()
{
    frank_init( FW_NAME, FW_VERSION );
    screenStart();
    frank_input_init();
    if ( frank_sd_mount() == FR_OK ) {
        f_mkdir( OWN );
        ready = archives.open( DATA );
        if ( ready ) {
            snprintf( mapFile, sizeof mapFile, "%s", FIRST_MAP );
            if ( f_stat( mapFile, nullptr ) != FR_OK && !nameMap( 0 ) ) {
                h3::lastError = "no maps";
                ready = false;
            }
        }
        char swap[40];
        snprintf( swap, sizeof swap, "%s/swap.bin", OWN );
        ready = ready && h3::swapOpen( swap, archives.sprites ) && h3::textLoad( archives.pictures, "smalfont.fnt" );
    }
    else
        h3::lastError = "no card";
    frank_console_add( "run", run, "the test again" );
    frank_watchdog_start( 8000 );
    frank_boot_ok();
    run( "" );

    /* the figures stay for a while, then the screens by turns until somebody comes */
    uint64_t last = time_us_64(), second = last;
    uint32_t frames = 0, drawUs = 0;
    int drift = 1;
    for ( ;; ) {
        frank_crumb( 100, 0 );
        h3::alive();
        frank_console_poll( nullptr, nullptr );
        if ( receive() && !ready )
            showReport();
        const uint64_t now = time_us_64();
        const uint32_t ms = static_cast<uint32_t>( ( now - last ) / 1000 );
        last = now;
        if ( !ready ) {
            sleep_ms( 5 );
            continue;
        }
        const h3::Screen was = h3::screenNow();
        input( ms > 100 ? 100 : ms );
        if ( reading ) {
            if ( !touched && time_us_64() - changed < 30000000 ) {
                sleep_ms( 5 );
                continue;
            }
            reading = false;
            if ( h3::screenNow() == was )
                go( h3::ADVENTURE );
            changed = last = time_us_64();
            continue;
        }
        if ( h3::screenNow() == h3::SCREENS ) {
            sleep_ms( 5 );
            continue;
        }
        if ( !touched ) {
            if ( time_us_64() - changed > 20000000 ) {
                go( ( was + 1 ) % h3::SCREENS );
                changed = last = time_us_64();
                continue;
            }
            const int at = h3::viewX();
            h3::viewMove( drift * static_cast<int>( ms > 100 ? 100 : ms ) / 4, 0 );
            if ( at == h3::viewX() && ms > 8 )
                drift = -drift;
        }
        h3::screenStep( ms > 100 ? 100 : ms );
        const uint64_t t = time_us_64();
        show();
        drawUs += static_cast<uint32_t>( time_us_64() - t );
        ++frames;
        if ( now - second > 1000000 ) {
            static uint32_t pages;
            snprintf( figureLine, sizeof figureLine, "%lu fps, %.1f ms a frame, %lu sprites from the card, cache %lu KB, %s",
                      static_cast<uint32_t>( frames * 1000000ull / ( now - second ) ), drawUs / 1000.0 / frames, h3::stats.pages - pages, cacheKb,
                      lookNames[look] );
            pages = h3::stats.pages;
            frames = drawUs = 0;
            second = now;
        }
        if ( ms < 8 )
            sleep_ms( 8 - ms );
    }
}
