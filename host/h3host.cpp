/*
 * pico-heroes - the screens on the PC: pictures to look at, and what the swap file and the
 * cache cost. h3host DATA-DIR MAP OUT-DIR [N: only N steps of the hero's walk]
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/words.h"
#include "fight.h"
#include "platform.h"

namespace
{
    uint8_t out[h3::OUT_W * h3::OUT_H], band[h3::GAME_W * h3::BAND_H];

    void save( const std::string & name, const uint8_t * px, const int w, const int h )
    {
        FILE * f = fopen( name.c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", w, h );
        for ( int i = 0; i < w * h; ++i )
            fwrite( h3::palette[px[i]], 1, 3, f );
        fclose( f );
    }

    /* a scroll over the map with a cache of this size; the card's cost from HoMM2's figures: 0.9 ms + 3.8 MB/s */
    void scroll( const uint32_t cache, const int speed )
    {
        if ( !h3::cacheSize( cache ) ) {
            printf( "  %4u KB: %s\n", cache / 1024, h3::lastError );
            return;
        }
        h3::viewSet( 0, 0, 0 );
        h3::stats = {};
        h3::present( out, band, h3::WINDOW, 0, 0, nullptr, nullptr, 0 );
        const uint32_t first = h3::stats.pageBytes, firstPages = h3::stats.pages;
        h3::stats = {};
        double worst = 0, sum = 0;
        int frames = 0, dir = 1, slow = 0;
        const int side = h3::map().size * 32;
        for ( int y = 0; y + 546 <= side && frames < 4000; ) {
            const uint32_t p = h3::stats.pages, n = h3::stats.pageBytes;
            const int before = h3::viewX();
            h3::viewMove( dir * speed, 0 );
            if ( h3::viewX() == before ) {
                dir = -dir;
                y += speed;
                h3::viewMove( 0, speed * 8 );
                y = h3::viewY() + 546 >= side ? side : h3::viewY();
            }
            h3::screenStep( 40 );
            h3::present( out, band, h3::WINDOW, 0, 0, nullptr, nullptr, 0 );
            const double ms = ( h3::stats.pages - p ) * 0.9 + ( h3::stats.pageBytes - n ) / 3800.0;
            worst = ms > worst ? ms : worst;
            sum += ms;
            slow += ms > 40;
            ++frames;
        }
        printf( "  %4u KB, %2d px a frame: first picture %u frames %u KB; then a frame reads %.1f sprites, %.1f KB = %.1f ms, worst %.0f ms, %d of %d over 40 ms\n",
                cache / 1024, speed, firstPages, first / 1024, double( h3::stats.pages ) / frames, h3::stats.pageBytes / 1024.0 / frames, sum / frames,
                worst, slow, frames );
    }

    /* the kept picture must be the one drawn anew, whatever the view, the pointer and the clock did */
    std::string where;
    int walkSteps = 6000;
    h3::Sprite * cursor;
    int px, py, frame, seen;
    void over( const h3::Band & b )
    {
        int x, y;
        h3::pointerSpot( frame, x, y );
        h3::draw( b, *cursor, frame, px - x, py - y );
    }
    /* what was seen stays so, a hero sees around himself, no way leads through the dark */
    bool darkness()
    {
        static std::vector<bool> was;
        const h3::Map & m = h3::map();
        const h3::Hero & h = h3::world().hero();
        was.resize( m.size * m.size * m.levels );
        seen = 0;
        for ( int i = 0; i < int( was.size() ); ++i ) {
            const int x = i % m.size, y = i / m.size % m.size, z = i / m.size / m.size;
            const bool now = h3::worldSeen( x, y, z ), near = z == h.z && ( x - h.x ) * ( x - h.x ) + ( y - h.y ) * ( y - h.y ) <= 30;
            if ( ( was[i] || near ) && !now ) {
                printf( "  WRONG: %d,%d,%d is dark, the hero is at %d,%d\n", x, y, z, h.x, h.y );
                return false;
            }
            was[i] = now;
            seen += now;
        }
        for ( int i = 0; i < h.steps; ++i )
            if ( !h3::worldSeen( h.path[i].x, h.path[i].y, h.z ) ) {
                printf( "  WRONG: the way goes through the dark at %d,%d\n", h.path[i].x, h.path[i].y );
                return false;
            }
        return true;
    }
    bool keeps( const h3::Archives & a )
    {
        static uint8_t fresh[sizeof out];
        cursor = h3::spriteLoad( a.sprites, "cradvntr.def" );
        int frameWas = 0;
        const auto draw = [&]( uint8_t * to ) {
            int x, y;
            h3::pointerSpot( frame, x, y );
            const h3::Frame & f = cursor->frame[frame];
            const h3::Over o = { int16_t( px + f.x - x ), int16_t( py + f.y - y ), int16_t( f.w ), int16_t( f.h ), frame != frameWas };
            frameWas = frame;
            h3::present( to, band, h3::SCALED, 0, 0, over, &o, 1 );
        };
        uint32_t r = 1, drawn = 0;
        const auto random = [&]( const int n ) { return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % n; };
        h3::touchAll();
        const bool plays = h3::screenNow() == h3::ADVENTURE && h3::worldPlays();
        int tiles = 0, days = 0, fights = 0, aims[8] = {};
        const int steps = plays ? walkSteps : 600;
        for ( int i = 0; i < steps; ++i ) {
            if ( plays && random( 4 ) == 0 ) {
                const h3::World & w = h3::world();
                if ( !w.hero().walking && random( 3 ) == 0 )
                    h3::worldGo();
                else if ( !w.hero().walking || random( 100 ) == 0 )
{
                    const int y = w.hero().y + random( 21 ) - 10, x = w.hero().x + random( 21 ) - 10, size = h3::map().size;
                    const bool stands = !w.hero().walking;
                    int turn = 0;
                    h3::Aim aim;
                    while ( ( aim = h3::worldLook( x, y, w.hero().z, turn ) ) == h3::AIM_LATER )
                        ;
                    h3::worldClick( x, y, w.hero().z );
                    /* the pointer promises what the click does */
                    if ( stands && !w.hero().walking && aim != h3::AIM_TOWN && x >= 0 && y >= 0 && x < size && y < size
                         && h3::worldSeen( x, y, w.hero().z ) ) { /* a click into the dark does nothing at all */
                        const bool way = aim == h3::AIM_MOVE || aim == h3::AIM_ATTACK || aim == h3::AIM_VISIT || aim == h3::AIM_MEET || aim == h3::AIM_SAIL || aim == h3::AIM_LAND || aim == h3::AIM_FLOATING;
                        const bool old = aim == h3::AIM_NOTHING && w.hero().steps && ( w.hero().path[w.hero().steps - 1].x != x || w.hero().path[w.hero().steps - 1].y != y ); /* a town whose gate is in the dark: nothing happens */
                        if ( way != ( w.hero().steps > 0 && !old ) || ( way && w.hero().steps < 256 && w.hero().path[w.hero().steps - 1].turn != turn ) ) {
                            printf( "  WRONG: the pointer says %d in %d days at %d,%d, the path has %d steps\n", aim, turn, x, y, w.hero().steps );
                            return false;
                        }
                    }
                    ++aims[aim];
                }
                if ( !w.hero().walking && w.hero().points < 100 )
                    h3::worldEndTurn(), ++days;
            }
            const int hx = plays ? h3::world().hero().x : 0, hy = plays ? h3::world().hero().y : 0;
            if ( random( 2 ) )
                h3::viewMove( random( 81 ) - 40, random( 81 ) - 40 );
            if ( random( 40 ) == 0 )
                h3::viewSet( random( 4000 ), random( 4000 ), random( 2 ) );
            if ( random( 2 ) )
                px = random( 640 ), py = random( 480 );
            h3::screenStep( random( 60 ) );
            fights += plays && fightWaiting();
            if ( plays && ( !i || h3::world().hero().x != hx || h3::world().hero().y != hy ) ) {
                tiles += i > 0;
                if ( !darkness() )
                    return false;
            }
            h3::stats = {};
            frame = h3::pointerFrame( px * 5 / 4, py * 5 / 4 );
            draw( out );
            drawn += h3::stats.drawnPx / steps;
            memcpy( fresh, out, sizeof out );
            h3::touchAll();
            draw( out );
            size_t x0 = h3::OUT_W, y0 = h3::OUT_H, x1 = 0, y1 = 0;
            for ( size_t k = 0; k < sizeof out; ++k )
                if ( out[k] != fresh[k] )
                    x0 = std::min( x0, k % h3::OUT_W ), x1 = std::max( x1, k % h3::OUT_W ), y0 = std::min( y0, k / h3::OUT_W ), y1 = std::max( y1, k / h3::OUT_W );
            if ( x0 <= x1 ) {
                if ( const char * const to = getenv( "H3_DIFF" ) ) { /* both, eight bits a point */
                    char name[300];
                    for ( int k = 0; k < 2; ++k ) {
                        snprintf( name, sizeof name, "%s%d.pgm", to, k );
                        if ( FILE * const f = fopen( name, "wb" ) ) {
                            fprintf( f, "P5 %d %d 255\n", h3::OUT_W, h3::OUT_H );
                            fwrite( k ? out : fresh, 1, sizeof out, f );
                            fclose( f );
                        }
                    }
                }
                printf( "  WRONG: picture %d differs from %zu,%zu to %zu,%zu%s\n", i, x0, y0, x1, y1, h3::worldTurning() ? ", in the turn of others" : "" );
                return false;
            }
        }
        printf( "  the kept picture is right in %d steps, %u of %u pixels drawn a step\n", steps, drawn, h3::GAME_W * h3::GAME_H );
        if ( plays ) {
            const h3::World & w = h3::world();
            printf( "  the hero walked %d tiles in %d days, %d battles; has", tiles, days, fights );
            for ( const int n : w.have )
                printf( " %d", n );
            printf( "; %s\n  %d of %d tiles seen\n", w.message, seen, h3::map().size * h3::map().size * h3::map().levels );
            printf( "  the pointer agreed: nothing %d, hero %d, town %d, move %d, attack %d, visit %d\n", aims[h3::AIM_NOTHING], aims[h3::AIM_HERO], aims[h3::AIM_TOWN],
                    aims[h3::AIM_MOVE], aims[h3::AIM_ATTACK], aims[h3::AIM_VISIT] );
            save( where + "/walked.ppm", out, h3::OUT_W, h3::OUT_H );
        }
        return true;
    }
}

/* a translation's texts: the same rows and cells without the quotes, with an odd quote, and with LF alone for the rows' ends */
int texts( const h3::Lod & lod )
{
    int bad = 0, cells = 0;
    for ( const char * const file : { "genrltxt.txt", "advevent.txt", "arraytxt.txt", "help.txt", "sptraits.txt", "sstraits.txt", "artraits.txt", "crtraits.txt", "overview.txt", "jktext.txt" } ) {
        uint32_t n = 0;
        uint8_t * const p = lod.load( file, n );
        if ( !p ) {
            printf( "WRONG: no %s\n", file );
            ++bad;
            continue;
        }
        const std::string whole( reinterpret_cast<char *>( p ), n );
        h3::bigFree( p );
        std::string bare, odd, unix;
        for ( const char c : whole ) {
            if ( c != '"' )
                bare += c;
            if ( c != '\r' )
                unix += c;
        }
        odd = bare;
        if ( const size_t at = odd.find( "\r\n" ); at != std::string::npos )
            odd.insert( at, "\"" ); /* and one that opens and never closes */
        if ( const size_t at = odd.find( "\r\n", odd.size() / 2 ); at != std::string::npos )
            odd.insert( at + 2, "\"" );
        const auto cell = []( const std::string & s, const int line, const int column, std::string & to ) {
            to.clear();
            return h3::cellRead( reinterpret_cast<const uint8_t *>( s.data() ), static_cast<uint32_t>( s.size() ), line, column, [&]( const char c ) {
                if ( c != '"' )
                    to += c;
                return true;
            } );
        };
        int wrong = 0;
        for ( int line = 0, column = 0;; ) {
            std::string is, other;
            if ( !cell( whole, line, column, is ) ) {
                if ( !column )
                    break;
                ++line;
                column = 0;
                continue;
            }
            for ( const std::string * const s : { &bare, &odd, &unix } )
                wrong += !cell( *s, line, column, other ) || other != is;
            ++cells;
            ++column;
        }
        if ( wrong )
            printf( "WRONG: %s: %d cells of a translation are not the same\n", file, wrong );
        bad += wrong != 0;
    }
    printf( "texts: %d cells, %s\n", cells, bad ? "WRONG" : "the same in a translation" );
    return bad;
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3host DATA-DIR MAP OUT-DIR\n" ), 1;
    const std::string to = where = argv[3];
    memoryBoard();
    h3::Archives a;
    if ( !a.open( argv[1] ) || !h3::swapOpen( ( to + "/swap.bin" ).c_str(), a.sprites ) || !h3::textLoad( a.pictures ) )
        return printf( "%s\n", h3::lastError ), 1;
    printf( "archives open: %zu KB\n", memoryNow / 1024 );
    int bad = texts( a.pictures );
    const bool walk = argc > 4;
    if ( walk )
        walkSteps = atoi( argv[4] );
    for ( int s = 0; s < ( walk ? 1 : h3::SCREENS ); ++s ) {
        h3::cacheSize( 64 );
        h3::stats = {};
        memoryPeak = 0;
        if ( !h3::screenLoad( a, static_cast<h3::Screen>( s ), argv[2], true ) ) {
            printf( "%s: %s\n", h3::screenNames[s], h3::lastError );
            ++bad;
            continue;
        }
        printf( "%s: %d sprites, swap %u KB (LOD read %u KB, unpacked %u KB), tables %u KB, memory %zu KB (while loading %zu), palette %.1f dB\n",
                h3::screenNames[s], h3::spriteCount(), h3::swapUsed() / 1024, h3::stats.readBytes / 1024, h3::stats.inflatedBytes / 1024,
                h3::spriteTables() / 1024, memoryNow / 1024, memoryPeak / 1024, h3::palettePsnr() );
        h3::stats = {};
        if ( !h3::cacheSize( 2 * 1024 * 1024 ) )
            printf( "  %s\n", h3::lastError );
        h3::screenStep( 1300 );
        std::vector<uint8_t> whole( h3::GAME_W * h3::GAME_H );
        h3::screenDraw( { whole.data(), h3::GAME_W, 0, 0, h3::GAME_W, h3::GAME_H } );
        const std::string name = to + "/" + std::to_string( s );
        save( name + "-800x600.ppm", whole.data(), h3::GAME_W, h3::GAME_H );
        h3::present( out, band, h3::WINDOW, 80, 60, nullptr, nullptr, 0 );
        save( name + "-window.ppm", out, h3::OUT_W, h3::OUT_H );
        h3::present( out, band, h3::SCALED, 0, 0, nullptr, nullptr, 0 );
        save( name + "-scaled.ppm", out, h3::OUT_W, h3::OUT_H );
        bad += !keeps( a );
        if ( walk )
            break;
        if ( s == h3::ADVENTURE )
            for ( const uint32_t kb : { 4096, 3072, 2048, 1024, 512 } )
                for ( const int speed : { 8, 32 } )
                    scroll( kb * 1024, speed );
        else {
            for ( const uint32_t kb : { 3072, 2048, 1024 } ) {
                h3::cacheSize( kb * 1024 );
                h3::stats = {};
                for ( int i = 0; i < 1000; ++i ) {
                    h3::screenStep( 40 );
                    h3::present( out, band, h3::WINDOW, 80, 60, nullptr, nullptr, 0 );
                }
                printf( "  %4u KB: %u sprites read in 1000 frames, %u KB\n", kb, h3::stats.pages, h3::stats.pageBytes / 1024 );
            }
        }
    }
    h3::screenDrop();
    return bad;
}
