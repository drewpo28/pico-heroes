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
        if ( !f )
            return nullptr;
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

    bool fileRead( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        soundFeed(); /* a long row of reads would starve the music */
        screenCard( false );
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

    bool fileStream( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        UINT done = 0;
        return f_lseek( &f->f, at ) == FR_OK && f_read( &f->f, to, n, &done ) == FR_OK && done == n;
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
            if ( f_write( &f->f, p, k, &done ) != FR_OK || done != k )
                return false;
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
    void alive()
    {
        frank_crumb_tick();
        frank_watchdog_feed();
        soundFeed();
    }
}
