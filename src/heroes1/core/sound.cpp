/*
 * pico-heroes - see h1.h: the sounds of HEROES.AGG and the music of the CD's folder SOUND. Both are bare signed bytes, one channel,
 * 22050 Hz. The first core reads, the second one mixes: soundMix() and what it calls touch nothing but the memory.
 * Which sound belongs to what is in OpenHeroes1 (MIT, see h1.h); the code is our own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace h1
{
    namespace
    {
        constexpr int CHANNELS = 16, LOOPS = 4, KEPT = 48, FULL = 32768, FADE = FULL / ( SOUND_RATE / SOUND_BLOCK / 3 ); /* a third of a second */
        constexpr int EFFECTS = 15000, MUSIC = 13000; /* of FULL: several at once before the peaks are cut */
        constexpr uint32_t STORE = 768 * 1024, RING = 256 * 1024, PIECE = 32 * 1024;

        struct Kept /* a sound in the store */
        {
            char name[16]; /* none: free */
            uint32_t at, size;
        };
        struct Channel
        {
            const uint8_t * data;
            uint32_t size, pos;
            int gain;
            std::atomic<int> goal;
            int16_t kept;
            bool loop;
            uint32_t age;
            std::atomic<bool> on;
        };
        const Agg * agg;
        uint8_t * store;
        uint32_t storeAt, ages;
        Kept kept[KEPT] H3_COLD;
        Channel channel[CHANNELS];
        SoundCount figures;
        std::atomic<bool> mixing{ false };
        std::atomic<int> effects{ EFFECTS }, music{ MUSIC };

        /* ---- the music ---- */
        constexpr int TERRAINS = 7, TRACKS = 64, NONE = -1;
        uint8_t * ring;
        std::atomic<uint32_t> put{ 0 }, got{ 0 };
        std::atomic<bool> playing{ false }, last{ false };
        std::atomic<int> goal{ 0 }, near_{ 0 };
        char folder[64] H3_COLD;
        h3::File * song;
        uint32_t songSize, songAt, placeOf[TRACKS] H3_COLD;
        int now = NONE, wanted = NONE, screenTrack = NONE;
        bool changes;
        uint64_t absent; /* a bit for each track that is not there */

        constexpr uint64_t bits( std::initializer_list<int> l )
        {
            uint64_t b = 0;
            for ( const int i : l )
                b |= 1ull << i;
            return b;
        }
        constexpr uint64_t RESUMES = bits( { 0, 1, 2, 3, 4, 5, 6, TAVERN_SONG, MENU_SONG, RIVALS_SONG } );
        constexpr uint64_t ROUND = RESUMES | bits( { TOWN_SONG, TOWN_SONG + 1, TOWN_SONG + 2, TOWN_SONG + 3, 40, 41, 42, 53, TRIUMPH_SONG } );

        void waitMixer()
        {
            std::atomic_thread_fence( std::memory_order_seq_cst );
            while ( mixing.load() )
                ;
        }
        bool plays( const int k )
        {
            return std::any_of( channel, channel + CHANNELS, [k]( const Channel & c ) { return c.on.load() && c.kept == k; } );
        }
        /* a place in the store: what lies there goes, but not what is heard */
        int makeRoom( const uint32_t bytes )
        {
            uint32_t at = storeAt;
            for ( int rounds = 0; bytes && bytes <= STORE; ) {
                if ( at + bytes > STORE ) {
                    at = 0;
                    if ( ++rounds > 1 )
                        break;
                }
                const auto there = [&]( const Kept & k ) { return *k.name && k.at < at + bytes && at < k.at + k.size; };
                int busy = NONE, to = NONE;
                for ( int k = 0; k < KEPT; ++k )
                    if ( there( kept[k] ) && plays( k ) )
                        busy = k;
                if ( busy >= 0 ) {
                    at = kept[busy].at + kept[busy].size;
                    continue;
                }
                for ( int k = 0; k < KEPT; ++k ) {
                    if ( there( kept[k] ) )
                        *kept[k].name = 0;
                    if ( !*kept[k].name && !plays( k ) )
                        to = k;
                }
                for ( int k = 0; k < KEPT && to < 0; ++k )
                    if ( !plays( k ) )
                        to = k;
                if ( to < 0 )
                    return NONE;
                kept[to] = { "", at, bytes };
                storeAt = at + bytes;
                return to;
            }
            return NONE;
        }
        int fetch( const char * const name )
        {
            for ( int k = 0; k < KEPT; ++k )
                if ( !strcmp( kept[k].name, name ) )
                    return k;
            const uint32_t size = agg->sizeOf( name );
            if ( !size ) {
                ++figures.missing;
            printf( "h1: there is no sound %s\n", name );
                return NONE;
            }
            const int k = makeRoom( size );
            if ( k < 0 || !agg->read( name, store + kept[k].at, size ) )
                return NONE;
            ++figures.loads;
            strncpy( kept[k].name, name, sizeof kept[k].name - 1 );
            return k;
        }
        void begin( Channel & c, const int k, const bool loop, const int gain, const int to )
        {
            c.data = store + kept[k].at;
            c.size = kept[k].size;
            c.pos = 0;
            c.kept = static_cast<int16_t>( k );
            c.gain = gain;
            c.goal = to;
            c.loop = loop;
            c.age = ++ages;
            c.on.store( true, std::memory_order_release );
        }
        int part( const int percent )
        {
            return std::clamp( percent, 0, 100 ) * FULL / 100;
        }

        /* ---- the second core ---- */
        void H3_FAST( mixBytes )( int32_t * const to, const uint8_t * const from, const int n, const int gain )
        {
            for ( int i = 0; i < n; ++i )
                to[i] += static_cast<int8_t>( from[i] ) * gain >> 7;
        }
        int nearer( const int is, const int to )
        {
            return is < to ? std::min( is + FADE, to ) : std::max( is - FADE, to );
        }
    }

    void soundMix( int16_t * const frames )
    {
        int32_t sum[SOUND_BLOCK] = {};
        mixing.store( true );
        std::atomic_thread_fence( std::memory_order_seq_cst );
        const int level = effects.load( std::memory_order_relaxed );
        for ( Channel & c : channel ) {
            if ( !c.on.load( std::memory_order_acquire ) )
                continue;
            c.gain = nearer( c.gain, c.goal.load( std::memory_order_relaxed ) );
            if ( !c.gain && !c.goal.load( std::memory_order_relaxed ) ) {
                c.on.store( false, std::memory_order_release );
                continue;
            }
            for ( int i = 0; i < SOUND_BLOCK; ) {
                const int n = static_cast<int>( std::min<uint32_t>( SOUND_BLOCK - i, c.size - c.pos ) );
                mixBytes( sum + i, c.data + c.pos, n, c.gain * level >> 15 );
                c.pos += n;
                i += n;
                if ( c.pos == c.size ) {
                    c.pos = 0;
                    if ( !c.loop ) {
                        c.on.store( false, std::memory_order_release );
                        break;
                    }
                }
            }
        }
        if ( const int loud = music.load( std::memory_order_relaxed ); loud && playing.load( std::memory_order_acquire ) ) {
            const int is = nearer( near_.load( std::memory_order_relaxed ), goal.load( std::memory_order_relaxed ) );
            near_.store( is, std::memory_order_release );
            const uint32_t from = got.load( std::memory_order_relaxed );
            const int n = is ? static_cast<int>( std::min<uint32_t>( put.load( std::memory_order_acquire ) - from, SOUND_BLOCK ) ) : 0;
            const int first = std::min<int>( n, static_cast<int>( RING - ( from & ( RING - 1 ) ) ) );
            mixBytes( sum, ring + ( from & ( RING - 1 ) ), first, is * loud >> 15 );
            mixBytes( sum + first, ring, n - first, is * loud >> 15 );
            got.store( from + n, std::memory_order_release );
            if ( is && !n && last.load() )
                playing.store( false, std::memory_order_release );
        }
        std::atomic_thread_fence( std::memory_order_seq_cst );
        mixing.store( false );
        for ( int i = 0; i < SOUND_BLOCK; ++i ) {
            constexpr int32_t KNEE = 24576;
            const int32_t v = sum[i], bent = v > KNEE ? KNEE + ( ( v - KNEE ) >> 2 ) : v < -KNEE ? -KNEE + ( ( v + KNEE ) >> 2 ) : v;
            frames[2 * i] = frames[2 * i + 1] = static_cast<int16_t>( std::clamp<int32_t>( bent, -32768, 32767 ) );
        }
    }

    /* ---- the first core ---- */
    bool soundOpen( const Agg & a, const char * const songs )
    {
        if ( store )
            return true;
        agg = &a;
        strncpy( folder, songs, sizeof folder - 1 );
        memset( kept, 0, sizeof kept );
        memset( placeOf, 0, sizeof placeOf );
        ring = static_cast<uint8_t *>( bigAlloc( RING ) );
        store = static_cast<uint8_t *>( bigAlloc( STORE ) );
        return store;
    }
    void soundLevel( const int e, const int m )
    {
        /* 0: none, 1 the loudest, 10 the softest */
        const auto by = []( const int l, const int gain ) { return l < 1 || l > 10 ? 0 : gain * ( 11 - l ) / 10; };
        effects = by( e, EFFECTS );
        music = by( m, MUSIC );
    }
    void sound( const char * const name, const int percent )
    {
        if ( !store )
            return;
        ++figures.asked;
        if ( !effects.load() )
            return;
        const int k = fetch( name );
        if ( k < 0 )
            return;
        /* a free channel; the same one three times is enough; else the oldest gives way */
        Channel *free = nullptr, *old = channel, *same = nullptr;
        int times = 0;
        for ( Channel * c = channel; c < channel + CHANNELS - LOOPS; ++c ) {
            if ( !c->on.load() ) {
                free = c;
                continue;
            }
            if ( !old->on.load() || c->age < old->age )
                old = c;
            if ( c->kept == k ) {
                ++times;
                if ( !same || c->age < same->age )
                    same = c;
            }
        }
        Channel & c = *( times >= 3 ? same : free ? free : old );
        c.on = false;
        waitMixer();
        begin( c, k, false, part( percent ), part( percent ) );
    }
    void soundOf( const char * const row, const int number, const int percent )
    {
        char name[16];
        snprintf( name, sizeof name, "%s%02d.82m", row, number );
        sound( name, percent );
    }
    void soundPick()
    {
        static uint32_t seed = 1;
        seed = seed * 1103515245 + 12345 + static_cast<uint32_t>( h3::nowUs() );
        soundOf( "pickup", 1 + static_cast<int>( ( seed >> 16 ) % 5 ), 100 );
    }
    void soundAround( const Around * const list, int n )
    {
        if ( !store )
            return;
        n = effects.load() ? std::min( n, LOOPS ) : 0;
        bool has[LOOPS] = {};
        Channel * const mine = channel + CHANNELS - LOOPS;
        for ( int i = 0; i < LOOPS; ++i ) {
            if ( !mine[i].on.load() )
                continue;
            int to = 0;
            for ( int k = 0; k < n; ++k ) {
                char name[16];
                snprintf( name, sizeof name, "loop%04d.82m", list[k].loop );
                if ( !has[k] && !strcmp( kept[mine[i].kept].name, name ) ) {
                    has[k] = true;
                    to = part( list[k].percent );
                }
            }
            mine[i].goal = to;
        }
        for ( int k = 0; k < n; ++k )
            for ( int i = 0; i < LOOPS && !has[k]; ++i )
                if ( !mine[i].on.load() ) { /* none is free while the last ones fade: the next time */
                    char name[16];
                    snprintf( name, sizeof name, "loop%04d.82m", list[k].loop );
                    has[k] = true;
                    ++figures.asked;
                    if ( const int f = fetch( name ); f >= 0 )
                        begin( mine[i], f, true, 0, part( list[k].percent ) );
                }
    }
    void soundQuiet()
    {
        for ( Channel & c : channel )
            c.goal = 0;
    }

    namespace
    {
        void turnTo( const int track )
        {
            if ( track == wanted )
                return;
            wanted = track;
            changes = true;
            if ( now >= 0 && now < TERRAINS )
                goal = 0; /* it fades first; any other is cut */
            else
                playing = false;
        }
        bool bring()
        {
            const uint32_t at = put.load(), into = at & ( RING - 1 ), n = std::min( std::min( PIECE, RING - into ), songSize - songAt );
            if ( !n || !h3::fileStream( song, songAt, ring + into, n ) ) {
                last = true;
                return false;
            }
            songAt += n;
            put.store( at + n, std::memory_order_release );
            if ( songAt >= songSize ) {
                songAt = 0;
                last = !( ROUND >> now & 1 );
            }
            return !last.load();
        }
        void change()
        {
            changes = playing = false;
            waitMixer();
            if ( song ) {
                if ( RESUMES >> now & 1 ) { /* where it is left, in whole pieces: the ring may hold its end and its beginning */
                    const uint32_t behind = ( put.load() - got.load() ) % songSize;
                    placeOf[now] = ( ( songAt + songSize - behind ) % songSize ) & ~511u;
                }
                h3::fileClose( song );
                song = nullptr;
            }
            now = wanted;
            if ( now < 0 || absent >> now & 1 )
                return;
            char path[96];
            snprintf( path, sizeof path, "%s/heroes%02d.82m", folder, now );
            song = h3::fileOpen( path, false );
            songSize = song ? h3::fileSize( song ) : 0;
            if ( songSize < 512 ) {
                if ( song )
                    h3::fileClose( song );
                song = nullptr;
                absent |= 1ull << now;
                return;
            }
            songAt = RESUMES >> now & 1 && placeOf[now] < songSize ? placeOf[now] : 0;
            put = got = 0;
            last = false;
            near_ = now < TERRAINS ? 0 : FULL;
            goal = FULL;
            if ( bring() )
                bring();
            playing = true;
        }
    }
    void musicPlay( const int track )
    {
        screenTrack = track;
        turnTo( track );
    }
    void musicOnce( const int track )
    {
        if ( ring && music.load() && track >= 0 && !( absent >> track & 1 ) )
            turnTo( track );
    }
    void soundFeed()
    {
        static bool busy; /* reading calls alive() */
        if ( busy || !ring || !music.load() )
            return;
        busy = true;
        if ( !changes && !playing.load() && wanted != screenTrack ) /* the one that came between is over, or is not there */
            turnTo( screenTrack );
        if ( changes && ( !playing.load() || !near_.load() ) )
            change();
        else if ( song && !changes && !last.load() && RING - ( put.load() - got.load() ) >= PIECE )
            bring();
        busy = false;
    }
    int songFor( const int kind )
    {
        static const uint8_t SONG[][2] = { { A_MINE, 23 },       { A_SAWMILL, 23 },  { A_CAVE, 23 },      { A_BUOY, 20 },    { AN_OASIS, 20 },  { A_SKELETON, 28 }, { A_CHEST, 28 },    { A_CAMPFIRE, 28 }, { A_WATERMILL, 28 },
                                           { A_WINDMILL, 28 },   { A_DEMON, 7 },     { A_RING, 8 },       { A_FOUNTAIN, 24 }, { A_GAZEBO, 9 },  { A_LAMP, 10 },     { A_HUT, 22 },      { A_HOUSE, 22 },    { A_CABIN, 22 },
                                           { A_LOG_CABIN, 22 },  { A_SNOW_CABIN, 22 }, { A_TENT, 15 },    { A_GRAVEYARD, 11 }, { DRAGON_CITY, 12 }, { A_LIGHTHOUSE, 26 }, { AN_OBELISK, 21 }, { A_SHRINE, 27 }, { A_STATUE, 14 },
                                           { LITHS, 16 },        { A_WAGON, 17 },    { A_WHIRLPOOL, 25 } };
        for ( const auto & s : SONG )
            if ( s[0] == kind )
                return s[1];
        return NONE;
    }
    SoundCount soundCount()
    {
        figures.now = static_cast<int>( std::count_if( channel, channel + CHANNELS, []( const Channel & c ) { return c.on.load(); } ) );
        figures.song = playing.load() ? now : NONE;
        return figures;
    }
}
