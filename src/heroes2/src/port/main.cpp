/*
 * pico-heroes2 - the game's firmware: the board first, then fheroes2's own main()
 * (fheroes2.cpp, compiled with main renamed to fheroes2_main).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>

#include "frank/platform.h"
#include "frank/storage.h"
#include "h2board.h"
#include "h2clock.h"
#include "h2display.h"
#include "h2heap.h"
#include "h2input.h"
#include "h2speed.h"
#include "pico/stdlib.h"
#include "screen.h"

int fheroes2_main( int argc, char ** argv );

int main()
{
    frank_init( FW_NAME, FW_VERSION );
    h2speedStart(); /* before what takes its own clock from the processor's */
    h2displayStart();
    const bool mounted = frank_sd_mount() == FR_OK;
    printf( "h2: card %s\n", mounted ? "mounted" : "NOT mounted" );
    if ( mounted ) {
        h2clockStart( "/heroes2/files/save", "/pico-heroes" );
        h2boardLoad();
    }
    frank_boot_ok();
    /* the engine's long runs (a map loaded, the computer's turn) cannot feed it:
     * from here on the stall watcher only records (as pico-amiga) */
    frank_watchdog_stop();

    /* the engine's heap: all of the PSRAM heap but what malloc keeps for the sprite
     * table, FatFs and the C library (docs/plan.md: a 7.5 MB heap is the target) */
    if ( !mounted || !h2heapStart( 512 * 1024 ) )
        printf( "h2: no heap of its own: the engine runs on malloc, nothing is evicted\n" );
    /* after the heap: its sprite store may erase flash, interrupts off, and the USB devices
     * are being found from here on */
    h2inputStart();
    frank_console_add( "heap", []( const char * ) { h2heapReport(); }, "the engine's heap and sprite cache" );

    /* the engine finds data/, maps/ and files/ here (Settings::GetRootDirs) */
    setenv( "FHEROES2_DATA", "/heroes2", 1 );

    /* no hardware cursor here: the engine draws it into the frame */
    fheroes2::cursor().forceSoftwareEmulation();

    static char name[] = "/heroes2/fheroes2";
    char * argv[] = { name, nullptr };
    const int rc = fheroes2_main( 1, argv );
    printf( "h2: fheroes2 returned %d\n", rc );
    /* "Quit" in the main menu: the start screen with the two games (src/heroes3/two) */
    sleep_ms( 50 );
    frank_reboot_clean( false );
}
