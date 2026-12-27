/*
 * pico-heroes - see sound.h.
 *
 * The sounds are IMA ADPCM as they lie in the archive; they stay so in a ring of memory, where the
 * oldest make room for new ones, and are unpacked while they are mixed.
 *
 * The two cores: a channel's `on` set gives it to the mixer, which takes it away by itself at the end; the
 * first core clears it and waits till no block is being mixed.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sound.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <strings.h>

#include "mp3.h"

namespace h3
{
    namespace
    {
        constexpr uint32_t STORE = 320 * 1024, MUSIC = 64 * 1024, PIECE = 8192;
        constexpr int CHANNELS = 8 + MOST_AROUND, MOST_KEPT = 64;
        constexpr int FULL = 1 << 15;
        constexpr int SOUND_GAIN = 22000, MUSIC_GAIN = 17000; /* of FULL: several at once before the peaks are cut */
        constexpr int FADE = FULL / ( SOUND_RATE / SOUND_BLOCK / 3 ); /* a third of a second */

        struct Entry
        {
            char name[17];
            uint8_t archive;
            uint32_t at, bytes;
        };
        struct Kept
        {
            int entry = -1;
            uint32_t at, bytes; /* in the store: the file */
            uint32_t data, size;
            uint16_t align;
            uint8_t channels;
        };
        struct Channel
        {
            const uint8_t * data;
            uint32_t size, block; /* block: where the one played begins */
            int n;                /* the frame in it */
            int align, value[2], index[2];
            int gain;
            std::atomic<int> goal{ 0 };
            std::atomic<bool> on{ false };
            uint8_t channels;
            bool loop, ends; /* ends: when goal is reached */
            int16_t kept;
            uint32_t number;
        };

        Entry * entries;
        int entryCount;
        File * archives[2];
        uint8_t * store;
        uint32_t storeAt;
        Kept kept[MOST_KEPT] H3_COLD;
        Channel channel[CHANNELS];
        uint32_t numbers;
        uint8_t * voice; /* soundSpeak()'s */
        uint32_t voiceNumber;
        SoundStats figures;
        std::atomic<bool> mixing{ false };
        std::atomic<int> soundGain{ SOUND_GAIN }, musicGain{ MUSIC_GAIN };
        std::atomic<Pipe *> film{ nullptr };

        /* ---- the music ---- */
        struct Place
        {
            char name[24];
            uint32_t at;
        };
        Mp3 mp3;
        Pipe pipe;
        void ( *feeder )();
        std::atomic<bool> musicOn{ false };
        std::atomic<int> musicGoal{ 0 }, musicNear{ 0 }; /* the way to the one it was */
        std::atomic<uint32_t> dry{ 0 };
        char folder[160] H3_COLD;
        char now[24], wanted[24]; /* wanted: comes after now has faded */
        bool changes, nowRound, wantedRound, wantedResumes;
        File * song;
        uint32_t songSize, songAt;
        Place places[12] H3_COLD;
        int placeNext;

        inline uint32_t le32( const uint8_t * p )
        {
            return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
        }

        void waitMixer()
        {
            std::atomic_thread_fence( std::memory_order_seq_cst );
            while ( mixing.load() )
                ;
        }

        int find( const char * name )
        {
            int from = 0, to = entryCount;
            while ( from < to ) {
                const int middle = ( from + to ) / 2, c = strcasecmp( entries[middle].name, name );
                if ( !c )
                    return middle;
                if ( c < 0 )
                    from = middle + 1;
                else
                    to = middle;
            }
            return -1;
        }

        /* adds what the archive has and the ones before it have not */
        void directory( const char * folder, const char * file, const int number )
        {
            char path[200];
            snprintf( path, sizeof path, "%s/%s", folder, file );
            File * const f = fileOpen( path, false );
            uint8_t top[4];
            if ( !f )
                return;
            const uint32_t size = fileSize( f );
            uint32_t n = 0;
            uint8_t * in = nullptr;
            Entry * both = nullptr;
            if ( fileRead( f, 0, top, 4 ) && ( n = le32( top ) ) < 5000 && n * 48 + 4 < size && ( in = static_cast<uint8_t *>( bigAlloc( n * 48 ) ) )
                 && ( both = static_cast<Entry *>( bigAlloc( ( n + entryCount ) * sizeof( Entry ) ) ) ) && fileRead( f, 4, in, n * 48 ) ) {
                if ( entryCount )
                    memcpy( both, entries, entryCount * sizeof( Entry ) );
                int count = entryCount;
                for ( uint32_t i = 0; i < n; ++i ) {
                    const uint8_t * const p = in + i * 48;
                    Entry e = {};
                    for ( int k = 0; k < 16 && p[k]; ++k )
                        e.name[k] = static_cast<char>( p[k] );
                    if ( char * const dot = strchr( e.name, '.' ) )
                        *dot = 0;
                    e.archive = static_cast<uint8_t>( number );
                    e.at = le32( p + 40 );
                    e.bytes = le32( p + 44 );
                    if ( e.at < size && e.bytes <= size - e.at && find( e.name ) < 0 )
                        both[count++] = e;
                }
                qsort( both, count, sizeof( Entry ), []( const void * a, const void * b ) { return strcasecmp( static_cast<const Entry *>( a )->name, static_cast<const Entry *>( b )->name ); } );
                std::swap( entries, both );
                const bool any = count > entryCount;
                entryCount = count;
                if ( any )
                    archives[number] = f;
            }
            bigFree( in );
            bigFree( both );
            if ( archives[number] != f )
                fileClose( f );
        }

        bool plays( const int k )
        {
            for ( const Channel & c : channel )
                if ( c.on.load() && c.kept == k )
                    return true;
            return false;
        }

        /* a place in the store: what lies there goes, but not what is heard */
        int makeRoom( const uint32_t bytes )
        {
            if ( bytes > STORE )
                return -1;
            uint32_t at = storeAt;
            for ( int rounds = 0; rounds < 2; ) {
                if ( at + bytes > STORE ) {
                    at = 0;
                    ++rounds;
                }
                bool free = true;
                for ( int k = 0; k < MOST_KEPT && free; ++k )
                    if ( kept[k].entry >= 0 && kept[k].at < at + bytes && at < kept[k].at + kept[k].bytes && plays( k ) ) {
                        at = kept[k].at + kept[k].bytes;
                        free = false;
                    }
                if ( !free )
                    continue;
                int to = -1;
                for ( int k = 0; k < MOST_KEPT; ++k ) {
                    if ( kept[k].entry >= 0 && kept[k].at < at + bytes && at < kept[k].at + kept[k].bytes )
                        kept[k].entry = -1;
                    if ( kept[k].entry < 0 )
                        to = k;
                }
                for ( int k = 0; k < MOST_KEPT && to < 0; ++k ) /* a lot of small ones */
                    if ( !plays( k ) )
                        kept[to = k].entry = -1;
                if ( to < 0 )
                    return -1;
                kept[to].at = at;
                kept[to].bytes = bytes;
                storeAt = at + bytes;
                return to;
            }
            return -1;
        }

        /* a file's head: where the sound is in it, from base on */
        bool wave( const uint8_t * const base, const uint32_t at, const uint32_t bytes, const char * const name, Kept & t )
        {
            const uint8_t * const w = base + at;
            if ( bytes < 60 || memcmp( w, "RIFF", 4 ) || memcmp( w + 8, "WAVE", 4 ) )
                return false;
            uint32_t format = 0, rate = 0;
            t.size = 0;
            for ( uint32_t p = 12; p + 8 <= bytes && !t.size; ) {
                const uint32_t n = le32( w + p + 4 );
                if ( !memcmp( w + p, "fmt ", 4 ) && p + 24 <= bytes ) {
                    format = w[p + 8] | w[p + 9] << 8;
                    t.channels = w[p + 10];
                    rate = le32( w + p + 12 );
                    t.align = static_cast<uint16_t>( w[p + 20] | w[p + 21] << 8 );
                }
                else if ( !memcmp( w + p, "data", 4 ) ) {
                    t.data = at + p + 8;
                    t.size = std::min( n, bytes - p - 8 );
                }
                if ( n > bytes )
                    break;
                p += 8 + n + ( n & 1 );
            }
            if ( format != 17 || rate != SOUND_RATE || t.channels < 1 || t.channels > 2 || t.align < 8 || t.align % ( 4 * t.channels ) || t.size <= 4u * t.channels ) {
                printf( "h3: the sound %s is of another kind: %lu, %lu Hz\n", name, static_cast<unsigned long>( format ), static_cast<unsigned long>( rate ) );
                return false;
            }
            return true;
        }

        /* the sound in the memory, -1: there is none */
        int fetch( const char * name )
        {
            const int e = store ? find( name ) : -1;
            if ( e < 0 )
                return -1;
            for ( int k = 0; k < MOST_KEPT; ++k )
                if ( kept[k].entry == e )
                    return k;
            const Entry & from = entries[e];
            /* whole sectors: straight into the memory */
            const uint32_t skip = from.at & 511, bytes = std::min( ( skip + from.bytes + 511 ) & ~511u, fileSize( archives[from.archive] ) - ( from.at - skip ) );
            const int k = makeRoom( ( bytes + 511 ) & ~511u );
            const uint64_t t0 = nowUs();
            if ( k < 0 || !fileStream( archives[from.archive], from.at - skip, store + kept[k].at, bytes ) )
                return -1;
            ++figures.loads;
            figures.loadBytes += bytes;
            figures.loadWorst = std::max( figures.loadWorst, static_cast<uint32_t>( nowUs() - t0 ) );
            Kept & t = kept[k];
            if ( !wave( store, t.at + skip, from.bytes, name, t ) )
                return -1; /* it is not kept: the entry was not set */
            t.entry = e;
            return k;
        }

        void begin( Channel & c, const uint8_t * const base, const Kept & of, const int k, const bool loop, const int gain, const int goal )
        {
            c.data = base + of.data;
            c.size = of.size;
            c.align = of.align;
            c.channels = of.channels;
            c.kept = static_cast<int16_t>( k );
            c.block = 0;
            c.n = 0;
            c.gain = gain;
            c.goal = goal;
            c.loop = loop;
            c.ends = false;
            c.number = ++numbers ? numbers : ++numbers;
            c.on.store( true, std::memory_order_release );
        }

        int percentGain( const int percent )
        {
            return std::clamp( percent, 0, 100 ) * FULL / 100;
        }

        uint32_t take( const uint8_t * const base, const Kept & of, const int k, const int percent, const bool loop )
        {
            Channel * to = nullptr;
            for ( int i = 0; i < CHANNELS - MOST_AROUND; ++i ) {
                Channel & c = channel[i];
                if ( !c.on.load() ) {
                    to = &c;
                    break;
                }
                if ( !c.loop && ( !to || c.number < to->number ) )
                    to = &c; /* all are taken: the oldest gives way */
            }
            if ( !to )
                return 0;
            to->on = false;
            waitMixer();
            begin( *to, base, of, k, loop, percentGain( percent ), percentGain( percent ) );
            return to->number;
        }
        uint32_t play( const char * name, const int percent, const bool loop )
        {
            if ( !soundGain.load() )
                return 0;
            const int k = fetch( name );
            return k < 0 ? 0 : take( store, kept[k], k, percent, loop );
        }

        /* ---- the second core ---- */
        const int16_t STEPS[89] = { 7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,   23,   25,   28,   31,   34,   37,   41,   45,    50,    55,    60,
                                    66,   73,   80,   88,   97,   107,  118,  130,  143,  157,  173,  190,  209,  230,  253,  279,  307,  337,  371,   408,   449,   494,   544,
                                    598,  658,  724,  796,  876,  963,  1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,  3660,  4026,  4428,  4871,
                                    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };

        inline void nibble( int & value, int & index, const int n )
        {
            const int step = STEPS[index];
            int d = step >> 3;
            if ( n & 1 )
                d += step >> 2;
            if ( n & 2 )
                d += step >> 1;
            if ( n & 4 )
                d += step;
            value = std::clamp( n & 8 ? value - d : value + d, -32768, 32767 );
            index = std::clamp( index + ( n & 4 ? ( ( n & 3 ) + 1 ) * 2 : -1 ), 0, 88 );
        }

        /* adds a block of the channel; its end takes it off */
        void H3_FAST( mixChannel )( Channel & c, int32_t * const left, int32_t * const right, const int level )
        {
            const int goal = c.goal.load( std::memory_order_relaxed );
            const int by = c.gain < goal ? std::min( c.gain + FADE, goal ) : std::max( c.gain - FADE, goal );
            c.gain = by;
            if ( !by && c.ends ) {
                c.on.store( false, std::memory_order_release );
                return;
            }
            const int gain = ( by * level ) >> 15, two = c.channels == 2, all = ( c.align - 4 * c.channels ) * 2 / c.channels + 1;
            const uint8_t * b = c.data + c.block;
            for ( int i = 0; i < SOUND_BLOCK; ++i ) {
                if ( !c.n ) {
                    if ( c.block + 4 * c.channels >= c.size ) {
                        if ( !c.loop ) {
                            c.on.store( false, std::memory_order_release );
                            return;
                        }
                        c.block = 0;
                        b = c.data;
                    }
                    for ( int k = 0; k <= two; ++k ) {
                        c.value[k] = static_cast<int16_t>( b[4 * k] | b[4 * k + 1] << 8 );
                        c.index[k] = std::min<int>( b[4 * k + 2], 88 );
                    }
                }
                else {
                    const uint32_t n = c.n - 1;
                    if ( two ) {
                        const uint32_t at = 8 + ( n >> 3 ) * 8 + ( n & 7 ) / 2;
                        nibble( c.value[0], c.index[0], b[at] >> ( n & 1 ) * 4 & 15 );
                        nibble( c.value[1], c.index[1], b[at + 4] >> ( n & 1 ) * 4 & 15 );
                    }
                    else
                        nibble( c.value[0], c.index[0], b[4 + n / 2] >> ( n & 1 ) * 4 & 15 );
                }
                left[i] += ( c.value[0] * gain ) >> 15;
                right[i] += ( c.value[two] * gain ) >> 15;
                ++c.n;
                /* the last block may be a part */
                if ( c.n == all || c.block + 4 * c.channels + ( two ? ( c.n - 1 + 7 ) / 8 * 8 : c.n / 2 ) >= c.size ) {
                    c.n = 0;
                    c.block += c.align;
                    b += c.align;
                }
            }
        }

        inline int16_t soft( int32_t v )
        {
            constexpr int32_t KNEE = 24576;
            if ( v > KNEE )
                v = KNEE + ( ( v - KNEE ) >> 2 );
            else if ( v < -KNEE )
                v = -KNEE + ( ( v + KNEE ) >> 2 );
            return static_cast<int16_t>( std::clamp<int32_t>( v, -32768, 32767 ) );
        }
    }

    void soundMix( int16_t * const frames )
    {
        int32_t left[SOUND_BLOCK] = {}, right[SOUND_BLOCK] = {};
        mixing.store( true );
        const int level = soundGain.load( std::memory_order_relaxed );
        for ( Channel & c : channel )
            if ( c.on.load( std::memory_order_acquire ) )
                mixChannel( c, left, right, level );
        if ( Pipe * const p = film.load() ) {
            const uint32_t n = std::min<uint32_t>( p->has() / 4, SOUND_BLOCK );
            for ( uint32_t i = 0; i < n; ++i ) {
                left[i] += static_cast<int16_t>( p->at( i * 4 ) | p->at( i * 4 + 1 ) << 8 ) * level >> 15;
                right[i] += static_cast<int16_t>( p->at( i * 4 + 2 ) | p->at( i * 4 + 3 ) << 8 ) * level >> 15;
            }
            p->took( n * 4 );
        }
        if ( musicOn.load( std::memory_order_acquire ) ) {
            const int goal = musicGoal.load( std::memory_order_relaxed ), was = musicNear.load( std::memory_order_relaxed );
            const int near = was < goal ? std::min( was + FADE, goal ) : std::max( was - FADE, goal );
            musicNear.store( near, std::memory_order_release );
            if ( near ) { /* else it waits for the next one */
                const float by = static_cast<float>( near ) * static_cast<float>( musicGain.load( std::memory_order_relaxed ) ) / ( 32768.0f * 32768.0f );
                for ( int i = 0; i < SOUND_BLOCK; i += Mp3::FRAMES )
                    if ( !mp3.play( pipe, left + i, right + i, by ) ) {
                        if ( pipe.last.load() && !pipe.has() )
                            musicOn.store( false );
                        else
                            dry.store( dry.load( std::memory_order_relaxed ) + 1, std::memory_order_relaxed );
                        break;
                    }
            }
        }
        std::atomic_thread_fence( std::memory_order_seq_cst );
        mixing.store( false );
        for ( int i = 0; i < SOUND_BLOCK; ++i ) {
            frames[2 * i] = soft( left[i] );
            frames[2 * i + 1] = soft( right[i] );
        }
    }

    /* ---- the first core ---- */
    bool soundOpen( const char * const data, const char * const music )
    {
        snprintf( folder, sizeof folder, "%s", music );
        if ( pipe.ring )
            return store;
        for ( Kept & k : kept )
            k.entry = -1;
        memset( places, 0, sizeof places );
        pipe.ring = static_cast<uint8_t *>( bigAlloc( MUSIC ) );
        pipe.size = MUSIC;
        directory( data, "Heroes3.snd", 0 );
        directory( data, "H3ab_ahd.snd", 1 ); /* the add-ons' sounds, where the first one is without them */
        if ( entryCount )
            store = static_cast<uint8_t *>( bigAlloc( STORE ) );
        return store;
    }

    bool soundThere( const char * const name )
    {
        return find( name ) >= 0;
    }

    void soundLevel( const int sounds, const int music )
    {
        /* the ear's way: half the way is about a quarter of the power */
        const auto by = []( const int l, const int gain ) {
            const int v = std::clamp( l, 0, SOUND_LEVELS );
            return gain * v * v / ( SOUND_LEVELS * SOUND_LEVELS );
        };
        soundGain = by( sounds, SOUND_GAIN );
        musicGain = by( music, MUSIC_GAIN );
    }

    uint32_t soundPlay( const char * const name, const int percent )
    {
        return play( name, percent, false );
    }

    uint32_t soundLoop( const char * const name, const int percent )
    {
        return play( name, percent, true );
    }

    uint32_t soundAny( const char * const name, const int first, const int count )
    {
        static uint32_t seed = 1;
        seed = seed * 1103515245 + 12345 + static_cast<uint32_t>( nowUs() );
        char s[24];
        snprintf( s, sizeof s, "%s%02d", name, first + static_cast<int>( ( seed >> 16 ) % static_cast<uint32_t>( count ) ) );
        return soundPlay( s );
    }

    void soundStop( const uint32_t number )
    {
        if ( number )
            for ( Channel & c : channel )
                if ( c.on.load() && c.number == number ) {
                    c.ends = true;
                    c.goal = 0;
                }
    }

    bool soundPlays( const uint32_t number )
    {
        for ( const Channel & c : channel )
            if ( number && c.on.load() && c.number == number )
                return true;
        return false;
    }

    void soundStopAll()
    {
        for ( Channel & c : channel )
            if ( c.on.load() ) {
                c.ends = true;
                c.goal = 0;
            }
    }

    uint32_t soundSpeak( const char * const name )
    {
        soundSilent();
        const int e = name[0] ? find( name ) : -1;
        if ( e < 0 )
            return 0;
        const Entry & from = entries[e];
        const uint32_t skip = from.at & 511, bytes = std::min( ( skip + from.bytes + 511 ) & ~511u, fileSize( archives[from.archive] ) - ( from.at - skip ) );
        voice = static_cast<uint8_t *>( bigAlloc( bytes ) );
        bool ok = voice != nullptr;
        for ( uint32_t at = 0; at < bytes && ok; at += 65536 ) {
            ok = fileStream( archives[from.archive], from.at - skip + at, voice + at, std::min<uint32_t>( bytes - at, 65536 ) );
            soundFeed();
        }
        Kept is;
        if ( !ok || !wave( voice, skip, from.bytes, name, is ) ) {
            soundSilent();
            return 0;
        }
        const uint32_t frames = is.size / is.align * ( ( is.align - 4u * is.channels ) * 2 / is.channels + 1 );
        if ( soundGain.load() )
            voiceNumber = take( voice, is, -1, 100, false );
        return static_cast<uint32_t>( uint64_t( frames ) * 1000 / SOUND_RATE );
    }
    void soundSilent()
    {
        for ( Channel & c : channel )
            if ( voiceNumber && c.on.load() && c.number == voiceNumber )
                c.on = false;
        voiceNumber = 0;
        waitMixer();
        bigFree( voice );
        voice = nullptr;
    }

    void soundAround( const Around * const list, const int count )
    {
        if ( !store )
            return;
        bool taken[MOST_AROUND] = {}, has[MOST_AROUND] = {};
        const int n = soundGain.load() ? std::min( count, MOST_AROUND ) : 0;
        Channel * const c = channel + CHANNELS - MOST_AROUND;
        for ( int i = 0; i < MOST_AROUND; ++i ) {
            if ( !c[i].on.load() )
                continue;
            taken[i] = true;
            bool stays = false;
            for ( int k = 0; k < n && !stays; ++k )
                if ( !has[k] && !strcasecmp( entries[kept[c[i].kept].entry].name, list[k].name ) ) {
                    stays = has[k] = true;
                    c[i].ends = false;
                    c[i].goal = percentGain( list[k].percent );
                }
            if ( !stays ) {
                c[i].ends = true;
                c[i].goal = 0;
            }
        }
        for ( int k = 0; k < n; ++k ) {
            if ( has[k] )
                continue;
            for ( int i = 0; i < MOST_AROUND; ++i )
                if ( !taken[i] ) { /* none is free while the last ones fade: the next time */
                    const int f = fetch( list[k].name );
                    taken[i] = true;
                    if ( f >= 0 )
                        begin( c[i], store, kept[f], f, true, 0, percentGain( list[k].percent ) );
                    break;
                }
        }
    }

    Mp3 & soundMp3()
    {
        return mp3;
    }
    void soundFeeder( void ( *const feed )() )
    {
        feeder = feed;
    }
    void soundFilm( Pipe * const p )
    {
        film = p;
        waitMixer();
    }

    void musicPlay( const char * const name, const bool round, const bool resumes )
    {
        if ( !pipe.ring )
            return;
        if ( !strcasecmp( name, now ) && ( round || changes || !name[0] ) ) { /* it plays: no other one comes */
            changes = false;
            musicGoal = FULL;
            return;
        }
        if ( changes && !strcasecmp( name, wanted ) )
            return;
        snprintf( wanted, sizeof wanted, "%s", name );
        wantedRound = round;
        wantedResumes = resumes;
        changes = true;
        musicGoal = 0;
        soundFeed();
    }

    void musicStop()
    {
        musicPlay( "" );
    }

    const char * musicNow()
    {
        return changes ? wanted : now[0] && ( nowRound || musicOn.load() ) ? now : "";
    }

    namespace
    {
        void change()
        {
            musicOn = false;
            waitMixer();
            changes = false;
            if ( song ) {
                if ( nowRound ) { /* where it is left */
                    Place * to = &places[placeNext];
                    for ( Place & p : places )
                        if ( !strcasecmp( p.name, now ) )
                            to = &p;
                    if ( to == &places[placeNext] )
                        placeNext = ( placeNext + 1 ) % static_cast<int>( sizeof places / sizeof places[0] );
                    memcpy( to->name, now, sizeof now );
                    const uint32_t behind = pipe.has();
                    to->at = songAt >= behind ? songAt - behind : 0;
                }
                fileClose( song );
                song = nullptr;
            }
            memcpy( now, wanted, sizeof now );
            nowRound = wantedRound;
            if ( !now[0] )
                return;
            char path[200];
            snprintf( path, sizeof path, "%s/%s.mp3", folder, now );
            song = fileOpen( path, false );
            if ( !song )
                return;
            songSize = fileSize( song );
            songAt = 0;
            if ( wantedResumes )
                for ( const Place & p : places )
                    if ( !strcasecmp( p.name, now ) && p.at < songSize )
                        songAt = p.at & ~511u;
            pipe.put = pipe.got = 0;
            pipe.last = false;
            mp3.start();
            musicNear = 0;
            musicGoal = FULL;
        }

        /* a piece of the file; false: it is all there, or the card does not give it */
        bool bring( const uint32_t piece )
        {
            const uint32_t put = pipe.put.load(), at = put & ( MUSIC - 1 );
            uint32_t n = std::min( std::min( piece, MUSIC - at ), songSize - songAt );
            if ( songAt + n < songSize && ( ( songAt + n ) & ~511u ) > songAt ) /* the next one begins with a sector */
                n = ( ( songAt + n ) & ~511u ) - songAt;
            if ( !n || !fileStream( song, songAt, pipe.ring + at, n ) ) {
                pipe.last = true;
                return false;
            }
            songAt += n;
            pipe.put.store( put + n, std::memory_order_release );
            if ( songAt >= songSize ) {
                if ( nowRound )
                    songAt = 0;
                else
                    pipe.last = true;
            }
            return !pipe.last.load();
        }
    }

    void soundFeed()
    {
        static bool busy; /* reading calls alive(), and that this */
        if ( feeder )
            return feeder();
        if ( busy || !pipe.ring )
            return;
        busy = true;
        if ( changes && ( !musicOn.load() || !musicNear.load() ) ) {
            change();
            if ( song && bring( PIECE ) )
                bring( PIECE );
            musicOn = song != nullptr;
        }
        else if ( song && !changes && !pipe.last.load() && pipe.room() >= PIECE + 1024 ) {
            bring( PIECE );
            if ( pipe.has() < MUSIC / 4 && !pipe.last.load() )
                bring( PIECE );
        }
        busy = false;
    }

    SoundStats soundStats()
    {
        figures.channels = 0;
        for ( const Channel & c : channel )
            figures.channels += c.on.load();
        figures.dry = dry.load();
        return figures;
    }
}
