/*
 * pico-heroes3 - two games in one flash, each an image of its own with all of the memory.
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

bool heroes2There();                     /* the flash holds it */
[[noreturn]] void heroes2Start();        /* restarts the board into it, from either image */
