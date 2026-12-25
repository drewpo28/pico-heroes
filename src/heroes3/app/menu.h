/* pico-heroes3 - windows that wait for an answer. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "../core/dialog.h"

struct MenuAct
{
    enum What
    {
        TICK,   /* the time is over */
        PICK,   /* a click or Enter */
        STEP,   /* the wheel or left and right: step is 1 or -1 */
        CANCEL
    } what;
    int item; /* a row, or rows + a button */
    int step;
};

void menuPump(); /* one turn of waiting: the input, the pointer, the watchdog */
/* list: a click chooses a row and the second one picks it, the wheel scrolls, letters jump */
MenuAct menuWait( h3::Dialog & d, h3::DialogLook & l, bool list = false, uint32_t tickMs = 0 );
/* the number of the button; no: Esc's when there are two */
int menuAsk( const char * title, const char * text, const char * yes = "Okay", const char * no = nullptr, bool careful = false );
