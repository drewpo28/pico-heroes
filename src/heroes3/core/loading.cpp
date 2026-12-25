/* pico-heroes - see loading.h. Where things are is as VCMI has it (GPL-2.0-or-later). SPDX-License-Identifier: GPL-2.0-or-later */
#include "loading.h"

#include "mainmenu.h"
#include "paint.h"

namespace h3
{
    using namespace paint;

    namespace
    {
        constexpr int BLOCKS = 20, BLOCK_X = 395, BLOCK_Y = 548, BLOCK_STEP = 18, BLOCK_MOST = 32; /* of 800x600 */
        struct
        {
            uint8_t * out;
            uint8_t * px; /* the blocks as they lie on the picture, in the palette's colours */
            Rect r[BLOCKS];
            uint32_t at[BLOCKS];
            int done;
        } bar H3_COLD;

        /* all of it as it is kept in the swap file, for the next time */
        constexpr uint32_t KEPT = 0x3142334C; /* "L3B1": change it with the format */
        constexpr int BLOCKS_PX = BLOCKS * 28 * 28;
        struct Kept
        {
            uint32_t mark;
            Rect r[BLOCKS];
            uint32_t at[BLOCKS];
            uint8_t px[BLOCKS_PX], colours[sizeof palette + sizeof shade + sizeof blendTo], page[W * H];
        };

        bool keptShow( const int sprite, uint8_t * const out )
        {
            Kept * const k = static_cast<Kept *>( bigAlloc( sizeof( Kept ) ) );
            uint8_t * const colours = k ? static_cast<uint8_t *>( bigAlloc( sizeof k->colours ) ) : nullptr;
            bar.px = colours ? static_cast<uint8_t *>( bigAlloc( BLOCKS_PX ) ) : nullptr;
            const bool good = bar.px && swapKept( sprite, k, sizeof( Kept ) ) && k->mark == KEPT && paletteBegin();
            if ( good ) {
                memcpy( colours, k->colours, sizeof k->colours );
                paletteBack( colours ); /* and frees it */
                memcpy( bar.r, k->r, sizeof bar.r );
                memcpy( bar.at, k->at, sizeof bar.at );
                memcpy( bar.px, k->px, BLOCKS_PX );
                memcpy( out, k->page, W * H );
                bar.out = out;
            }
            else {
                bigFree( colours );
                loadingDrop();
            }
            bigFree( k );
            return good;
        }

        void keep( const int sprite, const uint8_t * const out, const uint32_t bytes )
        {
            Kept * const k = bytes <= BLOCKS_PX ? static_cast<Kept *>( bigAlloc( sizeof( Kept ) ) ) : nullptr;
            void * const colours = k ? paletteKeep() : nullptr;
            if ( colours ) {
                memset( k, 0, sizeof( Kept ) );
                k->mark = KEPT;
                memcpy( k->r, bar.r, sizeof bar.r );
                memcpy( k->at, bar.at, sizeof bar.at );
                memcpy( k->px, bar.px, bytes );
                memcpy( k->colours, colours, sizeof k->colours );
                memcpy( k->page, out, W * H );
                swapKeep( sprite, k, sizeof( Kept ) );
            }
            bigFree( colours );
            bigFree( k );
        }

        constexpr int CREDITS_W = 350 * 4 / 5, CREDITS_X = W - CREDITS_W, MS_A_PIXEL = 25; /* 20 of 800x600 */
        struct
        {
            uint8_t * back; /* what of the menu is under them */
            char * text;
            uint8_t yellow, white, black;
        } credits H3_COLD;

        /* the blocks' places and colours over the page, which is the canvas */
        bool loadBlocks( const Lod & sprites )
        {
            uint32_t size = 0, bytes = 0;
            uint8_t * const def = sprites.load( "loadprog.def", size );
            const int w = def && size > 800 ? static_cast<int>( le( def + 4 ) ) : 0, h = w ? static_cast<int>( le( def + 8 ) ) : 0;
            bool good = w > 0 && h > 0 && w <= BLOCK_MOST && h <= BLOCK_MOST;
            for ( int i = 0; good && i < BLOCKS; ++i ) {
                const int x = BLOCK_X + BLOCK_STEP * i;
                Rect & r = bar.r[i];
                r.x = static_cast<int16_t>( x * 4 / 5 );
                r.y = static_cast<int16_t>( BLOCK_Y * 4 / 5 );
                r.w = static_cast<int16_t>( std::min( ( x + w ) * 4 / 5 + 1, W ) - r.x );
                r.h = static_cast<int16_t>( std::min( ( BLOCK_Y + h ) * 4 / 5 + 1, H ) - r.y );
                bar.at[i] = bytes;
                bytes += static_cast<uint32_t>( r.w * r.h );
            }
            uint8_t * const full = good ? static_cast<uint8_t *>( bigAlloc( w * h ) ) : nullptr;
            bar.px = full ? static_cast<uint8_t *>( bigAlloc( bytes * 3 ) ) : nullptr; /* first in 24 bits */
            good = bar.px != nullptr;
            for ( int i = 0; good && i < BLOCKS; ++i ) {
                good = defFrame( def, size, static_cast<uint32_t>( i ), full, static_cast<uint32_t>( w ), static_cast<uint32_t>( h ) );
                const Rect & r = bar.r[i];
                uint8_t * to = bar.px + bar.at[i] * 3;
                for ( int y = r.y; good && y < r.y + r.h; ++y )
                    for ( int x = r.x; x < r.x + r.w; ++x, to += 3 ) {
                        const uint8_t * const page = at( x, y );
                        uint32_t sum[3] = {};
                        for ( int v = y * 5; v < y * 5 + 5; ++v )
                            for ( int u = x * 5; u < x * 5 + 5; ++u ) {
                                const int fx = u / 4 - BLOCK_X - BLOCK_STEP * i, fy = v / 4 - BLOCK_Y;
                                const uint8_t c = fx >= 0 && fy >= 0 && fx < w && fy < h ? full[fy * w + fx] : 0;
                                for ( int k = 0; k < 3; ++k )
                                    sum[k] += c > 7 ? def[16 + c * 3 + k] : page[k];
                            }
                        for ( int k = 0; k < 3; ++k )
                            to[k] = static_cast<uint8_t>( sum[k] / 25 );
                        paletteCount( to[0], to[1], to[2], 4 );
                    }
            }
            bigFree( full );
            bigFree( def );
            return good;
        }
    }

    bool loadingShow( const Lod & sprites, const Lod & pictures, uint8_t * const out )
    {
        loadingDrop();
        lastError = nullptr;
        const int sprite = sprites.find( "loadprog.def" );
        if ( keptShow( sprite, out ) )
            return true;
        lastError = nullptr;
        canvas = { static_cast<uint8_t *>( bigAlloc( W * H * 3 ) ), 0, 0, W, H };
        uint8_t * const page = canvas.px;
        Picture art;
        const bool begun = page && art.pcx( pictures, "loadbar.pcx" ) && paletteBegin();
        if ( begun )
            art.draw( { 0, 0, W, H }, 0, 0, art.w, art.h );
        art.drop();
        const bool good = begun && loadBlocks( sprites );
        if ( good ) {
            for ( int i = 0; i < W * H; ++i )
                paletteCount( page[i * 3], page[i * 3 + 1], page[i * 3 + 2], 1 );
            paletteEnd( false );
            finish( out );
            for ( int i = 0; i < BLOCKS; ++i ) { /* the later ones lie after the earlier: in place */
                const Rect & r = bar.r[i];
                uint8_t * to = bar.px + bar.at[i];
                const uint8_t * from = bar.px + bar.at[i] * 3;
                for ( int y = r.y; y < r.y + r.h; ++y )
                    for ( int x = r.x; x < r.x + r.w; ++x, from += 3 ) {
                        int c[3] = { from[0], from[1], from[2] };
                        *to++ = shown( x, y, c );
                    }
            }
            bar.out = out;
        }
        else {
            if ( begun )
                paletteEnd( false );
            loadingDrop();
            lastError = "the picture for the loading cannot be read";
        }
        bigFree( page );
        canvas.px = nullptr;
        if ( good ) {
            keep( sprite, out, bar.at[BLOCKS - 1] + static_cast<uint32_t>( bar.r[BLOCKS - 1].w * bar.r[BLOCKS - 1].h ) );
            lastError = nullptr; /* without it, it is made anew the next time */
        }
        return good;
    }

    void loadingStep( const int part, const int of )
    {
        const int to = of > 0 ? std::min( part * BLOCKS / of, BLOCKS ) : 0;
        for ( ; bar.out && bar.done < to; ++bar.done ) {
            const Rect & r = bar.r[bar.done];
            for ( int y = 0; y < r.h; ++y )
                memcpy( bar.out + ( r.y + y ) * W + r.x, bar.px + bar.at[bar.done] + y * r.w, r.w );
        }
    }

    bool loadingOn()
    {
        return bar.out != nullptr;
    }

    void loadingDrop()
    {
        bigFree( bar.px );
        bar = {};
    }

    bool creditsOpen( const Lod & pictures, const char * const ours )
    {
        creditsClose();
        uint32_t size = 0;
        uint8_t * const file = pictures.load( "credits.txt", size );
        const size_t n = strlen( ours );
        credits.back = static_cast<uint8_t *>( bigAlloc( CREDITS_W * H ) );
        credits.text = static_cast<char *>( bigAlloc( n + size + 1 ) );
        if ( !file || !credits.back || !credits.text || !menuUnder( credits.back, CREDITS_X, CREDITS_W ) ) {
            bigFree( file );
            creditsClose();
            return false;
        }
        memcpy( credits.text, ours, n );
        size_t k = n;
        bool in = false;
        for ( uint32_t i = 0; i < size; ++i ) /* a title for itself, then all of it in quotes */
            if ( file[i] == '"' )
                in = !in;
            else if ( in && file[i] != '\r' )
                credits.text[k++] = static_cast<char>( file[i] );
        if ( k == n ) /* a translation without the quotes */
            for ( uint32_t i = 0; i < size; ++i )
                if ( file[i] != '\r' )
                    credits.text[k++] = static_cast<char>( file[i] );
        credits.text[k] = 0;
        bigFree( file );
        credits.yellow = paletteNearest( SKIN_YELLOW[0], SKIN_YELLOW[1], SKIN_YELLOW[2] );
        credits.white = paletteNearest( 255, 255, 255 );
        credits.black = paletteNearest( 0, 0, 0 );
        return true;
    }

    bool creditsDraw( uint8_t * const out, const uint32_t ms )
    {
        if ( !credits.back )
            return false;
        const Font & f = skin.big;
        const int step = std::max( f.height(), 1 );
        int y = H - static_cast<int>( ms / MS_A_PIXEL );
        bool lit = false;
        int drawn = 0; /* the rows that are right on the screen */
        static uint8_t line[CREDITS_W] H3_COLD;
        const auto plain = [&]( const int to ) {
            for ( ; drawn < std::min( to, H + 0 ); ++drawn )
                memcpy( out + drawn * W + CREDITS_X, credits.back + drawn * CREDITS_W, CREDITS_W );
        };
        for ( const char * s = credits.text; *s; y += step ) {
            const size_t n = strcspn( s, "\n" );
            char words[80];
            uint8_t ink[80];
            size_t k = 0;
            for ( size_t i = 0; i < n; ++i ) {
                if ( s[i] == '{' || s[i] == '}' )
                    lit = s[i] == '{';
                else if ( k + 1 < sizeof words ) {
                    ink[k] = lit ? credits.yellow : credits.white;
                    words[k++] = s[i];
                }
            }
            words[k] = 0;
            s += n + ( s[n] == '\n' );
            if ( y + step <= 0 || y >= H || !k )
                continue;
            plain( y );
            const int left = ( CREDITS_W - f.width( words ) ) / 2;
            for ( int v = std::max( y, 0 ); v < std::min( y + step, H + 0 ); ++v, ++drawn ) {
                memcpy( line, credits.back + v * CREDITS_W, CREDITS_W );
                int x = left;
                for ( size_t i = 0; i < k; ++i ) {
                    const uint32_t c = static_cast<uint8_t>( words[i] );
                    if ( f.pal || !f.raw )
                        break;
                    const uint8_t * const m = f.raw + 32 + c * 12;
                    const int w = static_cast<int>( le( m + 4 ) );
                    const uint32_t from = 32 + 256 * 16 + le( f.raw + 32 + 256 * 12 + c * 4 );
                    x += static_cast<int>( le( m ) );
                    if ( from + w * step <= f.size )
                        for ( int u = 0; u < w; ++u )
                            if ( const uint8_t p = f.raw[from + ( v - y ) * w + u]; p && x + u >= 0 && x + u < CREDITS_W )
                                line[x + u] = p == 255 ? ink[i] : credits.black;
                    x += w + static_cast<int>( le( m + 8 ) );
                }
                memcpy( out + v * W + CREDITS_X, line, CREDITS_W );
            }
        }
        plain( H );
        return y > 0;
    }

    void creditsClose()
    {
        if ( credits.back )
            menuTouch();
        bigFree( credits.back );
        bigFree( credits.text );
        credits = {};
    }
}
