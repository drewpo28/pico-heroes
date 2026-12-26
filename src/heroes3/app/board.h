/* pico-heroes - the board's settings: pico-heroes2's Board window for HoMM3. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

struct Settings /* and h3::prefs, which are kept with them */
{
    int figures = 0, icon = 1, brightness = 5, mouse = 5; /* 0 or 1, 0 or 1, 1 to 9, 1 to 9 */
    int game = 0; /* the one played last: 2, 3 or 4 */
    int map = -1, difficulty = 1; /* chosen last: its number in the list by file names, -1 none yet; 0 easy to 4 impossible */
};
extern Settings settings;

void settingsLoad();
void settingsSave();
void boardDialog();
void boardAfterStart(); /* asks about clocks on trial, tells about ones that did not work */
