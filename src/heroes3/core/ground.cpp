/*
 * pico-heroes3 - see ground.h. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ground.h"

#include <algorithm>

namespace h3
{
    namespace
    {
        struct Rule
        {
            uint8_t is, points;
        };
        struct Cell
        {
            uint8_t n;
            Rule rule[4];
        };
        struct Looks
        {
            uint8_t n, turns; /* turns: these pictures are turned already, so many ways */
            uint8_t of[2][2]; /* from, to: beside dirt and beside sand; or with nothing on it and with something */
        };
        struct Pattern
        {
            uint8_t points; /* at least */
            bool plain;
            Looks look[5]; /* of the usual grounds, dirt, sand, water, rock */
            Cell cell[9];
        };
#include "ground.inc"
        constexpr int COUNT = sizeof PATTERNS / sizeof PATTERNS[0];

        inline int groupOf( const uint8_t soil )
        {
            return soil == DIRT ? 1 : soil == SAND ? 2 : soil == WATERS ? 3 : soil == ROCK ? 4 : 0;
        }
        inline bool sandy( const uint8_t soil ) /* the others have sand towards it */
        {
            return soil == SAND || soil == WATERS || soil == ROCK;
        }

        /* flip: 1 left and right, 2 up and down. meets: DIRT_, SAND_ or ANY */
        bool fits( const Tile * const t, const int size, const int x, const int y, const Pattern & p, const int flip, const bool deep, int & meets )
        {
            const uint8_t mine = t[y * size + x].terrain;
            int points = 0;
            meets = ANY;
            for ( int i = 0; i < 9; ++i ) {
                if ( i == 4 )
                    continue;
                const int cx = x + i % 3 - 1, cy = y + i / 3 - 1;
                const bool outX = cx < 0 || cx >= size, outY = cy < 0 || cy >= size;
                const uint8_t its = outX && outY ? mine : t[std::max( 0, std::min( cy, size - 1 ) ) * size + std::max( 0, std::min( cx, size - 1 ) )].terrain;
                const bool alien = !outX && !outY && its != mine;
                const Cell & c = p.cell[( flip & 2 ? 2 - i / 3 : i / 3 ) * 3 + ( flip & 1 ? 2 - i % 3 : i % 3 )];
                int best = -1;
                for ( int r = 0; r < c.n; ++r ) {
                    int is = c.rule[r].is;
                    if ( is >= AS ) {
                        if ( !deep && !outX && !outY ) {
                            int none;
                            bool like = its == mine || ( mine == DIRT && !sandy( its ) );
                            const Pattern & other = PATTERNS[is - AS];
                            if ( like && other.look[groupOf( its )].n ) {
                                like = false;
                                for ( int f = 0; f < 4 && !like; ++f )
                                    like = fits( t, size, cx, cy, other, f, true, none );
                                if ( like )
                                    best = std::max<int>( best, c.rule[r].points );
                            }
                            continue;
                        }
                        is = SAME;
                    }
                    bool ok = is == ANY;
                    if ( mine == DIRT )
                        ok |= is == SAME ? !sandy( its ) : ( is == SAND_ || is == EITHER ) && sandy( its );
                    else if ( mine == SAND )
                        ok = true;
                    else if ( sandy( mine ) )
                        ok |= is == SAME ? !alien : ( is == SAND_ || is == EITHER ) && alien;
                    else if ( is == EITHER ) {
                        const bool dirt = alien && !sandy( its ), sand = sandy( its );
                        if ( meets == ANY && ( dirt || sand ) )
                            meets = dirt ? DIRT_ : SAND_;
                        ok = ( dirt && meets == DIRT_ ) || ( sand && meets == SAND_ );
                    }
                    else
                        ok |= is == SAME ? !alien : is == DIRT_ ? alien && !sandy( its ) : is == SAND_ && sandy( its );
                    if ( ok )
                        best = std::max<int>( best, c.rule[r].points );
                }
                if ( best < 0 )
                    return false;
                points += best;
            }
            return points >= p.points;
        }

        int match( const Tile * const t, const int size, const int x, const int y, int & flip, int & meets ) /* a pattern's number, -1 */
        {
            const int group = groupOf( t[y * size + x].terrain );
            for ( int i = 0; i < COUNT; ++i )
                for ( flip = 0; flip < 4 && PATTERNS[i].look[group].n; ++flip )
                    if ( fits( t, size, x, y, PATTERNS[i], flip, false, meets ) )
                        return i;
            return -1;
        }

        uint32_t roll( uint32_t & seed, const uint32_t n )
        {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            return seed % n;
        }

        /* the ways: '+' another piece of it is there, '-' none; h, v: may be mirrored */
        struct Line
        {
            char cell[10];
            int8_t road[2], river[2];
            bool h, v;
        };
        constexpr Line LINES[] = {
            { "-----?---", { 14, 14 }, { 9, 9 }, false, false }, { "?-+-++++?", { 2, 5 }, { -1, -1 }, true, true },
            { "?-?-++?+?", { 0, 1 }, { 0, 3 }, true, true },     { "?-?-++?-?", { 15, 15 }, { 11, 12 }, true, false },
            { "?-?-+-?+?", { 14, 14 }, { 9, 10 }, false, true }, { "?+?-++?+?", { 6, 7 }, { 7, 8 }, true, false },
            { "?-?+++?+?", { 8, 9 }, { 5, 6 }, false, true },    { "?-?+++?-?", { 12, 13 }, { 11, 12 }, false, false },
            { "?+?-+-?+?", { 10, 11 }, { 9, 10 }, false, false }, { "?+?+++?+?", { 16, 16 }, { 4, 4 }, false, false },
        };

        void drawLine( Tile * const level, const int size, const int x, const int y, uint8_t Tile::*const has, uint8_t Tile::*const view, const int8_t ( Line::*const looks )[2], const int shift, uint32_t & seed )
        {
            Tile & t = level[y * size + x];
            if ( !( t.*has ) )
                return;
            for ( const Line & l : LINES ) {
                if ( ( l.*looks )[0] < 0 )
                    continue;
                for ( int flip = 0; flip < 4; ++flip ) {
                    if ( ( flip & 1 && !l.h ) || ( flip & 2 && !l.v ) )
                        continue;
                    bool ok = true;
                    for ( int i = 0; ok && i < 9; ++i ) {
                        const char is = l.cell[( flip & 2 ? 2 - i / 3 : i / 3 ) * 3 + ( flip & 1 ? 2 - i % 3 : i % 3 )];
                        const int cx = x + i % 3 - 1, cy = y + i / 3 - 1;
                        if ( i == 4 || is == '?' )
                            continue;
                        const bool there = cx >= 0 && cy >= 0 && cx < size && cy < size && level[cy * size + cx].*has;
                        ok = there == ( is == '+' );
                    }
                    if ( !ok )
                        continue;
                    const int8_t * const r = l.*looks;
                    t.*view = static_cast<uint8_t>( r[0] + roll( seed, r[1] - r[0] + 1 ) );
                    t.mirror = static_cast<uint8_t>( ( t.mirror & ~( 3 << shift ) ) | flip << shift );
                    return;
                }
            }
        }
    }

    bool groundHolds( const Tile * const level, const int size, const int x, const int y )
    {
        const auto same = [&]( const int cx, const int cy ) {
            return cx < 0 || cy < 0 || cx >= size || cy >= size || level[cy * size + cx].terrain == level[y * size + x].terrain
                   || ( level[y * size + x].terrain == DIRT && !sandy( level[cy * size + cx].terrain ) ); /* these change towards dirt, not it */
        };
        if ( level[y * size + x].terrain == SAND ) /* it looks the same beside anything, the others change towards it */
            return true;
        bool block = false; /* a tile less than two wide has no picture */
        for ( int dy = -1; dy < 2; dy += 2 )
            for ( int dx = -1; dx < 2; dx += 2 )
                block |= same( x + dx, y ) && same( x, y + dy ) && same( x + dx, y + dy );
        int flip, meets;
        const uint8_t soil = level[y * size + x].terrain;
        if ( block ) {
            bool plain = true;
            for ( int i = 0; plain && i < 9; ++i )
                plain = same( x + i % 3 - 1, y + i / 3 - 1 );
            if ( plain )
                return true;
        }
        if ( block && ( soil == WATERS || soil == ROCK ) ) /* and these do not meet others at two corners */
            block = ( same( x - 1, y - 1 ) || same( x + 1, y + 1 ) ) && ( same( x + 1, y - 1 ) || same( x - 1, y + 1 ) );
        return block && match( level, size, x, y, flip, meets ) >= 0;
    }

    void groundDraw( Tile * const level, const int size, uint32_t & seed )
    {
        for ( int y = 0; y < size; ++y ) {
            for ( int x = 0; x < size; ++x ) {
                Tile & t = level[y * size + x];
                int flip = 0, meets = ANY;
                const int i = match( level, size, x, y, flip, meets );
                t.mirror = 0;
                t.view = 0;
                if ( i >= 0 ) {
                    const Pattern & p = PATTERNS[i];
                    const Looks & l = p.look[groupOf( t.terrain )];
                    const int which = l.n < 2 ? 0 : p.plain ? roll( seed, 100 ) < 10 : meets == SAND_;
                    int from = l.of[which][0], many = l.of[which][1] - from + 1;
                    if ( l.turns ) {
                        many /= l.turns;
                        from += many * ( l.turns == 2 && flip == 2 ? 1 : flip % l.turns );
                    }
                    else
                        t.mirror = static_cast<uint8_t>( flip );
                    t.view = static_cast<uint8_t>( from + roll( seed, many ) );
                }
                drawLine( level, size, x, y, &Tile::road, &Tile::roadDir, &Line::road, 4, seed );
                drawLine( level, size, x, y, &Tile::river, &Tile::riverDir, &Line::river, 2, seed );
            }
            alive();
        }
    }
}
