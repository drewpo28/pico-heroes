/*
 * pico-heroes - four images in one flash, each of its own with all of the memory.
 *
 * The first one (the start screen and HoMM3) is what the board starts. HoMM2 is started by a
 * restart with a word in a watchdog register, which a restart keeps and a power cut does not;
 * the first image sees it before it touches anything and jumps (jump.cpp). Any other restart,
 * HoMM2's own "Quit" too, comes to the start screen.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

constexpr uint32_t HEROES2_AT = 0x100000; /* in the flash; also in src/heroes2/ld/pico_flash_region.ld */
constexpr uint32_t HEROES4_AT = 0x400000; /* src/heroes4/ld/pico_flash_region.ld; only a chip of 16 MB has it and the next one */
constexpr uint32_t HEROES1_AT = 0x560000; /* src/heroes1/ld/pico_flash_region.ld; to 0x600000, where HoMM2's sprite store begins */

bool heroes2There();                     /* the flash holds it */
bool heroes4There();
bool heroes1There();
[[noreturn]] void heroes1Start();
[[noreturn]] void heroes4Start();
[[noreturn]] void startPageStart();      /* back to the start page */
[[noreturn]] void heroes2Start();        /* restarts the board into it, from either image */
