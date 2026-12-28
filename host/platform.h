#pragma once
#include <cstddef>
#include "../src/heroes3/core/h3.h"
extern size_t memoryNow, memoryPeak, memoryLimit;
namespace h3
{
    extern int spoil; /* fileStream(): one byte of so many is another; 0: none */
}

/* from here on the memory is the board's: so much, with its allocator, which leaves holes */
void memoryBoard();
size_t memoryBlock(); /* the largest piece there is now */

/* the memory without the game's texts, which stay once they were asked for */
size_t wordless();

/* a text of the game as it is shown: nothing is left of its holes, each { has its } */
inline bool wellSaid( const char * s )
{
    int open = 0;
    for ( ; *s; ++s ) {
        if ( *s == '%' && ( s[1] == 's' || s[1] == 'd' || s[1] == '+' ) )
            return false;
        open += *s == '{' ? 1 : *s == '}' ? -1 : 0;
        if ( open < 0 || open > 1 )
            return false;
    }
    return !open;
}
