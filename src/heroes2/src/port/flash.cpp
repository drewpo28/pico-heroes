/*
 * pico-heroes2 - writing to the flash while the picture goes on, see h2flash.h.
 *
 * While the flash is written nothing may read it or the PSRAM: this core's interrupts are
 * off and all it runs is in SRAM; core 1 scans the picture out of SRAM on and is only
 * kept from the sound's mixing (h2displayHold). As in murr-sdk's platform/flash.c, but
 * without parking core 1, which would take the picture away.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2flash.h"

#include <cstring>

#include "frank/flash.h"
#include "h2display.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

static void __no_inline_not_in_flash_func( flashOp )( const uint32_t offset, const uint8_t * data, const size_t n )
{
    const uint32_t t0 = qmi_hw->m[0].timing, c0 = qmi_hw->m[0].rcmd, f0 = qmi_hw->m[0].rfmt;
    const uint32_t t1 = qmi_hw->m[1].timing, c1 = qmi_hw->m[1].rcmd, f1 = qmi_hw->m[1].rfmt;
    const uint32_t irq = save_and_disable_interrupts();
    if ( data )
        flash_range_program( offset, data, n );
    else
        flash_range_erase( offset, n );
    qmi_hw->m[0].timing = t0; /* the SDK leaves the boot's slow read */
    qmi_hw->m[0].rcmd = c0;
    qmi_hw->m[0].rfmt = f0;
    qmi_hw->m[1].timing = t1;
    qmi_hw->m[1].rcmd = c1;
    qmi_hw->m[1].rfmt = f1;
    __dsb();
    __isb();
    restore_interrupts( irq );
}

uint32_t h2flashSize()
{
    static uint32_t size;
    if ( !size ) {
        size = frank_flash_size(); /* the chip's own word at the start; if it gave none, the build's 16 MB */
        /* a smaller chip shows its beginning again behind its end: the first image, never blank */
        const uint8_t * const flash = reinterpret_cast<const uint8_t *>( XIP_BASE );
        while ( size > ( 2u << 20 ) && !memcmp( flash, flash + size / 2, 4096 ) )
            size /= 2;
    }
    return size;
}

void h2flashWrite( const uint32_t offset, const uint8_t * data, const uint32_t n )
{
    h2displayHold( true );
    flashOp( offset, data, n );
    h2displayHold( false );
}

bool h2flashErase( const uint32_t offset, const uint32_t n )
{
    h2flashWrite( offset, nullptr, n );
    const uint8_t * p = reinterpret_cast<const uint8_t *>( XIP_BASE + offset );
    for ( uint32_t i = 0; i < n; ++i )
        if ( p[i] != 0xFF )
            return false;
    return true;
}

bool h2flashProgram( const uint32_t offset, const void * data, const uint32_t n )
{
    uint8_t page[FLASH_PAGE_SIZE] __attribute__( ( aligned( 4 ) ) );
    const uint32_t skip = offset % FLASH_PAGE_SIZE;
    if ( skip + n > sizeof page )
        return false;
    memset( page, 0xFF, sizeof page ); /* 1s leave the page's other bytes as they are */
    memcpy( page + skip, data, n );
    h2flashWrite( offset - skip, page, sizeof page );
    return !memcmp( reinterpret_cast<const uint8_t *>( XIP_BASE + offset ), data, n );
}
