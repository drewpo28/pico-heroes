/*
 * pico-heroes2 - input (input.cpp): what main() starts.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

/* murr-sdk's keyboards, mice and pads; the engine reads them through SDL_PollEvent() */
void h2inputStart();
void h2inputSetMouseSpeed( int level ); /* 1 to 9, 5: the mouse's own */
int h2inputMouseSpeed();
