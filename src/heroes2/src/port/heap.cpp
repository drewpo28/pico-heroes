/*
 * pico-heroes2 - the engine's heap and sprite cache on the chip: the PC bench's design
 * (host/h2mem.cpp, docs/plan.md) in one block of PSRAM, the evicted sprites in a swap
 * file on the card.
 *
 * - One block: the ordinary heap grows from the bottom, sprite pixels sit at the top,
 *   the boundary moves both ways. Sprites can be moved, so the top never fragments.
 * - Small objects (up to 128 bytes, and 512) come from 4 KB pages of one size.
 * - A registered sprite (h2pgRegister) may be evicted when room is wanted: written to
 *   /heroes2/swap.bin once (again only if it was written to), read back on h2pgTouch.
 *   Room is made EVICT_BATCH at a time, the longest unused first; the sprites are packed
 *   only when that is sure to make the room (hiFree), not at every allocation that fails.
 *   The last PIN sprites touched are never moved or evicted: a pointer from image()
 *   lives until the next image is touched.
 * - A small sprite goes to the flash instead (store.cpp), once and for good, and is used
 *   from there: found at h2pgRegister(), or written when it would be evicted. One that is
 *   drawn on comes back into the block.
 * - Before h2heapStart() (static constructors, the board's start) new is murr-sdk's
 *   malloc; delete tells the two apart by the address.
 * The swap file is made once (SWAP_BYTES), then read and written through FatFs's fast
 * seek. The card is read by the CPU (murr-sdk's SPI has no DMA), so straight into PSRAM.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "ff.h"
#include "frank/platform.h"
#include "h2display.h"
#include "h2heap.h"
#include "h2pager.h"
#include "h2sound.h"
#include "h2store.h"
#include "image.h"
#include "pico/stdlib.h"

namespace
{
    constexpr uint32_t PIN = 1;
    constexpr size_t EVICT_BATCH = 128u << 10;
    constexpr size_t PACK_MIN = 512u << 10; /* this much in holes among the sprites: pack them */
    constexpr uint32_t SWAP_BYTES = 96u << 20;
    constexpr const char * SWAP_NAME = "/heroes2/swap.bin";

    /* ---------- arena: boundary tags, best fit ---------- */
    struct Blk
    {
        uint32_t size; /* with the 8-byte header; bit 0 = used */
        uint32_t prev;
        Blk * nx;
        Blk * pv;
    };

    uint8_t * A;
    uint32_t AS;
    Blk fl;
    size_t live;
    size_t liveMax;
    uint8_t * bnd; /* heap below, sprite pixels above */
    size_t hiFree; /* free above bnd, as the last failed arenaAlloc( hi ) saw it */

    inline Blk * nextB( Blk * b )
    {
        return reinterpret_cast<Blk *>( reinterpret_cast<uint8_t *>( b ) + ( b->size & ~1u ) );
    }
    void fadd( Blk * b )
    {
        b->nx = fl.nx;
        b->pv = &fl;
        fl.nx->pv = b;
        fl.nx = b;
    }
    void frem( Blk * b )
    {
        b->nx->pv = b->pv;
        b->pv->nx = b->nx;
    }
    inline bool inArena( const void * p )
    {
        return A && static_cast<const uint8_t *>( p ) >= A && static_cast<const uint8_t *>( p ) < A + AS;
    }

    void * arenaAlloc( size_t n, bool hi, uint8_t * above = nullptr, bool any = false )
    {
        uint32_t need = static_cast<uint32_t>( ( n + 8 + 7 ) & ~7u );
        if ( need < 24 )
            need = 24;
        Blk * best = nullptr;
        hiFree = 0;
        for ( Blk * b = fl.nx; b != &fl; b = b->nx ) {
            const uint8_t * at = reinterpret_cast<uint8_t *>( b );
            if ( at + b->size > bnd )
                hiFree += at >= bnd ? b->size : static_cast<size_t>( at + b->size - bnd );
            if ( b->size < need )
                continue;
            const bool fits = hi ? at + b->size - need >= ( above ? above : bnd ) : ( any || at + need <= bnd );
            if ( fits && ( !best || ( hi ? b > best : b < best ) ) )
                best = b;
        }
        if ( !best )
            return nullptr;
        frem( best );
        if ( hi && best->size - need >= 32 ) { /* pixels are carved from the top end */
            const uint32_t rest = best->size - need;
            best->size = rest;
            fadd( best );
            Blk * r = nextB( best );
            r->size = need;
            r->prev = rest;
            nextB( r )->prev = need;
            best = r;
        }
        else if ( best->size - need >= 32 ) {
            const uint32_t rest = best->size - need;
            best->size = need;
            Blk * r = nextB( best );
            r->size = rest;
            r->prev = need;
            nextB( r )->prev = rest;
            fadd( r );
        }
        live += best->size;
        if ( live > liveMax )
            liveMax = live;
        best->size |= 1;
        return reinterpret_cast<uint8_t *>( best ) + 8;
    }

    void arenaFree( void * p )
    {
        Blk * b = reinterpret_cast<Blk *>( static_cast<uint8_t *>( p ) - 8 );
        if ( !( b->size & 1 ) )
            panic( "h2heap: double free at %p", p );
        b->size &= ~1u;
        live -= b->size;
        Blk * n = nextB( b );
        if ( !( n->size & 1 ) ) {
            frem( n );
            b->size += n->size;
        }
        if ( b->prev ) {
            Blk * q = reinterpret_cast<Blk *>( reinterpret_cast<uint8_t *>( b ) - b->prev );
            if ( !( q->size & 1 ) ) {
                frem( q );
                q->size += b->size;
                b = q;
            }
        }
        nextB( b )->prev = b->size;
        fadd( b );
    }

    /* ---------- the swap file ---------- */
    FIL swapFile;
    H2_PSRAM_BSS DWORD swapMap[256]; /* FatFs's cluster link map for fast seek */
    bool swapOk;
    uint32_t swapEnd;
    struct Extent
    {
        uint32_t off;
        uint32_t size;
    };
    H2_PSRAM_BSS Extent freeExt[1024]; /* the swap file's freed slots */
    uint32_t freeExtN;

    inline uint32_t swapSize( uint32_t n )
    {
        return ( n + 511 ) & ~511u;
    }

    uint32_t swapTake( uint32_t n )
    {
        const uint32_t sz = swapSize( n );
        for ( uint32_t i = 0; i < freeExtN; ++i ) {
            if ( freeExt[i].size >= sz ) {
                const uint32_t off = freeExt[i].off;
                freeExt[i].off += sz;
                freeExt[i].size -= sz;
                if ( !freeExt[i].size )
                    freeExt[i] = freeExt[--freeExtN];
                return off;
            }
        }
        if ( swapEnd + sz > SWAP_BYTES )
            panic( "h2heap: the swap file (%u MB) is full", static_cast<unsigned>( SWAP_BYTES >> 20 ) );
        const uint32_t off = swapEnd;
        swapEnd += sz;
        return off;
    }

    void swapGive( uint32_t off, uint32_t n )
    {
        if ( freeExtN < sizeof freeExt / sizeof freeExt[0] )
            freeExt[freeExtN++] = { off, swapSize( n ) };
    }

    uint64_t swapUs;

    void swapIo( uint32_t off, uint8_t * p, uint32_t n, bool write )
    {
        h2displayCard( write );
        const uint64_t t0 = time_us_64();
        UINT done = 0;
        FRESULT r = f_lseek( &swapFile, off );
        if ( r == FR_OK )
            r = write ? f_write( &swapFile, p, n, &done ) : f_read( &swapFile, p, n, &done );
        if ( r != FR_OK || done != n )
            panic( "h2heap: swap %s at %u, %u bytes: FatFs %d", write ? "write" : "read", static_cast<unsigned>( off ), static_cast<unsigned>( n ), r );
        swapUs += time_us_64() - t0;
    }

    /* Small sprites go out by the hundred, 2 ms each by itself: those whose places in the
     * file follow one another are written at once. Emptied before evictBatch() is over. */
    constexpr uint32_t PILE = 32u << 10;
    H2_PSRAM_BSS uint8_t pile[PILE] __attribute__( ( aligned( 4 ) ) );
    uint32_t pileAt;
    uint32_t pileN;

    void pileOut()
    {
        if ( pileN )
            swapIo( pileAt, pile, pileN, true );
        pileN = 0;
    }

    void swapWrite( const uint32_t off, uint8_t * p, const uint32_t n )
    {
        if ( pileN && ( pileAt + pileN != off || pileN + n > PILE ) )
            pileOut();
        if ( n > PILE ) {
            swapIo( off, p, n, true );
            return;
        }
        if ( !pileN )
            pileAt = off;
        memcpy( pile + pileN, p, n );
        pileN += n;
    }

    bool swapOpen()
    {
        FRESULT r = f_open( &swapFile, SWAP_NAME, FA_READ | FA_WRITE | FA_OPEN_ALWAYS );
        if ( r != FR_OK ) {
            printf( "h2heap: %s: FatFs %d\n", SWAP_NAME, r );
            return false;
        }
        if ( f_size( &swapFile ) < SWAP_BYTES ) {
            printf( "h2heap: making %s, %u MB (once)\n", SWAP_NAME, static_cast<unsigned>( SWAP_BYTES >> 20 ) );
            const uint64_t t0 = time_us_64();
            r = f_lseek( &swapFile, SWAP_BYTES );
            if ( r == FR_OK && f_tell( &swapFile ) != SWAP_BYTES )
                r = FR_DENIED; /* the card is full */
            if ( r == FR_OK )
                r = f_sync( &swapFile );
            if ( r != FR_OK ) {
                printf( "h2heap: no room for %s: FatFs %d\n", SWAP_NAME, r );
                f_close( &swapFile );
                return false;
            }
            printf( "h2heap: made in %lu ms\n", static_cast<unsigned long>( ( time_us_64() - t0 ) / 1000 ) );
        }
        swapMap[0] = sizeof swapMap / sizeof swapMap[0];
        swapFile.cltbl = swapMap;
        r = f_lseek( &swapFile, CREATE_LINKMAP );
        if ( r != FR_OK ) {
            printf( "h2heap: %s is in %lu pieces, more than fast seek's table holds: slow seeks\n", SWAP_NAME,
                    static_cast<unsigned long>( ( swapMap[0] - 1 ) / 2 ) );
            swapFile.cltbl = nullptr;
        }
        return true;
    }

    /* ---------- the sprite cache: its tables are malloc's, outside the arena ---------- */
    struct Ent
    {
        fheroes2::Image * img;
        uint32_t size;
        uint32_t tick;
        uint32_t disk; /* offset in the swap file + 1; 0: none */
        bool dirty;
        bool res; /* its pixels can be read: in the arena, or */
        bool rom; /* in the flash */
    };
    /* in chunks: a map registers 7000 sprites and more, and growing one block would want
     * the old and the new copy at once */
    constexpr uint32_t CHUNK = 1024;
    Ent * chunk[64];
    struct
    {
        Ent & operator[]( uint32_t i ) const
        {
            return chunk[i / CHUNK][i % CHUNK];
        }
    } E;
    uint32_t eN = 1;
    uint32_t eCap;
    uint32_t lastSlot;
    uint32_t freeHead; /* free slots, chained through .disk */
    uint32_t tickNow;
    size_t resBytes;
    size_t regBytes;
    uint32_t regCnt;
    uint64_t inB;
    uint64_t outB;
    uint32_t inN;
    uint32_t outN;
    uint32_t evN;
    uint32_t cmpN;
    uint32_t mvN;
    uint32_t strayN;
    uint64_t mvB;
    bool inAlloc;

    uint32_t romN; /* registered sprites that are in the flash */
    uint32_t backN; /* and those that came back from it to be drawn on */

    inline bool inBlock( const Ent & e )
    {
        return e.img && e.res && !e.rom;
    }

    size_t blkSz( size_t n )
    {
        const size_t v = ( n + 15 ) & ~7u;
        return v < 24 ? 24 : v;
    }
    inline bool pinned( const Ent & e )
    {
        return tickNow - e.tick <= PIN;
    }

    void die( size_t n );

    uint64_t * keys; /* evictBatch()'s and compact()'s list: what to sort by << 32 | slot */
    uint32_t keyCap;
    uint64_t packUs;

    void needKeys()
    {
        if ( keyCap >= eN )
            return;
        free( keys );
        keyCap = eCap;
        keys = static_cast<uint64_t *>( malloc( keyCap * sizeof( uint64_t ) ) );
        if ( !keys )
            panic( "h2heap: no memory for the sprite list (%u)", static_cast<unsigned>( keyCap ) );
    }

    void evict( Ent & e )
    {
        auto & d = e.img->h2data();
        if ( uint8_t * rom = h2storePut( d.get(), e.size ) ) {
            if ( e.disk )
                swapGive( e.disk - 1, e.size );
            e.disk = 0;
            e.dirty = false;
            e.rom = true;
            ++romN;
            resBytes -= blkSz( e.size );
            ++evN;
            arenaFree( d.release() );
            d.reset( rom );
            return;
        }
        if ( !e.disk ) {
            e.disk = swapTake( e.size ) + 1;
            e.dirty = true;
        }
        if ( e.dirty ) {
            /* whole sectors (the slot is): FatFs would read and rewrite a partial tail */
            swapWrite( e.disk - 1, d.get(), swapSize( e.size ) );
            outB += e.size;
            ++outN;
            e.dirty = false;
        }
        e.res = false;
        resBytes -= blkSz( e.size );
        ++evN;
        arenaFree( d.release() );
    }

    /* the longest unused sprites out, `want` bytes of them; 0: nothing left to evict */
    size_t evictBatch( size_t want )
    {
        if ( !swapOk )
            return 0;
        needKeys();
        uint32_t k = 0;
        for ( uint32_t i = 1; i < eN; ++i ) {
            const Ent & e = E[i];
            if ( inBlock( e ) && !pinned( e ) )
                keys[k++] = static_cast<uint64_t>( tickNow - e.tick ) << 32 | i;
        }
        std::make_heap( keys, keys + k );
        size_t freed = 0;
        while ( k && freed < want ) {
            Ent & e = E[static_cast<uint32_t>( keys[0] )];
            std::pop_heap( keys, keys + k-- );
            freed += blkSz( e.size );
            evict( e );
        }
        pileOut();
        return freed;
    }

    bool moveUp( Ent & e )
    {
        auto & d = e.img->h2data();
        uint8_t * o = d.get();
        uint8_t * q = static_cast<uint8_t *>( arenaAlloc( e.size, true, o + e.size ) );
        if ( !q )
            return false;
        memcpy( q, o, e.size );
        d.release();
        arenaFree( o );
        d.reset( q );
        ++mvN;
        mvB += e.size;
        return true;
    }

    /* the sprite's block to the far end of the hole right above it */
    void slideUp( Ent & e )
    {
        auto & d = e.img->h2data();
        Blk * b = reinterpret_cast<Blk *>( d.get() - 8 );
        Blk * hole = nextB( b );
        if ( hole->size & 1 )
            return;
        frem( hole );
        const uint32_t sz = b->size & ~1u;
        uint32_t gap = hole->size;
        const uint32_t before = b->prev;

        uint8_t * to = reinterpret_cast<uint8_t *>( b ) + gap;
        if ( gap >= sz ) {
            memcpy( to + 8, d.get(), sz - 8 );
        }
        else { /* they overlap: from the end, a word at a time (all is 8-aligned) */
            const uint32_t * f = reinterpret_cast<const uint32_t *>( reinterpret_cast<uint8_t *>( b ) + sz );
            uint32_t * t = reinterpret_cast<uint32_t *>( to + sz );
            for ( uint32_t n = ( sz - 8 ) / 4; n; --n )
                *--t = *--f;
        }
        d.release();
        d.reset( to + 8 );

        Blk * r = b;
        if ( before ) {
            Blk * q = reinterpret_cast<Blk *>( reinterpret_cast<uint8_t *>( b ) - before );
            if ( !( q->size & 1 ) ) {
                frem( q );
                gap += q->size;
                r = q;
            }
        }
        r->size = gap; /* r->prev stays */
        fadd( r );
        Blk * nb = reinterpret_cast<Blk *>( to );
        nb->size = sz | 1;
        nb->prev = gap;
        nextB( nb )->prev = sz;
        ++mvN;
        mvB += sz;
    }

    void compact() /* slide the sprites to the top, drop the boundary to the end of the heap part */
    {
        const uint64_t t0 = time_us_64();
        ++cmpN;
        needKeys();
        uint32_t k = 0;
        for ( uint32_t i = 1; i < eN; ++i )
            if ( inBlock( E[i] ) )
                keys[k++] = static_cast<uint64_t>( E[i].img->h2data().get() - A ) << 32 | i;
        std::sort( keys, keys + k );
        for ( uint32_t i = k; i-- > 0; ) {
            Ent & e = E[static_cast<uint32_t>( keys[i] )];
            if ( !pinned( e ) )
                slideUp( e );
        }
        /* down from the end while the blocks are sprites (their order is the same) or free */
        Blk * b = reinterpret_cast<Blk *>( A + AS - 16 );
        while ( b->prev ) {
            Blk * q = reinterpret_cast<Blk *>( reinterpret_cast<uint8_t *>( b ) - b->prev );
            if ( q->size & 1 ) {
                if ( !k || E[static_cast<uint32_t>( keys[k - 1] )].img->h2data().get() != reinterpret_cast<uint8_t *>( q ) + 8 )
                    break;
                --k;
            }
            b = q;
        }
        bnd = reinterpret_cast<uint8_t *>( b );
        packUs += time_us_64() - t0;
    }

    void * loAlloc( size_t n )
    {
        void * p = arenaAlloc( n, false );
        while ( !p ) { /* raise the boundary: the lowest hole that fits below every movable sprite */
            uint32_t low = 0;
            for ( uint32_t i = 1; i < eN; ++i )
                if ( inBlock( E[i] ) && !pinned( E[i] ) && ( !low || E[i].img->h2data().get() < E[low].img->h2data().get() ) )
                    low = i;
            uint8_t * lim = low ? E[low].img->h2data().get() : A + AS;
            p = arenaAlloc( n, false, nullptr, true );
            if ( p && static_cast<uint8_t *>( p ) < lim ) {
                uint8_t * e = reinterpret_cast<uint8_t *>( nextB( reinterpret_cast<Blk *>( static_cast<uint8_t *>( p ) - 8 ) ) );
                if ( e > bnd )
                    bnd = e;
                break;
            }
            if ( p ) {
                arenaFree( p );
                p = nullptr;
            }
            if ( !low )
                die( n );
            if ( !moveUp( E[low] ) && !evictBatch( std::max( n, EVICT_BATCH ) ) )
                die( n );
        }
        return p;
    }

    /* small objects: 4K pages of one size class, cut from 36K chunks; no per-block header */
    uint8_t * pgCls;
    /* up to 128 bytes, and 512: a std::deque's block, which the map's drawing takes by the hundred */
    void * smFree[65];
    inline bool smallSize( size_t n )
    {
        return n <= 128 || ( n > 504 && n <= 512 );
    }
    uint8_t * smPg;
    uint8_t * smEnd;
    size_t smPages;

    inline bool isSmall( const void * p )
    {
        return pgCls && inArena( p ) && pgCls[static_cast<uint32_t>( static_cast<const uint8_t *>( p ) - A ) >> 12];
    }

    void * smAlloc( size_t n )
    {
        const uint32_t c = n ? static_cast<uint32_t>( ( n + 7 ) >> 3 ) : 1;
        if ( !smFree[c] ) {
            if ( smPg == smEnd ) {
                uint8_t * q = static_cast<uint8_t *>( loAlloc( 36864 - 8 ) );
                smPg = A + ( ( ( q - A ) + 4095 ) & ~4095u );
                smEnd = A + ( ( ( q - A ) + 36856 ) & ~4095u );
            }
            pgCls[( smPg - A ) >> 12] = static_cast<uint8_t>( c );
            ++smPages;
            for ( uint32_t o = 0; o + c * 8 <= 4096; o += c * 8 ) {
                *reinterpret_cast<void **>( smPg + o ) = smFree[c];
                smFree[c] = smPg + o;
            }
            smPg += 4096;
        }
        void * r = smFree[c];
        smFree[c] = *static_cast<void **>( r );
        return r;
    }

    void smRelease( void * p )
    {
        const uint32_t c = pgCls[static_cast<uint32_t>( static_cast<uint8_t *>( p ) - A ) >> 12];
        *static_cast<void **>( p ) = smFree[c];
        smFree[c] = p;
    }

    void * hiAlloc( size_t n )
    {
        void * p;
        bool packed = false;
        while ( !( p = arenaAlloc( n, true ) ) ) {
            if ( !packed && hiFree >= std::max( n + 65536, PACK_MIN ) ) {
                compact();
                packed = true;
                continue;
            }
            if ( evictBatch( std::max( n + 65536, EVICT_BATCH ) ) ) {
                packed = false;
                continue;
            }
            compact(); /* nothing left to evict */
            if ( ( p = arenaAlloc( n, true ) ) )
                break;
            if ( ( p = arenaAlloc( n, false, nullptr, true ) ) ) {
                ++strayN;
                break;
            }
            die( n );
        }
        return p;
    }

    void * xalloc( size_t n, bool hi )
    {
        if ( !A ) { /* before h2heapStart(): murr-sdk's malloc */
            void * p = malloc( n ? n : 1 );
            if ( !p )
                panic( "h2heap: %u bytes before the heap started", static_cast<unsigned>( n ) );
            return p;
        }
        if ( inAlloc )
            panic( "h2heap: allocation from inside the allocator" );
        inAlloc = true;
        void * p = hi ? hiAlloc( n ) : smallSize( n ) ? smAlloc( n ) : loAlloc( n );
        inAlloc = false;
        return p;
    }

    void xfree( void * p )
    {
        if ( !p )
            return;
        if ( !inArena( p ) ) {
            if ( !h2storeOwns( p ) )
                free( p );
            return;
        }
        if ( isSmall( p ) ) {
            smRelease( p );
            return;
        }
        h2soundFreed( p ); /* core 1 may be playing it */
        arenaFree( p );
    }

    void die( size_t n )
    {
        printf( "\nh2heap: OUT OF MEMORY: %u bytes wanted\n", static_cast<unsigned>( n ) );
        h2heapReport();
        panic( "h2heap: out of memory" );
    }
}

void * operator new( size_t n )
{
    return xalloc( n, false );
}
void * operator new[]( size_t n )
{
    return xalloc( n, false );
}
void * operator new( size_t n, const std::nothrow_t & ) noexcept
{
    return xalloc( n, false );
}
void * operator new[]( size_t n, const std::nothrow_t & ) noexcept
{
    return xalloc( n, false );
}
void operator delete( void * p ) noexcept
{
    xfree( p );
}
void operator delete[]( void * p ) noexcept
{
    xfree( p );
}
void operator delete( void * p, size_t ) noexcept
{
    xfree( p );
}
void operator delete[]( void * p, size_t ) noexcept
{
    xfree( p );
}

/* libsmacker's malloc, calloc and free (CMakeLists.txt renames them in smacker.c):
 * its buffers are the engine's, so the sprite cache makes room for them */
extern "C" {
void * h2_c_malloc( size_t n )
{
    return xalloc( n, false );
}
void * h2_c_calloc( size_t k, size_t n )
{
    void * p = xalloc( k * n, false );
    memset( p, 0, k * n );
    return p;
}
void h2_c_free( void * p )
{
    xfree( p );
}
}

bool h2heapStart( size_t keep )
{
    const size_t have = frank_psram_free();
    if ( have < keep + ( 1u << 20 ) ) {
        printf( "h2heap: %u KB of PSRAM, not enough\n", static_cast<unsigned>( have / 1024 ) );
        return false;
    }
    uint32_t size = static_cast<uint32_t>( ( have - keep ) & ~4095u );
    uint8_t * block = nullptr;
    while ( size > ( 1u << 20 ) && !( block = static_cast<uint8_t *>( frank_psram_malloc( size ) ) ) )
        size -= 64 * 1024; /* dlmalloc's own headers */
    if ( !block )
        return false;
    pgCls = static_cast<uint8_t *>( calloc( ( size >> 12 ) + 1, 1 ) );
    if ( !pgCls )
        return false;

    fl.nx = fl.pv = &fl;
    Blk * b = reinterpret_cast<Blk *>( block );
    b->size = size - 16;
    b->prev = 0;
    fadd( b );
    Blk * end = nextB( b );
    end->size = 1;
    end->prev = b->size;
    bnd = block;
    AS = size;
    A = block; /* from here on new is the arena's */

    swapOk = swapOpen();
    h2storeStart();
    printf( "h2heap: %u KB in PSRAM at %p; swap %s; PSRAM left %u KB, SRAM %u KB\n", static_cast<unsigned>( AS / 1024 ), A,
            swapOk ? "on" : "OFF (nothing can be evicted)", static_cast<unsigned>( frank_psram_free() / 1024 ),
            static_cast<unsigned>( frank_sram_free() / 1024 ) );
    return true;
}

void h2heapReport()
{
    printf( "h2heap: live %u KB (peak %u) of %u, sprites resident %u KB, registered %u (%u KB)\n", static_cast<unsigned>( live / 1024 ),
            static_cast<unsigned>( liveMax / 1024 ), static_cast<unsigned>( AS / 1024 ), static_cast<unsigned>( resBytes / 1024 ),
            static_cast<unsigned>( regCnt ), static_cast<unsigned>( regBytes / 1024 ) );
    printf( "h2heap: evicted %u (%u written, %u KB), read back %u (%u KB), swap %u KB used, %u ms in card I/O\n", static_cast<unsigned>( evN ),
            static_cast<unsigned>( outN ), static_cast<unsigned>( outB / 1024 ), static_cast<unsigned>( inN ), static_cast<unsigned>( inB / 1024 ),
            static_cast<unsigned>( swapEnd / 1024 ), static_cast<unsigned>( swapUs / 1000 ) );
    printf( "h2heap: compactions %u (%u ms), moves %u (%u KB), stray %u, small pages %u\n", static_cast<unsigned>( cmpN ), static_cast<unsigned>( packUs / 1000 ), static_cast<unsigned>( mvN ),
            static_cast<unsigned>( mvB / 1024 ), static_cast<unsigned>( strayN ), static_cast<unsigned>( smPages ) );
    printf( "h2heap: %u sprites in the flash, %u came back to be drawn on\n", static_cast<unsigned>( romN ), static_cast<unsigned>( backN ) );
    h2storeReport();
    printf( "h2heap: malloc's PSRAM %u KB free, SRAM %u KB free; core 1's stack %u bytes\n", static_cast<unsigned>( frank_psram_free() / 1024 ),
            static_cast<unsigned>( frank_sram_free() / 1024 ), frank_core1_stack_used() );
}

void h2heapGetStats( h2heapStats & st )
{
    st.liveKB = static_cast<uint32_t>( live / 1024 );
    st.totalKB = AS / 1024;
    st.swapUs = swapUs;
    st.swapBytes = static_cast<uint64_t>( inB ) + outB;
    st.readBack = inN;
    st.written = outN;
    st.packs = cmpN;
    st.packUs = packUs;
    st.sprites = regCnt;
    st.residentKB = static_cast<uint32_t>( resBytes / 1024 );
}

/* ---------- h2pager.h ---------- */
void h2pgRegister( fheroes2::Image & img )
{
    if ( !A || img._pg || img.empty() )
        return;
    const uint32_t sz = static_cast<uint32_t>( img.width() * img.height() * ( img.singleLayer() ? 1 : 2 ) );
    if ( sz < 64 )
        return;
    bool rom;
    {
        auto & d = img.h2data();
        uint8_t * q = h2storeFind( d.get(), sz );
        rom = q != nullptr;
        if ( !rom ) {
            q = static_cast<uint8_t *>( xalloc( sz, true ) );
            memcpy( q, d.get(), sz );
        }
        d.reset( q ); /* the old pixels go through delete[] */
    }
    uint32_t s;
    if ( freeHead ) {
        s = freeHead;
        freeHead = E[s].disk;
    }
    else {
        if ( eN >= eCap ) {
            Ent * c = eCap / CHUNK < sizeof chunk / sizeof chunk[0] ? static_cast<Ent *>( malloc( CHUNK * sizeof( Ent ) ) ) : nullptr;
            if ( !c )
                panic( "h2heap: no memory for the sprite table (%u entries)", static_cast<unsigned>( eCap + CHUNK ) );
            chunk[eCap / CHUNK] = c;
            eCap += CHUNK;
        }
        s = eN++;
    }
    E[s] = { &img, sz, ++tickNow, 0, !rom, true, rom };
    img._pg = s;
    if ( rom )
        ++romN;
    else
        resBytes += blkSz( sz );
    regBytes += sz;
    ++regCnt;
}

void h2pgDrop( uint32_t & slot )
{
    Ent & e = E[slot];
    if ( e.rom )
        --romN;
    else if ( e.res )
        resBytes -= blkSz( e.size );
    if ( e.disk )
        swapGive( e.disk - 1, e.size );
    regBytes -= e.size;
    --regCnt;
    e.img = nullptr;
    e.disk = freeHead;
    freeHead = slot;
    if ( lastSlot == slot )
        lastSlot = 0;
    slot = 0;
}

void h2pgMoved( uint32_t slot, fheroes2::Image * now )
{
    if ( slot )
        E[slot].img = now;
}

void h2pgTouch( uint32_t s, bool write )
{
    if ( s != lastSlot ) {
        E[s].tick = ++tickNow;
        lastSlot = s;
    }
    if ( !E[s].res ) {
        const uint32_t sz = E[s].size;
        uint8_t * p = static_cast<uint8_t *>( xalloc( sz, true ) );
        swapIo( E[s].disk - 1, p, sz, false );
        E[s].img->h2data().reset( p );
        E[s].res = true;
        resBytes += blkSz( sz );
        ++inN;
        inB += sz;
    }
    if ( write ) {
        if ( E[s].rom ) {
            const uint32_t sz = E[s].size;
            uint8_t * p = static_cast<uint8_t *>( xalloc( sz, true ) );
            auto & d = E[s].img->h2data();
            memcpy( p, d.get(), sz );
            d.reset( p );
            E[s].rom = false;
            --romN;
            ++backN;
            resBytes += blkSz( sz );
        }
        E[s].dirty = true;
    }
}
