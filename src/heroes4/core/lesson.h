/*
 * pico-heroes - see h4.h: the window where heroes are taught (World::lessons(), teach.cpp) and the one where creatures would join
 * (World::sways(), joins.cpp). The whole screen is its own, as with a Choice.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "skills.h"

namespace h4
{
    class Lesson
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES, CHARMS, BRIBES }; /* the last two: World::sway( 0 or 1 ) */
        bool open( Pack & p, World & w, int town /* -1: the place that is visited */, uint8_t * screen, uint16_t * canvas ); /* false: lastError */
        bool open( Pack & p, World & w, const Sway & s, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        void all();
        void point( int x, int y );
        Did click( int x, int y );
        Did key( uint8_t k );     /* '1'..'4' a skill; '<', '>' a hero; 'b' it is paid; '\n'; 27 */
        void ask( int x, int y ); /* what the thing there is, or why it cannot be */
        Tip tip( int x, int y ) const; /* tips.cpp */
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        int seats() const
        {
            return _seats;
        }
        Box seat( int i ) const; /* a ring */
        Box button( int i ) const; /* 0..3 a skill, 4 to learn or to pay, 5 OK, 6 not at all */

    private:
        static constexpr int PARTS = 72, SEATS = 2 * STACKS, WORDS_ = 8;
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Box title, text, gold, name[4], icon[4], pay, ok, cancel, sheet, count /* on a ring */;
            struct Seat
            {
                Box at;                      /* what is clicked */
                int16_t x, y;                /* of the picture */
                const Part *face, *ring[3];  /* free, chosen, not to be had */
            } seat[SEATS];
            struct Shown
            {
                const Part * part;
                int16_t x, y;
            } back[10], big[4][2];
            const Part *frame[2], *payed[2], *okay, *no, *inset;
            char head[80], words[1100], label[4][56], key[WORDS_][420], number[SEATS][8];
            Class of;
            Sway sway;
            Say say;
        };
        bool begin( Pack & p, World & w, uint8_t * screen, uint16_t * canvas, const char * window );
        bool finish();
        const Part * part( const char * group, const char * layer );
        const Part * part( const char * group, uint32_t name );
        Box box( const char * layer );
        const Part * faceOf( int hero );
        void icon( int i, int skill, int well );
        void label( int i, int skill, int well );
        void row( const Box & at, int first, int n ); /* rings as the game puts so many */
        void compose();
        void words( char * s, uint32_t room, int hero ) const;
        bool may( int i ) const; /* the hero there can choose what is chosen */
        bool chosen( int i ) const;
        int picked() const;
        bool pays() const;
        int32_t price() const;
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        void parts();
        bool shut();
        void tell( const char * text );
        void learn();
        void pick( int i );
        void seatPick( int i );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Head * _head = nullptr; /* the window's, while it is opened */
        Font _large, _font, _small, _tiny;
        Notice _tells;
        int _left = 0, _top = 0, _on = 0, _who = 0, _seats = 0, _backs = 0;
        uint32_t _among = 0; /* a bit for each seat that is chosen */
        bool _joins = false, _ends = false, _ok = false;
    };
}
