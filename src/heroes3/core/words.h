/*
 * pico-heroes - the game's own words: a line of one of its texts with names and numbers put in. The files stay in
 * memory once they were asked for. SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstring>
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
    /* The tables mark a cell with an x: a translation may have that of its own alphabet, which looks the same */
    inline bool marked( const char c )
    {
        return c == 'x' || c == 'X' || static_cast<uint8_t>( c ) > 127;
    }

    /* A cell of the game's texts is quoted when it begins with a quote: line ends are then text up to the closing one, and
     * two quotes are one. A quote elsewhere is a letter like others: a translation may have an odd one. A tab ends a cell
     * and CR LF a row, whatever the quotes; an LF alone is of the text: the Russian files seem to have no quotes around
     * such ones. In a file without any CR an LF outside the quotes ends the row */
    struct Quotes
    {
        enum : uint8_t { BEGINS, PLAIN, INSIDE, SHUT } at = BEGINS;
        const bool bare; /* no CRs in the file */
        char was = 0;
        Quotes( const void * const file, const size_t n ) : bare( !file || !memchr( file, '\r', n ) ) {}
        bool in( const char c ) /* the next letter; true: it is no end of a cell or of a line */
        {
            const bool ends = c == '\t' || ( c == '\n' && ( was == '\r' || ( bare && at != INSIDE ) ) );
            was = c;
            if ( ends )
                at = BEGINS;
            else if ( at == INSIDE )
                at = c == '"' ? SHUT : INSIDE;
            else if ( c == '"' && at != PLAIN )
                at = INSIDE;
            else
                at = PLAIN;
            return at == INSIDE || ( c == '\n' && !ends );
        }
        bool mark( const char c ) const /* after in(): this quote is none of the text's; of two the second one is */
        {
            return c == '"' && at == SHUT;
        }
    };
    /* the cell of a text of n bytes, both from 0, without its quotes and CRs; true: there is one */
    template <class F>
    bool cellRead( const uint8_t * const p, const uint32_t n, int line, int column, const F & letter ) /* false from letter(): enough */
    {
        Quotes q( p, n );
        uint32_t i = 0;
        for ( ; i < n && ( line || column ); ++i ) {
            const char c = static_cast<char>( p[i] );
            if ( q.in( c ) )
                continue;
            if ( c == '\n' ) {
                if ( !line )
                    return false;
                --line;
            }
            else if ( c == '\t' && !line )
                --column;
        }
        if ( line || column )
            return false;
        for ( bool first = true; i < n; ++i, first = false ) {
            const char c = static_cast<char>( p[i] );
            const bool in = q.in( c );
            if ( !in && ( c == '\t' || c == '\n' ) )
                break;
            if ( c == '\r' || q.mark( c ) || ( first && c == '"' ) )
                continue;
            if ( !letter( c ) )
                break;
        }
        return true;
    }
    void wordsFrom( const Lod * texts ); /* Archives::open() */
    void wordsDrop();
    /* a line of genrltxt.txt; another file's, from 0, and its column. Quoted line ends stay */
    void said( char * to, uint32_t size, int line, std::initializer_list<Word> with = {} );
    void said( char * to, uint32_t size, const char * file, int line, int column, std::initializer_list<Word> with = {} );
    /* a short line without gaps, 60 bytes of it at most; kept, for one who paints asks again and again. It lasts till 40 others were asked for */
    const char * phrase( const char * file, int line );
    inline const char * phrase( const int line )
    {
        return phrase( "genrltxt.txt", line );
    }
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
