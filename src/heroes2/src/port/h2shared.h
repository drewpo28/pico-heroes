/*
 * pico-heroes - the settings both games go by, in one file on the card (shared.cpp). Each of them
 * writes the lines it knows and leaves the others as they are. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

struct h2sharedLine
{
    const char * name;
    int * value;
    int min, max;
};

/* what is not in the file stays as it is */
void h2sharedRead( const h2sharedLine * lines, int count );
/* and the time of now with them, which the next start goes on from */
bool h2sharedWrite( const h2sharedLine * lines, int count );
/* the time kept there as FAT has it; 0: none */
uint32_t h2sharedClock();
