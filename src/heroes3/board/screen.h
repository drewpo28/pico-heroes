/* pico-heroes3 - the 640x480 picture. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <cstdint>

constexpr int SCREEN_W = 640, SCREEN_H = 480;
extern "C" uint8_t h3screen[SCREEN_W * SCREEN_H];

void screenStart();
void screenPalette( const uint8_t rgb[256][3] );
void screenClear( uint8_t colour );
void screenText( int col, int row, const char * s, uint8_t colour ); /* cells of 12x16 */

/* put over the picture as its lines go out: an arrow, and at the top right a memory card while
 * the card is at work (blue, red when it writes) or screenAlive() has not been called for a while */
void screenPointer( bool on, int x = 0, int y = 0 );
void screenIcon( bool on );
void screenCard( bool write );
void screenAlive();
void screenBrightness( int level ); /* 1..9, 5: as it is */
