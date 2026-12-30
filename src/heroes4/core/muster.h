/*
 * pico-heroes - see h4.h: the game's window of an army (muster.cpp): who is in it, what the heroes can do and wear, and a second army beside it
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"
#include "figure.h"

namespace h4
{
    class Muster
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES, READS /* the book of whom() */ };
        bool open( Pack & p, World & w, int army, int other, int slot, uint8_t * screen, uint16_t * canvas ); /* other -1: one can be made. false: lastError */
        void close(); /* World::uncouple() is done then */
        ~Muster()
        {
            close();
        }
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void step( uint32_t ms ); /* at each turn: the creature that is looked at lives */
        Did click( int x, int y, bool half ); /* pressed there; half: a group is to be divided */
        void hold( bool held, int x, int y ); /* at each turn: what is dragged is dropped where the button is let go */
        void ask( int x, int y );             /* the right button */
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */
        Did key( uint8_t k );                 /* '<', '>' the next one; '\n'; 27 */
        void wheel( int by );
        Stack who() const
        {
            return chosen();
        }
        int whom() const /* a hero, -1 */
        {
            const Stack s = chosen();
            return s.what != NONE && s.what & HERO ? s.what & ~HERO : -1;
        }
        static constexpr uint32_t WANTS = 3700 * 1024; /* with what it counts and shows later */
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        Box seat( int row, int i ) const;
        Box box() const /* of the window over it, or the whole screen */
        {
            return _r->deal.is() ? _r->deal.box() : _r->notice.is() ? _r->notice.box() : Box{ 0, 0, SHOW_W, SHOW_H };
        }

    private:
        static constexpr int PARTS = 200, SKILLED = 5, IN_ROW = 4, SACKS = 10, NUMBERS = 13, LISTED = 4;
        enum Button : uint8_t { B_NO, B_OK, B_BOOK, B_LOOSE, B_TIGHT, B_SQUARE, B_HALF, B_DISMISS, B_TO_UP, B_TO_DOWN, B_UP, B_DOWN, B_LESS, B_MORE, B_VIALS, BUTTONS };
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Box button[BUTTONS], number[NUMBERS], skill[SKILLED][IN_ROW], sack[SACKS], worn[WORN], doll, headAt, face_, name, level, text, creature, gift[IN_ROW], icon[2], list, both /* the button that divides, beside two rows */;
            const Part *still[20], *back, *alone, *inset, *body, *mark, *large, *pressed[FORMS + 1], *face[2][STACKS], *ring[2][3], *lit[2][3], *shown[BUTTONS], *skills[SKILLED][IN_ROW][2], *thing[SACKS], *wear[WORN], *sign[2], *gifts[IN_ROW], *head[LISTED], *hoop[2], *halves[2], *vials, *ground[2];
            uint16_t has[SACKS], wears[WORN], army[LISTED]; /* World::gift()s; NONE */
            uint8_t skillOf[SKILLED][IN_ROW];
            uint32_t giftOf[IN_ROW]; /* the hash of what a creature can do */
            char name_[48], level_[64], number_[NUMBERS][28], can[480];
            Battle::Sum sum[STACKS];
            Deal deal;
            Notice notice;
            Figures figures;
            Say say;
        };
        const Part * part( const char * group, uint32_t name, int num = 0 /* of GROUND_DEN */ );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( int hero, int size );
        bool teaches( int creature ) const; /* spells, to itself */
        Stack chosen() const
        {
            return _on < 0 ? Stack{ NONE, 0 } : _world->stackOf( World::PAIR, _on / STACKS, _on % STACKS );
        }
        void compose(); /* all that an order can change */
        void renew();   /* and it is drawn */
        int button( int x, int y ) const;

        int seatAt( int x, int y ) const;
        void goes( int from, int to, bool half );
        void takes( int gift ); /* in the hand */
        bool drops( int x, int y );
        void puts( uint32_t gift, int hero ); /* it finds its place */
        void tells( int gift );
        Did after( int choice );
        void after( Deal::Answer a, const Box & b );
        bool has( int button ) const;
        Box hoop( int i ) const;
        void open( Say::Kind kind );
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _tiny, _fine;
        int _on = -1, _hand = -1, _from = 0, _first = 0, _many = 0, _armies = 0, _kept = 0, _x = 0, _y = 0;
        bool _ok = false, _half = false, _drags = false, _asks = false, _last = false /* the potions stand last */;
    };
}
