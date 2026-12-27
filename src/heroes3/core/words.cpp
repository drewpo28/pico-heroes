/* pico-heroes - see words.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "words.h"

#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int FILES = 10, PHRASES = 40;
        struct
        {
            const Lod * from;
            struct
            {
                char name[14];
                uint8_t * p;
                uint32_t n;
            } file[FILES];
            int next;
            struct
            {
                char file[14];
                int16_t line; /* + 1; 0: nothing there */
                char s[60];
            } phrase[PHRASES];
            int nextPhrase;
        } t H3_COLD;
    }

    void wordsDrop()
    {
        for ( auto & f : t.file ) {
            bigFree( f.p );
            f.p = nullptr;
            f.name[0] = 0;
        }
        t.next = t.nextPhrase = 0;
        for ( auto & p : t.phrase )
            p.line = 0;
    }

    void wordsFrom( const Lod * const texts )
    {
        wordsDrop();
        t.from = texts;
    }

    void said( char * const to, const uint32_t size, const char * const file, const int line, const int column, const std::initializer_list<Word> with )
    {
        to[0] = 0;
        int at = 0;
        while ( at < FILES && strcmp( t.file[at].name, file ) )
            ++at;
        if ( at == FILES ) {
            if ( !t.from )
                return;
            at = t.next;
            t.next = ( t.next + 1 ) % FILES;
            auto & f = t.file[at];
            bigFree( f.p );
            f.n = 0;
            f.p = t.from->load( file, f.n );
            snprintf( f.name, sizeof f.name, "%s", f.p ? file : "" );
        }
        const uint8_t * const p = t.file[at].p;
        const uint32_t n = t.file[at].n;
        if ( !p )
            return;
        uint32_t k = 0;
        const Word * w = with.begin();
        char held[2] = {}; /* a % and a + after it, till it is known what they are */
        const auto put = [&]( const char c ) {
            if ( k + 1 < size )
                to[k++] = c;
        };
        cellRead( p, n, line, column, [&]( const char c ) {
            if ( !held[0] ) {
                if ( c == '%' )
                    held[0] = c;
                else
                    put( c );
                return k + 1 < size;
            }
            if ( c == '+' && !held[1] ) {
                held[1] = c;
                return true;
            }
            const bool plus = held[1];
            held[0] = held[1] = 0;
            if ( c == '%' )
                put( '%' );
            else if ( c == 's' || c == 'd' ) {
                if ( w != with.end() ) {
                    char number[14];
                    const char * s = w->s;
                    if ( !s )
                        snprintf( number, sizeof number, plus ? "%+d" : "%d", w->n ), s = number;
                    while ( *s && k + 1 < size )
                        to[k++] = *s++;
                    ++w;
                }
            }
            else {
                put( '%' );
                if ( plus )
                    put( '+' );
                put( c );
            }
            return k + 1 < size;
        } );
        for ( const char c : held )
            if ( c )
                put( c );
        to[k] = 0;
    }

    const char * phrase( const char * const file, const int line )
    {
        for ( const auto & p : t.phrase )
            if ( p.line == line + 1 && !strcmp( p.file, file ) )
                return p.s;
        auto & p = t.phrase[t.nextPhrase];
        t.nextPhrase = ( t.nextPhrase + 1 ) % PHRASES;
        snprintf( p.file, sizeof p.file, "%s", file );
        said( p.s, sizeof p.s, file, line, 0 );
        if ( const size_t n = strlen( p.s ); p.s[0] == '{' && p.s[n - 1] == '}' ) { /* a heading's braces */
            memmove( p.s, p.s + 1, n - 2 );
            p.s[n - 2] = 0;
        }
        p.line = static_cast<int16_t>( p.s[0] ? line + 1 : 0 );
        return p.s;
    }

    void said( char * const to, const uint32_t size, const int line, const std::initializer_list<Word> with )
    {
        said( to, size, "genrltxt.txt", line, 0, with );
    }
}
