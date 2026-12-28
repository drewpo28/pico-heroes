/*
 * pico-heroes - see h4.h: the window of a smith, in a town or on the map, and of a conservatory (smith.cpp)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    class Smith
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES };
        bool open( Pack & p, World & w, int where /* a town, or World::SITE | a place */, uint8_t * screen, uint16_t * canvas ); /* false: lastError */
        void close();
        ~Smith()
        {
            close();
        }
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        Did click( int x, int y );
        void ask( int x, int y ); /* the right button */
        Did key( uint8_t k );     /* '<', '>' the next one; 'b' it is bought; '\n'; 27 */
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        int32_t sum() const;
        int shown() const
        {
            return _shown;
        }

    private:
        static constexpr int PARTS = 80, WARES_ = 10;
        struct Ware
        {
            uint16_t relic;
            int32_t cost;
            int n, x, y; /* of the picture's corner */
            const Part *is, *icon;
            Box at, less, more, number, price, iconAt;
        };
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Ware ware[WARES_];
            const Part *back, *border, *frame, *shop, *arrow[2], *box, *buy[2], *okay, *ring[2][3], *lit[2][3], *inset, *face[2][STACKS], *large;
            Box title, gold, total, face_, okayAt, buyAt, row;
            char head[60];
            Notice notice;
            Say say;
        };
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( const Stack & s, int size );
        bool sells( Head * h, const char * key, int relic, int x, int y );
        void looks(); /* at who is chosen */
        bool pays() const;
        void buy();
        Box seat( int i ) const;
        void paint( const Box & b );
        void draw( const Canvas & c ) const;
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _tiny;
        int _where = 0, _on = -1, _shown = 0;
        bool _ok = false, _two = false;
    };
}
