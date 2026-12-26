/* pico-heroes - between two.cpp and jump.cpp. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <cstdint>

#include "hardware/regs/addressmap.h"

constexpr int TWO_SCRATCH = 3;            /* murr-sdk keeps 0, 5 and 6, its launcher 2; the boot ROM 4 to 7 */
constexpr uint32_t TWO_GO = 0x324F4D48;   /* "HMO2" */
constexpr uint32_t ONE_GO = 0x314F4D48;   /* "HMO1" */
constexpr uint32_t FOUR_GO = 0x344F4D48;  /* "HMO4" */

/* a vector table: the stack in the SRAM, the reset handler near the table and in Thumb */
static inline bool twoLooksGood( const uint32_t * table )
{
    const uint32_t at = reinterpret_cast<uintptr_t>( table );
    return table[0] > SRAM_BASE && table[0] <= SRAM_END && !( table[0] & 7 ) && table[1] & 1 && table[1] > at && table[1] < at + 0x10000;
}
