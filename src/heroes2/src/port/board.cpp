/*
 * pico-heroes2 - the board's own settings, see h2board.h. The window is made of the engine's
 * parts; the sign is the CREDITS one with its text planed off, letters of the game's signs put
 * there and hung on a copy of its chains, all of it at run time from the game's own pictures.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2board.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <list>

#include "cursor.h"
#include "dialog.h"
#include "ff.h"
#include "frank/platform.h"
#include "game_assets.h"
#include "game_hotkeys.h"
#include "h2bar.h"
#include "h2clock.h"
#include "h2display.h"
#include "h2heap.h"
#include "h2input.h"
#include "h2perf.h"
#include "h2shared.h"
#include "h2sound.h"
#include "h2speed.h"
#include "hardware/clocks.h"
#include "icn.h"
#include "image.h"
#include "image_palette.h"
#include "localevent.h"
#include "pico/stdlib.h"
#include "screen.h"
#include "settings.h"
#include "translations.h"
#include "two.h"
#include "ui_button.h"
#include "ui_dialog.h"
#include "ui_option_item.h"
#include "ui_text.h"
#include "ui_window.h"

namespace
{
    constexpr int SIDE = fheroes2::optionIconSize;

    /* ---- the icons: the game's violet square and a drawing on it ---- */
    struct Icon
    {
        fheroes2::Sprite sprite;

        Icon()
        {
            /* the small loudspeaker's, with the loudspeaker taken away: the shade is the same
             * along the lines that go down to the right */
            sprite = Assets::getImage( ICN::SPANEL, 10 );
            constexpr int X1 = 18, X2 = 44, Y1 = 12, Y2 = 52;
            const int w = sprite.width();
            if ( w < SIDE || sprite.height() < SIDE )
                return;
            uint8_t * p = sprite.image();
            for ( int y = Y1; y < Y2; ++y ) {
                const int up = y - Y1 + 1;
                const int down = Y2 - y;
                for ( int x = X1; x < X2; ++x ) {
                    const int d = ( up < down && x - up > 1 ) || x + down > SIDE - 3 ? -up : down;
                    p[y * w + x] = p[( y + d ) * w + x + d];
                }
            }
        }

        void box( const int x, const int y, const int w, const int h, const uint8_t c )
        {
            fheroes2::Fill( sprite, x, y, w, h, c );
        }

        /* every point whose distance from the middle is in from..to, and which want() takes */
        template <class F>
        void round( const float from, const float to, const uint8_t c, const F & want )
        {
            for ( int y = 2; y < SIDE - 2; ++y ) {
                for ( int x = 2; x < SIDE - 2; ++x ) {
                    const float dx = static_cast<float>( x - SIDE / 2 );
                    const float dy = static_cast<float>( y - SIDE / 2 );
                    const float r = std::sqrt( dx * dx + dy * dy );
                    if ( r >= from && r <= to && want( dx, dy ) )
                        box( x, y, 1, 1, c );
                }
            }
        }

        void text( const char * s, const int y )
        {
            const fheroes2::Text t( s, fheroes2::FontType::normalWhite() );
            t.draw( ( SIDE - t.width() ) / 2, y, sprite );
        }
    };

    uint8_t rgb( const int r, const int g, const int b )
    {
        return fheroes2::GetColorId( static_cast<uint8_t>( r ), static_cast<uint8_t>( g ), static_cast<uint8_t>( b ) );
    }

    Icon chipIcon()
    {
        Icon i;
        const uint8_t gold = rgb( 219, 171, 31 );
        const uint8_t dark = rgb( 30, 30, 30 );
        for ( int k = 0; k < 6; ++k ) {
            const int at = 18 + k * 5;
            i.box( 10, at, 45, 3, gold );
            i.box( at, 10, 3, 45, gold );
        }
        i.box( 15, 15, 35, 35, rgb( 0, 0, 0 ) );
        i.box( 16, 16, 33, 33, rgb( 110, 110, 110 ) );
        i.box( 18, 18, 31, 31, rgb( 60, 60, 60 ) );
        i.box( 21, 21, 4, 4, dark );
        return i;
    }

    Icon boardIcon()
    {
        Icon i = chipIcon();
        const fheroes2::Text t( "H2", fheroes2::FontType::normalYellow() );
        t.draw( ( SIDE - t.width() ) / 2 + 1, 27, i.sprite );
        return i;
    }

    Icon speedIcon( const int number )
    {
        Icon i = chipIcon();
        const fheroes2::Text t( std::to_string( number ), fheroes2::FontType::normalYellow() );
        t.draw( ( SIDE - t.width() ) / 2 + 1, 27, i.sprite );
        return i;
    }

    Icon infoIcon()
    {
        Icon i;
        i.round( 0, 22, rgb( 0, 0, 0 ), []( float, float ) { return true; } );
        i.round( 0, 21, rgb( 219, 171, 31 ), []( float, float ) { return true; } );
        i.round( 0, 18, rgb( 40, 70, 150 ), []( float, float ) { return true; } );
        const uint8_t white = rgb( 240, 240, 240 );
        i.box( 30, 20, 6, 6, white );
        i.box( 28, 29, 8, 3, white );
        i.box( 31, 29, 5, 15, white );
        i.box( 28, 43, 11, 3, white );
        return i;
    }

    Icon figuresIcon()
    {
        Icon i;
        i.box( 8, 17, 49, 31, rgb( 0, 0, 0 ) );
        i.box( 9, 18, 47, 29, rgb( 90, 90, 90 ) );
        i.box( 11, 20, 43, 25, rgb( 0, 0, 0 ) );
        i.text( "60", 25 );
        return i;
    }

    Icon cardIcon()
    {
        Icon i;
        static const char * const rows[16] = { "KKKKKKKKKKKK....", "KBBBBBBBBBBBK...", "KBWWBWWBWWBBBK..", "KBWWBWWBWWBBBBK.", "KBWWBWWBWWBWWBBK", "KBWWBWWBWWBWWBBK",
                                               "KBBBBBBBBBBBBBBK", "KBBBBBBBBBBBBBBK", "KBWWWWWWWWWWWWBK", "KBWWWWWWWWWWWWBK", "KBWKKKKKKKKKKWBK", "KBWWWWWWWWWWWWBK",
                                               "KBWKKKKKKKKWWWBK", "KBWWWWWWWWWWWWBK", "KBBBBBBBBBBBBBBK", "KKKKKKKKKKKKKKKK" };
        const uint8_t black = rgb( 0, 0, 0 );
        const uint8_t blue = rgb( 40, 80, 220 );
        const uint8_t white = rgb( 240, 240, 240 );
        for ( int y = 0; y < 16; ++y )
            for ( int x = 0; x < 16; ++x )
                if ( rows[y][x] != '.' )
                    i.box( 9 + x * 3, 9 + y * 3, 3, 3, rows[y][x] == 'K' ? black : rows[y][x] == 'B' ? blue : white );
        return i;
    }

    Icon sunIcon()
    {
        Icon i;
        const uint8_t gold = rgb( 219, 171, 31 );
        i.round( 16, 25, gold, []( const float dx, const float dy ) {
            const float a = std::atan2( dy, dx ) * 8 / 6.2831853f;
            const float off = std::fabs( a - std::round( a ) ) * 6.2831853f / 8 * std::sqrt( dx * dx + dy * dy );
            return off < 1.8f;
        } );
        i.round( 0, 13, rgb( 0, 0, 0 ), []( float, float ) { return true; } );
        i.round( 0, 12, gold, []( float, float ) { return true; } );
        i.round( 0, 8, rgb( 255, 235, 110 ), []( float, float ) { return true; } );
        return i;
    }

    Icon dateIcon()
    {
        Icon i;
        const uint8_t black = rgb( 0, 0, 0 );
        const uint8_t white = rgb( 230, 225, 210 );
        i.box( 13, 13, 39, 41, black );
        i.box( 14, 14, 37, 39, white );
        i.box( 14, 14, 37, 9, rgb( 190, 30, 20 ) );
        for ( int k = 0; k < 3; ++k )
            i.box( 20 + k * 11, 10, 3, 8, rgb( 150, 150, 150 ) );
        for ( int r = 0; r < 4; ++r )
            for ( int c = 0; c < 5; ++c )
                i.box( 17 + c * 7, 26 + r * 7, 4, 4, r == 2 && c == 3 ? rgb( 190, 30, 20 ) : rgb( 110, 100, 90 ) );
        return i;
    }

    Icon restartIcon()
    {
        Icon i;
        const auto open = []( const float dx, const float dy ) { return !( dx > 0 && dy < 0 && dy > -dx * 1.4f ); };
        i.round( 13, 21, rgb( 0, 0, 0 ), open );
        i.round( 14, 20, rgb( 60, 170, 50 ), open );
        for ( int k = 0; k < 10; ++k ) /* the arrow's head, down at the gap's lower side */
            i.box( SIDE / 2 + 17 - ( 9 - k ), SIDE / 2 - k, 2 * ( 9 - k ) + 1, 1, rgb( 60, 170, 50 ) );
        return i;
    }

    Icon flashIcon()
    {
        Icon i = chipIcon();
        const uint8_t green = rgb( 80, 200, 60 );
        i.box( 29, 22, 7, 11, green );
        for ( int k = 0; k < 9; ++k )
            i.box( 24 + k, 33 + k, 17 - 2 * k, 1, green );
        return i;
    }

    /* ---- the sign ---- */
    constexpr int SIGN_X = 301; /* CREDITS in the 640x480 picture: the chains from 125, the boards from 136 to 180 */
    constexpr int SIGN_Y = 125;
    constexpr int SIGN_W = 79;
    constexpr int SIGN_H = 56;
    constexpr int CHAIN_H = 11;
    constexpr int SIGN_DOWN = 55;
    const fheroes2::Rect signArea{ SIGN_X, SIGN_Y + CHAIN_H + SIGN_DOWN, SIGN_W, SIGN_H - CHAIN_H };
    int signState;

    /* a letter as it is cut in another sign: its place in the picture; k counts its rows from the top */
    struct Letter
    {
        int frame; /* the sign's */
        int x, w, h, top;
        int ( *row )( int k );
    };
    const Letter letters[5] = {
        { 13, 316, 8, 18, 0, []( const int k ) { return k < 7 ? 148 + k : k < 16 ? 141 + k : 165 - k; } }, /* B: R's bowl twice, and its top upside down */
        { 5, 217, 14, 18, -1, []( const int k ) { return 201 + k; } },                                     /* O, A: from LOAD */
        { 5, 231, 15, 18, -1, []( const int k ) { return 201 + k; } },
        { 13, 316, 10, 20, 0, []( const int k ) { return 148 + k; } }, /* R, D: from CREDITS */
        { 13, 339, 12, 19, -1, []( const int k ) { return 147 + k; } },
    };

    /* state: 0 as it hangs, 1 the pointer on it, 2 pressed: as the frames of the CREDITS sign */
    void drawSign( const int state )
    {
        const fheroes2::Sprite & street = Assets::getImage( ICN::HEROES, 0 );
        fheroes2::Image sign;
        sign._disableTransformLayer();
        sign.resize( SIGN_W, SIGN_H );
        fheroes2::Copy( street, SIGN_X, SIGN_Y, sign, 0, 0, SIGN_W, SIGN_H );
        const fheroes2::Sprite & credits = Assets::getImage( ICN::BTNSHNGL, 13 + state );
        fheroes2::Blit( credits, sign, credits.x() - SIGN_X, credits.y() - SIGN_Y );

        const uint8_t gold[4] = { rgb( 83, 39, 0 ), rgb( 143, 91, 11 ), state == 1 ? rgb( 219, 171, 31 ) : rgb( 187, 143, 15 ),
                                  state == 1 ? rgb( 255, 220, 70 ) : rgb( 219, 171, 31 ) };

        uint32_t seed = 7;
        const auto rnd = [&seed]() {
            seed = seed * 1103515245 + 12345;
            return seed >> 16 & 0x7FFF;
        };

        const fheroes2::RGB * palette = fheroes2::getRGBGamePalette(); /* 6 bits a colour */
        uint8_t * p = sign.image();
        /* the middle board made of rows of the lower one, which has nothing on it */
        for ( int y = 22; y < 44; ++y ) {
            const uint8_t * from = p + ( 48 + rnd() % 5 ) * SIGN_W + 4;
            const uint32_t shift = rnd() % 60;
            for ( int x = 0; x < 73; ++x )
                p[y * SIGN_W + 3 + x] = from[( x + shift ) % 70];
        }
        int left = 6;
        for ( const Letter & l : letters ) {
            const fheroes2::Sprite & from = Assets::getImage( ICN::BTNSHNGL, l.frame );
            const uint8_t * f = from.image();
            uint8_t * to = sign.image(); /* not in the sprite cache: it stays where it is */
            for ( int k = 0; k < l.h; ++k ) {
                const int y = l.row( k ) - from.y();
                for ( int i = 0; i < l.w; ++i ) {
                    const int x = l.x + i - from.x();
                    if ( x < 0 || y < 0 || x >= from.width() || y >= from.height() )
                        continue;
                    const fheroes2::RGB & c = palette[f[y * from.width() + x]];
                    if ( c.r < c.b + 12 )
                        continue; /* not gold, nor wood */
                    const int g = l.frame == 13 ? c.g * 4 : c.g * 7 / 2; /* LOAD's are brighter */
                    if ( g >= 66 )
                        to[( 25 + l.top + k ) * SIGN_W + left + i] = gold[g >= 135 ? 3 : g >= 108 ? 2 : g >= 84 ? 1 : 0];
                }
            }
            left += l.w + 2;
        }

        fheroes2::Display & display = fheroes2::Display::instance();
        fheroes2::Copy( sign, 20, 0, display, SIGN_X + 20, SIGN_Y + SIGN_DOWN, 8, CHAIN_H );
        fheroes2::Copy( sign, 49, 0, display, SIGN_X + 49, SIGN_Y + SIGN_DOWN, 8, CHAIN_H );
        fheroes2::Copy( sign, 0, CHAIN_H, display, signArea.x, signArea.y, signArea.width, signArea.height );
        signState = state;
    }

    bool signFits()
    {
        const fheroes2::Display & display = fheroes2::Display::instance();
        return display.width() == fheroes2::Display::DEFAULT_WIDTH && display.height() == fheroes2::Display::DEFAULT_HEIGHT;
    }

    /* ---- the windows ---- */
    int asked( const char * title, const char * text )
    {
        return fheroes2::showStandardTextMessage( _( title ), _( text ), Dialog::YES | Dialog::NO );
    }

    void showInformation()
    {
        h2heapStats heap;
        h2heapGetStats( heap );
        DWORD clusters = 0;
        FATFS * fs = nullptr;
        char card[48] = "?";
        if ( f_getfree( "", &clusters, &fs ) == FR_OK )
            snprintf( card, sizeof card, "%.1f of %.1f GB free", static_cast<double>( static_cast<uint64_t>( clusters ) * fs->csize ) / 2097152,
                      static_cast<double>( static_cast<uint64_t>( fs->n_fatent - 2 ) * fs->csize ) / 2097152 );
        const unsigned up = static_cast<unsigned>( time_us_64() / 1000000 );
        std::string sound = h2soundName();
        std::transform( sound.begin(), sound.end(), sound.begin(), []( const char c ) { return c >= 'a' && c <= 'z' ? static_cast<char>( c - 32 ) : c; } );
        const h2speed speed = h2speedNow();
        char text[400];
        snprintf( text, sizeof text,
                  FW_BOARD_NAME "\n\nFirmware " FW_VERSION ", " __DATE__ "\nProcessor: %u MHz\nFlash: %u MHz, PSRAM: %u MHz\nMemory: %.1f of %.1f MB\nCard: %s\nSound: %s\nRunning for %u:%02u:%02u",
                  static_cast<unsigned>( clock_get_hz( clk_sys ) / 1000000 ), speed.cpu / speed.flash, speed.cpu / speed.psram, heap.liveKB / 1024.0, heap.totalKB / 1024.0, card,
                  sound.c_str(), up / 3600, up / 60 % 60, up % 60 );
        fheroes2::showStandardTextMessage( _( "Information" ), text, Dialog::OK );
    }

    bool selectDate()
    {
        const CursorRestorer cursorRestorer( true, Cursor::POINTER );
        fheroes2::Display & display = fheroes2::Display::instance();
        fheroes2::StandardWindow window( 320, 180, true, display );
        const fheroes2::Rect roi = window.activeArea();

        const bool evil = Settings::Get().isEvilInterfaceEnabled();
        fheroes2::Button ok;
        fheroes2::Button cancel;
        window.renderButton( ok, evil ? ICN::BUTTON_SMALL_OKAY_EVIL : ICN::BUTTON_SMALL_OKAY_GOOD, 0, 1, { 20, 11 }, fheroes2::StandardWindow::Padding::BOTTOM_LEFT );
        window.renderButton( cancel, evil ? ICN::BUTTON_SMALL_CANCEL_EVIL : ICN::BUTTON_SMALL_CANCEL_GOOD, 0, 1, { 20, 11 },
                             fheroes2::StandardWindow::Padding::BOTTOM_RIGHT );

        const tm now = h2clockGet();
        struct Field
        {
            const char * name;
            int min, max, value, x, y;
        };
        const Field fields[5] = { { "Day", 1, 31, now.tm_mday, 0, 0 },
                                  { "Month", 1, 12, now.tm_mon + 1, 1, 0 },
                                  { "Year", 2000, 2099, std::clamp( now.tm_year + 1900, 2000, 2099 ), 2, 0 },
                                  { "Hour", 0, 23, now.tm_hour, 0, 1 },
                                  { "Minute", 0, 59, now.tm_min, 1, 1 } };
        const fheroes2::Size size = fheroes2::ValueSelectionDialogElement::getArea();
        const int step = 96;
        std::list<fheroes2::ValueSelectionDialogElement> values; /* they are not to be moved */
        int results[5];
        for ( const Field & f : fields ) {
            const int left = roi.x + 14 + ( f.y ? step / 2 : 0 ) + f.x * step + ( step - size.width ) / 2;
            const int top = roi.y + 25 + f.y * 60;
            const fheroes2::Text name( _( f.name ), fheroes2::FontType::smallWhite() );
            name.draw( left + ( size.width - name.width() ) / 2, top - 15, display );
            values.emplace_back( f.min, f.max, f.value, 1, fheroes2::Point( left, top ) );
            values.back().draw( display );
        }
        display.render( window.totalArea() );

        LocalEvent & le = LocalEvent::Get();
        while ( le.HandleEvents() ) {
            ok.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( ok.area() ) );
            cancel.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( cancel.area() ) );
            if ( le.MouseClickLeft( cancel.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_CANCEL ) )
                return false;
            if ( le.MouseClickLeft( ok.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_OKAY ) ) {
                int n = 0;
                for ( const fheroes2::ValueSelectionDialogElement & v : values )
                    results[n++] = v.getValue();
                h2clockSet( results[2], results[1], results[0], results[3], results[4] );
                return true;
            }
            for ( fheroes2::ValueSelectionDialogElement & v : values ) {
                if ( v.processEvents() ) {
                    v.draw( display );
                    display.render( roi );
                }
            }
        }
        return false;
    }

    void speedButtons( fheroes2::StandardWindow & window, fheroes2::Button & left, fheroes2::Button & right, const bool question )
    {
        const bool evil = Settings::Get().isEvilInterfaceEnabled();
        const int yes = question ? ( evil ? ICN::BUTTON_SMALL_YES_EVIL : ICN::BUTTON_SMALL_YES_GOOD ) : ( evil ? ICN::BUTTON_SMALL_OKAY_EVIL : ICN::BUTTON_SMALL_OKAY_GOOD );
        const int no = question ? ( evil ? ICN::BUTTON_SMALL_NO_EVIL : ICN::BUTTON_SMALL_NO_GOOD ) : ( evil ? ICN::BUTTON_SMALL_CANCEL_EVIL : ICN::BUTTON_SMALL_CANCEL_GOOD );
        window.renderButton( left, yes, 0, 1, { 20, 11 }, fheroes2::StandardWindow::Padding::BOTTOM_LEFT );
        window.renderButton( right, no, 0, 1, { 20, 11 }, fheroes2::StandardWindow::Padding::BOTTOM_RIGHT );
    }

    /* the three clocks; restarts the board with new ones */
    void selectSpeed( const bool save )
    {
        if ( !h2speedCanKeep() ) {
            fheroes2::showStandardTextMessage( _( "Frequency" ), _( "This board's flash is smaller than 16 MB: there is no room to keep the choice." ), Dialog::OK );
            return;
        }
        const CursorRestorer cursorRestorer( true, Cursor::POINTER );
        fheroes2::Display & display = fheroes2::Display::instance();
        fheroes2::StandardWindow window( 289, fheroes2::optionsStepY + 52, true, display );
        const fheroes2::Rect roi = window.activeArea();
        fheroes2::Button ok;
        fheroes2::Button cancel;
        speedButtons( window, ok, cancel, false );
        fheroes2::ImageRestorer empty( display, roi.x, roi.y, roi.width, roi.height );

        static const char * const parts[3] = { "Processor", "Flash", "PSRAM" };
        static const char * const about[3] = { "The clock of the processor: 252 MHz is the usual one. A faster one makes the game faster, and the board warmer.",
                                               "The clock of the flash, where the program and the small pictures are.",
                                               "The clock of the PSRAM, where the map and the big pictures are." };
        h2speed s = h2speedNow();
        const auto at = [&roi]( const int i ) {
            return fheroes2::Rect{ roi.x + fheroes2::threeOptionsOffsetX + i * fheroes2::threeOptionsStepX, roi.y + fheroes2::optionsOffsetY, SIDE, SIDE };
        };
        const auto draw = [&]() {
            const int mhz[3] = { s.cpu, s.cpu / s.flash, s.cpu / s.psram };
            for ( int i = 0; i < 3; ++i )
                fheroes2::drawOption( at( i ), speedIcon( mhz[i] ).sprite, _( parts[i] ), "MHz", fheroes2::UiOptionTextWidth::THREE_ELEMENTS_ROW );
        };
        draw();
        display.render( window.totalArea() );

        LocalEvent & le = LocalEvent::Get();
        while ( le.HandleEvents() ) {
            ok.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( ok.area() ) );
            cancel.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( cancel.area() ) );
            if ( le.MouseClickLeft( cancel.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_CANCEL ) )
                return;
            if ( le.MouseClickLeft( ok.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_OKAY ) ) {
                if ( s == h2speedNow() )
                    return;
                if ( asked( "Frequency", "Restart the board with these clocks now? You will be asked to confirm them. If you cannot, switch the board off and on: the clocks of now come back." )
                     != Dialog::YES )
                    continue;
                if ( save )
                    Settings::Get().Save( Settings::configFileName );
                if ( h2speedTry( s ) )
                    heroes2Start(); /* this game asks about them, not the start screen */
                fheroes2::showStandardTextMessage( _( "Frequency" ), _( "The choice could not be written to the flash." ), Dialog::OK );
                return;
            }
            for ( int i = 0; i < 3; ++i ) {
                if ( le.isMouseRightButtonPressedInArea( at( i ) ) ) {
                    fheroes2::showStandardTextMessage( _( parts[i] ), _( about[i] ), Dialog::ZERO );
                    continue;
                }
                const bool click = le.MouseClickLeft( at( i ) );
                const int step = click || le.isMouseWheelUpInArea( at( i ) ) ? 1 : le.isMouseWheelDownInArea( at( i ) ) ? -1 : 0;
                if ( !step )
                    continue;
                if ( i == 0 )
                    s = h2speedNextCpu( s, step, click );
                else if ( i == 1 )
                    s.flash = h2speedNextDivider( s, s.flash, step, click );
                else
                    s.psram = h2speedNextDivider( s, s.psram, step, click );
                empty.restore();
                draw();
                display.render( roi );
            }
        }
    }

    /* false: No, or nobody there to see it */
    bool confirmSpeed()
    {
        const CursorRestorer cursorRestorer( true, Cursor::POINTER );
        fheroes2::Display & display = fheroes2::Display::instance();
        fheroes2::StandardWindow window( 289, 130, true, display );
        const fheroes2::Rect roi = window.activeArea();
        fheroes2::Button yes;
        fheroes2::Button no;
        speedButtons( window, yes, no, true );
        fheroes2::ImageRestorer empty( display, roi.x, roi.y, roi.width, 90 );

        const h2speed s = h2speedNow();
        const uint64_t until = time_us_64() + 20 * 1000000;
        int shown = -1;
        LocalEvent & le = LocalEvent::Get();
        while ( le.HandleEvents() ) {
            const int left = static_cast<int>( ( static_cast<int64_t>( until - time_us_64() ) + 999999 ) / 1000000 );
            if ( left <= 0 )
                return false;
            if ( left != shown ) {
                char text[160];
                snprintf( text, sizeof text, "Processor: %u MHz\nFlash: %u MHz, PSRAM: %u MHz\n\nKeep these clocks? %d", s.cpu, s.cpu / s.flash, s.cpu / s.psram, left );
                empty.restore();
                fheroes2::Text( text, fheroes2::FontType::normalWhite() ).draw( roi.x + 10, roi.y + 12, roi.width - 20, display );
                display.render( shown < 0 ? window.totalArea() : roi );
                shown = left;
            }
            yes.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( yes.area() ) );
            no.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( no.area() ) );
            if ( le.MouseClickLeft( yes.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_OKAY ) )
                return true;
            if ( le.MouseClickLeft( no.area() ) || Game::HotKeyPressEvent( Game::HotKeyEvent::DEFAULT_CANCEL ) )
                return false;
        }
        return false;
    }

    enum Item
    {
        FIGURES,
        CARD,
        BRIGHTNESS,
        MOUSE,
        SPEED,
        DATE,
        INFORMATION,
        RESTART,
        FLASHING,
        ITEMS
    };

    const char * const names[ITEMS] = { "FPS Line", "Card Icon", "Brightness", "Mouse Speed", "Frequency", "Date", "Information", "Restart", "USB Update" };
    const char * const helps[ITEMS] = {
        "Show frames per second, processor load and memory at the top of the screen. F12 does the same for a while.",
        "Show a memory card in the corner while the card is read (blue) or written (red), or the game is busy.",
        "Make the picture lighter or darker. The mouse wheel goes both ways.",
        "Make the mouse pointer faster or slower. The mouse wheel goes both ways.",
        "Set the clocks of the processor, the flash and the PSRAM. The board restarts with them, and goes back to these if they do not work.",
        "Set the date and time that saved games are marked with. The board has no clock of its own: after power off the time goes on from the last save.",
        "Show the board, the firmware, the memory and the card.",
        "Start the board anew.",
        "Restart the board to take a new firmware over its USB cable, as with the BOOTSEL button.",
    };

    fheroes2::Rect place( const int item, const fheroes2::Point & at )
    {
        return { at.x + fheroes2::threeOptionsOffsetX + item % 3 * fheroes2::threeOptionsStepX, at.y + fheroes2::optionsOffsetY + item / 3 * fheroes2::optionsStepY, SIDE, SIDE };
    }

    void drawItems( const fheroes2::Point & at )
    {
        const tm now = h2clockGet();
        char date[24];
        snprintf( date, sizeof date, "%02d.%02d.%04d", now.tm_mday, now.tm_mon + 1, now.tm_year + 1900 );
        const auto draw = [&at]( const Item item, const fheroes2::Sprite & icon, const std::string & value ) {
            fheroes2::drawOption( place( item, at ), icon, _( names[item] ), value, fheroes2::UiOptionTextWidth::THREE_ELEMENTS_ROW );
        };
        draw( FIGURES, figuresIcon().sprite, h2perfShown() ? _( "On" ) : _( "Off" ) );
        draw( CARD, cardIcon().sprite, h2displayIcon() ? _( "On" ) : _( "Off" ) );
        draw( BRIGHTNESS, sunIcon().sprite, std::to_string( h2displayBrightness() ) );
        draw( MOUSE, Assets::getImage( ICN::SPANEL, 21 ), std::to_string( h2inputMouseSpeed() ) );
        draw( SPEED, speedIcon( h2speedNow().cpu ).sprite, "MHz" );
        draw( DATE, dateIcon().sprite, date );
        draw( INFORMATION, infoIcon().sprite, _( "Show" ) );
        draw( RESTART, restartIcon().sprite, "" );
        draw( FLASHING, flashIcon().sprite, "" );
    }
}

namespace
{
    int kept[5];
    const h2sharedLine lines[5] = { { "fps line", &kept[0], 0, 1 },
                                    { "card icon", &kept[1], 0, 1 },
                                    { "brightness", &kept[2], 1, 9 },
                                    { "mouse speed", &kept[3], 1, 9 },
                                    { "hdmi sound", &kept[4], 0, 1 } };

    void takeKept()
    {
        kept[0] = h2perfShown();
        kept[1] = h2displayIcon();
        kept[2] = h2displayBrightness();
        kept[3] = h2inputMouseSpeed();
        kept[4] = h2soundHdmi();
    }
}

void h2boardLoad()
{
    takeKept(); /* for what the file has not */
    h2sharedRead( lines, 5 );
    h2perfShow( kept[0] != 0 );
    h2displaySetIcon( kept[1] != 0 );
    h2displaySetBrightness( kept[2] );
    h2inputSetMouseSpeed( kept[3] );
    h2soundSetHdmi( kept[4] != 0 );
}

void h2boardSave()
{
    takeKept();
    h2sharedWrite( lines, 5 );
}

void h2boardDrawOption( const fheroes2::Rect & roi, const int32_t textWidth )
{
    fheroes2::drawOption( roi, boardIcon().sprite, _( "Board" ), _( "Settings" ), textWidth );
}

void h2boardDrawSign()
{
    if ( signFits() )
        drawSign( 0 );
}

bool h2boardSign()
{
    if ( !signFits() )
        return false;
    LocalEvent & le = LocalEvent::Get();
    const int state = le.isMouseLeftButtonPressedInArea( signArea ) ? 2 : le.isMouseCursorPosInArea( signArea ) ? 1 : 0;
    if ( state != signState ) {
        drawSign( state );
        fheroes2::Display::instance().render( signArea );
    }
    if ( le.MouseClickLeft( signArea ) ) {
        if ( h2boardDialog() )
            Settings::Get().Save( Settings::configFileName );
        return true;
    }
    if ( le.isMouseRightButtonPressedInArea( signArea ) )
        fheroes2::showStandardTextMessage( _( "Board" ), _( "Change the settings of the board the game runs on." ), Dialog::ZERO );
    return false;
}

void h2boardAfterStart()
{
    h2barPrepare();
    if ( h2speedOnTrial() ) {
        if ( confirmSpeed() ) {
            h2speedKeep();
        }
        else {
            h2speedDrop();
            heroes2Start();
        }
    }
    else if ( h2speedWentBack() ) {
        fheroes2::showStandardTextMessage( _( "Frequency" ), _( "The board did not work at the chosen clocks, or they were not confirmed. The ones before are back." ), Dialog::OK );
    }
}

bool h2boardDialog()
{
    const CursorRestorer cursorRestorer( true, Cursor::POINTER );
    fheroes2::Display & display = fheroes2::Display::instance();
    fheroes2::StandardWindow window( 289, fheroes2::optionsStepY * 3 + 52, true, display );
    const fheroes2::Rect roi = window.activeArea();

    fheroes2::Button ok;
    window.renderButton( ok, Settings::Get().isEvilInterfaceEnabled() ? ICN::BUTTON_SMALL_OKAY_EVIL : ICN::BUTTON_SMALL_OKAY_GOOD, 0, 1, { 0, 11 },
                         fheroes2::StandardWindow::Padding::BOTTOM_CENTER );
    fheroes2::ImageRestorer empty( display, roi.x, roi.y, roi.width, roi.height );
    drawItems( roi.getPosition() );
    display.render( window.totalArea() );

    bool save = false;
    LocalEvent & le = LocalEvent::Get();
    while ( le.HandleEvents() ) {
        ok.drawOnState( le.isMouseLeftButtonPressedAndHeldInArea( ok.area() ) );
        if ( le.MouseClickLeft( ok.area() ) || Game::HotKeyCloseWindow() )
            break;
        if ( le.isMouseRightButtonPressedInArea( ok.area() ) )
            fheroes2::showStandardTextMessage( _( "Okay" ), _( "Exit this menu." ), Dialog::ZERO );

        bool changed = false;
        for ( int item = 0; item < ITEMS; ++item ) {
            const fheroes2::Rect at = place( item, roi.getPosition() );
            if ( le.isMouseRightButtonPressedInArea( at ) ) {
                fheroes2::showStandardTextMessage( _( names[item] ), _( helps[item] ), Dialog::ZERO );
                continue;
            }
            const bool click = le.MouseClickLeft( at );
            const int wheel = le.isMouseWheelUpInArea( at ) ? 1 : le.isMouseWheelDownInArea( at ) ? -1 : 0;
            if ( !click && !wheel )
                continue;
            /* a click goes round, the wheel stops at the ends */
            const auto next = [click, wheel]( const int v ) { return click ? v % 9 + 1 : std::clamp( v + wheel, 1, 9 ); };
            switch ( item ) {
            case FIGURES:
                h2perfShow( !h2perfShown() );
                changed = true;
                break;
            case CARD:
                h2displaySetIcon( !h2displayIcon() );
                changed = true;
                break;
            case BRIGHTNESS:
                h2displaySetBrightness( next( h2displayBrightness() ) );
                changed = true;
                break;
            case MOUSE:
                h2inputSetMouseSpeed( next( h2inputMouseSpeed() ) );
                changed = true;
                break;
            case SPEED:
                if ( click )
                    selectSpeed( save );
                break;
            case DATE:
                changed = click && selectDate();
                break;
            case INFORMATION:
                if ( click )
                    showInformation();
                break;
            case RESTART:
            case FLASHING:
                if ( click
                     && asked( names[item], item == RESTART ? "Restart the board now?"
                                                             : "Restart the board as a USB disk now? Connect it to a computer and copy a new firmware (.uf2) to that disk." )
                            == Dialog::YES ) {
                    if ( save )
                        Settings::Get().Save( Settings::configFileName );
                    frank_reboot_clean( item == FLASHING );
                }
                break;
            default:
                break;
            }
        }
        if ( changed ) {
            save = true;
            empty.restore();
            drawItems( roi.getPosition() );
            display.render( window.totalArea() );
        }
    }
    return save;
}
