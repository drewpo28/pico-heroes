/*
 * pico-heroes2 - small sprites kept in the flash: see h2store.h.
 *
 * The flash from STORE_AT to 64 KB before its end (a chip of 4 MB has no room for it): 128 KB of 16-byte entries (the first is the
 * header), then the sprites one after another, 16-byte aligned. Only appended to: the
 * entry goes in after its sprite is there and read back right, so a power cut costs the
 * sprite being written. When it is full the rest goes to the swap file as before.
 *
 * A block of 64 KB takes 0.3 s to erase, and the sound stands still in it (core 1 must not
 * read the PSRAM). So all that is not blank is erased at the start, once, with a notice;
 * in the game sprites are only written, about 1 ms each.
 *
 * Another firmware run on the board in between may write into the middle and leave the
 * entries (pico-heroes2 by itself has its store at 0x380000, over this one; the other way
 * round hw-confirmed 2026-12-23, DV). So the start looks at one sprite in every 64 KB and
 * begins the store anew when one is not what its entry says, and a sprite found is compared
 * whole before it is used.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "h2display.h"
#include "h2flash.h"
#include "h2pager.h"
#include "h2store.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/stdlib.h"

extern "C" const uint8_t __flash_binary_end[];

namespace
{
    constexpr uint32_t STORE_AT = 0x600000; /* HoMM2's image is below 0x400000 (../../ld), then HoMM4's and HoMM1's (../../../heroes4/ld, heroes1/ld) */
    constexpr uint32_t RESERVE = 65536; /* the flash's end: a Bluetooth stack's, settings, ... */
    constexpr uint32_t BLOCK = 65536;
    constexpr uint32_t INDEX = 2 * BLOCK;
    constexpr uint32_t ENTRIES = INDEX / 16;
    /* What a map and a battle write to the card: 6700 sprites, 22.5 MB; up to 2 KB 4500 of them,
     * 4.7 MB; up to 8 KB 6400, 11 MB. A small one costs as much time there as a big one. */
    constexpr uint32_t BIGGEST = 8192;
    constexpr uint32_t MAGIC = 0x53324834; /* another one when the layout changes */

    struct Entry
    {
        uint32_t h1;
        uint32_t h2;
        uint32_t at; /* from STORE_AT */
        uint32_t size;
    };

    const uint8_t * const base = reinterpret_cast<const uint8_t *>( XIP_BASE + STORE_AT );
    const Entry * const index_ = reinterpret_cast<const Entry *>( XIP_BASE + STORE_AT );
    H2_PSRAM_BSS uint16_t table[2 * ENTRIES]; /* open addressing, by h1; 0: free (entry 0 is the header) */
    uint32_t room; /* bytes from STORE_AT, by the chip on this board */
    bool on;
    uint32_t entries;
    uint32_t end;    /* the next sprite's place, from STORE_AT */
    uint32_t erased; /* blank from `end` up to here: after the start all, or up to a bad block */
    uint32_t foundN;
    uint32_t putN;
    uint32_t wrongN; /* not what their entries say */
    uint32_t eraseN;
    uint64_t putUs;

    bool blank( const uint32_t from, const uint32_t to )
    {
        const uint32_t * p = reinterpret_cast<const uint32_t *>( base + from );
        for ( uint32_t n = ( to - from ) / 4; n; --n )
            if ( *p++ != 0xFFFFFFFF )
                return false;
        return true;
    }

    bool eraseBlock( const uint32_t at )
    {
        if ( blank( at, at + BLOCK ) )
            return true;
        h2flashWrite( STORE_AT + at, nullptr, BLOCK );
        ++eraseN;
        return blank( at, at + BLOCK );
    }

    /* into blank flash; false: it did not take */
    bool program( uint32_t at, const uint8_t * px, uint32_t n )
    {
        uint8_t buf[1024] __attribute__( ( aligned( 4 ) ) );
        while ( n ) {
            const uint32_t page = at & ~( FLASH_PAGE_SIZE - 1 );
            const uint32_t skip = at - page;
            const uint32_t part = std::min<uint32_t>( n, sizeof buf - skip );
            const uint32_t whole = ( skip + part + FLASH_PAGE_SIZE - 1 ) & ~( FLASH_PAGE_SIZE - 1 );
            memset( buf, 0xFF, whole ); /* 1s leave the page's other bytes as they are */
            memcpy( buf + skip, px, part );
            h2flashWrite( STORE_AT + page, buf, whole );
            if ( memcmp( base + at, buf + skip, part ) )
                return false;
            at += part;
            px += part;
            n -= part;
        }
        return true;
    }

    void hash( const uint8_t * px, uint32_t n, uint32_t & h1, uint32_t & h2 )
    {
        uint32_t a = 0x9E3779B1u ^ n;
        uint32_t b = 0x85EBCA77u + n;
        for ( ; n >= 4; n -= 4, px += 4 ) {
            uint32_t v;
            __builtin_memcpy( &v, px, 4 );
            a = ( a ^ v ) * 0x9E3779B1u;
            a ^= a >> 15;
            b = ( ( b << 13 | b >> 19 ) + v ) * 0xC2B2AE3Du;
            b ^= b >> 16;
        }
        for ( ; n; --n, ++px ) {
            a = ( a ^ *px ) * 0x9E3779B1u;
            a ^= a >> 15;
            b = ( ( b << 13 | b >> 19 ) + *px ) * 0xC2B2AE3Du;
            b ^= b >> 16;
        }
        h1 = a;
        h2 = b;
    }

    void tableAdd( const uint32_t i )
    {
        uint32_t s = index_[i].h1 % ( 2 * ENTRIES );
        while ( table[s] )
            s = ( s + 1 ) % ( 2 * ENTRIES );
        table[s] = static_cast<uint16_t>( i );
    }

    uint8_t * find( const uint8_t * px, const uint32_t h1, const uint32_t h2, const uint32_t n )
    {
        for ( uint32_t s = h1 % ( 2 * ENTRIES ); table[s]; s = ( s + 1 ) % ( 2 * ENTRIES ) ) {
            const Entry & e = index_[table[s]];
            if ( e.h1 == h1 && e.h2 == h2 && e.size == n ) {
                if ( !memcmp( base + e.at, px, n ) )
                    return const_cast<uint8_t *>( base + e.at );
                ++wrongN; /* a good copy may have been put after it */
            }
        }
        return nullptr;
    }

    /* what is not blank from `erased` on; it ends early at a block that does not erase */
    void eraseRest( const uint32_t size )
    {
        uint32_t todo = 0, done = 0;
        for ( uint32_t at = erased; at < size; at += BLOCK )
            todo += !blank( at, at + BLOCK );
        const uint64_t t0 = time_us_64();
        for ( ; erased < size; erased += BLOCK ) {
            if ( blank( erased, erased + BLOCK ) )
                continue;
            char s[40];
            snprintf( s, sizeof s, "Preparing the flash: %u%%", static_cast<unsigned>( done++ * 100 / todo ) );
            h2displayNotice( s, "Once only. It takes up to half a minute." );
            if ( !eraseBlock( erased ) )
                break;
        }
        if ( todo ) {
            h2displayNotice( nullptr, nullptr );
            printf( "h2store: %u blocks erased in %u ms\n", static_cast<unsigned>( done ), static_cast<unsigned>( ( time_us_64() - t0 ) / 1000 ) );
        }
    }

    void off( const char * why )
    {
        printf( "h2store: off: %s\n", why );
        on = false;
    }

    /* an empty store; the sprites' blocks are erased when their turn comes */
    bool begin( const Entry & header )
    {
        for ( uint32_t at = 0; at < INDEX; at += BLOCK )
            if ( !eraseBlock( at ) ) {
                off( "it does not erase" );
                return false;
            }
        if ( !program( 0, reinterpret_cast<const uint8_t *>( &header ), sizeof header ) ) {
            off( "it does not take what is written" );
            return false;
        }
        return true;
    }

    bool intact( const Entry & e )
    {
        uint32_t h1, h2;
        hash( base + e.at, e.size, h1, h2 );
        return h1 == e.h1 && h2 == e.h2;
    }
}

void h2storeStart()
{
    const uint32_t flash = h2flashSize();
    room = flash >= STORE_AT + 2 * INDEX + RESERVE ? flash - RESERVE - STORE_AT : 0;
    const uint32_t size = room;
    if ( !room || reinterpret_cast<uintptr_t>( __flash_binary_end ) > reinterpret_cast<uintptr_t>( base ) ) {
        off( "no room in this flash" );
        return;
    }
    const Entry header = { MAGIC, INDEX, size, ~MAGIC };
    if ( memcmp( index_, &header, sizeof header ) && !begin( header ) )
        return;
    end = INDEX;
    uint32_t looked = 0; /* the last block with a sprite looked at */
    for ( entries = 1; entries < ENTRIES; ++entries ) {
        const Entry & e = index_[entries];
        if ( e.at == 0xFFFFFFFF && e.size == 0xFFFFFFFF && e.h1 == 0xFFFFFFFF && e.h2 == 0xFFFFFFFF )
            break;
        if ( e.at < end || e.at % 16 || !e.size || e.size > BIGGEST || e.at + e.size > size ) {
            /* cut short by a power cut: the sprites up to here are good, nothing goes in after it */
            printf( "h2store: entry %u is damaged\n", static_cast<unsigned>( entries ) );
            erased = 0;
            on = true;
            end = size;
            return;
        }
        if ( e.at / BLOCK != looked ) {
            looked = e.at / BLOCK;
            if ( !intact( e ) ) {
                printf( "h2store: overwritten at 0x%x by another firmware: begun anew\n", static_cast<unsigned>( STORE_AT + e.at ) );
                memset( table, 0, sizeof table );
                if ( !begin( header ) )
                    return;
                entries = 1;
                end = INDEX;
                break;
            }
        }
        tableAdd( entries );
        end = ( e.at + e.size + 15 ) & ~15u;
    }
    /* a sprite without its entry may lie after the last: its bytes are not blank */
    erased = ( end + BLOCK - 1 ) & ~( BLOCK - 1 );
    while ( end < erased && !blank( end, erased ) ) { /* nothing but that one sprite can be there */
        const uint32_t * p = reinterpret_cast<const uint32_t *>( base + erased );
        while ( p[-1] == 0xFFFFFFFF )
            --p;
        end = ( static_cast<uint32_t>( reinterpret_cast<const uint8_t *>( p ) - base ) + 15 ) & ~15u;
        break;
    }
    eraseRest( size );
    on = true;
    h2storeReport();
}

uint8_t * h2storeFind( const uint8_t * px, const uint32_t n )
{
    if ( !on || n > BIGGEST )
        return nullptr;
    uint32_t h1, h2;
    hash( px, n, h1, h2 );
    uint8_t * p = find( px, h1, h2, n );
    foundN += p != nullptr;
    return p;
}

uint8_t * h2storePut( const uint8_t * px, const uint32_t n )
{
    if ( !on || n > BIGGEST )
        return nullptr;
    uint32_t h1, h2;
    hash( px, n, h1, h2 );
    if ( uint8_t * p = find( px, h1, h2, n ) )
        return p;
    if ( entries >= ENTRIES || end + n > erased )
        return nullptr;
    const uint64_t t0 = time_us_64();
    const Entry e = { h1, h2, end, n };
    if ( !program( end, px, n ) || !program( entries * sizeof( Entry ), reinterpret_cast<const uint8_t *>( &e ), sizeof e ) ) {
        off( "it does not take what is written" );
        return nullptr;
    }
    tableAdd( entries++ );
    end = ( end + n + 15 ) & ~15u;
    ++putN;
    putUs += time_us_64() - t0;
    return const_cast<uint8_t *>( base + e.at );
}

bool h2storeOwns( const void * p )
{
    return static_cast<const uint8_t *>( p ) >= base && static_cast<const uint8_t *>( p ) < base + room;
}

void h2storeReport()
{
    printf( "h2store: %s, %u sprites, %u of %u KB; found %u, wrong %u, written %u in %u ms, %u blocks erased\n", on ? "on" : "off",
            static_cast<unsigned>( entries ? entries - 1 : 0 ), static_cast<unsigned>( end / 1024 ), static_cast<unsigned>( room / 1024 ),
            static_cast<unsigned>( foundN ), static_cast<unsigned>( wrongN ), static_cast<unsigned>( putN ), static_cast<unsigned>( putUs / 1000 ), static_cast<unsigned>( eraseN ) );
}
