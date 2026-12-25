/*
 * pico-heroes3 - the game's own words: a line of one of its texts with names and numbers put in. The files stay in
 * memory once they were asked for. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <initializer_list>

#include "h3.h"

namespace h3
{
    struct Word /* for a %s or a %d, in their order */
    {
        const char * s = nullptr;
        int n = 0;
        Word( const char * t ) : s( t ? t : "" ) {}
        Word( const int i ) : n( i ) {}
        Word( const unsigned i ) : n( static_cast<int>( i ) ) {}
    };
    void wordsFrom( const Lod * texts ); /* Archives::open() */
    void wordsDrop();
    /* a line of genrltxt.txt; another file's, from 0, and its column. Quoted line ends stay */
    void said( char * to, uint32_t size, int line, std::initializer_list<Word> with = {} );
    void said( char * to, uint32_t size, const char * file, int line, int column, std::initializer_list<Word> with = {} );
    inline uint32_t saidMore( char * const to, const uint32_t size, const int line, std::initializer_list<Word> with = {} ) /* after what is there */
    {
        uint32_t n = 0;
        while ( n < size && to[n] )
            ++n;
        if ( n < size )
            said( to + n, size - n, line, with );
        return n;
    }
}
