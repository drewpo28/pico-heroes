/*
 * pico-heroes - what the core needs, on the board: FatFs, the PSRAM heap, the clock.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../core/h3.h"
#include "../core/sound.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "hardware/regs/addressmap.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "screen.h"

namespace h3
{
    struct File
    {
        FIL f;
        DWORD pieces[128]; /* fast seek: without it a seek walks the FAT */
        bool used;
    };

    namespace
    {
        #ifndef H3_FILES
#define H3_FILES 7 /* the archives and the swap, a film, the sounds, the music */
#endif
        File files[H3_FILES] FRANK_PSRAM_BSS;

        /* A sprite starts and ends anywhere: read as it lies it is up to three commands to the
         * card, 1 ms each. Whole sectors into this and a copy are one. In SRAM: the SD driver
         * would go through a buffer of its own otherwise. */
        constexpr uint32_t BOUNCE = 8192;
        uint8_t bounce[BOUNCE] __attribute__( ( aligned( 8 ) ) );
    }

    File * fileOpen( const char * name, const uint32_t size )
    {
        File * f = nullptr;
        for ( File & i : files )
            if ( !i.used )
                f = &i;
        if ( !f ) {
            printf( "h3: %s: too many files are open\n", name );
            return nullptr;
        }
        memset( &f->f, 0, sizeof f->f );
        FRESULT r = f_open( &f->f, name, size ? FA_READ | FA_WRITE | FA_OPEN_ALWAYS : FA_READ );
        if ( r != FR_OK ) {
            printf( "h3: %s: FatFs %d\n", name, r );
            return nullptr;
        }
        if ( const uint32_t was = static_cast<uint32_t>( f_size( &f->f ) ); was < size ) { /* made once, at its full size: the fast seek's table needs that */
            r = f_lseek( &f->f, size );
            if ( r != FR_OK || f_tell( &f->f ) != size || f_sync( &f->f ) != FR_OK ) {
                printf( "h3: no room for %s\n", name );
                /* one that was there before stays as large as it was: the card is not to be filled up */
                if ( f_lseek( &f->f, was ) != FR_OK || f_truncate( &f->f ) != FR_OK || f_sync( &f->f ) != FR_OK || was < SWAP_BYTES ) {
                    f_close( &f->f );
                    return nullptr;
                }
            }
        }
        f->pieces[0] = sizeof f->pieces / sizeof f->pieces[0];
        f->f.cltbl = f->pieces;
        if ( f_lseek( &f->f, CREATE_LINKMAP ) != FR_OK ) {
            printf( "h3: %s is in too many pieces: slow seeks\n", name );
            f->f.cltbl = nullptr;
        }
        f->used = true;
        return f;
    }

    void fileClose( File * f )
    {
        f_close( &f->f );
        f->used = false;
    }

    uint32_t fileSize( File * f )
    {
        return static_cast<uint32_t>( f_size( &f->f ) );
    }

    /* FatFs remembers a failure of the card in the open file, and every read after it fails at once, though the card is well again.
     * true: it was the card, and the file can be asked once more */
    static bool fileHeals( File * const f )
    {
        const bool was = f->f.err;
        f->f.err = 0;
        return was;
    }

    uint32_t cardBytes;
    static bool fileReads( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        UINT done = 0;
        const uint32_t from = at & ~511u, skip = at - from;
        uint32_t span = ( skip + n + 511 ) & ~511u;
        if ( span <= BOUNCE ) {
            if ( from + span > f_size( &f->f ) )
                span = static_cast<uint32_t>( f_size( &f->f ) ) - from;
            if ( f_lseek( &f->f, from ) != FR_OK || f_read( &f->f, bounce, span, &done ) != FR_OK || done < skip + n )
                return false;
            memcpy( to, bounce + skip, n );
            return true;
        }
        if ( f_lseek( &f->f, at ) != FR_OK )
            return false;
        uint8_t * p = static_cast<uint8_t *>( to );
        for ( uint32_t left = n; left; ) {
            const uint32_t k = left < 262144 ? left : 262144;
            if ( f_read( &f->f, p, k, &done ) != FR_OK || done != k )
                return false;
            p += k;
            left -= k;
            alive();
        }
        return true;
    }
    bool fileRead( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        if ( !to && n ) { /* the card's CRC is counted from there: it looked like a card that fails */
            printf( "h3: %lu bytes at %lu to nowhere\n", static_cast<unsigned long>( n ), static_cast<unsigned long>( at ) );
            return false;
        }
        cardBytes += n;
        soundFeed(); /* a long row of reads would starve the music */
        screenCard( false );
        if ( fileReads( f, at, to, n ) )
            return true;
        if ( !fileHeals( f ) )
            return false;
        alive();
        const bool ok = fileReads( f, at, to, n );
        printf( "h3: the card failed: %lu bytes at %lu, once more: %s\n", static_cast<unsigned long>( n ), static_cast<unsigned long>( at ), ok ? "they are read" : "it failed again" );
        fileHeals( f ); /* what is asked next may be read */
        return ok;
    }

    bool fileStream( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        cardBytes += n;
        UINT done = 0;
        const bool ok = f_lseek( &f->f, at ) == FR_OK && f_read( &f->f, to, n, &done ) == FR_OK && done == n;
        if ( !ok )
            fileHeals( f );
        return ok;
    }

    bool fileWrite( File * f, const uint32_t at, const void * from, const uint32_t n )
    {
        if ( at + n > f_size( &f->f ) || f_lseek( &f->f, at ) != FR_OK )
            return false;
        screenCard( true );
        const uint8_t * p = static_cast<const uint8_t *>( from );
        UINT done = 0;
        for ( uint32_t left = n; left; ) {
            const uint32_t k = left < 65536 ? left : 65536;
            if ( f_write( &f->f, p, k, &done ) != FR_OK || done != k ) {
                fileHeals( f );
                return false;
            }
            p += k;
            left -= k;
            alive();
        }
        return true;
    }

    bool fileSync( File * f )
    {
        return f_sync( &f->f ) == FR_OK;
    }

    void * bigAlloc( const size_t n )
    {
        return frank_psram_malloc( n );
    }
    void * scratch( const size_t n )
    {
        return n <= BOUNCE ? bounce : nullptr;
    }
    void bigFree( void * p )
    {
        free( p );
    }
    uint64_t nowUs()
    {
        return time_us_64();
    }
    void bigPut( void * const to_, const void * const from_, size_t n )
    {
        uint8_t * to = static_cast<uint8_t *>( to_ );
        const uint8_t * from = static_cast<const uint8_t *>( from_ );
        /* a line of the cache is 8 bytes: only whole ones go past it */
        const size_t before = -reinterpret_cast<uintptr_t>( to ) & 7;
        if ( n < 32 || reinterpret_cast<uintptr_t>( to ) >> 24 != 0x11 || ( reinterpret_cast<uintptr_t>( from ) + before ) & 3 ) {
            memcpy( to, from, n );
            return;
        }
        memcpy( to, from, before );
        to += before, from += before, n -= before;
        /* what the cache has of it is forgotten first, or it would be seen, or written over the new */
        for ( volatile uint8_t *drop = to + ( XIP_MAINTENANCE_BASE - XIP_BASE ) + 2, *const end = drop + ( n & ~7u ); drop < end; drop += 8 )
            *drop = 0;
        __dmb();
        volatile uint32_t * out = reinterpret_cast<volatile uint32_t *>( to + ( XIP_NOCACHE_NOALLOC_BASE - XIP_BASE ) );
        const uint32_t * in = reinterpret_cast<const uint32_t *>( from );
        size_t k = n / 8;
        for ( ; k >= 4; k -= 4, out += 8, in += 8 ) {
            const uint32_t a = in[0], b = in[1], c = in[2], d = in[3], e = in[4], f = in[5], g = in[6], h = in[7];
            out[0] = a, out[1] = b, out[2] = c, out[3] = d, out[4] = e, out[5] = f, out[6] = g, out[7] = h;
        }
        for ( ; k; --k, out += 2, in += 2 )
            out[0] = in[0], out[1] = in[1];
        __dmb();
        memcpy( to + ( n & ~7u ), from + ( n & ~7u ), n & 7 );
    }
    void * bigPast( void * const p, const size_t n )
    {
        if ( reinterpret_cast<uintptr_t>( p ) >> 24 != 0x11 )
            return p;
        for ( volatile uint8_t *drop = static_cast<uint8_t *>( p ) + ( XIP_MAINTENANCE_BASE - XIP_BASE ) + 2, *const end = drop + n; drop < end; drop += 8 )
            *drop = 0;
        __dmb();
        return static_cast<uint8_t *>( p ) + ( XIP_NOCACHE_NOALLOC_BASE - XIP_BASE );
    }
    void nextFrame()
    {
        const uint32_t was = frank_video_frame_count(), from = time_us_32();
        while ( frank_video_frame_count() == was && time_us_32() - from < 40000 ) /* never for ever: some outputs may not count */
            tight_loop_contents();
    }
    void alive()
    {
        frank_crumb_tick();
        frank_watchdog_feed();
        soundFeed();
    }
}
