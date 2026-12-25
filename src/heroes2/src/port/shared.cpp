/*
 * pico-heroes - see h2shared.h. Lines of "name = number", and "clock = 2026-12-25 14:30".
 * Written beside the old file, which goes only then: it is written with every saved game.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2shared.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ff.h"
#include "h2clock.h"

namespace
{
    constexpr const char * FOLDER = "/pico-heroes";
    constexpr const char * NAME = "/pico-heroes/settings.cfg";
    constexpr const char * PART = "/pico-heroes/settings.new";
    constexpr const char * CLOCK = "clock";

    FIL file;

    struct Text
    {
        char s[1024];

        Text()
        {
            UINT n = 0;
            /* the card pulled out between the two steps of a writing: the new one is whole */
            if ( f_open( &file, NAME, FA_READ ) == FR_OK || f_open( &file, PART, FA_READ ) == FR_OK ) {
                if ( f_read( &file, s, sizeof s - 1, &n ) != FR_OK )
                    n = 0;
                f_close( &file );
            }
            s[n] = 0;
        }
    };

    /* is this line the one of that name? then where its value begins */
    const char * valueOf( const char * line, const char * name )
    {
        const size_t n = strlen( name );
        if ( strncmp( line, name, n ) != 0 )
            return nullptr;
        line += n;
        while ( *line == ' ' )
            ++line;
        return *line == '=' ? line + 1 : nullptr;
    }

    const char * nextLine( const char * line )
    {
        const char * end = strchr( line, '\n' );
        return end ? end + 1 : line + strlen( line );
    }

    const char * find( const Text & t, const char * name )
    {
        for ( const char * l = t.s; *l; l = nextLine( l ) )
            if ( const char * v = valueOf( l, name ) )
                return v;
        return nullptr;
    }

    bool put( const char * s, const size_t n )
    {
        UINT done = 0;
        return f_write( &file, s, static_cast<UINT>( n ), &done ) == FR_OK && done == n;
    }
}

void h2sharedRead( const h2sharedLine * lines, const int count )
{
    const Text t;
    for ( int i = 0; i < count; ++i )
        if ( const char * v = find( t, lines[i].name ) )
            *lines[i].value = std::max( lines[i].min, std::min( atoi( v ), lines[i].max ) );
}

uint32_t h2sharedClock()
{
    const Text t;
    const char * v = find( t, CLOCK );
    unsigned y, mo, d, h, mi;
    if ( !v || sscanf( v, "%u-%u-%u %u:%u", &y, &mo, &d, &h, &mi ) != 5 || y < 2000 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 )
        return 0;
    return static_cast<uint32_t>( y - 1980 ) << 25 | static_cast<uint32_t>( mo ) << 21 | static_cast<uint32_t>( d ) << 16 | static_cast<uint32_t>( h ) << 11 | static_cast<uint32_t>( mi ) << 5;
}

bool h2sharedWrite( const h2sharedLine * lines, const int count )
{
    const Text old;
    f_mkdir( FOLDER );
    bool ok = f_open( &file, PART, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
    if ( ok ) {
        char s[80];
        for ( int i = 0; i < count && ok; ++i )
            ok = put( s, snprintf( s, sizeof s, "%s = %d\n", lines[i].name, *lines[i].value ) );
        const tm now = h2clockGet();
        ok = ok && put( s, snprintf( s, sizeof s, "%s = %04d-%02d-%02d %02d:%02d\n", CLOCK, now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour, now.tm_min ) );
        for ( const char * l = old.s; *l && ok; l = nextLine( l ) ) { /* the other game's */
            bool mine = valueOf( l, CLOCK ) || !strchr( l, '=' );
            for ( int i = 0; i < count && !mine; ++i )
                mine = valueOf( l, lines[i].name );
            const size_t n = nextLine( l ) - l;
            if ( !mine )
                ok = put( l, n ) && ( l[n - 1] == '\n' || put( "\n", 1 ) );
        }
        ok = f_close( &file ) == FR_OK && ok;
        if ( ok ) {
            f_unlink( NAME );
            ok = f_rename( PART, NAME ) == FR_OK;
        }
        else
            f_unlink( PART );
    }
    if ( !ok )
        printf( "the settings are not saved\n" );
    return ok;
}
