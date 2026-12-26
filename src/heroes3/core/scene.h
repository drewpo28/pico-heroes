/*
 * pico-heroes - four screens of the game, composed as the original lays them out: 800x600.
 *
 * There is no 800x600 buffer (469 KB, SRAM has 520 for everything): the screen is drawn in
 * bands, and each band goes to the 640x480 picture cut (a window) or scaled by 0.8. The scaled
 * picture is kept: only what changed since is drawn, and a scroll moves what is there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "world.h"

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
    void sceneSaved( const uint8_t * save, uint32_t n ); /* till nullptr the adventure screen is loaded with this game on its map */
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
    void viewHero(); /* the hero in the middle */
    /* a screen shown for a while over the map, which stays as it was; nullptr: the map again. Gives what was there */
    using Cover = void ( * )( const Band & );
    Cover sceneCover( Cover draw );
    Cover sceneCover(); /* what is there now */
    /* the same for a window, which hides all that is under it; sceneCover() takes it away */
    void sceneWindow( Cover draw, int x, int y, int w, int h );
    /* a window over whatever is there, a window too; sceneBack() gives back what sceneOver() has given */
    struct Under
    {
        Cover draw = nullptr;
        int x = 0, y = 0, w = 0, h = 0;
        bool there = false;
    };
    Under sceneOver( Cover draw, int x, int y, int w, int h );
    void sceneBack( const Under & was );
    void sceneUnder( const Band & b, Cover under = nullptr ); /* what is seen around the window; under: not the map but that */
    /* what a screen can do without while another window is over it, and loads again by itself: it is asked for it when the
     * memory is short. nullptr: nothing */
    void sceneSpare( void ( *drop )() );
    /* before a window is loaded: the cache stays if there is so much memory without it; what is to be given to cacheGive() */
    uint32_t cacheLend( uint32_t need );
    void cacheGive( uint32_t bytes ); /* cacheSize() of so much or less, as the memory allows */
    /* tiles of the view's level in small, size pixels each, into to; bare: without the dark, but nothing that is hidden is shown */
    void sceneShrunk( uint8_t * to, int stride, int tx, int ty, int tw, int th, int size, bool bare );
    /* as the author of the map left it: only the ground and what nobody can come to; its corner in the map's pixels, black beside it */
    void sceneBare( uint8_t * to, int stride, int x, int y, int z, int w, int h );
    void sceneFrame( int x, int y, int w, int h ); /* the frame on the small map, in the map's pixels; w 0: the view's own */
    bool tileAt( int x, int y, int & tx, int & ty ); /* under a point of the 800x600 screen; false: not on the map */
    /* the frame of cradvntr.def for a point of the 800x600 screen; its spot is the pixel that points */
    int pointerFrame( int x, int y );
    void pointerSpot( int frame, int & x, int & y );
    void screenHint( const char * s ); /* the line under the map, when the game says nothing */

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
    void typeLine( const char * s ); /* what is typed instead of the line under the map, a town or a battle; "": nothing */
    const char * typeLine();
    void touchAll();                          /* all of it: also when somebody else drew into the picture */

    /* the game's own fonts */
    enum Letters
    {
        SMALL,
        MEDIUM,
        BIG,
        TINY, /* only instead of SMALL in the scaled picture */
        HIGH, /* there only after textHigh() */
        LETTERS
    };
    /* In the scaled picture a text is not scaled: it is put in after, in the next smaller of the game's fonts,
     * whose pixels stay whole. That one is narrower than the scaled letters, so all places stay. */
    bool textLoad( const Lod & pictures ); /* all of them */
    void textHigh( const Lod * pictures ); /* the largest ones, for a while; nullptr: they go */
    void textCover( int x, int y, int w, int h ); /* what is drawn now hides the texts drawn before it there */
    int textHeight( Letters l );
    int textWidth( const char * s, Letters l = SMALL );
    void textDraw( const Band & b, int x, int y, const char * s, uint8_t colour, Letters l = SMALL );
    void textMiddle( const Band & b, int x, int y, const char * s, uint8_t colour, Letters l = SMALL ); /* x: its middle */
    void textBox( const Band & b, int x, int y, int w, int h, const char * s, uint8_t colour, Letters l = SMALL ); /* wrapped, in the middle */
    /* wrapped, from the left, the first lines left out; gives how many there are */
    int textLines( const Band & b, int x, int y, int w, int h, const char * s, uint8_t colour, Letters l, int first );
    /* the colours of the game's texts in this screen's palette */
    extern uint8_t inkYellow, inkGold;
    void inksCount(); /* before paletteEnd() */
    void inksFind();  /* after it */
    void resourcesDraw( const Band & b, int x, int step, int dateX, int dateW ); /* the figures on the lowest bar */

    /* a line of figures in the frame of the game's own bar; in the output's coordinates, at 0,0 */
    struct Figure
    {
        const char * name;
        char value[14];
        int16_t w;
    };
    constexpr int STRIP_H = 22;
    void stripDraw( const Band & b, const Image & bar, const Figure * f, int n );
    const Image & sceneBar(); /* the map's, for it */
    void frameDraw( const Band & b, int x, int y, int w, int h, uint8_t colour );
}
