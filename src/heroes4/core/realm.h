/*
 * pico-heroes - see h4.h: the game's quest log and its overview of the kingdom (realm.cpp)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"

namespace h4
{
    class Realm
    {
    public:
        enum Kind : uint8_t { LOG, LAND, HEROES_, ARMIES }; /* the quests; the kingdom: its towns, its heroes, its armies */
        enum Did : uint8_t { STAYS, CLOSES, ENTERS /* town() */, LEADS /* army() */, READS /* the book of hero() */ };
        bool open( Pack & p, World & w, Panel & panel, Kind k, uint8_t * screen, uint16_t * canvas, int hero = -1 ); /* hero: who is looked at. false: lastError */
        void close();
        ~Realm()
        {
            close();
        }
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        Did click( int x, int y, uint32_t ms ); /* twice on the same one: ENTERS, LEADS */
        void ask( int x, int y );               /* the right button */
        Did key( uint8_t k );                   /* '<', '>'; '\n'; 27; 't', 'h', 'a' the lists */
        void drag( int x, int y );              /* the button is held */
        void wheel( int by );
        int town() const
        {
            return _which;
        }
        int army() const
        {
            return _which;
        }
        int hero() const
        {
            return _which;
        }
        const Spot & where() const /* the map is to show that; column -1: nothing was clicked */
        {
            return _to;
        }
        Kind kind() const
        {
            return _kind;
        }
        static bool prepare( Pack & p );
        const char * wrong() const; /* for tests */
        int listed() const
        {
            return _many;
        }
        int spots() const;
        Box spot( int i ) const; /* what may be clicked */

    private:
        static constexpr int PARTS = 230, LISTED = 200, ROWS = 5, NEAR_W = 48, NEAR_H = 48, PRIMARY = 5, COLUMNS = 4, NUMBERS = 8, TEXT = 400;
        struct Line
        {
            const Part *face[4], *ring[2][STACKS], *skill[PRIMARY][2];
            uint16_t near[NEAR_W * NEAR_H];
            Box map, mark; /* on the screen */
            uint16_t ready[STACKS]; /* to be hired */
            uint8_t bar[2]; /* of 100: how far it can go, how strong it is */
            char text[TEXT];
        };
        struct Row
        {
            uint32_t of; /* a town, a hero, an army; Errand::thing */
            Spot at;
            const Quest * quest;
            const Stack ( *with )[STACKS];
            uint16_t army;
        };
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Line line[ROWS];
            Row row[LISTED];
            const Part *back, *title, *okay, *bar[4] /* the scroll bar's: background, up, down, thumb */, *kind[3][2], *purse[MATERIALS], *layer[20], *ring[3], *inset, *mark, *button[2], *sign[2], *skills[PRIMARY][COLUMNS][2];
            Box title_, ok, tab[3], track, owned[MATERIALS], earned[MATERIALS], money[MATERIALS], at[24], lineAt[ROWS], number[NUMBERS], press[2], skill[PRIMARY][COLUMNS], text;
            char head[48], words[2][40], owned_[MATERIALS][16], earned_[MATERIALS][24], number_[NUMBERS][16];
            int32_t from[4][MATERIALS];
            uint8_t skillOf[PRIMARY][COLUMNS], well[PRIMARY][COLUMNS];
            Say say;
            Notice notice;
        };
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( const Stack & s );
        Box box( Head * h, const char * layer );
        bool lay();     /* what all the lists have in common */
        bool turns( Kind k );
        void gather();  /* what is listed */
        void lines();   /* what is seen of it */
        void rings( Line & l, int row, const Stack ( &s )[STACKS] );
        void hero_();   /* the one that is looked at */
        void little( Line & l, const Spot & at );
        void scroll( int to );
        void tells( const char * title, const char * text, int y );
        void row( const Canvas & c, int i ) const;
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        int rowAt( int x, int y ) const;
        Box faceAt( int i ) const; /* of a row: what is clicked */
        Box mapAt( int i ) const;
        Box ringsAt( int i, int row ) const;
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        Panel * _panel = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _large, _font, _small, _tiny;
        Kind _kind = LOG;
        int _many = 0, _first = 0, _seen = 3, _on = 0, _fixed = 0, _common = 0, _which = -1, _dx = 0, _dy = 0, _last = -1;
        uint32_t _clicked = 0;
        Spot _to = { -1, -1, 0, false };
        bool _ok = false;
    };
}
