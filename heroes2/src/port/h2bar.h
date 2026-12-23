/*
 * pico-heroes2 - the bar with the figures at the top of the screen (bar.cpp makes it of the
 * game's window background and small font, display.cpp puts it over the picture).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

struct h2figures
{
    unsigned fps;
    unsigned cpu;     /* %, core 0 */
    unsigned picture; /* %, core 1's line interrupt */
    unsigned liveKB;
    unsigned totalKB;
    unsigned cardKB; /* in the second */
};

void h2barPrepare(); /* from the engine's own code (it takes sprites); again when the interface changes */
void h2barSet( const h2figures & f );

/* ---- between bar.cpp and display.cpp ---- */
constexpr int BAR_H = 16;
constexpr int BAR_TILE = 64;      /* the background's step */
constexpr int BAR_TEXT_Y = 3;
constexpr int BAR_TEXT_H = 11;
constexpr int BAR_LINES = 5;        /* between the fields */

struct h2barLook
{
    uint8_t tile[BAR_H][BAR_TILE];
    uint8_t colours[4]; /* 1 names, 2 values, 3 their shadow */
    uint8_t dark;       /* the lines between the fields */
    uint8_t light;
    uint16_t lines[BAR_LINES];
};
void h2displayBar( const h2barLook & look );

/* The letters as steps, for the line interrupt has no time to look for them: in each row the
 * points of colour 1, then of 2, then of 3; each colour from x = 0, a byte is the step to the
 * next point, BAR_HOP one without a point, 0 the end. 1500 bytes are usual. */
constexpr int BAR_STEPS = 1760;
constexpr uint8_t BAR_HOP = 255;

struct h2barText
{
    uint16_t rows[BAR_TEXT_H]; /* where each begins */
    uint8_t steps[BAR_STEPS];
};
void h2displayBarText( const h2barText & text );
