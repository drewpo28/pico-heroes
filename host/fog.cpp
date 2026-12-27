/*
 * pico-heroes - what the player has not seen, on the PC: h3fog DATA-DIR MAP OUT-DIR. What is seen at the start, how far a
 * hero sees, the places that show more, the dark for the pointer and the way, the saved game.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <zlib.h>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/hero.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/town.h"
#include "../src/heroes3/core/towns.h"
#include "hear.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        check( !memcmp( before, out, sizeof out ), what );
    }
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return all().list[world().now];
    }

    using Seen = std::vector<bool>;
    Seen now()
    {
        const Map & m = map();
        Seen s;
        for ( int z = 0; z < m.levels; ++z )
            for ( int y = 0; y < m.size; ++y )
                for ( int x = 0; x < m.size; ++x )
                    s.push_back( worldSeen( x, y, z ) );
        return s;
    }
    void circle( Seen & s, const int cx, const int cy, const int cz, const int radius )
    {
        const int size = map().size;
        for ( int y = 0; y < size; ++y )
            for ( int x = 0; x < size; ++x )
                if ( ( x - cx ) * ( x - cx ) + ( y - cy ) * ( y - cy ) <= radius * radius + radius )
                    s[( cz * size + y ) * size + x] = true;
    }
    int count( const Seen & s )
    {
        int n = 0;
        for ( const bool b : s )
            n += b;
        return n;
    }
    bool within( const Seen & a, const Seen & b )
    {
        for ( size_t i = 0; i < a.size(); ++i )
            if ( a[i] && !b[i] )
                return false;
        return true;
    }

    /* the dark is not told of, and there is no way into it */
    void dark()
    {
        const Map & m = map();
        const Hero & h = me();
        int looked = 0, named = 0;
        for ( int y = 0; y < m.size; ++y )
            for ( int x = 0; x < m.size; ++x ) {
                if ( worldSeen( x, y, h.z ) )
                    continue;
                int turn;
                Aim aim;
                while ( ( aim = worldLook( x, y, h.z, turn ) ) == AIM_LATER )
                    ;
                check( aim == AIM_NOTHING, "the pointer knows the dark", x, y );
                me().steps = me().at = 0;
                worldClick( x, y, h.z );
                check( !h.steps && !h.walking, "a way into the dark", x, y );
                char s[96];
                worldName( x, y, h.z, s, sizeof s );
                named += !strcmp( s, "Uncharted Territory" );
                ++looked;
            }
        check( named == looked, "the name of the dark", named, looked );
    }

    /* the start, scouting; then nothing gets dark again */
    void sight()
    {
        const Map & m = map();
        Seen want( m.size * m.size * m.levels );
        for ( int i = 0; i < world().heroes; ++i ) {
            const Hero & h = world().list[i];
            circle( want, h.x, h.y, h.z, 5 + h.can( SCOUTING ) );
        }
        for ( int i = 0; i < worldTowns(); ++i ) {
            const Town & t = worldTown( i );
            if ( t.owner == world().player )
                circle( want, t.x, t.y, t.z, t.type == 2 && t.has >> SPECIAL_2 & 1 ? 20 : 5 );
        }
        const Seen start = now();
        check( within( want, start ), "what is seen at the start", count( want ), count( start ) );
        printf( "%d of %zu tiles at the start, %d of them by heroes and towns\n", count( start ), start.size(), count( want ) );

        /* somewhere far, with each level of the skill */
        const Hero kept = me();
        Seen last = start;
        for ( int level = 0; level < 4; ++level ) {
            memset( me().able, 0, sizeof me().able );
            if ( level )
                me().able[0] = { SCOUTING, static_cast<uint8_t>( level ) };
            me().x = static_cast<uint8_t>( m.size - 1 - me().x );
            me().y = static_cast<uint8_t>( std::min( m.size - 1, level * m.size / 4 + 3 ) );
            Seen expect = last;
            circle( expect, me().x, me().y, me().z, 5 + level );
            worldLookAround();
            last = now();
            check( last == expect, "how far he sees", level, count( last ) - count( expect ) );
            viewHero();
            screenStep( 0 );
            same( "the picture after a look" );
        }
        me() = kept;
        worldLookAround();
        worldEndTurn();
        /* a Necropolis with its cover hides what is around it from its enemies each night, but not what they see just then */
        Seen hidden( last.size() );
        const auto foe = [&]( const int owner ) { return owner < 8 && owner != world().player && ( m.team[owner] == 255 || m.team[owner] != m.team[world().player] ); };
        int covers = 0;
        for ( int i = 0; i < worldTowns(); ++i )
            if ( const Town & t = worldTown( i ); t.type == 4 && foe( t.owner ) && t.has >> SPECIAL_1 & 1 ) {
                circle( hidden, t.x, t.y, t.z, 20 );
                ++covers;
            }
        const Seen next = now();
        int gone = 0, wrong = 0;
        for ( size_t i = 0; i < next.size(); ++i ) {
            gone += last[i] && !next[i];
            wrong += next[i] != last[i] && ( next[i] || !hidden[i] || want[i] );
        }
        check( !wrong, "the next day", wrong, gone );
        if ( covers )
            printf( "%d covers of darkness: %d tiles are dark again\n", covers, gone );
    }

    /* what is seen from a town, whose palette is another one, as by its new lookout tower: the small map keeps its colours */
    void fromTown( const Archives & a )
    {
        if ( map().levels < 2 ) /* nothing to compare with */
            return;
        for ( int i = 0; i < worldTowns(); ++i ) {
            if ( worldTown( i ).owner != world().player || me().z )
                continue;
            const Map & m = map();
            const Hero kept = me();
            if ( !townOpen( a, i ) )
                return check( false, lastError, i );
            show();
            me().x = static_cast<uint8_t>( m.size / 2 ); /* where he was not yet */
            me().y = static_cast<uint8_t>( m.size / 2 );
            const int had = count( now() );
            worldLookAround();
            const int more = count( now() ) - had;
            townClose();
            me() = kept;
            viewHero();
            screenStep( 0 );
            touchAll();
            show();
            memcpy( before, out, sizeof out );
            save( "tower" );
            /* the same, all of it made anew */
            viewSet( viewX(), viewY(), 1 );
            viewHero();
            screenStep( 0 );
            touchAll();
            show();
            int wrong = 0;
            for ( int y = 26 * OUT_H / GAME_H + 1; y < 170 * OUT_H / GAME_H - 1; ++y )
                for ( int x = 630 * OUT_W / GAME_W + 1; x < 774 * OUT_W / GAME_W - 1; ++x )
                    wrong += before[y * OUT_W + x] != out[y * OUT_W + x];
            check( !wrong, "the small map after a town", wrong, more );
            printf( "seen from a town: %d tiles\n", more );
            return;
        }
    }

    /* the hero is put before each place that shows more */
    void places( const Archives & a )
    {
        hearAll( a.pictures );
        const Map & m = map();
        int met[256] = {};
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind & k = m.kind[t.kind];
            const int id = k.id;
            if ( t.z == NOWHERE || ( id != 13 && id != 15 && id != 27 && id != 37 && id != 58 && id != 60 ) || met[id] >= 6 )
                continue;
            int x = -1, y = -1;
            for ( int row = 0; row < 6; ++row )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[row] >> c & 1 )
                        x = t.x - c, y = t.y - row;
            for ( int time = 0; time < 2 && x >= 0 && y >= 0 && y + 1 < m.size; ++time ) {
                const Hero kept = me();
                me().x = static_cast<uint8_t>( x );
                me().y = static_cast<uint8_t>( y + 1 );
                me().z = t.z;
                me().points = me().most = 3000;
                me().steps = me().at = 0;
                all().have[GOLD] = 5000;
                worldSleep( false );
                worldLookAround();
                worldClick( x, y, t.z );
                static Ask q;
                const Seen was = now();
                if ( me().steps == 1 ) {
                    worldGo();
                    for ( int s = 0; s < 40 && me().walking; ++s )
                        worldStep( 50 );
                }
                if ( worldBattle() || !worldAsks( a.pictures, q ) ) { /* guarded, or in the water */
                    me() = kept;
                    break;
                }
                check( !q.title[0] && strlen( q.text ) > 20 && wellSaid( q.text ), "what it says", id, time );
                if ( !met[id]++ )
                    printf( "  %d: %s: %.100s\n", id, q.title, q.text );
                worldAnswer( 0 );
                hearAll( a.pictures );
                Seen want = was;
                const int gold = 5000 - world().have[GOLD];
                circle( want, me().x, me().y, me().z, 5 + me().can( SCOUTING ) );
                if ( id == 58 || id == 60 )
                    circle( want, x, y, t.z, 20 );
                if ( id == 13 ) {
                    static bool sold[3];
                    check( gold == ( sold[k.sub] ? 0 : 1000 ), "what a map costs", k.sub, gold );
                    sold[k.sub] = true;
                    for ( int n = 0; n < m.size * m.size * m.levels; ++n ) {
                        const bool below = n >= m.size * m.size, water = m.tile[n].terrain == 8, rock = m.tile[n].terrain == 9;
                        if ( k.sub == 0 ? water : ( k.sub == 2 ) == below && !water && !rock ) /* the sea on both levels */
                            want[n] = true;
                    }
                }
                if ( id == 37 )
                    for ( int n = 0; n < m.things; ++n ) {
                        const Kind & eye = m.kind[m.thing[n].kind];
                        if ( eye.id == 27 && eye.sub == k.sub && m.thing[n].z != NOWHERE )
                            for ( int row = 0; row < 6; ++row )
                                for ( int c = 0; c < 8; ++c )
                                    if ( eye.visit[row] >> c & 1 )
                                        circle( want, m.thing[n].x - c, m.thing[n].y - row, m.thing[n].z, 10 );
                    }
                const Seen is = now();
                check( is == want, "what a place shows", id, count( is ) - count( want ) );
                for ( int s = 0; s < 40; ++s ) { /* the view goes to the eyes */
                    screenStep( 400 );
                    if ( s % 5 == 1 )
                        same( "the picture after a place" );
                    if ( s % 20 == 6 )
                        bad += hold( a, out, "map", 10, [&]( const int x, const int y, h3::Tip & t ) { return mapTip( t, a, x, y ); }, [] { show(); }, []( const std::string & s ) { save( s ); } );
                    if ( s == 1 && met[id] == 1 )
                        save( "place" + std::to_string( id ) );
                }
            }
        }
        printf( "places visited:" );
        for ( int i = 0; i < 256; ++i )
            if ( met[i] )
                printf( " %d:%d", i, met[i] );
        printf( "\n" );
    }

    void saved()
    {
        std::vector<uint8_t> file;
        static std::vector<uint8_t> * to;
        to = &file;
        static MapHead head;
        check( worldSave( head, 0, []( const void * p, const uint32_t n ) {
                   to->insert( to->end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        const Seen was = now();
        me().x = static_cast<uint8_t>( map().size / 2 );
        worldLookAround();
        check( worldLoad( file.data(), static_cast<uint32_t>( file.size() ) ) && now() == was, "the saved one", count( was ), count( now() ) );
        /* a game from before the dark has no such piece */
        size_t at = 0;
        for ( size_t i = 0; i + 4 < file.size(); ++i )
            if ( !memcmp( &file[i], "SEEN", 4 ) || !memcmp( &file[i], "NEES", 4 ) )
                at = i;
        check( at, "the piece in the file" );
        file[at] = 'X';
        const uint32_t sum = crc32( crc32( 0, nullptr, 0 ), file.data(), static_cast<uInt>( file.size() - 4 ) );
        memcpy( &file[file.size() - 4], &sum, 4 );
        const bool ok = worldLoad( file.data(), static_cast<uint32_t>( file.size() ) );
        const Seen old = now();
        check( ok && within( old, was ) && worldSeen( me().x, me().y, me().z ), "a game of an older version", ok, count( old ) );
        printf( "saved: %zu bytes; %d tiles, %d if the game is an older one\n", file.size(), count( was ), count( old ) );
    }
}

/* the flag of a mine that is higher than the map is seen at the map's edge */
static void flagsAtEdge( const Archives & a )
{
    int high = 0, seen = 0;
    for ( int i = 0; i < 50 && !worldCalm(); ++i ) { /* what the first day tells */
        static Ask q;
        while ( worldAsks( a.pictures, q ) )
            worldAnswer( 0 );
        screenStep( 100 );
    }
    check( worldCheat( "vcmimap", -1, -1, -1 ) != CHEAT_NONE, "the map is not shown" );
    for ( int i = 0; i < map().things; ++i ) {
        Thing & t = const_cast<Map &>( map() ).thing[i];
        const Sprite * const s = map().kind[t.kind].sprite;
        if ( map().kind[t.kind].id != 53 || !s || ( t.y + 1 ) * 32 >= s->fullH )
            continue;
        const uint8_t was = t.owner;
        int n[2] = {};
        for ( const int owner : { 0, 1 } ) {
            t.owner = static_cast<uint8_t>( owner );
            viewSet( ( t.x - 9 ) * 32, 0, t.z );
            screenStep( 0 );
            touchAll();
            present( out, band, WINDOW, 0, 0, nullptr, nullptr, 0 );
            const int right = ( t.x + 1 ) * 32 - viewX() + 7;
            for ( int y = 7; y < 7 + 96; ++y )
                for ( int x = std::max( 7, right - s->fullW ); x < right && x < 601; ++x )
                    n[owner] += out[y * 640 + x] == PAL_PLAYER + owner;
        }
        ++high;
        seen += n[0] > 8 && n[1] > 8;
        save( "edge" );
        t.owner = was;
    }
    if ( high )
        printf( "%d mines higher than the map, the flags of %d are seen\n", high, seen );
    bad += high != seen;
    /* a tree before a mine does not hide whose it is */
    int mines = 0, hid = 0;
    for ( int i = 0; i < map().things; ++i ) {
        Thing & t = const_cast<Map &>( map() ).thing[i];
        if ( map().kind[t.kind].id != 53 || !map().kind[t.kind].sprite || t.x >= map().size || t.y >= map().size )
            continue;
        const uint8_t was = t.owner;
        int n = 0;
        viewSet( ( t.x - 9 ) * 32, ( t.y - 8 ) * 32, t.z );
        screenStep( 0 );
        for ( const int owner : { 0, 1 } ) {
            t.owner = static_cast<uint8_t>( owner );
            touchAll();
            present( out, band, WINDOW, 0, 0, nullptr, nullptr, 0 );
            if ( !owner )
                memcpy( before, out, sizeof out );
        }
        for ( size_t k = 0; k < sizeof out; ++k )
            n += out[k] == PAL_PLAYER + 1 && before[k] == PAL_PLAYER;
        t.owner = was;
        ++mines;
        if ( n < 8 )
            printf( "WRONG: the flag of the mine at %d, %d, %d is not seen\n", t.x, t.y, t.z ), ++hid;
    }
    printf( "%d mines, the flags of %d are hidden\n", mines, hid );
    bad += hid;
    /* the map's corners can be in the middle of the view, and the stone is around them */
    for ( int k = 0; k < 4; ++k ) {
        const int side = map().size * 32, far = k & 1 ? 9999 : -9999, low = k & 2 ? 9999 : -9999;
        viewSet( far, low, 0 );
        touchAll();
        present( out, band, WINDOW, 0, 0, nullptr, nullptr, 0 );
        save( "corner" + std::to_string( k ) );
        int tx = -1, ty = -1, wrong = 0;
        const auto drawn = []( const int at ) { return ( at + 1000 ) / 5 * 5 - 1000; }; /* the picture stands at whole fives */
        const int cx = 7 + ( k & 1 ? side - 1 : 0 ) - drawn( viewX() ), cy = 7 + ( k & 2 ? side - 1 : 0 ) - drawn( viewY() );
        wrong += !tileAt( cx, cy, tx, ty ) || tx != ( k & 1 ? map().size - 1 : 0 ) || ty != ( k & 2 ? map().size - 1 : 0 );
        wrong += tileAt( cx + ( k & 1 ? 1 : -1 ), cy, tx, ty ) || tileAt( cx, cy + ( k & 2 ? 1 : -1 ), tx, ty );
        if ( wrong )
            printf( "WRONG: the view at the corner %d\n", k ), ++bad;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3fog DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryBoard();
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !screenLoad( a, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    if ( world().now >= MOST_HEROES )
        return printf( "no hero\n0 wrong\n" ), 0;
    viewHero();
    screenStep( 0 );
    touchAll();
    show();
    save( "start" );
    dark();
    sight();
    places( a );
    fromTown( a );
    saved();
    h3::screenLoad( a, ADVENTURE, argv[2], true ); /* the map alone again */
    flagsAtEdge( a );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
