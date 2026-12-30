/*
 * pico-heroes - see detail.cpp: the game's window about one who fights
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"

namespace h4
{
    class Detail
    {
    public:
        /* over the middle of so much of the screen; false: lastError, there may be no memory */
        bool open( Pack & p, const World & w, const Battle & b, int who, int wide );
        void close();
        ~Detail()
        {
            close();
        }
        bool is() const
        {
            return _r != nullptr;
        }
        Box box() const;
        void draw( const Canvas & c ) const;
        bool click( int x, int y, Box & changed ); /* true: it is to be closed */
        void wheel( int by, Box & changed );
        void hint( int x, int y, bool held, char * to, uint32_t room ) const;
        static bool prepare( Pack & p );
        static void count( Pack & p, uint16_t * canvas ); /* its colours, for the palette */
        const char * wrong() const;                       /* for tests */

    private:
        enum Value : uint8_t { DAMAGE, STRIKES, STANDS, HEALTH, WOUNDS, MORALE, LUCK, SHOTS, SHOTS_HIT, SHOTS_STAND, POINTS, MOVES, SPEED, VALUES };
        static constexpr int PARTS = 48, CAN = 5, SEEN = 4 /* of the spells on it */;
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Part back;
            Box all, name, level, side, face, ok, okText, value[VALUES], sign[2], can[CAN], icon[2] /* above the spells */, slot[2][SEEN], bar[2];
            const Part *layer[24], *ring, *portrait, *okay, *skill[CAN][2], *mood[2], *spell[2][SEEN], *up, *down;
            uint32_t gift[CAN];
            uint8_t skillOf[CAN], well[CAN];
            uint8_t ill[2][64];
            int many[2], first[2]; /* what is good for it, and what is bad */
            char name_[64], level_[64], side_[48], value_[VALUES][16];
            Fighter who;
        };
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        int spellOf( uint8_t ill ) const; /* the first one that does it, -1 */
        void spells( int k );
        void scroll( int k, int by, Box & changed );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const World * _world = nullptr;
        Font _font, _small, _tiny;
        bool _ok = false;
    };
}
