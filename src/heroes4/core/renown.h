/*
 * pico-heroes - see h4.h: the game's windows about how one stands: the scenario's information, the thieves' guild, what a won game was worth, the best of all (renown.cpp);
 * what they tell is reckoned in score.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    struct Annals /* the best; the file on the card is this. first() when there is none, or it is not good() */
    {
        static constexpr uint32_t SIGN = 0x31483448; /* H4H1 */
        static constexpr int LINES = 10, NAME = 24;
        struct Line
        {
            char name[NAME], map[64];
            int32_t score;
            uint16_t days, none;
        };
        uint32_t sign, sum;
        char last[NAME];     /* who wrote a name last: it is proposed */
        Line line[2][LINES]; /* scenarios, campaigns */
        void first( const World & w );
        bool good() const;
        int put( const char * map, const char * name, int score, int days, bool campaign = false ); /* its place in that list, -1: it is none of the best */
        void names( int which, bool campaign, const char * name ); /* it gets another one */

    private:
        uint32_t summed() const;
    };

    /* it has the whole screen */
    class Renown
    {
    public:
        enum Kind : uint8_t { SCENARIO, GUILD, SCORE, TABLE };
        struct About
        {
            const MapHead * map = nullptr;     /* of the first three */
            const MapWords * told = nullptr;   /* of SCENARIO: what the map says about itself */
            Annals * best = nullptr;           /* of SCORE and TABLE */
            int line = -1;                     /* of TABLE: it is shown lit */
            bool campaigns = false;            /* of TABLE: that line, and what is shown first */
        };
        bool open( Pack & p, const World & w, Kind k, const About & about, uint8_t * screen, uint16_t * canvas ); /* false: lastError */
        void close();
        ~Renown()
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
        enum Did : uint8_t { STAYS, CLOSES, KEEPS /* the table is the first one again: it has to be written */ };
        Did click( int x, int y );
        void ask( int x, int y ); /* the right button */
        Did key( uint8_t k );     /* '\n', 27, 1 and 2: up and down, 8 and letters */
        void drag( int x, int y );
        void wheel( int by );
        Kind kind() const
        {
            return _kind;
        }
        const World::Score & score() const
        {
            return _r->score;
        }
        int named() const /* of TABLE: the line of a campaign that name() is for; -1 */
        {
            return _r && _kind == TABLE && _about.campaigns ? _about.line : -1;
        }
        const char * name() const /* as it was typed */
        {
            return _r->name;
        }
        static bool prepare( Pack & p );
        /* for tests */
        const char * wrong() const;
        Box spot( int i ) const; /* what may be clicked, SPOTS of them */
        static constexpr int SPOTS = 6;

    private:
        static constexpr int PARTS_ = 72, SEEN = 5;
        using S = World::Score;
        struct Rank
        {
            char word[20], one[24];
            uint16_t worth, at;
        };
        struct Room
        {
            Part part[PARTS_];
            Box title, words, edit, press[4], pressed, track, at[2 * S::PARTS + 6], row[SEEN], flag[PLAYERS], graph[3], label[3];
            char head[96], tale[1600], goal[2][400], word[2 * S::PARTS + 6][64], button[4][32], name[Annals::NAME];
            int8_t team[PLAYERS];
            World::Standing standing;
            World::Score score;
            Say say;
            Notice notice;
            Rank * rank; /* all creatures, the weakest first; only while it opens */
            int ranks;
        };
        int part( const char * group, const char * layer );
        int part( const char * group, uint32_t name );
        int face( int hero );
        bool ranks();
        const Rank * rankOf( int points, int most ) const; /* the creature that stands for so many */
        Box box( Head * h, const char * layer );
        void phrase( const char * key, char * to, size_t room );
        bool scenario();
        bool thieves();
        bool reckoning();
        bool table();
        void draw( const Canvas & c ) const;
        void draws( const Canvas & c, int part, int x, int y ) const;
        void drawScenario( const Canvas & c ) const;
        void drawThieves( const Canvas & c ) const;
        void drawScore( const Canvas & c ) const;
        void drawTable( const Canvas & c ) const;
        void button( const Canvas & c, int i, bool can ) const;
        void fitted( const Canvas & c, const Box & b, const char * s, bool middle ) const;
        void paint( const Box & b );
        void scroll( int to );
        void type( const char * s );
        Did answered( int choice );
        Box thumb() const;
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        const World * _world = nullptr;
        About _about;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _huge, _large, _font, _small, _tiny;
        Kind _kind = SCENARIO;
        bool _ok = false, _campaigns = false, _asks = false;
        int _parts = 0, _first = 0, _dx = 0, _dy = 0;
    };
}
