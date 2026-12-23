/* pico-heroes3 - see two.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "two.h"

#include "frank/platform.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/watchdog.h"
#include "jump.h"

bool heroes2There()
{
    return twoLooksGood( reinterpret_cast<const uint32_t *>( XIP_BASE + HEROES2_AT ) );
}

void heroes2Start()
{
    watchdog_hw->scratch[TWO_SCRATCH] = TWO_GO;
    frank_reboot_clean( false );
}
