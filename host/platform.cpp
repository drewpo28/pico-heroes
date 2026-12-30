/*
 * pico-heroes - what the core needs, on the PC. Memory is counted, and can be given a limit.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <dirent.h>
#include <unistd.h>
#include <strings.h>

#include "platform.h"
#include "../src/heroes3/core/words.h"

size_t memoryNow, memoryPeak, memoryLimit = SIZE_MAX;

/* the board's heap: its allocator, over as much as the board has behind .psram_bss */
extern "C" {
void * create_mspace_with_base( void * base, size_t capacity, int locked );
void * mspace_malloc( void * space, size_t bytes );
void mspace_free( void * space, void * p );
}
namespace
{
    constexpr size_t HEAP = 7512 * 1024; /* the boot log's "heap: ... PSRAM 0/7512 KB" */
    constexpr size_t SOUND = 432 * 1024; /* what soundOpen() keeps there: the store, the music's ring, the list */
    void * heap;
    uint8_t * heapAt;
}

void memoryBoard()
{
    if ( const char * const kb = getenv( "H3_PLAIN" ) ) { /* the PC's own allocator, for the sanitizers: only so much of it */
        memoryLimit = strtoul( kb, nullptr, 10 ) * 1024;
        return;
    }
    const char * const less = getenv( "H3_LESS" ); /* so many KB are taken: what does it do then? */
    heapAt = static_cast<uint8_t *>( malloc( HEAP ) );
    heap = create_mspace_with_base( heapAt, HEAP, 0 );
    const size_t other = SOUND + ( less ? strtoul( less, nullptr, 10 ) * 1024 : 0 );
    mspace_malloc( heap, other );
    memoryLimit = HEAP - other;
}

size_t memoryBlock()
{
    if ( !heap )
        return SIZE_MAX;
    size_t lo = 0, hi = HEAP;
    while ( hi - lo > 1024 ) {
        const size_t mid = ( lo + hi ) / 2;
        void * const p = mspace_malloc( heap, mid );
        if ( p )
            mspace_free( heap, p );
        ( p ? lo : hi ) = mid;
    }
    return lo;
}

namespace h3
{
    struct File
    {
        FILE * f;
    };

    File * fileOpen( const char * name, const uint32_t size )
    {
        FILE * f = fopen( name, size ? "r+b" : "rb" );
        if ( !f && size )
            f = fopen( name, "w+b" );
        if ( f && size && ( fseek( f, 0, SEEK_END ) || ( ftell( f ) < static_cast<long>( size ) && ftruncate( fileno( f ), size ) ) ) ) {
            fclose( f );
            f = nullptr;
        }
        if ( !f && !size ) { /* the card's file system does not tell cases apart */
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
    int spoil = 0; /* for tests: of so many bytes one is another */
    bool fileStream( File * f, const uint32_t at, void * to, const uint32_t n )
    {
        if ( !fileRead( f, at, to, n ) )
            return false;
        for ( uint32_t i = spoil ? static_cast<uint32_t>( rand() ) % spoil : n; i < n; i += 1 + static_cast<uint32_t>( rand() ) % spoil )
            static_cast<uint8_t *>( to )[i] = static_cast<uint8_t>( rand() );
        return true;
    }
    bool fileWrite( File * f, const uint32_t at, const void * from, const uint32_t n )
    {
        return at + n <= fileSize( f ) && !fseek( f->f, at, SEEK_SET ) && fwrite( from, 1, n, f->f ) == n; /* as on the board */
    }

    bool fileSync( File * f )
    {
        return !fflush( f->f );
    }

    void * bigAlloc( const size_t n )
    {
        if ( memoryNow + n + 16 > memoryLimit )
            return nullptr;
        size_t * p = static_cast<size_t *>( heap ? mspace_malloc( heap, n + 16 ) : malloc( n + 16 ) );
        if ( !p )
            return nullptr;
        *p = n + 16;
        memoryNow += n + 16;
        if ( memoryNow > memoryPeak )
            memoryPeak = memoryNow;
        return p + 2;
    }
    void * bigPast( void * const p, size_t )
    {
        return p;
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
        if ( heap && reinterpret_cast<uint8_t *>( q ) >= heapAt && reinterpret_cast<uint8_t *>( q ) < heapAt + HEAP )
            mspace_free( heap, q );
        else
            free( q );
    }
    uint64_t nowUs()
    {
        return std::chrono::duration_cast<std::chrono::microseconds>( std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
    void bigPut( void * const to, const void * const from, const size_t n )
    {
        memcpy( to, from, n );
    }
    void nextFrame() {}
    void alive() {}
}

size_t wordless()
{
    h3::wordsDrop();
    return memoryNow;
}
