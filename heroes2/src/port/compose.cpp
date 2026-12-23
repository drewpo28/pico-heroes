/*
 * pico-heroes2 - the adventure map drawn a cell at a time: see h2compose.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstring>

#include "h2compose.h"
#include "h2display.h"
#include "h2pager.h"
#include "h2perf.h"
#include "hardware/regs/addressmap.h"
#include "hardware/sync.h"
#include "image.h"
#include "pico/stdlib.h"

bool h2composeOff;
uint32_t h2displayTouched;
bool h2composeScrolled;

namespace
{
    constexpr int SIDE = 32;
    constexpr int CELLS = 17; /* across and down: 480 px and a part of a cell at each end */
    constexpr uint16_t NONE = 0xFFFF;

    struct Cmd
    {
        const fheroes2::Image * src;
        int16_t dx, dy;
        int16_t sx, sy;
        uint32_t w : 14;
        uint32_t h : 14;
        uint32_t flip : 1;
        uint32_t copy : 1;
        uint32_t raw : 1;  /* px, w wide, then the transform layer, in place of an image */
        uint32_t fill : 1; /* with the colour sx */
        const uint8_t * px;
    };
    struct Link
    {
        uint16_t cmd;
        uint16_t next;
    };
    H2_PSRAM_BSS Cmd cmds[2048];
    H2_PSRAM_BSS Link links[4096];
    uint32_t cmdN;
    uint32_t linkN;

    struct Cell
    {
        uint16_t first;
        uint16_t last;
    };
    Cell cells[CELLS * CELLS];
    int32_t cols = CELLS; /* the battlefield is 20 x 14 cells */
    bool covered[CELLS * CELLS]; /* the first blit of the list fills the cell */
    uint8_t px[SIDE * SIDE] __attribute__( ( aligned( 8 ) ) );

    /* What each cell of the last picture was made of. A cell made of the same is on the frame
     * already, or, the map scrolled, in the picture (SRAM) at its old place. Good while nobody
     * else has drawn on the engine's frame (h2displayTouched). */
    uint32_t sig[CELLS * CELLS]; /* 0: unknown */
    H2_PSRAM_BSS uint32_t oldSig[CELLS * CELLS];
    bool oldGood;
    bool oldShown;           /* the picture holds it, but for the cursor */
    uint32_t oldTouched;
    uint32_t begunTouched;
    int32_t oldTileX, oldTileY, oldOrgX, oldOrgY;
    int32_t tileX, tileY;
    int32_t oldWin[4];
    int32_t curX, curY, curW, curH; /* the cursor in the picture */
    const uint8_t * shownPx;
    /* Nothing but the map's position is new: the window's pixels are all good, and only the
     * cells that come into it are made. */
    bool partial;
    bool need[CELLS * CELLS];
    constexpr int WANT = CELLS + 4;
    H2_PSRAM_BSS bool want[WANT * WANT]; /* the tiles that may reach into those cells, from tile -2, -2 on */
    bool again; /* not the first flush of this picture */

    uint32_t mix( uint32_t h, uint32_t v )
    {
        h = ( h ^ v ) * 0x9E3779B1u;
        return h ^ ( h >> 15 );
    }

    H2_PSRAM_BSS uint8_t scratch[96 * 1024] __attribute__( ( aligned( 8 ) ) );
    size_t scratchN;

    fheroes2::Image * target;

    /* ---- the battlefield, see h2arenaBegin() ---- */
    bool recording;
    bool directAllowed;  /* the next image() is for a part that is accounted for */
    uint8_t * arenaPx;   /* the surface's pixels */
    H2_PSRAM_BSS uint32_t surfSig[CELLS * CELLS]; /* what each cell of the surface is made of, 0: unknown */
    uint32_t toShow[( CELLS * CELLS + 31 ) / 32];  /* the surface's cell is not on the engine's frame yet */
    uint32_t toFrame[( CELLS * CELLS + 31 ) / 32]; /* the frame's cell is not in the picture yet */
    bool showAll;
    bool frameAll;
    uint32_t shownTouched;
    int32_t cur[4], curWas[4]; /* the cursor's x, y, w, h: now, and in the picture */
    uint32_t arenaStarted;
    const fheroes2::Image * stable[8]; /* images outside the sprite cache that do not change */
    int stableN;

    void setBit( uint32_t * bits, const int32_t i )
    {
        bits[i / 32] |= 1u << ( i % 32 );
    }
    bool getBit( const uint32_t * bits, const int32_t i )
    {
        return bits[i / 32] >> ( i % 32 ) & 1;
    }

    /* the frame's pixels, without telling Display::image() that someone draws */
    uint8_t * targetPx()
    {
        if ( recording )
            return arenaPx;
        return const_cast<uint8_t *>( static_cast<const fheroes2::Image *>( target )->image() );
    }
    int32_t winX, winY, winX2, winY2; /* the window */
    int32_t orgX, orgY;

    void forget()
    {
        cmdN = linkN = 0;
        for ( Cell & c : cells )
            c = { NONE, NONE };
        memset( covered, 0, sizeof covered );
    }

    /* Rows of a finished cell to the frame. Writes past the XIP cache go to PSRAM in long bursts,
     * 46 MB/s against the cache's 16 (hw-confirmed 2026-12-22, DV); the whole 8-byte lines go
     * so, their old copies dropped from the cache first, the ends through the cache. */
    void __not_in_flash_func( putCell )( uint8_t * to, const uint8_t * from, int32_t fromStride, int32_t w, int32_t h, int32_t stride )
    {
        for ( ; h > 0; --h, to += stride, from += fromStride ) {
            uint8_t * d = to;
            const uint8_t * s = from;
            int32_t n = w;
            while ( n > 0 && ( reinterpret_cast<uintptr_t>( d ) & 7 ) ) {
                *d++ = *s++;
                --n;
            }
            const uintptr_t line = XIP_MAINTENANCE_BASE + ( reinterpret_cast<uintptr_t>( d ) & 0x03FFFFFF ) + 2; /* 2: invalidate by address */
            for ( int32_t i = 0; i + 8 <= n; i += 8 )
                *reinterpret_cast<volatile uint8_t *>( line + i ) = 0;
            uint32_t * t = reinterpret_cast<uint32_t *>( d + ( XIP_NOCACHE_NOALLOC_BASE - XIP_BASE ) );
            for ( ; n >= 8; n -= 8, d += 8, s += 8 ) {
                uint32_t a; /* s may be at any address: no LDRD */
                uint32_t b;
                __builtin_memcpy( &a, s, 4 );
                __builtin_memcpy( &b, s + 4, 4 );
                *t++ = a;
                *t++ = b;
            }
            while ( n-- > 0 )
                *d++ = *s++;
        }
    }

    void __not_in_flash_func( copyRows )( uint8_t * to, int32_t toStride, const uint8_t * from, int32_t fromStride, int32_t w, int32_t h )
    {
        for ( ; h > 0; --h, to += toStride, from += fromStride )
            memcpy( to, from, w );
    }

    /* the cell as it is in the last picture; false: it must be made */
    bool oldCell( const int32_t index )
    {
        if ( again || !covered[index] ) {
            sig[index] = 0; /* it stands on what was there before */
            return false;
        }
        const int32_t col = index % CELLS;
        const int32_t row = index / CELLS;
        const int32_t left = orgX + col * SIDE;
        const int32_t top = orgY + row * SIDE;
        const int32_t x1 = std::max( left, winX );
        const int32_t y1 = std::max( top, winY );
        const int32_t x2 = std::min( left + SIDE, winX2 );
        const int32_t y2 = std::min( top + SIDE, winY2 );
        sig[index] = mix( sig[index], ( x1 - left ) | ( y1 - top ) << 8 | ( x2 - left ) << 16 | ( y2 - top ) << 24 ) | 1;
        const int32_t c = col + tileX - oldTileX;
        const int32_t r = row + tileY - oldTileY;
        if ( !oldGood || c < 0 || r < 0 || c >= CELLS || r >= CELLS || oldSig[r * CELLS + c] != sig[index] )
            return false;
        const int32_t dx = oldOrgX + c * SIDE - left;
        const int32_t dy = oldOrgY + r * SIDE - top;
        if ( !dx && !dy ) {
            h2perfCell( 0 );
            return true;
        }
        const int32_t fx = x1 + dx;
        const int32_t fy = y1 + dy;
        if ( !oldShown || ( fx < curX + curW && curX < fx + SIDE && fy < curY + curH && curY < fy + SIDE ) )
            return false;
        const uint8_t * from = h2picture( fx, fy );
        const int32_t stride = target->width();
        putCell( targetPx() + y1 * stride + x1, from, stride, x2 - x1, y2 - y1, stride );
        h2perfCell( 1 );
        return true;
    }

    /* the cell's part inside the window */
    bool cellRect( const int32_t index, int32_t & x1, int32_t & y1, int32_t & w, int32_t & h )
    {
        const int32_t left = orgX + index % CELLS * SIDE;
        const int32_t top = orgY + index / CELLS * SIDE;
        x1 = std::max( left, winX );
        y1 = std::max( top, winY );
        w = std::min( left + SIDE, winX2 ) - x1;
        h = std::min( top + SIDE, winY2 ) - y1;
        return w > 0 && h > 0;
    }

    void findNeeded()
    {
        memset( want, 0, sizeof want );
        const int32_t dx = oldOrgX + ( tileX - oldTileX ) * SIDE - orgX;
        const int32_t dy = oldOrgY + ( tileY - oldTileY ) * SIDE - orgY;
        for ( int32_t i = 0; i < CELLS * CELLS; ++i ) {
            int32_t x, y, w, h;
            need[i] = false;
            if ( !cellRect( i, x, y, w, h ) )
                continue;
            x += dx;
            y += dy;
            need[i] = x < winX || y < winY || x + w > winX2 || y + h > winY2 || ( x < curX + curW && curX < x + w && y < curY + curH && curY < y + h );
            if ( !need[i] )
                continue;
            /* a tile's pictures reach two tiles left and up, one right and down: the engine's own margins */
            for ( int32_t r = i / CELLS - 1; r <= i / CELLS + 2; ++r )
                for ( int32_t c = i % CELLS - 1; c <= i % CELLS + 2; ++c )
                    want[( r + 2 ) * WANT + c + 2] = true;
        }
    }

    void moveRest()
    {
        const int32_t dc = tileX - oldTileX;
        const int32_t dr = tileY - oldTileY;
        const int32_t dx = oldOrgX + dc * SIDE - orgX;
        const int32_t dy = oldOrgY + dr * SIDE - orgY;
        const bool still = !dx && !dy && begunTouched == h2displayTouched;
        const int32_t stride = target->width();
        for ( int32_t i = 0; i < CELLS * CELLS; ++i ) {
            int32_t x, y, w, h;
            if ( need[i] || !cellRect( i, x, y, w, h ) )
                continue;
            if ( !still )
                putCell( targetPx() + y * stride + x, h2picture( x + dx, y + dy ), stride, w, h, stride );
            h2perfCell( still ? 0 : 1 );
            /* what it is made of is known still if it was whole and is */
            const int32_t c = i % CELLS + dc;
            const int32_t r = i / CELLS + dr;
            const bool whole = w == SIDE && h == SIDE && oldOrgX + c * SIDE >= winX && oldOrgY + r * SIDE >= winY && oldOrgX + ( c + 1 ) * SIDE <= winX2
                               && oldOrgY + ( r + 1 ) * SIDE <= winY2;
            sig[i] = whole && c >= 0 && r >= 0 && c < CELLS && r < CELLS ? oldSig[r * CELLS + c] : 0;
        }
    }

    void drawCell( const int32_t index )
    {
        const int32_t left = orgX + index % cols * SIDE;
        const int32_t top = orgY + index / cols * SIDE;
        const int32_t x1 = std::max( left, winX );
        const int32_t y1 = std::max( top, winY );
        const int32_t x2 = std::min( left + SIDE, winX2 );
        const int32_t y2 = std::min( top + SIDE, winY2 );
        const int32_t stride = target->width();
        h2perfCell( 2 );

        if ( !covered[index] )
            copyRows( px, SIDE, targetPx() + y1 * stride + x1, stride, x2 - x1, y2 - y1 );

        for ( uint16_t l = cells[index].first; l != NONE; l = links[l].next ) {
            const Cmd & c = cmds[links[l].cmd];
            const int32_t cx1 = std::max<int32_t>( c.dx, x1 );
            const int32_t cy1 = std::max<int32_t>( c.dy, y1 );
            const int32_t w = std::min<int32_t>( c.dx + static_cast<int32_t>( c.w ), x2 ) - cx1;
            const int32_t h = std::min<int32_t>( c.dy + static_cast<int32_t>( c.h ), y2 ) - cy1;
            if ( w <= 0 || h <= 0 )
                continue;
            if ( c.fill ) {
                for ( int32_t y = cy1 - y1; y < cy1 - y1 + h; ++y )
                    memset( px + y * SIDE + cx1 - x1, c.sx, w );
                continue;
            }
            const int32_t srcW = c.raw ? static_cast<int32_t>( c.w ) : c.src->width();
            const int32_t sx = c.sx + cx1 - c.dx;
            const int32_t at = ( c.sy + cy1 - c.dy ) * srcW + ( c.flip ? srcW - 1 - sx : sx );
            uint8_t * to = px + ( cy1 - y1 ) * SIDE + cx1 - x1;
            const uint8_t * image = ( c.raw ? c.px : c.src->image() ) + at;
            if ( c.copy )
                copyRows( to, SIDE, image, srcW, w, h );
            else
                fheroes2::h2blitRows( image, ( c.raw ? c.px + c.w * c.h : c.src->transform() ) + at, srcW, to, SIDE, w, h, c.flip );
        }
        putCell( targetPx() + y1 * stride + x1, px, SIDE, x2 - x1, y2 - y1, stride );
    }
    /* what is written down goes to the surface; a cell made of the same as the last time stays */
    void arenaCells()
    {
        for ( int32_t i = 0; i < CELLS * CELLS; ++i ) {
            if ( cells[i].first == NONE )
                continue;
            const uint32_t s = again || !covered[i] ? 0 : sig[i] | 1;
            if ( s && surfSig[i] == s ) {
                h2perfCell( 0 );
                continue;
            }
            drawCell( i );
            surfSig[i] = s;
            setBit( toShow, i );
        }
    }
}

void h2composeFlush()
{
    if ( !target || !cmdN )
        return;
    const uint32_t started = h2perfNow();
    if ( recording )
        arenaCells();
    else
        for ( int32_t i = 0; i < CELLS * CELLS; ++i )
            if ( cells[i].first != NONE && !oldCell( i ) )
                drawCell( i );
    __dmb();
    forget();
    again = true;
    h2perfFlush( started );
}

void h2composeBegin( fheroes2::Image & dst, int32_t x, int32_t y, int32_t w, int32_t h, int32_t ox, int32_t oy, int32_t tx, int32_t ty )
{
    const bool scrolled = h2composeScrolled;
    h2composeScrolled = false;
    partial = false;
    if ( recording ) {
        h2composeFlush();
        recording = false;
    }
    cols = CELLS;
    target = nullptr;
    scratchN = 0;
    if ( h2composeOff || !dst.singleLayer() || x < 0 || y < 0 || x + w > dst.width() || y + h > dst.height() || ox > x || oy > y
         || x + w > ox + CELLS * SIDE || y + h > oy + CELLS * SIDE )
        return;
    target = &dst;
    winX = x;
    winY = y;
    winX2 = x + w;
    winY2 = y + h;
    orgX = ox;
    orgY = oy;
    tileX = tx;
    tileY = ty;
    forget();
    memset( sig, 0, sizeof sig );
    again = false;
    begunTouched = h2displayTouched;
    const int32_t win[4] = { winX, winY, winX2, winY2 };
    oldGood = oldGood && oldTouched == h2displayTouched && !memcmp( win, oldWin, sizeof win ) && targetPx() == shownPx;
    memcpy( oldWin, win, sizeof win );
    if ( scrolled && oldGood && oldShown ) {
        partial = true;
        findNeeded();
    }
}

namespace
{
    /* the command goes to the cells it falls on; id: what its pixels are */
    void write( const Cmd & cmd, const uint32_t id, const int32_t c1, const int32_t r1, const int32_t c2, const int32_t r2 )
    {
        const int32_t dx = cmd.dx, dy = cmd.dy, sx = cmd.sx, sy = cmd.sy;
        const int32_t w = static_cast<int32_t>( cmd.w ), h = static_cast<int32_t>( cmd.h );
        if ( cmdN == sizeof cmds / sizeof cmds[0] || linkN + ( c2 - c1 + 1 ) * ( r2 - r1 + 1 ) > sizeof links / sizeof links[0] )
            h2composeFlush();

        const uint32_t n = cmdN++;
        cmds[n] = cmd;
        for ( int32_t r = r1; r <= r2; ++r ) {
            for ( int32_t c = c1; c <= c2; ++c ) {
                if ( partial && !need[r * cols + c] )
                    continue;
                Cell & cell = cells[r * cols + c];
                const uint32_t l = linkN++;
                links[l] = { static_cast<uint16_t>( n ), NONE };
                const int32_t left = orgX + c * SIDE;
                const int32_t top = orgY + r * SIDE;
                if ( ( cmd.copy || cmd.fill ) && dx <= std::max( left, winX ) && dy <= std::max( top, winY ) && dx + w >= std::min( left + SIDE, winX2 )
                     && dy + h >= std::min( top + SIDE, winY2 ) ) {
                    cell.first = NONE; /* all of the cell: what was there does not show */
                    covered[r * cols + c] = true;
                    sig[r * cols + c] = 0;
                }
                uint32_t & s = sig[r * cols + c]; /* the source, where it lies in the cell, the part drawn */
                s = mix( s, id );
                s = mix( s, static_cast<uint32_t>( dx - sx - left ) << 16 | ( static_cast<uint32_t>( dy - sy - top ) & 0xFFFF ) );
                s = mix( s, std::max<int32_t>( dx - left, 0 ) | std::max<int32_t>( dy - top, 0 ) << 6 | std::min<int32_t>( dx + w - left, SIDE ) << 12
                                | std::min<int32_t>( dy + h - top, SIDE ) << 18 | ( cmd.flip ? 1u << 30 : 0 ) | ( cmd.copy ? 1u << 31 : 0 ) );
                if ( cell.first == NONE )
                    cell.first = static_cast<uint16_t>( l );
                else
                    links[cell.last].next = static_cast<uint16_t>( l );
                cell.last = static_cast<uint16_t>( l );
            }
        }
        }
}

bool h2composeBlit( const fheroes2::Image & src, int32_t sx, int32_t sy, fheroes2::Image & dst, int32_t dx, int32_t dy, int32_t w, int32_t h, bool flip, bool copy )
{
    if ( !target || target != &dst )
        return false;
    if ( w <= 0 || h <= 0 )
        return true;
    if ( !flip && src.singleLayer() )
        copy = true;
    if ( ( !copy && src.singleLayer() ) || sx < 0 || sy < 0 || sx + w > src.width() || sy + h > src.height() || dx < winX || dy < winY || dx + w > winX2
         || dy + h > winY2 || w > 8191 || h > 8191 ) {
        h2composeFlush();
        return false;
    }

    const int32_t c1 = ( dx - orgX ) / SIDE;
    const int32_t r1 = ( dy - orgY ) / SIDE;
    const int32_t c2 = ( dx + w - 1 - orgX ) / SIDE;
    const int32_t r2 = ( dy + h - 1 - orgY ) / SIDE;
    if ( partial ) {
        bool any = false;
        for ( int32_t r = r1; r <= r2; ++r )
            for ( int32_t c = c1; c <= c2; ++c )
                any |= need[r * CELLS + c];
        if ( !any )
            return true;
    }
    write( { &src, static_cast<int16_t>( dx ), static_cast<int16_t>( dy ), static_cast<int16_t>( sx ), static_cast<int16_t>( sy ), static_cast<uint32_t>( w ),
             static_cast<uint32_t>( h ), flip, copy, false, false, nullptr },
           reinterpret_cast<uintptr_t>( &src ), c1, r1, c2, r2 );
    return true;
}
void h2composeEnd()
{
    if ( !target )
        return;
    h2composeFlush();
    if ( partial ) {
        const uint32_t started = h2perfNow();
        moveRest();
        partial = false;
        h2perfFlush( started );
    }
    memcpy( oldSig, sig, sizeof sig );
    oldGood = begunTouched == h2displayTouched;
    oldTouched = h2displayTouched;
    oldShown = false;
    oldTileX = tileX;
    oldTileY = tileY;
    oldOrgX = orgX;
    oldOrgY = orgY;
    target = nullptr;
}

bool h2composeWants( int32_t x, int32_t y )
{
    if ( !partial )
        return true;
    x -= tileX - 2;
    y -= tileY - 2;
    return x >= 0 && y >= 0 && x < WANT && y < WANT && want[y * WANT + x];
}

void h2composeShown( const uint8_t * px, int32_t x, int32_t y, int32_t w, int32_t h )
{
    shownPx = px;
    curW = curH = 0;
    if ( x <= oldWin[0] && y <= oldWin[1] && x + w >= oldWin[2] && y + h >= oldWin[3] )
        oldShown = true;
}

void h2composeCursor( int32_t x, int32_t y, int32_t w, int32_t h )
{
    curX = x;
    curY = y;
    curW = w;
    curH = h;
}

void * h2scratch( size_t n )
{
    n = ( n + 7 ) & ~static_cast<size_t>( 7 );
    if ( n > sizeof scratch - scratchN )
        return ::operator new( n );
    void * p = scratch + scratchN;
    scratchN += n;
    return p;
}

void h2scratchFree( void * p )
{
    if ( p < scratch || p >= scratch + sizeof scratch )
        ::operator delete( p );
}

/* Through the XIP cache a copy inside PSRAM makes 8 MB/s: a line read for each line written, and
 * the two evict each other. Here half a KB at a time comes to SRAM and goes out past the cache. */
void __not_in_flash_func( h2copy )( void * to, const void * from, size_t n )
{
    uint8_t * d = static_cast<uint8_t *>( to );
    const uint8_t * s = static_cast<const uint8_t *>( from );
    const uintptr_t at = reinterpret_cast<uintptr_t>( to );
    if ( n >= 64 && at >= XIP_BASE + 0x01000000 && at < XIP_BASE + 0x02000000 ) { /* the second chip select: PSRAM */
        uint32_t line[512 / 4] __attribute__( ( aligned( 8 ) ) );
        const size_t head = -at & 7;
        memcpy( d, s, head );
        d += head;
        s += head;
        n -= head;
        while ( n >= 8 ) {
            const size_t part = std::min( n & ~static_cast<size_t>( 7 ), sizeof line );
            memcpy( line, s, part );
            putCell( d, reinterpret_cast<const uint8_t *>( line ), 0, static_cast<int32_t>( part ), 1, 0 );
            d += part;
            s += part;
            n -= part;
        }
        __dmb();
    }
    memcpy( d, s, n );
}

/* ---- the battlefield ---- */
const fheroes2::Image * h2arenaSurface;

bool h2arenaBegin( fheroes2::Image & surface, const fheroes2::Image & ground )
{
    const int32_t w = surface.width();
    const int32_t h = surface.height();
    if ( h2composeOff || !surface.singleLayer() || w != 640 || h > 480 || ground.width() != w || ground.height() != h ) {
        h2arenaDrop();
        return false;
    }
    if ( h2arenaSurface != &surface ) {
        const int named = stableN;
        h2arenaDrop();
        stableN = named;
        arenaPx = surface.image();
        h2arenaSurface = &surface;
        memset( surfSig, 0, sizeof surfSig );
        showAll = frameAll = true;
    }
    else if ( recording ) {
        h2composeFlush(); /* begun twice and not shown */
    }
    arenaStarted = h2perfNow();
    h2composeScrolled = partial = false;
    oldGood = false; /* the map's cells */
    recording = true;
    target = &surface;
    cols = ( w + SIDE - 1 ) / SIDE;
    winX = winY = orgX = orgY = 0;
    winX2 = w;
    winY2 = h;
    scratchN = 0;
    again = false;
    forget();
    memset( sig, 0, sizeof sig );
    return h2composeBlit( ground, 0, 0, surface, 0, 0, w, h, false, true );
}

void h2arenaStable( const fheroes2::Image & image )
{
    for ( int i = 0; i < stableN; ++i )
        if ( stable[i] == &image )
            return;
    if ( stableN < static_cast<int>( sizeof stable / sizeof stable[0] ) )
        stable[stableN++] = &image;
}

void h2arenaGround()
{
    memset( surfSig, 0, sizeof surfSig );
}

void h2arenaDrop()
{
    if ( recording )
        h2composeFlush();
    recording = false;
    directAllowed = false;
    target = nullptr;
    stableN = 0;
    h2arenaSurface = nullptr;
}

/* this part of the surface is about to be drawn on past us, through its next image() */
static void direct( int32_t x, int32_t y, int32_t w, int32_t h )
{
    if ( recording )
        h2composeFlush();
    for ( int32_t r = y / SIDE; r <= ( y + h - 1 ) / SIDE; ++r ) {
        for ( int32_t c = x / SIDE; c <= ( x + w - 1 ) / SIDE; ++c ) {
            const int32_t i = r * ( ( winX2 + SIDE - 1 ) / SIDE ) + c;
            surfSig[i] = 0;
            setBit( toShow, i );
        }
    }
    directAllowed = true;
}

void h2arenaPart( int32_t x, int32_t y, int32_t w, int32_t h )
{
    direct( x, y, w, h );
}

void h2arenaTaken( const bool write )
{
    if ( directAllowed && write ) {
        directAllowed = false;
        return;
    }
    if ( recording )
        h2composeFlush();
    if ( write ) {
        memset( surfSig, 0, sizeof surfSig );
        showAll = true;
    }
}

bool h2arenaBlit( const fheroes2::Image & src, int32_t sx, int32_t sy, int32_t dx, int32_t dy, int32_t w, int32_t h, bool flip, bool copy )
{
    if ( !recording ) {
        direct( dx, dy, w, h );
        return false;
    }
    bool known = src._pg != 0;
    for ( int i = 0; i < stableN; ++i )
        known = known || stable[i] == &src;
    if ( !known ) {
        /* It may be gone, or be something else, by the time the cells are made: its pixels are
         * kept and stand for it in the signature. */
        const bool two = !copy && !src.singleLayer();
        const size_t size = static_cast<size_t>( w ) * h * ( two ? 2 : 1 );
        const size_t room = ( size + 7 ) & ~static_cast<size_t>( 7 );
        if ( ( flip && !two ) || room > sizeof scratch ) {
            direct( dx, dy, w, h );
            return false;
        }
        if ( room > sizeof scratch - scratchN ) {
            h2composeFlush();
            scratchN = 0;
        }
        uint8_t * to = scratch + scratchN;
        scratchN += room;
        const int32_t stride = src.width();
        const int32_t at = sy * stride + ( flip ? stride - sx - w : sx ); /* flipped: the row's first pixel is its last */
        const uint8_t * image = src.image() + at;
        for ( int32_t y = 0; y < h; ++y )
            memcpy( to + y * w, image + y * stride, w );
        if ( two ) {
            const uint8_t * transform = src.transform() + at;
            for ( int32_t y = 0; y < h; ++y )
                memcpy( to + ( h + y ) * w, transform + y * stride, w );
        }
        memset( to + size, 0, room - size );
        uint32_t id = mix( w, h );
        for ( size_t i = 0; i < room; i += 4 )
            id = mix( id, *reinterpret_cast<const uint32_t *>( to + i ) );
        write( { nullptr, static_cast<int16_t>( dx ), static_cast<int16_t>( dy ), 0, 0, static_cast<uint32_t>( w ), static_cast<uint32_t>( h ), flip, !two, true,
                 false, to },
               id, dx / SIDE, dy / SIDE, ( dx + w - 1 ) / SIDE, ( dy + h - 1 ) / SIDE );
        return true;
    }
    if ( h2composeBlit( src, sx, sy, *target, dx, dy, w, h, flip, copy ) )
        return true;
    direct( dx, dy, w, h );
    return false;
}

bool h2arenaFill( int32_t dx, int32_t dy, int32_t w, int32_t h, uint8_t colour )
{
    if ( !recording ) {
        direct( dx, dy, w, h );
        return false;
    }
    write( { nullptr, static_cast<int16_t>( dx ), static_cast<int16_t>( dy ), colour, 0, static_cast<uint32_t>( w ), static_cast<uint32_t>( h ), false, false, false,
             true, nullptr },
           0xF1110000u | colour, dx / SIDE, dy / SIDE, ( dx + w - 1 ) / SIDE, ( dy + h - 1 ) / SIDE );
    return true;
}

bool h2arenaShow( fheroes2::Image & display )
{
    if ( !h2arenaSurface || display.width() != winX2 || h2arenaSurface->width() != winX2 )
        return false;
    if ( recording )
        h2composeFlush();
    if ( showAll || shownTouched != h2displayTouched ) {
        h2copy( display.image(), arenaPx, static_cast<size_t>( winX2 ) * winY2 ); /* image(): one more touch */
        frameAll = true;
    }
    else {
        uint8_t * to = const_cast<uint8_t *>( static_cast<const fheroes2::Image &>( display ).image() );
        for ( int32_t i = 0; i < CELLS * CELLS; ++i ) {
            if ( !getBit( toShow, i ) )
                continue;
            const int32_t x = i % cols * SIDE;
            const int32_t y = i / cols * SIDE;
            const int32_t h = std::min<int32_t>( SIDE, winY2 - y );
            copyRows( px, SIDE, arenaPx + y * winX2 + x, winX2, SIDE, h );
            putCell( to + y * winX2 + x, px, SIDE, SIDE, h, winX2 );
            setBit( toFrame, i );
        }
        __dmb();
    }
    memset( toShow, 0, sizeof toShow );
    showAll = false;
    if ( recording )
        h2perfMap( arenaStarted );
    recording = false;
    shownTouched = h2displayTouched;
    return true;
}

void h2arenaOver( int32_t x, int32_t y, int32_t w, int32_t h )
{
    if ( !h2arenaSurface )
        return;
    const int32_t x2 = std::min( x + w, winX2 );
    const int32_t y2 = std::min( y + h, winY2 );
    for ( int32_t r = std::max<int32_t>( y, 0 ) / SIDE; r * SIDE < y2; ++r ) {
        for ( int32_t c = std::max<int32_t>( x, 0 ) / SIDE; c * SIDE < x2; ++c ) {
            setBit( toFrame, r * cols + c );
            setBit( toShow, r * cols + c );
        }
    }
}

void h2arenaCursor( int32_t x, int32_t y, int32_t w, int32_t h )
{
    cur[0] = x;
    cur[1] = y;
    cur[2] = w;
    cur[3] = h;
}

static void rows( uint8_t * frame, const uint8_t * px, int32_t x, int32_t y, int32_t w, int32_t h, const int32_t stride, const int32_t height )
{
    w = std::min( x + w, stride ) - std::max<int32_t>( x, 0 );
    h = std::min( y + h, height ) - std::max<int32_t>( y, 0 );
    x = std::max<int32_t>( x, 0 );
    y = std::max<int32_t>( y, 0 );
    if ( w > 0 )
        copyRows( frame + y * stride + x, stride, px + y * stride + x, stride, w, h );
}

bool h2arenaFrame( uint8_t * frame, const uint8_t * px, int32_t x, int32_t y, int32_t w, int32_t h, const int32_t stride, const int32_t height )
{
    bool done = false;
    if ( h2arenaSurface && x == 0 && y == 0 && w == stride && h == height && shownTouched == h2displayTouched ) {
        if ( !frameAll ) {
            for ( int32_t i = 0; i < CELLS * CELLS; ++i )
                if ( getBit( toFrame, i ) )
                    copyRows( frame + i / cols * SIDE * stride + i % cols * SIDE, stride, px + i / cols * SIDE * stride + i % cols * SIDE, stride, SIDE,
                              std::min<int32_t>( SIDE, winY2 - i / cols * SIDE ) );
            rows( frame, px, 0, winY2, stride, height - winY2, stride, height ); /* the status bar */
            rows( frame, px, curWas[0], curWas[1], curWas[2], curWas[3], stride, height );
            rows( frame, px, cur[0], cur[1], cur[2], cur[3], stride, height );
            done = true;
        }
        frameAll = false;
        memset( toFrame, 0, sizeof toFrame );
    }
    memcpy( curWas, cur, sizeof cur );
    return done;
}
