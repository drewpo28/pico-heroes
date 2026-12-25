/*
 * pico-heroes2 - h2pager.h's clock on the chip. The sprite cache is heap.cpp's,
 * the picture display.cpp's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "frank/platform.h"
#include "h2display.h"
#include "h2pager.h"
#include "h2perf.h"
#include "pico/stdlib.h"

void h2delay( uint32_t ms )
{
    frank_crumb_tick();
    h2displayBusy( false );
    const uint64_t t0 = time_us_64();
    sleep_ms( ms );
    h2perfIdle( static_cast<uint32_t>( time_us_64() - t0 ) );
    h2displayBusy( true );
    h2perfTick();
}
