/*
 * pico-heroes - see puzzle.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "puzzle.h"

#include "cues.h"
#include "towns.h"
#include "words.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
#include "puzzle.inc"

        constexpr int L = 7, T = 7, W = 594, H = 546, OKAY_X = 670, OKAY_Y = 538, OKAY_W = 64, OKAY_H = 32;
        constexpr int STEPS = 16;
        constexpr uint32_t FADE_MS = 1600;

        struct State
        {
            bool open, done, armed, inside;
            void * palette;
            int mark, seen, all, step;
            uint32_t cache, ms;
            uint8_t *place, *covered; /* the map with the pieces that are left; with all of them */
            Image back, logo, bar, piece[PUZZLES];
            Sprite *okay, *cross;
            char title[32];
        };
        State t H3_COLD;

        void drawPuzzle( const Band & all )
        {
            t.back.draw( all, 0, 0 );
            t.logo.draw( all, 607, 3 );
            textMiddle( all, 700, 95 - textHeight( BIG ) / 2, t.title, inkYellow, BIG );
            char s[48];
            snprintf( s, sizeof s, "%s: %d / %d", phrase( "jktext.txt", 29 ), t.seen, t.all );
            textMiddle( all, 700, 115, s, PAL_WHITE );
            draw( all, *t.okay, t.armed && t.inside, OKAY_X, OKAY_Y );
            t.bar.draw( all, 3, 575 );
            resourcesDraw( all, 36, 85, 610, 180 );
            const Band b = all.cut( L, T, W, H );
            static const uint8_t ORDER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; /* which pixels go first */
            for ( int y = 0; y < b.h; ++y ) {
                const int at = ( b.y + y - T ) * W + b.x - L;
                uint8_t * const to = b.px + y * b.stride;
                const uint8_t * const now = t.place + at, * const was = t.covered + at, * const order = ORDER + ( ( b.y + y ) & 3 ) * 4;
                if ( t.step >= STEPS )
                    memcpy( to, now, b.w );
                else
                    for ( int x = 0; x < b.w; ++x )
                        to[x] = order[( b.x + x ) & 3] < t.step ? now[x] : was[x];
            }
        }
    }

    bool puzzleOpen( const Archives & a )
    {
        t = State();
        t.cache = cacheLend( 2 * W * H + 64 * 1024 );
        t.open = true;
        t.mark = spritesMark();
        lastError = nullptr;
        t.place = static_cast<uint8_t *>( bigAlloc( W * H ) );
        t.covered = static_cast<uint8_t *>( bigAlloc( W * H ) );
        int x = map().size / 2, y = map().size / 2, z = 0;
        const bool there = worldGrailAt( x, y, z );
        bool ok = t.place && t.covered;
        if ( ok && !cacheSize() )
            cacheGive( 512 * 1024 ); /* nothing is drawn without any */
        ok = ok && cacheSize();
        if ( ok ) { /* the map in its own palette, and what is left of it: how light it is */
            sceneBare( t.place, W, x * 32 + 16 - W / 2, y * 32 + 16 - H / 2, z, W, H );
            uint8_t light[256];
            for ( int i = 0; i < 256; ++i )
                light[i] = static_cast<uint8_t>( ( palette[i][0] * 77 + palette[i][1] * 151 + palette[i][2] * 28 ) >> 8 );
            for ( int i = 0; i < W * H; ++i )
                t.place[i] = light[t.place[i]];
        }
        cacheLend( 2304 * 1024 ); /* for the pictures */
        t.palette = ok ? paletteKeep() : nullptr;
        ok = ok && t.palette && paletteBegin() && t.back.load( a.pictures, "puzzle.pcx", true ) && t.logo.load( a.pictures, "puzzlogo.pcx" ) && t.bar.load( a.pictures, "aresbar.pcx" );
        /* the kind of town he began with; now: that of his first one */
        int kind = world().list[0].type / 2;
        for ( int i = worldTowns() - 1; i >= 0; --i )
            if ( worldTown( i ).owner == world().player )
                kind = worldTown( i ).type;
        for ( int i = 0; i < PUZZLES && ok; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "%s%02d.pcx", PUZZLE[kind % TOWN_TYPES], i );
            ok = t.piece[i].load( a.pictures, name, true );
        }
        ok = ok && ( t.okay = spriteLoad( a.sprites, "iok6432.def" ) ) && ( t.cross = spriteLoad( a.sprites, "adag.def" ) ) && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        /* old paper: the map is only light and dark */
        const auto paper = []( const int v, int c[3] ) {
            c[0] = std::min( 255, v * 282 >> 8 );
            c[1] = v * 246 >> 8;
            c[2] = v * 190 >> 8;
        };
        if ( ok ) {
            uint32_t used[256] = {};
            for ( int i = 0; i < W * H; ++i )
                ++used[t.place[i]];
            int c[3];
            for ( int v = 0; v < 256; ++v )
                if ( used[v] ) {
                    paper( v, c );
                    paletteCount( c[0], c[1], c[2], used[v] );
                }
            inksCount();
        }
        if ( paletteCounting() )
            paletteEnd( true );
        if ( !ok ) {
            const char * const why = lastError;
            puzzleClose();
            lastError = why ? why : "no memory for the puzzle, or a picture of it is missing";
            return false;
        }
        inksFind();
        spritesRemap();
        for ( Image * i : { &t.back, &t.logo, &t.bar } )
            i->remap();
        uint8_t to[256];
        for ( int v = 0; v < 256; ++v ) {
            int c[3];
            paper( v, c );
            to[v] = paletteNearest( c[0], c[1], c[2] );
        }
        for ( int i = 0; i < W * H; ++i )
            t.place[i] = to[t.place[i]];
        cacheGive( 512 * 1024 );
        const Band whole = { t.place, W, L, T, W, H };
        if ( there )
            draw( whole, *t.cross, 0, L + W / 2 - 16, T + H / 2 - 16 );
        memcpy( t.covered, t.place, W * H );
        worldObelisks( t.seen, t.all );
        const int gone = t.all ? PUZZLES * t.seen / t.all : 0;
        for ( int i = 0; i < PUZZLES; ++i ) {
            Image & p = t.piece[i];
            const Shard & o = PIECE[kind % TOWN_TYPES][i];
            p.remap();
            if ( p.px )
                p.draw( { t.covered, W, L, T, W, H }, o.x, o.y );
            if ( p.px && o.goes > gone )
                p.draw( whole, o.x, o.y );
            p.drop();
        }
        if ( !gone )
            t.step = STEPS;
        static const int line = 464;
        worldLine( a.pictures, &line, 1, t.title, sizeof t.title );
        soundPlay( "OBELISK" );
        sceneCover( drawPuzzle );
        return true;
    }

    void puzzleClose()
    {
        if ( !t.open )
            return;
        sceneCover( nullptr );
        for ( Image * i : { &t.back, &t.logo, &t.bar } )
            i->drop();
        for ( Image & i : t.piece )
            i.drop();
        bigFree( t.place );
        bigFree( t.covered );
        spritesRelease( t.mark );
        if ( t.palette ) {
            paletteBack( t.palette );
            inksFind();
        }
        const uint32_t bytes = t.cache;
        t = State();
        cacheGive( bytes );
    }

    void puzzleStep( const uint32_t ms )
    {
        t.ms = std::min( t.ms + ms, FADE_MS );
        const int now = static_cast<int>( t.ms * STEPS / FADE_MS );
        if ( now <= t.step )
            return;
        t.step = now;
        touch( L, T, W, H );
    }

    void puzzleMouse( const int x, const int y, const bool click, const bool held )
    {
        const bool in = x >= OKAY_X && y >= OKAY_Y && x < OKAY_X + OKAY_W && y < OKAY_Y + OKAY_H, was = t.armed && t.inside;
        if ( click && in ) {
            t.armed = true;
            buttonSound();
        }
        t.inside = in;
        if ( t.armed && !click && !held ) {
            t.armed = false;
            t.done |= in;
        }
        if ( was != ( t.armed && t.inside ) )
            touch( OKAY_X, OKAY_Y, OKAY_W, OKAY_H );
    }

    void puzzleEnd()
    {
        t.done = true;
    }

    bool puzzleDone()
    {
        return t.done;
    }
}
