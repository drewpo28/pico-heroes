/*
 * pico-heroes2 - the clocks, see h2speed.h.
 *
 * The board starts at the firmware's own clocks (murr-sdk, before main()); the chosen ones
 * are set here, before core 1, the picture and the card take theirs from clk_sys. Then the
 * flash is read and the PSRAM written and read at them, from code in SRAM: when something
 * comes back wrong, the firmware's clocks are set again. The processor's three clocks are
 * those with a whole or a half step to the picture's 252 MHz.
 *
 * The record is one flash page, written once per choice; "tried" and "kept" are words of it
 * programmed to 0 later, which needs no erase. A trial that hangs, shows no picture or is
 * not confirmed leaves "tried" without "kept", and the next start takes the ones before.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2speed.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "frank/clocks.h"
#include "frank/flash.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "h2flash.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/watchdog.h"
#include "hardware/vreg.h"
#include "hardware/xip_cache.h"
#include "pico/stdlib.h"

#ifndef FRANK_FLASH_RXDELAY
#define FRANK_FLASH_RXDELAY -1
#endif

namespace
{
    /* one of the first sectors after the sprite store (place()); the last ones may be other
     * firmware's (a Bluetooth stack keeps its pairings there) and are not touched */
    constexpr uint32_t FIRST = 0xFF0000;
    constexpr uint32_t SECTORS = 12;
    uint32_t at = FIRST;
    constexpr uint32_t MAGIC = 0x53504432;
    constexpr uint32_t UNSET = 0xFFFFFFFF;

    struct Record
    {
        uint32_t magic;
        h2speed speed;
        h2speed before;
        uint32_t check;
        uint32_t tried;
        uint32_t kept;
    };
    static_assert( sizeof( h2speed ) == 4 && sizeof( Record ) == 24 );

    const Record * record = reinterpret_cast<const Record *>( XIP_BASE + FIRST );

    struct Cpu
    {
        uint16_t mhz;
        uint8_t vreg;
        uint8_t dividers[4]; /* the flash's and the PSRAM's, up to 126 MHz; both are good for 133 */
    };
    const Cpu cpus[3] = { { 252, VREG_VOLTAGE_1_30, { 4, 3, 2, 0 } }, { 378, VREG_VOLTAGE_1_50, { 6, 5, 4, 3 } }, { 504, VREG_VOLTAGE_1_65, { 8, 6, 5, 4 } } };

    h2speed now;
    bool trial;
    bool wentBack;

    /* where the record is, or where it can be: what was in the flash before this firmware may have
     * left something there. No blank sector: the first one, as the sprite store takes all below it */
    void place()
    {
        if ( !h2speedCanKeep() )
            return;
        const auto wordsOf = []( const uint32_t i ) { return reinterpret_cast<const uint32_t *>( XIP_BASE + FIRST + i * FLASH_SECTOR_SIZE ); };
        uint32_t to = SECTORS;
        for ( uint32_t i = 0; i < SECTORS && to == SECTORS; ++i )
            if ( wordsOf( i )[0] == MAGIC )
                to = i;
        for ( uint32_t i = 0; i < SECTORS && to == SECTORS; ++i ) {
            const uint32_t * p = wordsOf( i );
            uint32_t k = 0;
            while ( k < FLASH_SECTOR_SIZE / 4 && p[k] == UNSET )
                ++k;
            if ( k == FLASH_SECTOR_SIZE / 4 )
                to = i;
        }
        at = FIRST + ( to == SECTORS ? 0 : to ) * FLASH_SECTOR_SIZE;
        record = reinterpret_cast<const Record *>( XIP_BASE + at );
    }

    const Cpu * cpuOf( const h2speed & s )
    {
        for ( const Cpu & c : cpus )
            if ( c.mhz == s.cpu )
                return &c;
        return nullptr;
    }

    bool has( const Cpu & c, const uint8_t divider )
    {
        return divider && memchr( c.dividers, divider, sizeof c.dividers );
    }

    bool good( const h2speed & s )
    {
        const Cpu * c = cpuOf( s );
        return s == h2speedDefault() || ( c && has( *c, s.flash ) && has( *c, s.psram ) );
    }

    uint32_t checkOf( const Record & r )
    {
        uint32_t v[2];
        memcpy( v, &r.speed, sizeof v );
        return ~( v[0] * 31 + v[1] ) ^ MAGIC;
    }

    bool valid()
    {
        return h2speedCanKeep() && record->magic == MAGIC && record->check == checkOf( *record ) && good( record->speed ) && good( record->before );
    }

    bool write( const h2speed s, const h2speed before, const uint32_t kept ) /* copies: they may come from the record that is erased here */
    {
        if ( !h2speedCanKeep() )
            return false;
        if ( !h2flashErase( at, FLASH_SECTOR_SIZE ) )
            return false;
        Record r = { MAGIC, s, before, 0, kept, kept };
        r.check = checkOf( r );
        return h2flashProgram( at, &r, sizeof r );
    }

    void mark( const size_t field )
    {
        const uint32_t zero = 0;
        h2flashProgram( at + field, &zero, sizeof zero );
    }

    void apply( const h2speed & s )
    {
        xip_cache_clean_all();
        const Cpu * c = cpuOf( s );
        const bool own = s == h2speedDefault();
        const auto mhz = [&s]( const uint8_t divider ) { return ( s.cpu + divider - 1u ) / divider; };
        frank_clocks_apply( s.cpu, own ? FRANK_VREG : c->vreg, own ? FRANK_FLASH_MHZ : mhz( s.flash ), own ? FRANK_FLASH_RXDELAY : -1 );
        if ( frank_psram_size() )
            frank_psram_retime( own ? FRANK_PSRAM_MHZ : mhz( s.psram ) );
        now = s;
    }

    /* past the cache */
    uint32_t __no_inline_not_in_flash_func( flashSum )()
    {
        const volatile uint32_t * p = reinterpret_cast<const volatile uint32_t *>( XIP_NOCACHE_NOALLOC_BASE );
        uint32_t sum = 0;
        for ( uint32_t i = 0; i < 1024 * 1024 / 4; ++i )
            sum = ( sum << 5 | sum >> 27 ) + p[i];
        return sum;
    }

    uint32_t __no_inline_not_in_flash_func( psramErrors )( volatile uint32_t * p, const uint32_t words )
    {
        uint32_t errors = 0;
        for ( uint32_t pass = 0; pass < 3; ++pass ) {
            const uint32_t flip = pass == 0 ? 0 : pass == 1 ? 0xFFFFFFFF : 0x5AA55AA5;
            for ( uint32_t i = 0; i < words; ++i )
                p[i] = ( i * 0x9E3779B1u ) ^ flip;
            for ( uint32_t i = 0; i < words; ++i )
                errors += p[i] != ( ( i * 0x9E3779B1u ) ^ flip );
        }
        return errors;
    }

    /* false: the firmware's own clocks are on again */
    bool applyChecked( const h2speed & s )
    {
        constexpr size_t SIZE = 512 * 1024;
        void * p = malloc( SIZE ); /* too big for the SRAM; taken and given back at clocks that work */
        const uint32_t before = flashSum();
        apply( s );
        const char * wrong = flashSum() != before ? "the flash" : nullptr;
        if ( !wrong && p && reinterpret_cast<uintptr_t>( p ) >> 24 == FRANK_PSRAM_BASE >> 24 ) {
            xip_cache_clean_all();
            const uintptr_t at = reinterpret_cast<uintptr_t>( p );
            if ( psramErrors( reinterpret_cast<volatile uint32_t *>( at - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE ), SIZE / 4 )
                 || psramErrors( reinterpret_cast<volatile uint32_t *>( at ), SIZE / 4 ) )
                wrong = "the PSRAM";
        }
        if ( wrong ) {
            apply( h2speedDefault() );
            printf( "h2speed: %u MHz, flash /%u, PSRAM /%u: %s reads wrong\n", s.cpu, s.flash, s.psram, wrong );
        }
        free( p );
        return !wrong;
    }
}

h2speed h2speedDefault()
{
    const auto divider = []( const unsigned mhz ) { return static_cast<uint8_t>( ( FRANK_CPU_MHZ + mhz - 1 - mhz / 16 ) / mhz ); };
    return { FRANK_CPU_MHZ, divider( FRANK_FLASH_MHZ ), static_cast<uint8_t>( ( FRANK_CPU_MHZ + FRANK_PSRAM_MHZ - 1 ) / FRANK_PSRAM_MHZ ) };
}

bool h2speedCanKeep()
{
    return h2flashSize() >= FIRST + SECTORS * FLASH_SECTOR_SIZE;
}

void h2speedStart()
{
    now = h2speedDefault();
    place();
    if ( !valid() )
        return;
    const h2speed before = record->before;
    h2speed wanted = record->speed;
    if ( record->kept == UNSET && record->tried != UNSET ) {
        printf( "h2speed: %u MHz, flash /%u, PSRAM /%u was not confirmed: back\n", wanted.cpu, wanted.flash, wanted.psram );
        wentBack = true;
        write( before, before, 0 );
        wanted = before;
    }
    else if ( record->kept == UNSET ) {
        mark( offsetof( Record, tried ) );
        trial = true;
    }
    else if ( watchdog_hw->scratch[0] & 0xFF ) { /* murr-sdk's boot guard: starts that failed before this one */
        printf( "h2speed: the last start failed: the firmware's clocks for this one\n" );
        return;
    }
    if ( !( wanted == now ) && !applyChecked( wanted ) && trial ) {
        trial = false;
        wentBack = true;
        write( before, before, 0 );
        if ( !( before == now ) )
            applyChecked( before );
    }
    printf( "h2speed: %u MHz, flash %u, PSRAM %u MHz%s\n", now.cpu, now.cpu / now.flash, now.cpu / now.psram, trial ? ", on trial" : "" );
}

h2speed h2speedNow()
{
    return now;
}

h2speed h2speedNextCpu( h2speed s, const int step, const bool round )
{
    int i = 0;
    while ( i < 2 && cpus[i].mhz != s.cpu )
        ++i;
    int to = i + step;
    if ( round )
        to = ( to + 3 ) % 3;
    if ( to < 0 || to > 2 )
        return s;
    const Cpu & c = cpus[to];
    /* the flash and the PSRAM as near to what they were as can be */
    const auto near = [&s, &c]( const uint8_t divider ) {
        const int was = s.cpu / divider;
        uint8_t best = c.dividers[0];
        for ( const uint8_t d : c.dividers )
            if ( d && abs( c.mhz / d - was ) < abs( c.mhz / best - was ) )
                best = d;
        return best;
    };
    return { c.mhz, near( s.flash ), near( s.psram ) };
}

uint8_t h2speedNextDivider( const h2speed & s, const uint8_t divider, const int step, const bool round )
{
    const Cpu * c = cpuOf( s );
    if ( !c )
        return divider;
    const int n = c->dividers[3] ? 4 : 3;
    int i = 0;
    while ( i < n - 1 && c->dividers[i] != divider )
        ++i;
    int to = i + step;
    if ( round )
        to = ( to + n ) % n;
    return to < 0 || to >= n ? divider : c->dividers[to];
}

bool h2speedTry( const h2speed & s )
{
    return good( s ) && write( s, now, UNSET );
}

bool h2speedOnTrial()
{
    return trial;
}

void h2speedKeep()
{
    trial = false;
    mark( offsetof( Record, kept ) );
}

void h2speedDrop()
{
    trial = false;
    write( record->before, record->before, 0 );
}

bool h2speedWentBack()
{
    const bool was = wentBack;
    wentBack = false;
    return was;
}
