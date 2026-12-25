/*
 * pico-heroes2 - the engine's 640x480 8-bit frame on the board's output.
 *
 * The engine draws into its own Display image (in PSRAM, as all it allocates);
 * h2frame() copies the part that changed into the SRAM frame below, which core 1
 * scans out. The copy is the CPU's: no DMA from PSRAM while the picture runs.
 *
 * Two things are put over the picture as its lines go out, in a copy of the line, so the
 * frame stays the engine's and they do not flicker: at the top right a memory card while
 * the card is at work or the engine has shown nothing for a while without sleeping (blue,
 * red when it writes; after the drive icons of pico-speccy and pico-amiga), and, F12, the
 * bar with perf.cpp's figures (bar.cpp makes it). Their code and data are in SRAM.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "frank/platform.h"
#include "frank/video.h"
#include "font5x7.h"
#include "h2bar.h"
#include "h2compose.h"
#include "h2display.h"
#include "h2pager.h"
#include "h2perf.h"
#include "h2sound.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace
{
    constexpr int W = 640;
    constexpr int H = 480;

    uint8_t frame[W * H] __attribute__( ( aligned( 4 ) ) );

    /* ---- what core 1 draws: all in SRAM ---- */
    h2barLook bar;
    h2barText barText = { {}, {} };
    volatile uint32_t rowNow; /* the line asked for last */
    volatile bool barReady; /* made, and the palette is the one it was made for (a video has its own) */
    H2_PSRAM_BSS uint8_t barRgb[256 * 3];
    volatile bool osdOn;
    volatile bool iconOn = true;
    int brightness = 5;
    H2_PSRAM_BSS uint8_t engineRgb[256 * 3]; /* the palette as the engine gave it */
    H2_PSRAM_BSS uint8_t shownRgb[256 * 3];
    bool paletteWaits; /* for the frame it is for */

    constexpr int ICON = 16;
    constexpr int ICON_X = W - ICON - 6;
    constexpr int ICON_Y = 6;
    constexpr int ICON_Y_BAR = BAR_H + 4;
    constexpr uint32_t ICON_HOLD_US = 500000;
    constexpr int32_t BUSY_AFTER_US = 400000;

    /* K outline, B body, W contacts and label; two bits a pixel, the left one highest */
    constexpr uint32_t iconRow( const char * s )
    {
        uint32_t v = 0;
        for ( int i = 0; i < ICON; ++i )
            v = v << 2 | ( s[i] == 'K' ? 1 : s[i] == 'B' ? 2 : s[i] == 'W' ? 3 : 0 );
        return v;
    }
    uint32_t __not_in_flash( "icon" ) icon[ICON] = {
        iconRow( "KKKKKKKKKKKK...." ), iconRow( "KBBBBBBBBBBBK..." ), iconRow( "KBWWBWWBWWBBBK.." ), iconRow( "KBWWBWWBWWBBBBK." ),
        iconRow( "KBWWBWWBWWBWWBBK" ), iconRow( "KBWWBWWBWWBWWBBK" ), iconRow( "KBBBBBBBBBBBBBBK" ), iconRow( "KBBBBBBBBBBBBBBK" ),
        iconRow( "KBWWWWWWWWWWWWBK" ), iconRow( "KBWWWWWWWWWWWWBK" ), iconRow( "KBWKKKKKKKKKKWBK" ), iconRow( "KBWWWWWWWWWWWWBK" ),
        iconRow( "KBWKKKKKKKKWWWBK" ), iconRow( "KBWWWWWWWWWWWWBK" ), iconRow( "KBBBBBBBBBBBBBBK" ), iconRow( "KKKKKKKKKKKKKKKK" ),
    };

    volatile uint32_t lastShownUs; /* the engine's last frame, or its last sleep */
    volatile bool asleep;
    volatile uint32_t cardReads;   /* core 0: the card taken for this */
    volatile uint32_t cardWrites;
    volatile int iconLit;          /* core 1: 0 off, 1 reading or busy, 2 writing */

    volatile uint8_t ink = 255;
    volatile uint8_t paper = 0;
    volatile uint8_t blue = 0;
    volatile uint8_t red = 0;

    uint8_t lines[2][W] __attribute__( ( aligned( 4 ) ) ); /* one may be in use while the next is made */

    /* in the line interrupt. Its loops must not become calls of memcpy(), which is in the flash */
    __attribute__( ( optimize( "no-tree-loop-distribute-patterns" ) ) ) const uint8_t * __not_in_flash_func( row )( uint32_t y )
    {
        rowNow = y;
        const bool withBar = osdOn && barReady;
        const uint32_t ri = y - ( withBar ? ICON_Y_BAR : ICON_Y );
        const int lit = ri < static_cast<uint32_t>( ICON ) ? iconLit : 0;
        const bool inBar = withBar && y < static_cast<uint32_t>( BAR_H );
        if ( !lit && !inBar )
            return frame + y * W;

        uint8_t * line = lines[y & 1];
        uint32_t * to4 = reinterpret_cast<uint32_t *>( line );
        if ( inBar ) {
            const uint32_t * from4 = reinterpret_cast<const uint32_t *>( bar.tile[y] );
            for ( int k = 0; k < W / BAR_TILE; ++k, to4 += BAR_TILE / 4 )
                for ( int i = 0; i < BAR_TILE / 4; ++i )
                    to4[i] = from4[i];
            if ( y >= 2 && y < BAR_H - 2 ) {
                for ( int i = 0; i < BAR_LINES; ++i ) {
                    line[bar.lines[i]] = bar.dark;
                    line[bar.lines[i] + 1] = bar.light;
                }
            }
            const uint32_t rt = y - BAR_TEXT_Y;
            if ( rt < static_cast<uint32_t>( BAR_TEXT_H ) ) {
                const uint8_t * step = barText.steps + barText.rows[rt];
                for ( int k = 1; k < 4; ++k ) {
                    const uint8_t c = bar.colours[k];
                    uint8_t * p = line - 1;
                    while ( const uint32_t d = *step++ ) {
                        if ( d != BAR_HOP )
                            *( p += d ) = c;
                        else
                            p += BAR_HOP - 1;
                    }
                }
            }
            return line;
        }
        const uint32_t * from4 = reinterpret_cast<const uint32_t *>( frame + y * W );
        for ( int i = 0; i < W / 4; ++i )
            to4[i] = from4[i];
        if ( lit ) {
            uint32_t bits = icon[ri];
            const uint8_t body = lit == 2 ? red : blue;
            for ( uint8_t * p = line + ICON_X; bits; ++p, bits <<= 2 ) {
                const uint32_t k = bits >> 30;
                if ( k )
                    *p = k == 1 ? paper : k == 2 ? body : ink;
            }
        }
        return line;
    }

    volatile bool holdMix;
    volatile bool mixing1;

    void __not_in_flash_func( core1Idle )()
    {
        mixing1 = true;
        __dmb();
        if ( !holdMix )
            h2soundPump();
        __dmb();
        mixing1 = false;

        /* the memory card: lit for a while after each use, so that a row of short ones is one */
        static uint32_t reads;
        static uint32_t writes;
        static uint32_t readUs;
        static uint32_t writeUs;
        static bool read;
        static bool write;
        const uint32_t shownUs = lastShownUs; /* before the time: core 0 may show a frame between the two */
        const uint32_t now = time_us_32();
        if ( reads != cardReads || ( !asleep && static_cast<int32_t>( now - shownUs ) > BUSY_AFTER_US ) ) {
            reads = cardReads;
            readUs = now;
            read = true;
        }
        else if ( read && now - readUs > ICON_HOLD_US ) {
            read = false;
        }
        if ( writes != cardWrites ) {
            writes = cardWrites;
            writeUs = now;
            write = true;
        }
        else if ( write && now - writeUs > ICON_HOLD_US ) {
            write = false;
        }
        iconLit = !iconOn ? 0 : write ? 2 : read ? 1 : 0;
    }

    void __not_in_flash_func( core1 )()
    {
        frank_video_run( core1Idle );
    }

    /* ---- core 0 ---- */
    void copyRect( const uint8_t * px, int x, int y, int rw, int rh )
    {
        const uint8_t * from = px + y * W + x;
        uint8_t * to = frame + y * W + x;
        if ( rw == W ) {
            memcpy( to, from, static_cast<size_t>( W ) * rh );
            return;
        }
        for ( int i = 0; i < rh; ++i, from += W, to += W )
            memcpy( to, from, rw );
    }

    uint8_t nearest( const uint8_t * rgb, int r, int g, int b )
    {
        int best = 0;
        int bestD = 1 << 30;
        for ( int i = 0; i < 256; ++i ) {
            const int dr = rgb[i * 3] - r;
            const int dg = rgb[i * 3 + 1] - g;
            const int db = rgb[i * 3 + 2] - b;
            const int d = dr * dr + dg * dg + db * db;
            if ( d < bestD ) {
                bestD = d;
                best = i;
            }
        }
        return static_cast<uint8_t>( best );
    }
}

/* The 640x480 mode's tables (27 KB on the PIO back-end), lent to murr-sdk. From its SRAM
 * heap they need one free piece, and the engine's static constructors have left holes in
 * it by then: a build with 1 KB less of heap came up without a picture. */
extern "C" void * frank_video_hires_memory( const size_t n )
{
    static uint8_t tables[27 * 1024] __attribute__( ( aligned( 16 ) ) );
    if ( n > sizeof tables ) {
        printf( "h2: the video mode wants %u bytes, %u here\n", static_cast<unsigned>( n ), static_cast<unsigned>( sizeof tables ) );
        return nullptr;
    }
    return tables;
}

bool h2displayStart()
{
    static const uint8_t black[256 * 3] = {};
    lastShownUs = time_us_32();
    asleep = true; /* no icon before the engine starts */

    frank_video_init();
    if ( !frank_video_set_mode( W, H ) ) {
        printf( "h2: no %dx%d mode on this output\n", W, H );
        return false;
    }
    frank_video_set_palette( black, 3 );
    frank_video_set_row_callback( row );
    frank_launch_core1( core1 );
    printf( "h2: picture %dx%d, %s\n", W, H, frank_video_backend() );
    return true;
}

void h2displayNotice( const char * what, const char * more )
{
    H2_PSRAM_BSS static uint8_t rgb[256 * 3];
    memset( rgb, 0, sizeof rgb );
    memset( frame, 0, sizeof frame );
    if ( what ) {
        static const uint8_t colours[6] = { 255, 210, 90, 200, 200, 200 };
        memcpy( rgb + 3, colours, sizeof colours );
        int line = 0;
        for ( const char * s : { what, more } ) {
            ++line;
            int x = ( W - static_cast<int>( strlen( s ) ) * 12 ) / 2;
            for ( ; *s && x >= 0 && x + 12 <= W; ++s, x += 12 )
                for ( int r = 0; r < 14; ++r )
                    for ( int c = 0; c < 10; ++c )
                        if ( font5x7[glyph( *s )][r / 2] & ( 0x10 >> ( c / 2 ) ) )
                            frame[( H / 2 - 48 + line * 28 + r ) * W + x + c] = static_cast<uint8_t>( line );
        }
    }
    frank_video_set_palette( rgb, 3 );
}

void h2displayBusy( const bool on )
{
    asleep = !on;
    lastShownUs = time_us_32();
}

/* the colours that move on the map (214 and up) do not count */
static void checkBarPalette()
{
    barReady = !memcmp( barRgb + 10 * 3, engineRgb + 10 * 3, ( 214 - 10 ) * 3 );
}

void h2displayBar( const h2barLook & look )
{
    barReady = false;
    __dmb();
    memcpy( &bar, &look, sizeof bar );
    memcpy( barRgb, engineRgb, sizeof barRgb );
    __dmb();
    barReady = true;
}

void h2displayBarText( const h2barText & text )
{
    /* while the lines are far from the bar: half of these and half of those steps would lead
     * out of the line. 80 lines are 2.5 ms, the copy takes less than 0.1 */
    const uint32_t t0 = time_us_32();
    while ( rowNow < 40 || rowNow >= 400 )
        if ( time_us_32() - t0 > 10000 )
            return;
    const uint32_t irq = save_and_disable_interrupts();
    if ( rowNow >= 40 && rowNow < 440 )
        memcpy( &barText, &text, sizeof barText );
    restore_interrupts( irq );
}

static void setPalette()
{
    const uint8_t * const rgb768 = engineRgb;
    memcpy( shownRgb, engineRgb, sizeof shownRgb );
    paletteWaits = false;
    checkBarPalette();
    if ( brightness == 5 ) {
        frank_video_set_palette( rgb768, 3 );
    }
    else { /* a gamma: black and white stay */
        uint8_t curve[256];
        uint8_t out[256 * 3];
        const float power = std::exp2( static_cast<float>( 5 - brightness ) * 0.2f );
        for ( int i = 0; i < 256; ++i )
            curve[i] = static_cast<uint8_t>( std::lround( std::pow( i / 255.0f, power ) * 255.0f ) );
        for ( size_t i = 0; i < sizeof out; ++i )
            out[i] = curve[rgb768[i]];
        frank_video_set_palette( out, 3 );
    }
    ink = nearest( rgb768, 255, 255, 255 );
    paper = nearest( rgb768, 0, 0, 0 );
    blue = nearest( rgb768, 40, 80, 220 );
    red = nearest( rgb768, 220, 30, 30 );
}

/* another picture's palette altogether */
static bool paletteIsOther()
{
    int n = 0;
    for ( int i = 0; i < 256 * 3; i += 3 )
        n += abs( engineRgb[i] - shownRgb[i] ) + abs( engineRgb[i + 1] - shownRgb[i + 1] ) + abs( engineRgb[i + 2] - shownRgb[i + 2] ) > 96;
    return n > 64;
}

void h2displaySetIcon( const bool on )
{
    iconOn = on;
}

bool h2displayIcon()
{
    return iconOn;
}

void h2displaySetBrightness( const int level )
{
    brightness = level < 1 ? 1 : level > 9 ? 9 : level;
    setPalette();
}

int h2displayBrightness()
{
    return brightness;
}

void h2osdShow( const bool on )
{
    osdOn = on;
}

void h2displayCard( const bool write )
{
    if ( write )
        cardWrites = cardWrites + 1;
    else
        cardReads = cardReads + 1;
}

/* the picture's pixels as the engine drew them */
const uint8_t * h2picture( int x, int y )
{
    return frame + y * W + x;
}

void h2displayHold( const bool on )
{
    holdMix = on;
    __dmb();
    while ( on && mixing1 )
        tight_loop_contents();
}

void h2frame( const uint8_t * px, int w, int h, int x, int y, int rw, int rh )
{
    frank_crumb_tick();
    if ( w != W || h != H ) {
        static bool told;
        if ( !told ) {
            printf( "h2: the engine draws %dx%d, the picture is %dx%d\n", w, h, W, H );
            told = true;
        }
        return;
    }
    lastShownUs = time_us_32();
    asleep = false;

    /* the engine's rectangle, kept inside the frame */
    if ( x < 0 ) {
        rw += x;
        x = 0;
    }
    if ( y < 0 ) {
        rh += y;
        y = 0;
    }
    if ( x + rw > W )
        rw = W - x;
    if ( y + rh > H )
        rh = H - y;

    if ( paletteWaits && rw == W && rh == H && paletteIsOther() ) {
        /* black while the frame is copied, or a part of either picture is seen in the other's colours */
        static const uint8_t black[256 * 3] = {};
        frank_video_set_palette( black, 3 );
        const uint32_t shown = frank_video_frame_count();
        const uint32_t since = time_us_32();
        while ( frank_video_frame_count() == shown && time_us_32() - since < 40000 )
            tight_loop_contents();
    }

    const uint64_t t0 = time_us_64();
    if ( !h2arenaFrame( frame, px, x, y, rw, rh, W, H ) && rw > 0 && rh > 0 )
        copyRect( px, x, y, rw, rh );
    h2composeShown( px, x, y, rw, rh );
    if ( paletteWaits )
        setPalette();

    h2perfCopy( static_cast<uint32_t>( time_us_64() - t0 ) );
    h2perfTick();
}

/* The palette is the whole screen's at once, and the engine changes it before it shows the frame
 * made for it (on a PC the shown pixels keep their colours till then): it waits for that frame.
 * After a video its last picture stood in the game's colours until the menu was loaded. */
void h2palette( const uint8_t * rgb768 )
{
    memcpy( engineRgb, rgb768, sizeof engineRgb );
    paletteWaits = true;
}
