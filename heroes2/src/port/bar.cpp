/*
 * pico-heroes2 - the bar with the figures, see h2bar.h.
 *
 * The background and the letters are taken from the game's sprites once, in the main menu:
 * the figures change inside h2frame(), where no sprite may be touched.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2bar.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "h2pager.h"
#include "h2speed.h"
#include "image.h"
#include "image_palette.h"
#include "ui_text.h"
#include "ui_window.h"

namespace
{
    constexpr int FIRST = 33;
    constexpr int LAST = 126;
    constexpr int SPACE = 4;
    constexpr int VALUE_GAP = 5;
    constexpr int FIELDS = BAR_LINES + 1;

    struct Glyph
    {
        uint8_t width;
        uint32_t rows[BAR_TEXT_H]; /* two bits a pixel, the left one highest: 1 ink, 3 shadow */
    };
    H2_PSRAM_BSS Glyph glyphs[LAST - FIRST + 1];
    constexpr int WORDS = 640 / 16;
    H2_PSRAM_BSS uint32_t text[BAR_TEXT_H][WORDS]; /* two bits a pixel as in the glyphs */
    H2_PSRAM_BSS h2barText steps;
    bool ready;
    int left[FIELDS];
    h2figures shown;

    /* the widest each may be: the places do not move with the figures */
    const char * const names[FIELDS] = { "FPS", "Processor", "Picture", "Memory", "Card", "Clock" };
    const char * const widest[FIELDS] = { "200", "100%", "100%", "6.4 of 7.2 MB", "8888 KB", "504 MHz" };

    int width( const char * s )
    {
        int w = 0;
        for ( ; *s; ++s )
            w += *s < FIRST || *s > LAST ? SPACE : glyphs[*s - FIRST].width + 1;
        return w;
    }

    int put( int x, const char * s, const uint32_t ink )
    {
        for ( ; *s; ++s ) {
            if ( *s < FIRST || *s > LAST ) {
                x += SPACE;
                continue;
            }
            const Glyph & g = glyphs[*s - FIRST];
            if ( x + g.width > 640 )
                break;
            for ( int y = 0; y < BAR_TEXT_H; ++y ) {
                uint32_t v = g.rows[y];
                if ( ink == 2 ) { /* 1 -> 2, 3 stays */
                    const uint32_t only = v & 0x55555555 & ~( v >> 1 );
                    v ^= only * 3;
                }
                const int shift = x % 16 * 2;
                text[y][x / 16] |= v >> shift;
                if ( shift && x / 16 + 1 < WORDS )
                    text[y][x / 16 + 1] |= v << ( 32 - shift );
            }
            x += g.width + 1;
        }
        return x;
    }

    /* false: more than there is room for, the figures of before stay */
    bool makeSteps()
    {
        int n = 0;
        for ( int y = 0; y < BAR_TEXT_H; ++y ) {
            steps.rows[y] = static_cast<uint16_t>( n );
            for ( uint32_t colour = 1; colour < 4; ++colour ) {
                int at = -1; /* so that a point at x = 0 is a step of 1 */
                for ( int x = 0; x < 640; ++x ) {
                    if ( ( text[y][x / 16] >> ( 30 - x % 16 * 2 ) & 3 ) != colour )
                        continue;
                    for ( ; x - at >= BAR_HOP; at += BAR_HOP - 1 ) {
                        if ( n >= BAR_STEPS - 2 )
                            return false;
                        steps.steps[n++] = BAR_HOP;
                    }
                    if ( n >= BAR_STEPS - 2 )
                        return false;
                    steps.steps[n++] = static_cast<uint8_t>( x - at );
                    at = x;
                }
                steps.steps[n++] = 0;
            }
        }
        return true;
    }

    void takeGlyphs()
    {
        constexpr int SIDE = 24;
        constexpr int X = 4;
        constexpr int Y = 4;
        const uint8_t back = fheroes2::GetColorId( 255, 0, 255 );
        const uint8_t white = fheroes2::GetColorId( 255, 255, 255 );
        fheroes2::Image image;
        image._disableTransformLayer();
        image.resize( SIDE, SIDE );
        for ( int c = FIRST; c <= LAST; ++c ) {
            Glyph & g = glyphs[c - FIRST];
            memset( &g, 0, sizeof g );
            image.fill( back );
            fheroes2::Text( std::string( 1, static_cast<char>( c ) ), fheroes2::FontType::smallWhite() ).draw( X, Y, image );
            const uint8_t * p = image.image();
            int from = SIDE;
            int to = -1;
            for ( int i = 0; i < SIDE * SIDE; ++i ) {
                if ( p[i] != back ) {
                    from = std::min( from, i % SIDE );
                    to = std::max( to, i % SIDE );
                }
            }
            if ( to < 0 )
                continue;
            g.width = static_cast<uint8_t>( std::min( to - from + 1, 16 ) );
            for ( int y = 0; y < BAR_TEXT_H; ++y )
                for ( int x = 0; x < g.width; ++x )
                    if ( const uint8_t v = p[( Y - 1 + y ) * SIDE + from + x]; v != back )
                        g.rows[y] |= ( v == white ? 1u : 3u ) << ( 30 - 2 * x );
        }
    }

    void takeLook()
    {
        h2barLook look;
        constexpr int SIDE = 180;
        fheroes2::Image image;
        image._disableTransformLayer();
        image.resize( SIDE, SIDE );
        image.fill( 0 );
        const fheroes2::RGB * palette = fheroes2::getRGBGamePalette(); /* 6 bits a colour */
        {
            const fheroes2::StandardWindow window( 100, 100, true, image );
            const uint8_t * p = image.image();
            for ( int y = 0; y < BAR_H; ++y ) {
                const int part = y == 0 ? 112 : y == BAR_H - 2 ? 34 : y == BAR_H - 1 ? 16 : 62; /* an edge, % of the light */
                for ( int x = 0; x < BAR_TILE; ++x ) {
                    const fheroes2::RGB & c = palette[p[( 82 + y ) * SIDE + 58 + x]];
                    const auto lit = [part]( const uint8_t v ) { return static_cast<uint8_t>( std::min( 255, v * 4 * part / 100 ) ); };
                    look.tile[y][x] = fheroes2::GetColorId( lit( c.r ), lit( c.g ), lit( c.b ) );
                }
            }
        }
        look.colours[0] = 0;
        look.colours[1] = fheroes2::GetColorId( 255, 255, 255 );
        look.colours[2] = fheroes2::GetColorId( 228, 200, 20 );
        look.colours[3] = look.tile[BAR_H - 1][0];
        look.dark = look.tile[BAR_H - 1][0];
        look.light = look.tile[0][0];

        int w[FIELDS];
        int all = 0;
        for ( int i = 0; i < FIELDS; ++i )
            all += w[i] = width( names[i] ) + VALUE_GAP + width( widest[i] );
        const int gap = ( 640 - all ) / FIELDS;
        int x = gap / 2;
        for ( int i = 0; i < FIELDS; ++i ) {
            left[i] = x;
            x += w[i] + gap;
            if ( i < BAR_LINES )
                look.lines[i] = static_cast<uint16_t>( x - gap / 2 );
        }
        h2displayBar( look );
    }
}

void h2barPrepare()
{
    takeGlyphs();
    takeLook();
    ready = true;
    h2barSet( shown );
}

void h2barSet( const h2figures & f )
{
    shown = f;
    if ( !ready )
        return;
    char values[FIELDS][24];
    snprintf( values[0], sizeof values[0], "%u", f.fps );
    snprintf( values[1], sizeof values[1], "%u%%", f.cpu );
    snprintf( values[2], sizeof values[2], "%u%%", f.picture );
    snprintf( values[3], sizeof values[3], "%u.%u of %u.%u MB", f.liveKB / 1024, f.liveKB % 1024 * 10 / 1024, f.totalKB / 1024, f.totalKB % 1024 * 10 / 1024 );
    snprintf( values[4], sizeof values[4], "%u KB", std::min( f.cardKB, 9999u ) );
    snprintf( values[5], sizeof values[5], "%u MHz", static_cast<unsigned>( h2speedNow().cpu ) );
    memset( text, 0, sizeof text );
    for ( int i = 0; i < FIELDS; ++i )
        put( put( left[i], names[i], 1 ) + VALUE_GAP, values[i], 2 );
    if ( makeSteps() )
        h2displayBarText( steps );
}
