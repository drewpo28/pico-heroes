/*
 * pico-heroes - see h4.h: saved games of our own (save.cpp). What a game has changed since the map's file was read goes out as it lies in memory;
 * the board and the PC lay it out alike, and there are no pointers in it. Not the PC game's format.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

#include <type_traits>

namespace h4
{
    struct SaveHead
    {
        uint32_t magic, version, size, sum; /* of all that follows the head */
        uint32_t when;                      /* there is no clock: the newest has the most */
        int32_t day;
        char map[136];                      /* its file, without the folder */
        char title[64];                     /* the map's name */
    };
    /* a file that is written or read through a small room: a whole copy has no place beside a large map */
    constexpr uint32_t tag( const char ( &s )[5] )
    {
        return static_cast<uint32_t>( s[0] ) | static_cast<uint32_t>( s[1] ) << 8 | static_cast<uint32_t>( s[2] ) << 16 | static_cast<uint32_t>( s[3] ) << 24;
    }
    struct Ark
    {
        using Put = bool ( * )( uint32_t at, const void * from, uint32_t n );
        static constexpr uint32_t ROOM = 16384;
        bool writes, ok;
        uint32_t at, held, taken, sum, end; /* held: so much is in the room; taken: so much of it was read */
        File * from;
        Put to;
        uint8_t * room;
        uint32_t version;
        void bytes( void * p, uint32_t n );
        void flush();
        template <class T> void one( T & t )
        {
            static_assert( std::is_trivially_copyable<T>::value, "it goes as it lies" );
            bytes( &t, sizeof t );
        }
        bool list( uint32_t tag, uint32_t each, uint32_t & n ); /* what follows; when it is read, n is how many there were */
        template <class T> bool all( const uint32_t tag, T * const p, const uint32_t n ) /* always as many */
        {
            uint32_t k = n;
            if ( !list( tag, sizeof( T ), k ) || k != n )
                return ok = false;
            bytes( p, n * sizeof( T ) );
            return ok;
        }
        template <class T> bool grown( const uint32_t tag, T *& p, uint32_t & n, const uint32_t most ) /* a list of more() */
        {
            uint32_t k = n;
            if ( !list( tag, sizeof( T ), k ) || k > most )
                return ok = false;
            if ( !writes ) {
                uint32_t room_ = 1;
                while ( room_ < k )
                    room_ *= 2;
                T * const now = static_cast<T *>( bigAlloc( room_ * sizeof( T ) ) );
                if ( !now ) {
                    lastError = "no memory for the saved game";
                    return ok = false;
                }
                bigFree( p );
                p = now;
                n = k;
            }
            bytes( p, k * sizeof( T ) );
            return ok;
        }
    };

    /* a game's name as the card has it, in UTF-8, and back: its texts have a byte for each letter, of Windows' table 1251 or 1252. What a file cannot be
       called becomes _ ; false: it is too long, or has letters the game does not know */
    bool fileName( const char * name, bool russian, char * to, size_t room );
    bool nameOfFile( const char * file, size_t n, bool russian, char * to, size_t room );
    /* when the turn is the person's, nobody walks and nothing is asked; the head goes out last. 0: lastError, else how long it is */
    uint32_t gameSave( Ark::Put to, const char * mapFile, uint32_t when, Map & m, World & w );
    bool saveHead( const char * file, SaveHead & h ); /* false: it is none of ours */
    bool saveWhole( const char * file );              /* every byte is as it was written */
    bool gameLoad( const char * file, Map & m, World & w ); /* after World::open() on the same map, before View::open() and World::dress(); false: both are spoiled */
}
