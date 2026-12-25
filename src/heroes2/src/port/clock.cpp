/*
 * pico-heroes2 - the date. The board has no clock that runs without power: the time goes on from
 * what the settings keep, written with each saved game; without that from the newest one (or from
 * the day the firmware was built), so that the saves stay in order.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h2clock.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/time.h>

#include "ff.h"
#include "h2shared.h"

namespace
{
    bool isSet = false;

    DWORD builtOn()
    {
        static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
        char mon[4] = {};
        int day = 1;
        int year = 2026;
        sscanf( __DATE__, "%3s %d %d", mon, &day, &year );
        const char * m = strstr( months, mon );
        const DWORD month = m ? static_cast<DWORD>( m - months ) / 3 + 1 : 1;
        return ( static_cast<DWORD>( year - 1980 ) << 25 ) | ( month << 21 ) | ( static_cast<DWORD>( day ) << 16 );
    }
}

void h2clockStart( const char * dir, const char * dir2 )
{
    const DWORD kept = h2sharedClock(); /* the files do not count then: the date may have been put back */
    DWORD newest = kept ? kept : builtOn();
    for ( const char * const i : { dir, dir2 } ) {
        FFDIR d;
        FILINFO info;
        if ( kept || f_opendir( &d, i ) != FR_OK )
            continue;
        while ( f_readdir( &d, &info ) == FR_OK && info.fname[0] ) {
            const DWORD t = ( static_cast<DWORD>( info.fdate ) << 16 ) | info.ftime;
            if ( t > newest )
                newest = t;
        }
        f_closedir( &d );
    }
    FILINFO cfg;
    if ( !kept && f_stat( "/heroes2/fheroes2.cfg", &cfg ) == FR_OK )
        newest = std::max( newest, ( static_cast<DWORD>( cfg.fdate ) << 16 ) | cfg.ftime );
    tm t{};
    t.tm_year = static_cast<int>( newest >> 25 ) + 80;
    t.tm_mon = static_cast<int>( ( newest >> 21 ) & 15 ) - 1;
    t.tm_mday = static_cast<int>( ( newest >> 16 ) & 31 );
    t.tm_hour = static_cast<int>( ( newest >> 11 ) & 31 );
    t.tm_min = static_cast<int>( ( newest >> 5 ) & 63 ) + 1; /* mktime() carries it over */
    const timeval now{ mktime( &t ), 0 };
    isSet = settimeofday( &now, nullptr ) == 0;
}

tm h2clockGet()
{
    const time_t now = time( nullptr );
    tm t{};
    localtime_r( &now, &t );
    return t;
}

void h2clockSet( const int year, const int month, const int day, const int hour, const int minute )
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = month == 2 && year % 4 == 0; /* 2000 to 2099 */
    tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = std::min( day, days[month - 1] + ( leap ? 1 : 0 ) );
    t.tm_hour = hour;
    t.tm_min = minute;
    const timeval now{ mktime( &t ), 0 };
    isSet = settimeofday( &now, nullptr ) == 0;
}

/* the date FatFs gives a file: replaces frank_storage.c's */
extern "C" DWORD get_fattime()
{
    const time_t now = time( nullptr );
    tm t{};
    if ( !isSet || !localtime_r( &now, &t ) )
        return builtOn();
    return ( static_cast<DWORD>( t.tm_year - 80 ) << 25 ) | ( static_cast<DWORD>( t.tm_mon + 1 ) << 21 ) | ( static_cast<DWORD>( t.tm_mday ) << 16 )
           | ( static_cast<DWORD>( t.tm_hour ) << 11 ) | ( static_cast<DWORD>( t.tm_min ) << 5 ) | ( static_cast<DWORD>( t.tm_sec ) / 2 );
}
