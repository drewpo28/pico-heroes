/*
 * pico-heroes - see h4.h: the figures of creatures that live in the game's windows (figure.cpp), as they are in a battle
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    extern Pack * figures; /* where the pictures of battles are; nullptr: the windows show faces */

    constexpr int GROUND_DEN = 70;
    constexpr int groundNum( const Box & in ) /* the ground of a town, 280 wide, for that box: num of GROUND_DEN */
    {
        return ( in.x1 - in.x0 + 3 ) / 4;
    }

    class Figures /* has no memory of its own but by set(); all bits 0: closed */
    {
    public:
        static constexpr int MOST = 6;
        /* the one of that number: a creature or a hero (World::called()) in a box of the screen, as many as fit there. false: it cannot be shown */
        bool set( int i, const char * name, const Box & in, int most = 3 );
        void drop( int i );
        void close();
        bool is( const int i ) const
        {
            return _stand[i].what && _stand[i].many;
        }
        bool step( uint32_t ms, Box & changed ); /* at each turn: one of them moves on */
        void draw( const Canvas & c, int i );

    private:
        enum Doing : uint8_t { STANDS, WAITS, FIDGETS, SETS_OFF, WALKS, STOPS, STRIKES, SHOOTS, FLINCHES, GUARDS, CONJURES, DOINGS };
        struct Stand
        {
            uint32_t what; /* the hash of its name; 0: none */
            Box in;
            uint8_t many, foot, num;
            uint8_t act, shown;   /* what it does; what is seen of it: between two acts it stands */
            uint8_t times, frame; /* so often still */
            uint8_t fps[DOINGS];
            uint32_t since, sequence[DOINGS];
            Head * head[DOINGS];
            int16_t x[3], y[3]; /* the feet */
        };
        Head * head( Stand & s, int doing );
        void begins( Stand & s, int doing );
        void next( Stand & s );
        Box seen( const Stand & s ) const;
        void free( Stand & s );
        Stand _stand[MOST];
        Ring _ring;
        uint32_t _chance, _now;
        int _turn;
    };
}
