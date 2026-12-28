/*
 * pico-heroes - see h4.h: the game's windows of a campaign (trail.cpp): which one, the story before a map and after it, and what all its maps were worth.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "campaign.h"
#include "h4.h"

namespace h4
{
    /* it has the whole screen */
    class Trail
    {
    public:
        enum Kind : uint8_t { CHOICE, PROLOGUE, EPILOGUE, RESULTS };
        struct About
        {
            int tour = 0;                     /* of CHOICE: one of the six that are shown */
            int map = 0;
            uint32_t won = 0;                 /* a bit for each campaign that was */
            const Journey * journey = nullptr; /* RESULTS: what the maps were worth; PROLOGUE: who may be chosen */
            Setup how;                        /* of PROLOGUE: from the second map on it stays so */
        };
        bool open( Pack & p, const World & w, Kind k, const About & about, uint8_t * screen, uint16_t * canvas ); /* false: lastError */
        void close();
        ~Trail()
        {
            close();
        }
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        enum Did : uint8_t { STAYS, LEAVES, GOES };
        Did click( int x, int y );
        void ask( int x, int y ); /* the right button */
        void point( int x, int y );
        Did key( uint8_t k );     /* '\n', 27, '<', '>': the difficulty; 'g': the guards; 'p': Pause; 1 and 2: up and down */
        void wheel( int by );
        void step( uint32_t ms ); /* the story goes on */
        Kind kind() const
        {
            return _kind;
        }
        int tour() const /* of CHOICE, that was taken */
        {
            return _about.tour;
        }
        int map() const
        {
            return _about.map;
        }
        const Setup & setup() const
        {
            return _about.how;
        }
        /* of RESULTS */
        int score() const
        {
            return _r->score;
        }
        int days() const
        {
            return _r->days;
        }
        const char * name() const /* of the campaign */
        {
            return _r->tour.name;
        }
        const char * voice() const /* as the sounds are called; "": there is none */
        {
            return _r->voice;
        }
        static bool possible( const Tour & t, uint32_t won ); /* the others that it needs were won */
        static int called( const char * name );               /* the campaign of that name, -1 */
        static bool there( const Pack & p, int set );         /* the six are in the archives */
        static bool prepare( Pack & p );
        /* for tests */
        const char * wrong() const;
        static constexpr int SPOTS = 14;
        Box spot( int i ) const; /* what may be clicked */

    private:
        static constexpr int PARTS_ = 44, LINES = 6, TABS = 3;
        struct Room
        {
            Part part[PARTS_];
            Tour tour;
            MapHead head;
            MapWords told;
            Box title, story, words, press[2], pressed, sizeAt, hardAt, hardText, guard, guardText, left, right, replay, pause, tab[TABS], at[LINES], line[LINES + 3], lineName, lineScore, track;
            char head_[64], button[2][32], tabs[TABS][32], hard[5][32], guards[2][48], tale[TABS][1700], voice[48], map[Journey::MAPS][48], average[40];
            char rows[1200]; /* of the story */
            char text[1900]; /* of the tab */
            int lines, seen;
            Slider slider;
            bool can[LINES], won[LINES];
            int count, score, days, mean;
            Say say;
            Notice notice;
        };
        int part( const char * group, const char * layer );
        Box box( Head * h, const char * layer );
        void phrase( const char * key, char * to, size_t room );
        bool choice();
        bool scene();
        bool results();
        void voiceOf( const char * key );
        void begins( bool again );
        void draw( const Canvas & c ) const;
        void draws( const Canvas & c, int part, int x, int y ) const;
        void drawChoice( const Canvas & c ) const;
        void drawScene( const Canvas & c ) const;
        void drawResults( const Canvas & c ) const;
        void drawStory( const Canvas & c ) const;
        void button( const Canvas & c, int i ) const;
        void fitted( const Canvas & c, const Box & b, const char * s, int side ) const; /* 0 left, 1 in the middle, 2 right */
        void paint( const Box & b );
        void harder( int by );
        void scroll( int to );
        void leaf(); /* the tab's text */
        Box slide() const;
        void tells( const char * title, const char * text );
        void pauses();
        Did takes();
        Did answered( int choice );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const World * _world = nullptr;
        About _about;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _huge, _large, _font, _small, _tiny;
        Kind _kind = CHOICE;
        bool _ok = false, _asks = false, _paused = false;
        int8_t _tab = 2, _men[PLAYERS] = {};
        int _parts = 0, _first = 0, _dx = 0, _dy = 0, _rows = 0, _up = 0, _range = 0;
        uint32_t _time = 0 /* the story's, ms */, _since = 0, _gone = 0;
    };
}
