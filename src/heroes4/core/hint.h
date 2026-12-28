/*
 * pico-heroes - see h4.h: the small windows about what the pointer is on. A yellow one stands there when the mouse rests, one of paper
 * while the right button is held. What is drawn below them meanwhile goes past them (toPalette), and is there when they go.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    bool tell( const Store & store, const Tip & tip, bool held, char * to, uint32_t room ); /* tips.cpp: its name; held: what it is good for */

    class Hint
    {
    public:
        static constexpr uint32_t RESTS = 1000; /* ms */
        /* paper: nullptr, or what has its pictures; x, y: the pointer. False: no words, or no memory */
        bool open( const Font & f, const char * text, int x, int y, uint8_t * screen, uint16_t * canvas, Pack * paper = nullptr );
        void close();
        bool is() const
        {
            return _mine;
        }
        bool held() const
        {
            return _paper;
        }
        Box box() const
        {
            return _box;
        }
        static constexpr int WIDE = 300;

    private:
        uint8_t *_mine = nullptr, *_below = nullptr, *_screen = nullptr;
        Box _box = {};
        bool _paper = false;
        friend void toPalette( const Canvas & c, uint8_t * out, int stride );
    };
}
