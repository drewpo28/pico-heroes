/* pico-heroes3 - the 640x480 picture. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <cstdint>

constexpr int SCREEN_W = 640, SCREEN_H = 480;
extern "C" uint8_t h3screen[SCREEN_W * SCREEN_H];

void screenStart();
void screenPalette( const uint8_t rgb[256][3] );
void screenClear( uint8_t colour );
void screenText( int col, int row, const char * s, uint8_t colour ); /* cells of 12x16 */
