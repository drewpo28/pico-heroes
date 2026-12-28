/*
 * pico-heroes - see h4.h: the view of the world (atlas.cpp)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* The whole map, half, a quarter or an eighth as large, with a sign over what one looks for. There is not room for all at once, so it
     * opens in steps: open() while the map is awake; then View::rest(), Panel::close() and frame(); then View::wake() and all() */
    class Atlas
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES };
        bool open( Pack & p, const Map & m, const World & w, View & v, Panel & panel, int x, int y, int level /* what is in the middle of the map's window */, uint8_t * screen, uint16_t * canvas ); /* after h3::paletteBegin(); false: lastError */
        bool frame(); /* what does not change; its colours are counted, then h3::paletteEnd() */
        void close();
        ~Atlas()
        {
            close();
        }
        Tip tip( int x, int y ) const; /* tips.cpp: what there is a hint about */
        bool is() const
        {
            return _r != nullptr;
        }
        void all();                 /* what is ready of the map, and the small one for the rest */
        bool step( uint32_t us );   /* the map is drawn, for about so long; true: there is more */
        Did click( int x, int y );
        void drag( int x, int y );  /* the button is held */
        void drop();                /* and let go */
        bool point( int x, int y );
        Did key( uint8_t k );       /* '<' '>' '^' 'v'; '1' '2' '4' how large; 'u' the other level; '\n'; 27 */
        static bool prepare( Pack & p );
        void renew(); /* nothing is ready; for tests */
        const char * wrong() const;
        int marks() const
        {
            return _marks;
        }
        int level() const
        {
            return _level;
        }
        int zoom() const
        {
            return _zoom;
        }

    private:
        static constexpr int ICONS = 21, KINDS = 20, MINI = 124, LOOK_W = 512, LOOK_H = 256, MARKS = 1600;
        enum { B_NONE, B_OK, B_1, B_2, B_4, B_LEVEL, BUTTONS };
        struct Room
        {
            Part icon[ICONS], zoom[3][3], other[2][3], okay[2];
            World::Mark mark[MARKS];
            uint16_t mini[2][MINI * MINI];
            uint16_t side[60 * 150], low[60 * 40]; /* what is behind the buttons */
            uint8_t under[72 * 48]; /* what is under the button OK */
            Box underAt;
            Box pane, mini_, zoomAt[3], levelAt, okayAt, sideAt, lowAt;
            uint32_t done[40]; /* a bit for each part of the map */
        };
        Box view() const; /* what of the map's picture is seen, in its pixels */
        void go( int x, int y ); /* its upper left corner; as far as the map goes */
        void turns( int zoom, int level );
        void draw( int part ); /* into _pic */
        Box partAt( int part ) const; /* in the picture that is so small */
        int across() const;
        bool ready( const int part ) const
        {
            return _r->done[part >> 5] >> ( part & 31 ) & 1;
        }
        void show( Box b );      /* of the window */
        void signs( const Canvas & c ) const;
        Box signAt( const World::Mark & m ) const;
        void small();
        void button( int b );
        int at( int x, int y ) const;
        Room * _r = nullptr;
        uint8_t * _pic = nullptr; /* of the window, in the screen's colours and without the signs */
        Pack * _pack = nullptr;
        const Map * _map = nullptr;
        const World * _world = nullptr;
        View * _view = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        int _x = 0, _y = 0; /* of the smaller picture */
        int _zoom = 2, _level = 0, _marks = 0, _parts = 0, _over = 0, _next = 0;
        int _fromX = 0, _fromY = 0;
        uint8_t _holds = 0; /* 1 the map, 2 the small one */
        bool _ok = false;
    };
}
