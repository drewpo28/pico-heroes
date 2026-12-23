/*
 * pico-heroes2 - the engine's heap and sprite cache (heap.cpp): what main() starts.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>

/* After frank_init() (PSRAM up) and the card mounted (the swap file): the arena takes
 * all of the PSRAM heap but `keep` bytes, which stay malloc's (tables, FatFs, emutls). */
bool h2heapStart( size_t keep );
void h2heapReport();

struct h2heapStats
{
    uint32_t liveKB;
    uint32_t totalKB;
    uint64_t swapUs;   /* spent in the swap file, all told */
    uint64_t swapBytes; /* read and written there */
    uint32_t readBack; /* sprites read back, all told */
    uint32_t written;  /* sprites written out, all told */
    uint32_t packs;    /* compactions, all told */
    uint64_t packUs;
    uint32_t sprites;  /* in the table */
    uint32_t residentKB;
};
void h2heapGetStats( h2heapStats & s );
