/*
 * pico-heroes - see h4.h: a list of names with a value each, in the game's window for loading (board.cpp). The board's own settings
 * stand in it; what they are and do is told by who opens it (app/board.cpp).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* the whole screen is its own, as with Options */
    class Board
    {
    public:
        static constexpr int LINES = 11;
        struct Line
        {
            char name[56], value[40];
        };
        /* what it is given stays where it is; no: nullptr, there is one button only. false: lastError */
        bool open( Pack & p, const char * title, const Line * lines, int many, const char * yes, const char * no, uint8_t * screen, uint16_t * canvas );
        void fill( const char * title, const Line * lines, int many, const char * yes, const char * no ); /* others in the same window; then all() */
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void again( int i ); /* that line has another value */
        int chosen() const
        {
            return _chosen;
        }
        enum : int { YES = 100, NO, NOTHING = -1 };
        int at( int x, int y ) const; /* a line, YES, NO */
        void choose( int i );
        /* a window of the game over it: a question, a text. s stays where it is */
        bool ask( const Say & s );
        bool asks() const
        {
            return _ask.is();
        }
        void point( int x, int y );
        bool answers( int choice ); /* what click() or key() of it said; true: it is closed */
        int clicked( int x, int y );
        int keyed( bool yes );
        const char * wrong() const; /* for tests */

    private:
        struct Room
        {
            Part back, button, bar[3]; /* the bar's: background, up, down */
            Box title, name, value, line[LINES], yes, no, words, track;
        };
        Box row( int i ) const;
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const char *_title = nullptr, *_yes = nullptr, *_no = nullptr;
        const Line * _line = nullptr;
        int _many = 0, _chosen = 0;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small;
        Notice _ask;
    };
}
