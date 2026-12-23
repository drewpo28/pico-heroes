/*
 * pico-heroes2 - host bench internals.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once
#include <cstdint>
void h2phase( const char * name );
void h2shot( const char * name );
uint64_t h2skewMs();
extern int h2keyMode; // 0 = Return only, 1 = Escape
