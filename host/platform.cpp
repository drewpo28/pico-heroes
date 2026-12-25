/*
 * pico-heroes3 - what the core needs, on the PC. Memory is counted, and can be given a limit.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <dirent.h>
#include <strings.h>

#include "platform.h"
#include "../src/heroes3/core/words.h"

size_t memoryNow, memoryPeak, memoryLimit = SIZE_MAX;

namespace h3
{
    struct File
    {
        FILE * f;
    };

    File * fileOpen( const char * name, const bool create )
    {
        FILE * f = fopen( name, create ? "r+b" : "rb" );
        if ( !f && create )
            f = fopen( name, "w+b" );
        if ( !f && !create ) { /* the card's file system does not tell cases apart */
            const std::string s = name;
            const size_t cut = s.rfind( '/' );
            if ( DIR * d = opendir( s.substr( 0, cut ).c_str() ) ) {
                while ( const dirent * e = readdir( d ) )
                    if ( !strcasecmp( e->d_name, s.c_str() + cut + 1 ) )
                        f = fopen( ( s.substr( 0, cut + 1 ) + e->d_name ).c_str(), "rb" );
                closedir( d );
            }
        }
        return f ? new File{ f } : nullptr;
    }
    void fileClose( File * f )
    {
        fclose( f->f );
        delete f;
    }
    uint32_t fileSize( File * f )
    {
        fseek( f->f, 0, SEEK_END );
        return static_cast<uint32_t>( ftell( f->f ) );
    }
    bool fileRead( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        return !fseek( f->f, at, SEEK_SET ) && fread( to, 1, n, f->f ) == n;
    }
    bool fileStream( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        return fileRead( f, at, to, n );
    }
    bool fileWrite( File * f, const uint32_t at, const void * from, const uint32_t n )
    {
        return !fseek( f->f, at, SEEK_SET ) && fwrite( from, 1, n, f->f ) == n;
    }

    bool fileSync( File * f )
    {
        return !fflush( f->f );
    }

    void * bigAlloc( const size_t n )
    {
        if ( memoryNow + n + 16 > memoryLimit )
            return nullptr;
        size_t * p = static_cast<size_t *>( malloc( n + 16 ) );
        *p = n + 16;
        memoryNow += n + 16;
        if ( memoryNow > memoryPeak )
            memoryPeak = memoryNow;
        return p + 2;
    }
    void * scratch( const size_t n )
    {
        static uint64_t memory[1024];
        return n <= sizeof memory ? memory : nullptr;
    }
    void bigFree( void * p )
    {
        if ( !p )
            return;
        size_t * q = static_cast<size_t *>( p ) - 2;
        memoryNow -= *q;
        free( q );
    }
    uint64_t nowUs()
    {
        return std::chrono::duration_cast<std::chrono::microseconds>( std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
    void alive() {}
}

size_t wordless()
{
    h3::wordsDrop();
    return memoryNow;
}
