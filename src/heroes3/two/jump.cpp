/*
 * pico-heroes - the jump to HoMM2's, HoMM4's or HoMM1's image, only in the first image: before the clocks, the
 * voltage, the PSRAM and the boot guard, so that the other one finds the chip as after a reset.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hardware/structs/scb.h"
#include "hardware/structs/watchdog.h"
#include "jump.h"
#include "pico/runtime_init.h"
#include "two.h"

extern "C" void twoJump()
{
    const uint32_t go = watchdog_hw->scratch[TWO_SCRATCH];
    if ( go != TWO_GO && go != FOUR_GO && go != ONE_GO )
        return;
    watchdog_hw->scratch[TWO_SCRATCH] = 0;
    const uint32_t * table = reinterpret_cast<const uint32_t *>( XIP_BASE + ( go == TWO_GO ? HEROES2_AT : go == FOUR_GO ? HEROES4_AT : HEROES1_AT ) );
    if ( !twoLooksGood( table ) )
        return;
    scb_hw->vtor = reinterpret_cast<uintptr_t>( table );
    const uint32_t stack = table[0], reset = table[1];
    __asm volatile( "msr msplim, %2\n"
                    "msr msp, %0\n"
                    "dsb\n"
                    "isb\n"
                    "bx %1\n"
                    :
                    : "r"( stack ), "r"( reset ), "r"( 0 ) );
    __builtin_unreachable();
}
extern "C" {
PICO_RUNTIME_INIT_FUNC_HW( twoJump, "00000" );
}
