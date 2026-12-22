/*
 * pico-heroes3 - four screens of the game, composed as the original lays them out: 800x600.
 *
 * There is no 800x600 buffer (469 KB, SRAM has 520 for everything): the screen is drawn in
 * bands, and each band goes to the 640x480 picture cut (a window) or scaled by 0.8. The scaled
 * picture is kept: only what changed since is drawn, and a scroll moves what is there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "map.h"

namespace h3
{
    constexpr int GAME_W = 800, GAME_H = 600, OUT_W = 640, OUT_H = 480;
#ifndef H3_BAND_H /* rows drawn at a time; a multiple of 5 */
#define H3_BAND_H 20
#endif
    constexpr int BAND_H = H3_BAND_H;

    enum Screen
    {
        ADVENTURE,
        TOWN,
        BATTLE,
        HERO,
        SCREENS
    };
    extern const char * const screenNames[SCREENS];

    struct Archives
    {
        Lod sprites, pictures;
        bool open( const char * dir );
    };

    /* loads a screen; the one before it goes. false: lastError */
    bool screenLoad( const Archives & a, Screen s, const char * mapFile, bool withMix );
    void screenDrop();
    Screen screenNow();
    void screenStep( uint32_t ms ); /* the animations' time */
    void screenDraw( const Band & b );
    const Map & map();

    /* the adventure map's view: its corner in pixels, level */
    void viewMove( int dx, int dy );
    void viewSet( int x, int y, int z );
    int viewX();
    int viewY();
    int viewZ();

    enum Fit
    {
        WINDOW, /* 640x480 of it, moved by the mouse */
        SCALED  /* all of it, 5 pixels into 4 */
    };
    /* what lies over the picture: the pointer, a line of figures; in the output's coordinates */
    struct Over
    {
        int16_t x, y, w, h;
        bool changed; /* its looks, not its place */
    };
    /* band: GAME_W * BAND_H bytes of SRAM; draw() draws what is over on a finished band */
    void present( uint8_t * out, uint8_t * band, Fit fit, int winX, int winY, void ( *draw )( const Band & ), const Over * over, int overs );
    void touch( int x, int y, int w, int h ); /* a piece of the 800x600 screen is to be drawn anew */
    void touchAll();                          /* all of it: also when somebody else drew into the picture */

    /* the game's own fonts */
    bool textLoad( const Lod & pictures, const char * name );
    int textWidth( const char * s );
    void textDraw( const Band & b, int x, int y, const char * s, uint8_t colour );
    void frameDraw( const Band & b, int x, int y, int w, int h, uint8_t colour );
}
