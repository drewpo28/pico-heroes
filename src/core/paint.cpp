/* pico-heroes3 - see paint.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "paint.h"

namespace h3::paint
{
    Canvas canvas;
    Skin skin;

    namespace
    {
        uint8_t pal2[768] H3_COLD; /* HoMM2's colours outlive its archive */
    }

    bool skinLoad( const Lod * heroes3, const char * heroes2 )
    {
        if ( skin.small.raw )
            return true;
        if ( heroes3 ) {
            skin.big.raw = heroes3->load( "bigfont.fnt", skin.big.size );
            skin.small.raw = heroes3->load( "medfont.fnt", skin.small.size );
            if ( skin.big.raw && skin.small.raw ) {
                skin.wall.pcx( *heroes3, "diboxbck.pcx" );
                return true;
            }
            bigFree( skin.big.raw );
            bigFree( skin.small.raw );
            skin.big.raw = skin.small.raw = nullptr;
        }
        Agg agg;
        if ( agg.open( heroes2 ) ) {
            memcpy( pal2, agg.pal, sizeof pal2 );
            for ( Font * const i : { &skin.big, &skin.small } ) {
                i->raw = agg.load( "FONT.ICN", i->size );
                i->pal = pal2;
            }
            if ( agg.picture( "STONEBAK.ICN", skin.wall ) )
                skin.wall.pal = pal2;
        }
        agg.close();
        return skin.big.raw && skin.small.raw;
    }

    void tile( const Rect & r, const Picture & wall )
    {
        for ( int y = r.y; y < r.y + r.h; ++y ) {
            for ( int x = r.x; x < r.x + r.w; ++x ) {
                uint32_t c[3] = { 74, 46, 26 };
                if ( wall.raw ) {
                    c[0] = c[1] = c[2] = 0;
                    wall.get( x % wall.w, y % wall.h, c, 1 );
                }
                put( x, y, static_cast<int>( c[0] ), static_cast<int>( c[1] ), static_cast<int>( c[2] ) );
            }
            if ( !( y & 15 ) )
                alive();
        }
    }

    void countSkin()
    {
    for ( int y = 0; y < 128; ++y )
        for ( int x = 0; x < 128; ++x ) {
            uint32_t c[3] = { 74, 46, 26 };
            if ( skin.wall.raw ) {
                c[0] = c[1] = c[2] = 0;
                skin.wall.get( x % skin.wall.w, y % skin.wall.h, c, 1 );
            }
            paletteCount( c[0] * 216 / 256, c[1] * 216 / 256, c[2] * 216 / 256, 2 );
        }
    for ( int v = 16; v < 256; v += 16 )
        paletteCount( v * 250 >> 8, v * 200 >> 8, v * 96 >> 8, 300 );
    }

    void dim( const Rect & r, const int alpha )
    {
        for ( int y = r.y; y < r.y + r.h; ++y )
            for ( int x = r.x; x < r.x + r.w; ++x )
                put( x, y, 0, 0, 0, alpha );
    }

    void frame( const Rect & r )
    {
        static const uint8_t tone[EDGE] = { 24, 120, 235, 190, 130, 90, 20 };
        for ( int i = 0; i < EDGE; ++i ) {
            const int x0 = r.x + i, y0 = r.y + i, x1 = r.x + r.w - 1 - i, y1 = r.y + r.h - 1 - i;
            const auto dot = [&]( const int x, const int y, const bool lit ) {
                const int t = lit ? tone[i] : tone[EDGE - 1 - i] * 3 / 4;
                const int grain = ( ( x * 7 + y * 13 ) ^ ( x * y >> 4 ) ) & 15;
                const int v = std::max( 0, t - grain );
                put( x, y, v * 250 >> 8, v * 200 >> 8, v * 96 >> 8 );
            };
            for ( int x = x0; x <= x1; ++x ) {
                dot( x, y0, true );
                dot( x, y1, false );
            }
            for ( int y = y0; y <= y1; ++y ) {
                dot( x0, y, true );
                dot( x1, y, false );
            }
        }
    }

    void shadow( const Rect & r )
    {
        for ( int i = 1; i <= 6; ++i )
            dim( { static_cast<int16_t>( r.x + i ), static_cast<int16_t>( r.y + i ), r.w, r.h }, 44 );
    }

    Rect inside( const Rect & r )
    {
        return { static_cast<int16_t>( r.x + EDGE ), static_cast<int16_t>( r.y + EDGE ), static_cast<int16_t>( r.w - 2 * EDGE ),
                 static_cast<int16_t>( r.h - 2 * EDGE ) };
    }

    void fill( const Rect & r, const Picture & p, const int sx )
    {
        const int sw = std::min( p.w, p.h * r.w / r.h );
        p.draw( r, std::min( sx, p.w - sw ), 0, sw, p.h );
    }

    void finish( uint8_t * out )
    {
        const uint8_t * p = canvas.px;
        for ( int y = canvas.y; y < canvas.y + canvas.h; ++y ) {
            for ( int x = canvas.x; x < canvas.x + canvas.w; ++x, p += 3 ) {
                int c[3] = { p[0], p[1], p[2] };
                out[y * W + x] = shown( x, y, c );
            }
            if ( !( y & 15 ) )
                alive();
        }
    }
}
