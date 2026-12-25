/*
 * pico-heroes2 - core 0's second: frames shown, the share of time asleep (the rest is
 * the load), the frame copy, the swap file and the game's files.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>

#include "h2bar.h"
#include "h2display.h"
#include "h2heap.h"
#include "h2perf.h"
#include "h2sound.h"
#include "pico/stdlib.h"

/* murr-sdk's PIO and HSTX back-ends count core 1's time in the line interrupt */
extern "C" volatile uint32_t psxv_irq_us __attribute__( ( weak ) );

namespace
{
    uint64_t start;
    uint32_t frames;
    uint64_t idleUs;
    uint64_t copyUs;
    uint64_t fileUs;
    uint64_t fileBytes;
    uint32_t mapUs;
    uint32_t maps;
    uint32_t flushUs;
    uint32_t cells[3];
    h2heapStats last;
    bool shown;

    unsigned pct( uint64_t part, uint64_t whole )
    {
        return whole ? static_cast<unsigned>( ( part * 100 + whole / 2 ) / whole ) : 0;
    }
}

void h2perfIdle( uint32_t us )
{
    idleUs += us;
}

void h2perfCopy( uint32_t us )
{
    copyUs += us;
    ++frames;
}

void h2perfFile( uint32_t us, uint32_t bytes )
{
    fileUs += us;
    fileBytes += bytes;
}

uint32_t h2perfNow()
{
    return time_us_32();
}

void h2perfMap( uint32_t startedUs )
{
    mapUs += time_us_32() - startedUs;
    ++maps;
}

void h2perfFlush( uint32_t startedUs )
{
    flushUs += time_us_32() - startedUs;
}

void h2perfCell( int how )
{
    ++cells[how];
}

void h2perfShow( const bool on )
{
    shown = on;
    h2osdShow( on );
}

bool h2perfShown()
{
    return shown;
}

void h2perfToggle()
{
    h2perfShow( !shown );
}

void h2perfTick()
{
    const uint64_t now = time_us_64();
    if ( !start ) {
        start = now;
        h2heapGetStats( last );
        return;
    }
    const uint64_t span = now - start;
    if ( span < 1000000 )
        return;

    h2heapStats hs;
    h2heapGetStats( hs );
    const uint64_t swapUs = hs.swapUs - last.swapUs;
    const unsigned fps10 = static_cast<unsigned>( ( frames * 10000000ull + span / 2 ) / span );
    const unsigned load = 100 - pct( idleUs, span );

    char line[96];
    snprintf( line, sizeof line, "%u.%u FPS  CPU %u%%  COPY %u%%  SWAP %u%% %u/%u  FILES %u%% %uK  HEAP %u/%uK", fps10 / 10, fps10 % 10, load,
              pct( copyUs, span ), pct( swapUs, span ), static_cast<unsigned>( hs.readBack - last.readBack ),
              static_cast<unsigned>( hs.written - last.written ), pct( fileUs, span ), static_cast<unsigned>( fileBytes / 1024 ),
              static_cast<unsigned>( hs.liveKB ), static_cast<unsigned>( hs.totalKB ) );
    printf( "perf: %s", line );
    if ( span > 1500000 ) /* nobody came here for a while: one long job */
        printf( "  IN %u.%u S", static_cast<unsigned>( span / 1000000 ), static_cast<unsigned>( span / 100000 % 10 ) );
    if ( hs.packs != last.packs )
        printf( "  PACKS %u, %u ms", static_cast<unsigned>( hs.packs - last.packs ), static_cast<unsigned>( ( hs.packUs - last.packUs ) / 1000 ) );
    if ( maps ) {
        const unsigned t = mapUs / maps / 100;
        printf( "  MAP %u of %u.%u ms", static_cast<unsigned>( maps ), t / 10, t % 10 );
        const unsigned f = flushUs / maps / 100;
        printf( " (cells %u.%u: %u kept, %u moved, %u made)", f / 10, f % 10, static_cast<unsigned>( cells[0] / maps ),
                static_cast<unsigned>( cells[1] / maps ), static_cast<unsigned>( cells[2] / maps ) );
        mapUs = maps = flushUs = cells[0] = cells[1] = cells[2] = 0;
    }
    uint32_t mixUs;
    uint32_t dry;
    h2soundStats( mixUs, dry );
    printf( "  SOUND %u%% of core 1", pct( mixUs, span ) );
    if ( dry )
        printf( ", DRY %u", static_cast<unsigned>( dry ) );
    printf( "  SPRITES %u, %uK in\n", static_cast<unsigned>( hs.sprites ), static_cast<unsigned>( hs.residentKB ) );
    static uint32_t lastIrqUs;
    const uint32_t irqUs = &psxv_irq_us ? psxv_irq_us : 0;
    h2barSet( { ( fps10 + 5 ) / 10, load, pct( irqUs - lastIrqUs, span ), hs.liveKB, hs.totalKB, static_cast<unsigned>( ( fileBytes + hs.swapBytes - last.swapBytes ) / 1024 ) } );
    lastIrqUs = irqUs;

    static unsigned lines;
    if ( ++lines % 30 == 0 )
        h2heapReport();

    start = now;
    frames = 0;
    idleUs = copyUs = fileUs = fileBytes = 0;
    last = hs;
}
