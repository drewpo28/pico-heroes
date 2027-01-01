/*
 * pico-heroes - see h4.h: the game's windows for how loud and how fast it is, and what is told in a battle (options.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* it has the whole screen */
    class Options
    {
    public:
        bool open( Pack & p, bool battle, uint8_t * screen, uint16_t * canvas );
        void close();
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        enum Did : uint8_t { STAYS, LEAVES /* habits are the new ones, or as they were */, BEGINS, LOADS, SAVES, QUITS, BOARD /* the board's own settings; habits are the new ones */ };
        Did click( int x, int y );
        void drag( int x, int y ); /* the button is held */
        Did key( uint8_t k );      /* '\n', 27 */
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */

    private:
        static constexpr int SLIDERS = 5, CHECKS = 5, BUTTONS = 6;
        struct Room
        {
            Part back, arrow[2], bar, thumb, check[2], ok, cancel, button[2];
            Box board; /* the button of these: where the original has other sizes of the screen */
            Box slider[SLIDERS], told[SLIDERS], check_[CHECKS], says[CHECKS], place[BUTTONS], title, size[3], words;
            char word[18][48];
        };
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        const char * board() const;
        uint8_t & value( int slider );
        int most( int slider ) const;
        bool * ticked( int check );
        Box thumbAt( int slider ) const;
        void sets( int slider, int to );
        Did leaves( bool keeps );
        Room * _r = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font;
        Habits _was;
        bool _battle = false;
        int8_t _slides = -1;
        int16_t _x = 0, _y = 0; /* its corner */
    };
}
