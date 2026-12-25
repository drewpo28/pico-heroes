/* pico-heroes3 - see words.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "words.h"

#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int FILES = 10;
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
        } t H3_COLD;

        /* where the cell begins; n: there is none */
        uint32_t find( const uint8_t * const p, const uint32_t n, int line, int column )
        {
            uint32_t i = 0;
            for ( bool quoted = false; i < n && ( line || column ); ++i ) {
                if ( p[i] == '"' )
                    quoted = !quoted;
                else if ( p[i] == '\n' && !quoted ) {
                    if ( !line )
                        return n;
                    --line;
                }
                else if ( p[i] == '\t' && !quoted && !line )
                    --column;
            }
            return i;
        }
    }

    void wordsDrop()
    {
        for ( auto & f : t.file ) {
            bigFree( f.p );
            f.p = nullptr;
            f.name[0] = 0;
        }
        t.next = 0;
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
        uint32_t i = find( p, n, line, column ), k = 0;
        const Word * w = with.begin();
        const bool quoted = i < n && p[i] == '"';
        for ( i += quoted; i < n && k + 1 < size; ++i ) {
            const uint8_t c = p[i];
            if ( quoted && c == '"' && ( ++i >= n || p[i] != '"' ) )
                break;
            if ( !quoted && ( c == '\t' || c == '\r' || c == '\n' ) )
                break;
            if ( c == '\r' )
                continue;
            if ( c != '%' || i + 1 >= n ) {
                to[k++] = static_cast<char>( c );
                continue;
            }
            const bool plus = p[i + 1] == '+' && i + 2 < n;
            const uint8_t what = p[i + 1 + plus];
            if ( what == '%' )
                to[k++] = '%';
            else if ( what == 's' || what == 'd' ) {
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
                to[k++] = '%';
                continue;
            }
            i += 1 + plus;
        }
        to[k] = 0;
    }

    void said( char * const to, const uint32_t size, const int line, const std::initializer_list<Word> with )
    {
        said( to, size, "genrltxt.txt", line, 0, with );
    }
}
