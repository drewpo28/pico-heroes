/* pico-heroes - the right button on the PC: held at many points of a screen it shows its window, which is drawn in pieces as at
 * once, and leaves everything as it was. Only for one program at a time. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/split.h"
#include "../src/heroes3/core/tip.h"
#include "platform.h"

/* what: bool( x, y, Tip & ), the screen's own; show: draws into out; save: a name of a picture. Gives how many things are wrong */
template <class What, class Show, class Save, size_t N>
int hold( const h3::Archives & a, uint8_t ( &out )[N], const std::string & name, const int tries, What what, Show show, Save save )
{
    static uint32_t r = 1;
    static bool saved[8];
    static std::string last;
    if ( last != name )
        memset( saved, 0, sizeof saved );
    last = name;
    const auto roll = [&]( const int m ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
    std::vector<uint8_t> before( N ), held( N );
    h3::touchAll();
    show();
    memcpy( before.data(), out, N );
    int bad = 0, shown = 0;
    const auto wrong = [&]( const char * s, const h3::Tip & t, const int x, const int y ) { printf( "WRONG: the right button on %s at %d,%d (%s): %s\n", name.c_str(), x, y, t.title, s ), ++bad; };
    for ( int k = 0; k < tries && bad < 5; ++k ) {
        const int x = roll( h3::GAME_W ), y = roll( h3::GAME_H );
        static h3::Tip t;
        t = {};
        if ( !what( x, y, t ) )
            continue;
        ++shown;
        if ( t.kind == h3::Tip::TEXT && !t.title[0] && !t.text[0] )
            wrong( "an empty window", t, x, y );
        if ( strchr( t.title, '{' ) || std::count( t.text, t.text + strlen( t.text ), '{' ) != std::count( t.text, t.text + strlen( t.text ), '}' ) || strstr( t.text, "%d" ) || strstr( t.text, "%s" ) )
            wrong( t.text, t, x, y );
        const size_t memory = wordless();
        const uint32_t cache = h3::cacheSize();
        const int sprites = h3::spriteCount();
        if ( !h3::tipOpen( a, t, x, y ) ) {
            wrong( h3::lastError, t, x, y );
            continue;
        }
        show();
        memcpy( held.data(), out, N );
        h3::touchAll();
        show();
        const auto where = [&]( const uint8_t * a ) {
            int n = 0, x0 = 9999, y0 = 9999, x1 = 0, y1 = 0;
            for ( size_t i = 0; i < N; ++i )
                if ( const int u = int( i % h3::OUT_W ), v = int( i / h3::OUT_W ); a[i] != out[i] )
                    ++n, x0 = std::min( x0, u ), x1 = std::max( x1, u ), y0 = std::min( y0, v ), y1 = std::max( y1, v );
            printf( "  %d pixels of 640x480 from %d,%d to %d,%d\n", n, x0, y0, x1, y1 );
        };
        if ( memcmp( held.data(), out, N ) )
            wrong( "drawn anew it is another", t, x, y ), where( held.data() );
        if ( !memcmp( before.data(), out, N ) )
            wrong( "nothing is seen", t, x, y );
        const int kind = t.kind * 2 + ( t.kind == h3::Tip::BEAST ? t.spells > 0 : !t.close );
        if ( !saved[kind] || ( t.kind == h3::Tip::TEXT && strlen( t.text ) > 250 && !saved[1] ) )
            save( name + "-hold" + std::to_string( kind ) ), saved[t.kind == h3::Tip::TEXT && saved[0] ? 1 : kind] = true;
        h3::tipClose();
        show();
        if ( memcmp( before.data(), out, N ) )
            wrong( "it leaves something behind", t, x, y ), where( before.data() );
        if ( h3::spriteCount() != sprites || ( h3::cacheSize() == cache && wordless() > memory ) || h3::cacheSize() + 512 * 1024 < cache )
            wrong( "it keeps memory", t, x, y ), printf( "  sprites %d %d, memory %zu %zu, cache %u %u\n", sprites, h3::spriteCount(), memory, memoryNow, cache, h3::cacheSize() );
    }
    printf( "the right button on %s: %d windows of %d\n", name.c_str(), shown, tries );
    return bad;
}

/* the window for a stack to be divided, if the last click has asked for it; gives how many such there were. False in ok: it did not open */
inline int divides( const h3::Archives & a, bool & ok )
{
    static uint32_t r = 7;
    const auto roll = [&]( const int m ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
    if ( !h3::splitWanted() )
        return 0;
    const size_t memory = wordless() - h3::cacheSize();
    if ( !h3::splitOpen( a ) ) {
        printf( "  the window for a stack: %s\n", h3::lastError ? h3::lastError : "no reason" );
        ok = false;
        return 1;
    }
    for ( int i = roll( 8 ); i; --i )
        h3::splitKey( "lr0123456789\b"[roll( 13 )] );
    for ( int i = 0; i < 4 && !h3::splitDone(); ++i )
        h3::splitMouse( 251 + roll( 298 ), 325 + roll( 16 ), true, true ), h3::splitMouse( 251 + roll( 298 ), 325 + roll( 16 ), false, false, roll( 3 ) - 1 );
    h3::splitKey( roll( 5 ) ? '\r' : 27 );
    ok = ok && h3::splitDone();
    h3::splitClose();
    if ( wordless() - h3::cacheSize() > memory ) /* less: a town gave away what is not seen */
        printf( "  the window for a stack: %d bytes of memory, cache %u KB\n", static_cast<int>( wordless() - h3::cacheSize() - memory ), h3::cacheSize() / 1024 ), ok = false;
    return 1;
}

/* what a screen says or asks, in the game's window over it: it is drawn in pieces as at once, takes the answer and leaves everything
 * as it was. A picture of each text that is new, seven of a name. Gives how many things are wrong */
template <class Show, class Save, size_t N>
int asks( const h3::Archives & a, uint8_t ( &out )[N], const std::string & name, const h3::Ask & q, const bool yes, Show show, Save save )
{
    static std::vector<std::string> seen;
    static int number;
    static std::string last;
    if ( last != name )
        number = 0, seen.clear();
    last = name;
    int bad = 0;
    const auto wrong = [&]( const char * s ) { printf( "WRONG: %s asks (%.300s): %s\n", name.c_str(), q.text, s ), ++bad; };
    if ( ( !q.text[0] && !q.options ) || strstr( q.text, "%s" ) || strstr( q.text, "%d" ) )
        wrong( "the text" );
    std::string key = q.text;
    key.erase( std::remove_if( key.begin(), key.end(), []( const char c ) { return c >= '0' && c <= '9'; } ), key.end() );
    if ( std::find( seen.begin(), seen.end(), key ) != seen.end() )
        return bad;
    seen.push_back( key );
    std::vector<uint8_t> before( N ), once( N );
    h3::touchAll();
    show();
    memcpy( before.data(), out, N );
    const size_t memory = wordless() - h3::cacheSize();
    if ( !h3::askOpen( a, q ) )
        return wrong( h3::lastError ? h3::lastError : "no reason" ), bad;
    show();
    memcpy( once.data(), out, N );
    if ( !memcmp( before.data(), out, N ) )
        wrong( "nothing is seen" );
    h3::touchAll();
    show();
    if ( memcmp( once.data(), out, N ) )
        wrong( "drawn anew it is another" );
    if ( number < 7 )
        save( name + "-asks" + std::to_string( number++ ) );
    printf( "%s asks: %s\n", name.c_str(), q.text );
    int option = -1;
    const bool told = !q.refusal && ( q.all || q.plain || !q.options ); /* nothing to choose: both keys close it */
    h3::askKey( told ? number & 1 ? 27 : '\r' : yes || !q.refusal ? '\r' : 27 );
    if ( !h3::askDone( option ) || ( q.refusal && option != ( yes ? 0 : q.options - 1 ) ) )
        wrong( "the answer" );
    h3::askClose();
    show();
    if ( memcmp( before.data(), out, N ) )
        wrong( "it leaves something behind" );
    if ( wordless() - h3::cacheSize() > memory ) /* less: a town gave away what is not seen */
        wrong( "it keeps memory" );
    return bad;
}
