/* pico-heroes3 - see menu.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "menu.h"

#include <algorithm>
#include <cctype>

#include "../board/screen.h"
#include "../core/cues.h"
#include "frank/platform.h"
#include "input.h"
#include "pico/stdlib.h"

void menuPump()
{
    frank_crumb( 100, 0 );
    h3::alive();
    screenAlive();
    frank_console_poll( nullptr, nullptr );
    sleep_ms( 4 );
    inputPoll( true );
    screenPointer( true, input.x * 4 / 5, input.y * 4 / 5 );
}

MenuAct menuWait( h3::Dialog & d, h3::DialogLook & l, const bool list, const uint32_t tickMs )
{
    const uint64_t until = time_us_64() + tickMs * 1000ull;
    static bool onBar; /* the bar beside the list is held */
    const int all = l.rows + l.buttonCount();
    const auto follow = [&]() {
        if ( l.focus < l.rows )
            l.first = std::max( l.focus - l.visible + 1, std::min( l.first, l.focus ) );
    };
    for ( ;; ) {
        d.draw( l, h3screen );
        if ( tickMs && time_us_64() >= until )
            return { MenuAct::TICK, 0, 0 };
        menuPump();
        const int y = input.y * 4 / 5, under = d.at( l, input.x * 4 / 5, y );
        const int most = std::max( 0, l.rows - l.visible );
        if ( input.click )
            onBar = under == h3::Dialog::TRACK;
        if ( input.held && onBar ) {
            l.first = d.firstAt( l, y );
            continue;
        }
        if ( l.pressed >= 0 ) { /* a button works when it is let go on it */
            const int item = l.rows + l.pressed;
            if ( input.held )
                continue;
            l.pressed = -1;
            if ( under == item )
                return { MenuAct::PICK, item, 0 };
        }
        if ( input.moved && !list && under >= 0 )
            l.focus = under;
        if ( input.click && under >= l.rows ) {
            h3::buttonSound();
            l.focus = under;
            l.pressed = under - l.rows;
        }
        else if ( input.click && under >= 0 ) {
            if ( !list || under == l.focus )
                return { MenuAct::PICK, under, 0 };
            l.focus = under;
        }
        if ( input.wheel ) {
            const int step = input.wheel > 0 ? 1 : -1;
            if ( list )
                l.first = std::max( 0, std::min( most, l.first - 3 * step ) );
            else if ( under >= 0 && under < l.rows )
                return { MenuAct::STEP, under, step };
        }
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            const int last = ( list ? l.rows : all ) - 1;
            int to = l.focus;
            switch ( k ) {
            case KEY_ESC:
                return { MenuAct::CANCEL, 0, 0 };
            case KEY_ENTER:
            case KEY_SPACE:
            case 0x58:
                return { MenuAct::PICK, l.focus, 0 };
            case KEY_DOWN:
                to = !list && to == last ? 0 : to + 1;
                break;
            case KEY_TAB:
                to = to >= last ? 0 : to + 1;
                break;
            case KEY_UP:
                to = !list && to == 0 ? last : to - 1;
                break;
            case KEY_LEFT:
            case KEY_RIGHT: {
                const int step = k == KEY_RIGHT ? 1 : -1;
                if ( list )
                    to += step * l.visible;
                else if ( l.focus < l.rows )
                    return { MenuAct::STEP, l.focus, step };
                else
                    to = std::max( l.rows, to + step );
                break;
            }
            case KEY_PAGE_UP:
                to -= l.visible;
                break;
            case KEY_PAGE_DOWN:
                to += l.visible;
                break;
            case KEY_HOME:
                to = 0;
                break;
            case KEY_END:
                to = last;
                break;
            default:
                if ( list && k >= KEY_A && k <= KEY_Z ) /* the next one with this letter */
                    for ( int n = 1; n <= l.rows; ++n ) {
                        h3::DialogRow r = {};
                        l.row( ( l.focus + n ) % l.rows, r );
                        if ( toupper( static_cast<unsigned char>( r.name[0] ) ) == 'A' + k - KEY_A ) {
                            to = ( l.focus + n ) % l.rows;
                            break;
                        }
                    }
                break;
            }
            l.focus = std::max( 0, std::min( to, last ) );
            follow();
        }
    }
}

int menuAsk( const char * title, const char * text, const char * yes, const char * no, const bool careful )
{
    h3::DialogLook l;
    l.title = title && *title ? title : nullptr;
    l.text = text;
    l.buttons[0] = yes;
    l.buttons[1] = no;
    l.focus = careful && no ? 1 : 0;
    h3::Dialog d;
    if ( !d.open( l, h3screen ) )
        return no ? 1 : 0;
    MenuAct a;
    do
        a = menuWait( d, l );
    while ( a.what == MenuAct::STEP );
    d.close( h3screen );
    return a.what == MenuAct::PICK ? a.item : no ? 1 : 0;
}
