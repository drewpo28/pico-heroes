/* pico-heroes - the mouse, keys and pads for the game and the windows. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <cstdint>

enum Key : uint8_t /* HID's */
{
    KEY_A = 0x04, KEY_B = 0x05, KEY_C = 0x06, KEY_D = 0x07, KEY_E = 0x08, KEY_F = 0x09, KEY_G = 0x0A, KEY_H = 0x0B, KEY_I = 0x0C, KEY_K = 0x0E, KEY_L = 0x0F, KEY_M = 0x10, KEY_N = 0x11, KEY_O = 0x12, KEY_P = 0x13, KEY_Q = 0x14, KEY_R = 0x15, KEY_S = 0x16, KEY_T = 0x17, KEY_U = 0x18, KEY_V = 0x19, KEY_W = 0x1A, KEY_Y = 0x1C, KEY_Z = 0x1D,
    KEY_ENTER = 0x28, KEY_ESC = 0x29, KEY_TAB = 0x2B, KEY_1 = 0x1E, KEY_0 = 0x27, KEY_BACKSPACE = 0x2A, KEY_SPACE = 0x2C, KEY_MINUS = 0x2D, KEY_DELETE = 0x4C, KEY_F12 = 0x45,
    KEY_HOME = 0x4A, KEY_PAGE_UP = 0x4B, KEY_END = 0x4D, KEY_PAGE_DOWN = 0x4E,
    KEY_RIGHT = 0x4F, KEY_LEFT = 0x50, KEY_DOWN = 0x51, KEY_UP = 0x52
};

struct Input
{
    int x = 400, y = 300; /* of 800x600 */
    bool moved, click, held; /* the left button */
    bool ask, asks;          /* the right one: it went down now, it is down; on a pad the button to the left */
    bool shift;              /* held; on a pad a shoulder */
    int wheel;               /* up is more */
    uint8_t keys[8];
    int keyCount;
    uint32_t arrows; /* held: 1 left 2 right 4 up 8 down */
};
extern Input input;

void inputPoll( bool menu ); /* menu: the pad's cross is the arrows, held arrows repeat */
void inputMouseSpeed( int level ); /* 1..9 */
