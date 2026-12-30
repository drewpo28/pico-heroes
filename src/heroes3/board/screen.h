/* pico-heroes - the 640x480 picture. SPDX-License-Identifier: GPL-2.0-or-later */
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
struct PointerShape /* another one instead of the arrow. It must lie in SRAM and stay as it is while it is shown */
{
    static constexpr int W = 40, H = 40, NONE = 255; /* NONE: nothing there */
    uint8_t w, h, x, y; /* x, y: the point of it that points */
    uint8_t px[H][W];
};
void screenPointerShape( const PointerShape * s ); /* nullptr: the arrow */
void screenIcon( bool on );
void screenCard( bool write );
void screenAlive();
namespace h3
{
    extern uint32_t cardBytes; /* read since the start (platform.cpp) */
}
void screenBrightness( int level ); /* 1..9, 5: as it is */
