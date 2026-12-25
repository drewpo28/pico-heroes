/* pico-heroes2 - writing to the flash (flash.cpp); the picture goes on. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <cstdint>

/* whole sectors (4 KB); false: it did not take */
bool h2flashErase( uint32_t offset, uint32_t n );
bool h2flashProgram( uint32_t offset, const void * data, uint32_t n ); /* within one page */
/* whole pages from the SRAM or, without data, whole sectors erased; not checked */
void h2flashWrite( uint32_t offset, const uint8_t * data, uint32_t n );
