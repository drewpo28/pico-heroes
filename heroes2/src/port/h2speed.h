/*
 * pico-heroes2 - the clocks of the processor, the flash and the PSRAM, chosen in the Board
 * window (speed.cpp). Kept in a flash sector of their own, for they are wanted before the
 * card; new ones are on trial until h2speedKeep(), and a start without it goes back.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

struct h2speed
{
    uint16_t cpu;  /* MHz: 252, 378 or 504 */
    uint8_t flash; /* what the processor's clock is divided by */
    uint8_t psram;

    bool operator==( const h2speed & o ) const
    {
        return cpu == o.cpu && flash == o.flash && psram == o.psram;
    }
};

void h2speedStart(); /* core 0, after frank_init() and before the picture and the card */

h2speed h2speedNow();
h2speed h2speedDefault();
/* the next one that can be chosen, up (1) or down (-1); round: from the last to the first */
h2speed h2speedNextCpu( h2speed s, int step, bool round );
uint8_t h2speedNextDivider( const h2speed & s, uint8_t divider, int step, bool round );

bool h2speedCanKeep();             /* there is a place for the choice */
bool h2speedTry( const h2speed & s ); /* for the next start; then restart the board */
bool h2speedOnTrial();
void h2speedKeep();
void h2speedDrop();     /* the ones before again, for the next start */
bool h2speedWentBack(); /* the last choice did not work; true once */
