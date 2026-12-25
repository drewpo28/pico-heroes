/*
 * pico-heroes2 - newlib's files over FatFs: fopen() and the rest end up here.
 * Descriptors 0-2 are the console; files start at 3.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <new>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ff.h"
#include "h2display.h"
#include "h2perf.h"
#include "pico/time.h"

namespace
{
    constexpr int FIRST = 3;
    constexpr int MAX_FILES = 8;
    FIL * files[MAX_FILES];

    int fail( FRESULT r )
    {
        switch ( r ) {
        case FR_NO_FILE:
        case FR_NO_PATH:
        case FR_INVALID_NAME:
            errno = ENOENT;
            break;
        case FR_EXIST:
            errno = EEXIST;
            break;
        case FR_DENIED:
        case FR_WRITE_PROTECTED:
            errno = EACCES;
            break;
        case FR_TOO_MANY_OPEN_FILES:
            errno = EMFILE;
            break;
        case FR_NOT_ENOUGH_CORE:
            errno = ENOMEM;
            break;
        default:
            errno = EIO;
            break;
        }
        return -1;
    }

    FIL * fileOf( int fd )
    {
        if ( fd < FIRST || fd >= FIRST + MAX_FILES )
            return nullptr;
        return files[fd - FIRST];
    }

    void fillStat( struct stat * st, FSIZE_t size, BYTE attrib )
    {
        memset( st, 0, sizeof *st );
        st->st_size = static_cast<off_t>( size );
        st->st_mode = ( attrib & AM_DIR ) ? ( S_IFDIR | 0755 ) : ( S_IFREG | ( ( attrib & AM_RDO ) ? 0444 : 0644 ) );
        st->st_nlink = 1;
        st->st_blksize = 512;
    }
}

struct h2_dir
{
    FFDIR dir;
    struct dirent entry;
};

extern "C" {

int _open( const char * name, int flags, ... )
{
    int slot = 0;
    while ( slot < MAX_FILES && files[slot] )
        ++slot;
    if ( slot == MAX_FILES ) {
        errno = EMFILE;
        return -1;
    }

    BYTE mode = 0;
    switch ( flags & O_ACCMODE ) {
    case O_RDONLY:
        mode = FA_READ;
        break;
    case O_WRONLY:
        mode = FA_WRITE;
        break;
    default:
        mode = FA_READ | FA_WRITE;
        break;
    }
    if ( flags & O_CREAT )
        mode |= ( flags & O_EXCL ) ? FA_CREATE_NEW : ( flags & O_TRUNC ) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    else if ( flags & O_TRUNC )
        mode |= FA_CREATE_ALWAYS;

    FIL * f = new ( std::nothrow ) FIL;
    if ( !f ) {
        errno = ENOMEM;
        return -1;
    }
    const FRESULT r = f_open( f, name, mode );
    if ( r != FR_OK ) {
        delete f;
        return fail( r );
    }
    if ( ( flags & O_APPEND ) && f_lseek( f, f_size( f ) ) != FR_OK ) {
        f_close( f );
        delete f;
        errno = EIO;
        return -1;
    }
    files[slot] = f;
    return FIRST + slot;
}

int _close( int fd )
{
    FIL * f = fileOf( fd );
    if ( !f ) {
        errno = EBADF;
        return -1;
    }
    const FRESULT r = f_close( f );
    delete f;
    files[fd - FIRST] = nullptr;
    return r == FR_OK ? 0 : fail( r );
}

int _read( int fd, char * buf, int len )
{
    if ( fd < FIRST )
        return 0; /* no console input through stdin */
    FIL * f = fileOf( fd );
    if ( !f ) {
        errno = EBADF;
        return -1;
    }
    UINT done = 0;
    const uint64_t t0 = time_us_64();
    h2displayCard( false );
    const FRESULT r = f_read( f, buf, static_cast<UINT>( len ), &done );
    h2perfFile( static_cast<uint32_t>( time_us_64() - t0 ), done );
    return r == FR_OK ? static_cast<int>( done ) : fail( r );
}

int _write( int fd, const char * buf, int len )
{
    if ( fd < FIRST ) {
        printf( "%.*s", len, buf ); /* murr-sdk's console */
        return len;
    }
    FIL * f = fileOf( fd );
    if ( !f ) {
        errno = EBADF;
        return -1;
    }
    UINT done = 0;
    const uint64_t t0 = time_us_64();
    h2displayCard( true );
    const FRESULT r = f_write( f, buf, static_cast<UINT>( len ), &done );
    h2perfFile( static_cast<uint32_t>( time_us_64() - t0 ), done );
    return r == FR_OK ? static_cast<int>( done ) : fail( r );
}

off_t _lseek( int fd, off_t pos, int whence )
{
    FIL * f = fileOf( fd );
    if ( !f ) {
        errno = fd < FIRST ? ESPIPE : EBADF;
        return -1;
    }
    FSIZE_t to = 0;
    switch ( whence ) {
    case SEEK_SET:
        to = static_cast<FSIZE_t>( pos );
        break;
    case SEEK_CUR:
        to = f_tell( f ) + pos;
        break;
    case SEEK_END:
        to = f_size( f ) + pos;
        break;
    default:
        errno = EINVAL;
        return -1;
    }
    /* FatFs grows a file opened for writing on a seek past its end; reading must not */
    if ( to > f_size( f ) && !( f->flag & FA_WRITE ) )
        to = f_size( f );
    const FRESULT r = f_lseek( f, to );
    return r == FR_OK ? static_cast<off_t>( f_tell( f ) ) : fail( r );
}

int _fstat( int fd, struct stat * st )
{
    if ( fd < FIRST ) {
        memset( st, 0, sizeof *st );
        st->st_mode = S_IFCHR;
        return 0;
    }
    FIL * f = fileOf( fd );
    if ( !f ) {
        errno = EBADF;
        return -1;
    }
    fillStat( st, f_size( f ), 0 );
    return 0;
}

int _isatty( int fd )
{
    return fd < FIRST;
}

int _stat( const char * name, struct stat * st )
{
    if ( !strcmp( name, "/" ) || !strcmp( name, "." ) ) {
        fillStat( st, 0, AM_DIR );
        return 0;
    }
    FILINFO info;
    const FRESULT r = f_stat( name, &info );
    if ( r != FR_OK )
        return fail( r );
    fillStat( st, info.fsize, info.fattrib );
    return 0;
}

int _unlink( const char * name )
{
    const FRESULT r = f_unlink( name );
    return r == FR_OK ? 0 : fail( r );
}

/* over an existing file, as POSIX wants it: FatFs refuses that */
int rename( const char * from, const char * to )
{
    FRESULT r = f_stat( from, nullptr );
    if ( r != FR_OK )
        return fail( r );
    r = f_unlink( to );
    if ( r == FR_OK || r == FR_NO_FILE )
        r = f_rename( from, to );
    return r == FR_OK ? 0 : fail( r );
}

int mkdir( const char * name, mode_t )
{
    const FRESULT r = f_mkdir( name );
    return r == FR_OK ? 0 : fail( r );
}

DIR * opendir( const char * name )
{
    DIR * d = new ( std::nothrow ) DIR;
    if ( !d ) {
        errno = ENOMEM;
        return nullptr;
    }
    const FRESULT r = f_opendir( &d->dir, name );
    if ( r != FR_OK ) {
        delete d;
        fail( r );
        return nullptr;
    }
    return d;
}

struct dirent * readdir( DIR * d )
{
    FILINFO info;
    if ( f_readdir( &d->dir, &info ) != FR_OK || info.fname[0] == 0 )
        return nullptr;
    d->entry.d_ino = 0;
    d->entry.d_type = ( info.fattrib & AM_DIR ) ? DT_DIR : DT_REG;
    strncpy( d->entry.d_name, info.fname, sizeof d->entry.d_name - 1 );
    d->entry.d_name[sizeof d->entry.d_name - 1] = 0;
    return &d->entry;
}

int closedir( DIR * d )
{
    f_closedir( &d->dir );
    delete d;
    return 0;
}

}
