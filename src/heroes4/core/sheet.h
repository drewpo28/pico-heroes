/*
 * pico-heroes - see h4.h: two of the game's windows (sheet.cpp): on whom a spell is cast that heals, and what is known of an army
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"

namespace h4
{
    class Sheet
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES, CHOSEN }; /* CHOSEN: whom() */
        bool open( Pack & p, World & w, int spell, uint8_t * screen, uint16_t * canvas ); /* one of World::needy(); false: lastError */
        bool look( Pack & p, World & w, int army, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        Did click( int x, int y );
        Did key( uint8_t k ); /* '<', '>' the next one; '\n'; 27 */
        int whom() const
        {
            return _r->who[_on];
        }
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        int seats() const
        {
            return _seats;
        }
        Box seat( const int i ) const
        {
            return _r->seat[i];
        }

    private:
        static constexpr int PARTS = 50, KEPT = 30 /* the frame, the rings and the faces */, MORE = 12 /* of one creature */, SKILLS_ = 5, NUMBERS = 13;
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Frame frame;
            Box all, ok, cancel, title, seat[STACKS] /* what is clicked */, name[STACKS], state[STACKS], count[STACKS], level, side, outlook, number[NUMBERS], skill[SKILLS_], icon[2];
            struct Place
            {
                int16_t x, y;
                const Part *ring, *lit, *face;
            } place[STACKS];
            const Part *back, *okay, *no, *sign[2], *skills[SKILLS_][2];
            uint16_t who[STACKS]; /* heroes, or what there is in the army */
            char head[96], label[STACKS][40], state_[STACKS][48], many[STACKS][16], outlook_[96], level_[64], side_[24], number_[NUMBERS][16];
            Battle::Sum sum[STACKS];
        };
        bool begin( Pack & p, World & w, uint8_t * screen, uint16_t * canvas );
        bool finish();
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( int hero );
        void compose(); /* what the chosen one changes */
        void pick( int i );
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _tiny;
        int _seats = 0, _on = 0, _spell = -1, _army = -1, _knows = 0;
        bool _ok = false;
    };
}
