/*
 * pico-heroes3 - the sounds on the PC: h3sound DATA-DIR MUSIC-DIR [OUT-DIR [MAP]]. Every name in the tables is in the archives;
 * all the sounds come out of the mixer to their ends; loops, fades, the store when it is full; the tunes change, come
 * back to where they were, end; the films' sound is as long as they are; what is heard on the map as the hero is put about.
 * OUT-DIR: all the sounds and the films' as raw 16 bit stereo, to be compared with another decoder's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../src/heroes3/core/cues.h"
#include "../src/heroes3/core/film.h"
#include "../src/heroes3/core/scene.h"
#include "../src/heroes3/core/world.h"
#include "platform.h"

using namespace h3;

namespace
{
    int bad;
    void check( const bool good, const std::string & what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what.c_str(), a, b );
    }
    int16_t block[SOUND_BLOCK * 2];
    /* so many blocks; gives the loudest value */
    int mix( const int blocks, std::vector<int16_t> * const to = nullptr )
    {
        int most = 0;
        for ( int i = 0; i < blocks; ++i ) {
            soundMix( block );
            soundFeed();
            for ( const int16_t v : block )
                most = std::max( most, std::abs( static_cast<int>( v ) ) );
            if ( to )
                to->insert( to->end(), block, block + SOUND_BLOCK * 2 );
        }
        return most;
    }
    void write( const std::string & name, const std::vector<int16_t> & v )
    {
        if ( FILE * const f = fopen( name.c_str(), "wb" ) ) {
            fwrite( v.data(), 2, v.size(), f );
            fclose( f );
        }
    }
    constexpr int SECOND = SOUND_RATE / SOUND_BLOCK;
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h3sound DATA-DIR MUSIC-DIR [OUT-DIR [MAP]]\n" ), 1;
    const std::string data = argv[1], out = argc > 3 ? argv[3] : "";
    check( !soundPlay( "BUTTON" ) && !mix( 4 ), "silence before it is open" );
    const size_t before = wordless();
    check( soundOpen( argv[1], argv[2] ), "the archive" );
    printf( "%zu KB for the sounds\n", ( memoryNow - before ) / 1024 );
    check( memoryNow - before <= SOUND_MEMORY + 64 * 1024, "the memory", int( ( memoryNow - before ) / 1024 ) );
    soundLevel( SOUND_LEVELS, 0 );

    /* the names */
    std::set<std::string> names = { "BUTTON", "NEWDAY", "NEWWEEK", "NEWMONTH", "NWHEROLV", "BUILDTWN", "DIGSOUND", "ULTIMATEARTIFACT", "KILLFADE", "LOOPOCEA", "GOODLUCK", "GOODMRLE", "BADMRLE", "DEATHBLO",
                                    "DRAINLIF", "REGENER", "MANADRAI", "FEAR", "MAGICRES", "WALLHIT", "WALLMISS", "DRAWBRG", "KEEPSHOT", "QUIKSAND", "LANDKILL", "FIREWALL", "HORSE10" };
    for ( int i = 0; i < 10; ++i ) {
        names.insert( "HORSE0" + std::to_string( i ) );
        if ( i != 8 )
            names.insert( "HORSE2" + std::to_string( i ) );
        if ( i < 8 )
            names.insert( "BATTLE0" + std::to_string( i ) );
        if ( i && i < 8 )
            names.insert( "PICKUP0" + std::to_string( i ) );
    }
    int without = 0;
    for ( int who = 0; who < FIGHTING; ++who )
        for ( int k = 0; k < CREATURE_CUES; ++k ) {
            char s[17];
            if ( creatureSoundName( who, static_cast<CreatureSound>( k ), s ) && !soundThere( s ) ) {
                ++without;
                printf( " no %s (creature %d)", s, who );
            }
            else if ( s[0] )
                names.insert( s );
            else
                check( k > SOUND_WINCE || ( who >= 122 && who <= 128 && who % 2 == 0 ), "a creature without a sound", who, k );
        }
    printf( "\n%d of the creatures' names are not in the archives\n", without );
    for ( int i = 0; i < SPELLS + BEASTLY; ++i )
        if ( spellSoundName( i )[0] )
            names.insert( spellSoundName( i ) );
    for ( int id = 0; id < 256; ++id )
        for ( int sub = 0; sub < 256; ++sub )
            for ( const char * const s : { placeAround( id, sub ), placeVisit( id, sub ) } )
                if ( s[0] )
                    names.insert( s );

    /* each of them to its end, alone */
    double all = 0;
    for ( const std::string & s : names ) {
        check( soundThere( s.c_str() ), "there is no " + s );
        const uint32_t n = soundPlay( s.c_str() );
        std::vector<int16_t> v;
        int most = 0, blocks = 0;
        for ( ; soundPlays( n ) && blocks < 20 * SECOND; ++blocks )
            most = std::max( most, mix( 1, &v ) );
        check( n && most > 300 && blocks < 20 * SECOND, s + " is heard", most, blocks );
        all += double( blocks ) / SECOND;
        if ( !out.empty() )
            write( out + "/" + s + ".raw", v );
    }
    printf( "%zu sounds, %.0f s\n", names.size(), all );
    check( !mix( 4 ), "silence after them" );

    /* many at once, more than there are channels and memory for */
    std::vector<std::string> list( names.begin(), names.end() );
    uint32_t r = 1;
    const auto roll = [&r]( const uint32_t m ) { return ( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m; };
    const uint32_t loop = soundLoop( "HORSE22" );
    for ( int i = 0; i < 4000; ++i ) {
        soundPlay( list[roll( uint32_t( list.size() ) )].c_str(), int( roll( 101 ) ) );
        mix( int( roll( 12 ) ) );
    }
    check( soundPlays( loop ), "a loop lives on" );
    soundStop( loop );
    mix( SECOND / 2 );
    check( !soundPlays( loop ), "till it is stopped" );
    soundStopAll();
    mix( SECOND / 2 );
    check( !mix( 2 ) && !soundStats().channels, "all of them stop" );

    /* around the hero */
    for ( int i = 0; i < 3000; ++i ) {
        Around a[MOST_AROUND];
        const int n = int( roll( MOST_AROUND + 1 ) );
        for ( int k = 0; k < n; ++k )
            a[k] = { list[( roll( 5 ) * 5 + k ) % list.size()].c_str(), int( roll( 100 ) ) };
        soundAround( a, n );
        mix( int( roll( 60 ) ) );
        check( soundStats().channels <= MOST_AROUND, "no more of them", soundStats().channels );
    }
    soundAround( nullptr, 0 );
    mix( SECOND / 2 );
    check( !soundStats().channels, "and none" );

    /* the tunes */
    soundLevel( 0, SOUND_LEVELS );
    for ( const char * const s : { "MainMenu", "Dirt", "Sand", "Grass", "Snow", "Swamp", "Rough", "Underground", "Lava", "Water", "AITheme0", "AITheme1", "AITheme2", "CstleTown", "Rampart", "TowerTown", "InfernoTown",
                                   "necroTown", "Dungeon", "StrongHold", "FortressTown", "ElemTown", "COMBAT01", "COMBAT02", "COMBAT03", "COMBAT04", "Win Battle", "Defend Castle", "LoseCombat", "Retreat Battle",
                                   "Surrender Battle", "LoseCastle", "Win Scenario", "UltimateLose" } ) {
        musicPlay( s, false );
        check( !strcmp( musicNow(), s ), std::string( s ) + " comes" );
        check( mix( 4 * SECOND ) > 300, std::string( s ) + " is heard" );
    }
    musicPlay( "Win Battle", false );
    int blocks = 0;
    for ( ; musicNow()[0] && blocks < 60 * SECOND; ++blocks )
        mix( 1 );
    check( blocks > 3 * SECOND && blocks < 60 * SECOND && !mix( 4 ), "a tune ends by itself", blocks );
    /* where it was left: what comes then is what would have come */
    std::vector<int16_t> whole, first, second;
    musicPlay( "Grass" );
    mix( 14 * SECOND, &whole );
    musicStop();
    mix( SECOND );
    check( !musicNow()[0] && !mix( 4 ), "it stops" );
    musicPlay( "Grass" ); /* from the beginning: twice the same */
    mix( SECOND, &first );
    musicPlay( "Dirt" );
    mix( SECOND );
    musicPlay( "Grass", true, true );
    mix( 3 * SECOND, &second );
    const auto loud = []( const std::vector<int16_t> & v, const size_t from, const size_t n ) {
        double e = 0;
        for ( size_t i = from; i < from + n && i < v.size(); ++i )
            e += double( v[i] ) * v[i];
        return e;
    };
    size_t at = 0;
    double best = 1e30;
    const size_t probe = 2 * SOUND_RATE * 2, length = 8192;
    for ( size_t i = 0; i + length < whole.size(); i += 2 ) {
        double e = 0;
        for ( size_t k = 0; k < length && e < best; k += 2 ) {
            const double d = whole[i + k] - second[probe + k];
            e += d * d;
        }
        if ( e < best )
            best = e, at = i;
    }
    const double error = best / std::max( 1.0, loud( second, probe, length ) / 2 ), seconds = double( at ) / 2 / SOUND_RATE;
    printf( "Grass went on where it was: %.2f s after its beginning, error %.4f\n", seconds, error );
    check( error < 0.01 && seconds > 2.5 && seconds < 5, "a tune goes on", int( seconds * 100 ), int( error * 1000 ) );
    check( soundStats().dry < 8, "the music comes in time", int( soundStats().dry ) );
    musicPlay( "there is no such tune" );
    check( !mix( SECOND ) || !mix( SECOND ), "a tune that is not there" );
    musicPlay( "MainMenu" );
    check( mix( 2 * SECOND ) > 300, "and one that is" );
    musicStop();
    mix( SECOND );

    /* the films */
    soundLevel( SOUND_LEVELS, 0 );
    for ( const char * const s : { "HSANIM.SMK", "HSLOOP.SMK", "LOSEGAME.SMK" } ) {
        Film f;
        if ( !f.open( argv[1], s ) ) {
            check( false, std::string( "no film " ) + s );
            continue;
        }
        std::vector<int16_t> v;
        double owed = 0;
        int frames = 0, most = 0;
        while ( f.next() ) {
            ++frames;
            if ( frames == 1 )
                continue;
            owed += f.ms / 1000.0 * SOUND_RATE / SOUND_BLOCK;
            const int n = int( owed );
            owed -= n;
            most = std::max( most, mix( n, &v ) );
        }
        while ( f.sound().has() && v.size() < 200u * SOUND_RATE )
            mix( 1, &v );
        printf( "%s: %d frames of %d ms, %.2f s of sound%s, the loudest %d\n", s, frames, f.ms, double( v.size() ) / 2 / SOUND_RATE, f.sound().size ? "" : " (it has none)", most );
        check( frames == f.frames, "all its frames", frames, f.frames );
        check( !f.sound().size || most > 300, "a film is heard", most );
        if ( !out.empty() )
            write( out + "/" + s + ".film", v );
        f.drop();
        check( !mix( 4 ), "silence after it" );
    }

    /* the map */
    if ( argc > 4 ) {
        Archives a;
        check( a.open( data.c_str() ) && swapOpen( ( out + "/swap.bin" ).c_str(), a.sprites ) && textLoad( a.pictures ) && screenLoad( a, ADVENTURE, argv[4], true ), lastError ? lastError : "the map" );
        if ( !bad && worldPlays() ) {
            World & w = const_cast<World &>( world() );
            Hero & h = w.list[w.now];
            soundLevel( SOUND_LEVELS, SOUND_LEVELS );
            std::set<std::string> tunes;
            int heard = 0, tries = 0;
            for ( int y = 1; y < map().size; y += 5 )
                for ( int x = 1; x < map().size; x += 5, ++tries ) {
                    h.x = static_cast<uint8_t>( x );
                    h.y = static_cast<uint8_t>( y );
                    cuesStep( CUE_MAP );
                    mix( 2 );
                    cuesStep( CUE_NOTHING );
                    cuesStep( CUE_MAP );
                    tunes.insert( musicNow() );
                    heard += soundStats().channels > 0;
                    mix( 130 );
                }
            printf( "%d of %d tiles are not silent; the ground's tunes:", heard, tries );
            for ( const std::string & s : tunes )
                printf( " %s", s.c_str() );
            printf( "\n" );
            check( heard > 0 && !tunes.empty() && !tunes.count( "" ), "what is heard on the map" );
            for ( int i = 0; i < worldTowns() && i < 9; ++i ) {
                cuesStep( CUE_TOWN, i );
                check( mix( 2 * SECOND ) > 100, "a town is heard", i );
            }
            cuesStep( CUE_BATTLE );
            for ( int i = 0; i < 12 * 60; ++i ) {
                cuesStep( CUE_BATTLE );
                mix( SECOND / 60 );
            }
            check( !strncmp( musicNow(), "COMBAT", 6 ), std::string( "a battle's tune: " ) + musicNow() );
            cuesFought( "Win Battle" );
            mix( SECOND );
            cuesStep( CUE_BATTLE );
            check( !strcmp( musicNow(), "Win Battle" ), musicNow() );
        }
    }
    printf( bad ? "%d things are WRONG\n" : "ok\n", bad );
    return bad != 0;
}
