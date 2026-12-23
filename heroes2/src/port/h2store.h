/*
 * pico-heroes2 - small sprites kept in the flash after the firmware (store.cpp).
 *
 * Found by what is in them: a sprite decoded once is there for good, over power cycles,
 * and is drawn from there, no PSRAM and no swap file for it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>

void h2storeStart(); /* core 0; before the first of the rest */
/* n bytes the same as px in the flash, or nullptr */
uint8_t * h2storeFind( const uint8_t * px, uint32_t n );
/* the same, written now if it is not there; nullptr: too big, no room, or no store. Takes milliseconds. */
uint8_t * h2storePut( const uint8_t * px, uint32_t n );
bool h2storeOwns( const void * p ); /* in the store: not to be written to or freed */
void h2storeReport();
