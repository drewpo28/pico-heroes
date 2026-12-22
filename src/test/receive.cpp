/*
 * pico-heroes3 - files from the PC to the card through the debug probe (tools/put.py). The
 * screen's memory is the buffer, in two halves. What is on the card already is left alone.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>

#include "../core/h3.h"
#include "frank/storage.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "receive.h"
#include "screen.h"
#include "zlib.h"

extern "C" {
/* state: 1 the PC has a file, 2 taking it, 3 done, 4 it is there already, 5 error */
volatile struct
{
    uint32_t state, seq, ack, len[2], crc, error;
    char name[232];
} h3put;
}

namespace
{
    constexpr uint32_t HALF = 131072;

    uint32_t take( const char * name )
    {
        static FIL f;
        char part[240];
        snprintf( part, sizeof part, "%s.part", name );
        for ( char * p = strchr( part + 1, '/' ); p; p = strchr( p + 1, '/' ) ) {
            *p = 0;
            f_mkdir( part );
            *p = '/';
        }
        if ( f_stat( name, nullptr ) == FR_OK )
            return 4;
        FRESULT r = f_open( &f, part, FA_CREATE_ALWAYS | FA_WRITE | FA_READ );
        h3put.error = r;
        if ( r != FR_OK )
            return 5;
        h3put.state = 2;
        uint64_t heard = time_us_64();
        bool ok = true;
        for ( ;; ) {
            h3::alive();
            if ( h3put.ack == h3put.seq ) {
                if ( time_us_64() - heard > 20000000 ) {
                    h3put.error = 100;
                    ok = false;
                    break;
                }
                continue;
            }
            __dmb();
            const uint32_t half = h3put.ack & 1, n = h3put.len[half];
            if ( !n )
                break;
            UINT done = 0;
            r = f_write( &f, h3screen + half * HALF, n <= HALF ? n : 0, &done );
            if ( r != FR_OK || done != n ) {
                h3put.error = r != FR_OK ? r : 101; /* 101: the card is full */
                ok = false;
                break;
            }
            h3put.ack = h3put.ack + 1;
            heard = time_us_64();
        }
        uint32_t crc = 0;
        ok = ok && f_sync( &f ) == FR_OK && f_lseek( &f, 0 ) == FR_OK;
        for ( UINT done = HALF; ok && done == HALF; ) { /* what the card really has */
            h3::alive();
            ok = f_read( &f, h3screen, HALF, &done ) == FR_OK;
            crc = crc32( crc, h3screen, done );
        }
        h3put.crc = crc;
        ok = f_close( &f ) == FR_OK && ok;
        if ( ok )
            ok = f_rename( part, name ) == FR_OK;
        else
            f_unlink( part );
        return ok ? 3 : 5;
    }
}

bool receive()
{
    if ( h3put.state != 1 )
        return false;
    char name[232];
    for ( size_t i = 0; i < sizeof name; ++i )
        name[i] = h3put.name[i];
    name[sizeof name - 1] = 0;
    const uint32_t s = take( name );
    printf( "h3: %s: %s\n", name, s == 3 ? "taken" : s == 4 ? "there already" : "FAILED" );
    __dmb();
    h3put.state = s;
    return true;
}
