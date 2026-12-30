/*
 * pico-heroes - see sound.h. The sounds are bytes of 8 or 16 bits at 22050 Hz, those of the additions at 44100 with two channels; the
 * music, the voices and the tunes of the windows are MP3, played by HoMM3's Mp3. All are packed by gzip. The sounds are kept in 8 bits
 * a value, on a logarithmic scale: half the memory, and as good as 13 bits.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <zlib.h>

#include "../../heroes3/core/mp3.h"
#include "../../heroes3/core/sound.h"
#include "h4.h"

namespace h4
{
    static_assert( SOUND_RATE == h3::SOUND_RATE && SOUND_BLOCK == h3::SOUND_BLOCK );
    namespace
    {
        constexpr int CHANNELS = 8 + MOST_AROUND, KEPT = 64, FULL = 32768;
        constexpr int FADE = FULL / ( SOUND_RATE / SOUND_BLOCK / 3 ), CUT = FADE * 4; /* a third of a second; what makes way for a tune */
        constexpr int EFFECTS = 16000, MUSIC = 17000; /* of FULL: several at once before the peaks are cut */
        constexpr uint32_t STORE = 256 * 1024, RING = 64 * 1024, PIECE = 8 * 1024, IN = 4096, OUT = 4096;

        struct Kept /* a sound in the store; the name 0: free */
        {
            uint32_t name, at, size;
        };
        struct Channel
        {
            const uint8_t * data;
            uint32_t size, pos, number, age;
            int gain;
            std::atomic<int> goal;
            int kept;
            bool loop, ends; /* ends: at the goal it is over */
            std::atomic<bool> on;
        };

        /* a file of the archives that is unpacked by pieces */
        struct Flow
        {
            z_stream z;
            h3::File * f;
            uint32_t at, left;
            uint8_t * in; /* IN bytes */
            bool open, packed;

            bool begin( const Store & s, const Store::Entry & e )
            {
                f = s.fileOf( e );
                at = e.at;
                packed = e.packed != 0;
                left = packed ? e.packed : e.size & 0xFFFFFFF;
                z.next_in = in;
                z.avail_in = 0;
                open = f && in && ( !packed || inflateReset( &z ) == Z_OK );
                return open;
            }
            uint32_t read( uint8_t * const to, const uint32_t n )
            {
                if ( !open )
                    return 0;
                if ( !packed ) {
                    const uint32_t m = std::min( n, left );
                    if ( !m || !h3::fileRead( f, at, to, m ) )
                        return 0;
                    at += m;
                    left -= m;
                    return m;
                }
                z.next_out = to;
                z.avail_out = n;
                while ( z.avail_out ) {
                    if ( !z.avail_in ) {
                        const uint32_t m = std::min( left, IN - ( at & 511 ) ); /* then whole sectors */
                        if ( !m || !h3::fileRead( f, at, in, m ) )
                            break;
                        at += m;
                        left -= m;
                        z.next_in = in;
                        z.avail_in = m;
                    }
                    if ( inflate( &z, Z_NO_FLUSH ) != Z_OK )
                        break;
                }
                return n - z.avail_out;
            }
            bool prepare()
            {
                memset( &z, 0, sizeof z );
                z.zalloc = []( void *, const uInt items, const uInt size ) -> void * { return h3::bigAlloc( items * size ); };
                z.zfree = []( void *, void * const p ) { h3::bigFree( p ); };
                in = static_cast<uint8_t *>( h3::bigAlloc( IN ) );
                if ( !in || inflateInit2( &z, 31 ) != Z_OK )
                    return false;
                return true;
            }
        };

        const Store * files;
        uint8_t *store, *out;
        uint32_t storeAt, ages, numbers;
        Kept held[KEPT] H3_COLD;
        Channel channel[CHANNELS] H3_COLD;
        Flow flow[2] H3_COLD; /* of the sounds, of the music */
        SoundCount figures H3_COLD;
        std::atomic<bool> mixing{ false };
        std::atomic<int> effects{ EFFECTS }, music{ MUSIC };

        /* ---- the music ---- */
        h3::Pipe pipe;
        std::atomic<bool> playing{ false }, stands{ false };
        std::atomic<int> goal{ 0 }, near_{ 0 };
        std::atomic<int> pace{ FADE };
        std::atomic<bool> tune{ false }; /* it is as loud as a sound */
        uint32_t now, wanted, base;      /* hashes; 0: silence. base: what comes after a tune */
        uint32_t startAt;                /* where in the pipe it began this time */
        bool nowOnce, wantedOnce, changes;

        constexpr uint32_t le32( const uint8_t * const p )
        {
            return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
        }

        /* ---- 8 bits a value: a sign, eight ranges, sixteen steps in each ---- */
        uint8_t pressed( const int v )
        {
            const uint32_t is = std::min( ( v < 0 ? -v : v ) + 132, 32767 );
            const int range = 24 - __builtin_clz( is );
            return static_cast<uint8_t>( ( v < 0 ? 128 : 0 ) | range << 4 | ( is >> ( range + 3 ) & 15 ) );
        }
        struct Law
        {
            int16_t v[256];
            constexpr Law() : v{}
            {
                for ( int i = 0; i < 256; ++i ) {
                    const int is = ( ( ( ( i & 15 ) << 3 ) + 132 ) << ( i >> 4 & 7 ) ) - 132;
                    v[i] = static_cast<int16_t>( i & 128 ? -is : is );
                }
            }
        };
        constexpr Law LAW;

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
        /* a place in the store: what lies there goes, but not what is heard; -1 */
        int makeRoom( const uint32_t bytes )
        {
            uint32_t at = storeAt;
            for ( int rounds = 0; bytes && bytes <= STORE; ) {
                if ( at + bytes > STORE ) {
                    at = 0;
                    if ( ++rounds > 1 )
                        break;
                }
                const auto there = [&]( const Kept & k ) { return k.name && k.at < at + bytes && at < k.at + k.size; };
                int busy = -1, to = -1;
                for ( int k = 0; k < KEPT; ++k )
                    if ( there( held[k] ) && plays( k ) )
                        busy = k;
                if ( busy >= 0 ) {
                    at = held[busy].at + held[busy].size;
                    continue;
                }
                for ( int k = 0; k < KEPT; ++k ) {
                    if ( there( held[k] ) )
                        held[k].name = 0;
                    if ( !held[k].name && !plays( k ) )
                        to = k;
                }
                for ( int k = 0; k < KEPT && to < 0; ++k )
                    if ( !plays( k ) )
                        to = k;
                if ( to < 0 )
                    return -1;
                held[to] = { 0, at, bytes };
                storeAt = at + bytes;
                return to;
            }
            return -1;
        }
        int fetch( const uint32_t name )
        {
            for ( int k = 0; k < KEPT; ++k )
                if ( held[k].name == name )
                    return k;
            const Store::Entry * const e = files->find( name );
            uint8_t head[15];
            const uint64_t from = h3::nowUs();
            Flow & f = flow[0];
            if ( !e || !f.begin( *files, *e ) || f.read( head, 15 ) != 15 )
                return -1;
            const uint32_t bits = head[3], channels = head[4], rate = le32( head + 5 );
            uint32_t bytes = le32( head + 9 );
            bytes = std::min( bytes, ( e->size & 0xFFFFFFF ) - std::min<uint32_t>( e->size & 0xFFFFFFF, 15 ) );
            const uint32_t each = bits / 8 * channels * ( rate >= 44100 ? 2 : 1 ); /* bytes that give one value */
            if ( head[0] || ( bits != 8 && bits != 16 ) || channels < 1 || channels > 2 || ( rate != 22050 && rate != 44100 ) || !each )
                return -1;
            const uint32_t size = std::min( bytes / each, STORE / 2 ); /* a bird sings for 21 seconds */
            const int k = makeRoom( size );
            if ( k < 0 )
                return -1;
            uint8_t * to = store + held[k].at;
            const int parts = static_cast<int>( each * 8 / bits ), shift = parts == 4 ? 2 : parts == 2 ? 1 : 0;
            for ( uint32_t left = size; left; ) {
                const uint32_t n = std::min( left, OUT / each );
                if ( f.read( out, n * each ) != n * each )
                    return -1;
                const uint8_t * p = out;
                for ( uint32_t i = 0; i < n; ++i ) {
                    int sum = 0;
                    for ( int j = 0; j < parts; ++j, p += bits / 8 )
                        sum += bits == 8 ? ( *p - 128 ) * 256 : static_cast<int16_t>( p[0] | p[1] << 8 );
                    *to++ = pressed( sum >> shift );
                }
                left -= n;
                h3::alive();
            }
            held[k].name = name;
            ++figures.loads;
            figures.loadWorst = std::max( figures.loadWorst, static_cast<uint32_t>( h3::nowUs() - from ) );
            return k;
        }
        void begin( Channel & c, const int k, const bool loop, const int gain, const int to )
        {
            c.data = store + held[k].at;
            c.size = held[k].size;
            c.pos = 0;
            c.kept = k;
            c.gain = gain;
            c.goal = to;
            c.loop = loop;
            c.ends = false;
            c.age = ++ages;
            c.number = ++numbers;
            c.on.store( true, std::memory_order_release );
        }
        int part( const int percent )
        {
            return std::clamp( percent, 0, 100 ) * FULL / 100;
        }

        /* ---- the second core ---- */
        void H3_FAST( mixPressed )( int32_t * const to, const uint8_t * const from, const int n, const int gain )
        {
            const int16_t * const law = LAW.v;
            for ( int i = 0; i < n; ++i )
                to[i] += law[from[i]] * gain >> 15;
        }
        int nearer( const int is, const int to, const int by )
        {
            return is < to ? std::min( is + by, to ) : std::max( is - by, to );
        }
    }

    namespace
    {
        struct Reel_ /* a film's sound: both sides by turns */
        {
            static constexpr uint32_t ROOM = 1u << 16; /* frames, three seconds */
            std::atomic<int16_t *> ring;
            std::atomic<uint32_t> put, got;
        } reel;
    }
    void soundMix( int16_t * const frames )
    {
        int32_t left[SOUND_BLOCK] = {}, right[SOUND_BLOCK];
        mixing.store( true );
        std::atomic_thread_fence( std::memory_order_seq_cst );
        const int level = effects.load( std::memory_order_relaxed );
        for ( Channel & c : channel ) {
            if ( !c.on.load( std::memory_order_acquire ) )
                continue;
            const int to = c.goal.load( std::memory_order_relaxed );
            c.gain = nearer( c.gain, to, FADE );
            if ( !c.gain && !to && c.ends ) {
                c.on.store( false, std::memory_order_release );
                continue;
            }
            for ( int i = 0; i < SOUND_BLOCK; ) {
                const int n = static_cast<int>( std::min<uint32_t>( SOUND_BLOCK - i, c.size - c.pos ) );
                mixPressed( left + i, c.data + c.pos, n, c.gain * ( level >> 1 ) >> 14 );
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
        memcpy( right, left, sizeof right );
        if ( playing.load( std::memory_order_acquire ) && !stands.load( std::memory_order_relaxed ) ) {
            const int is = nearer( near_.load( std::memory_order_relaxed ), goal.load( std::memory_order_relaxed ), pace.load( std::memory_order_relaxed ) );
            const int loud = tune.load( std::memory_order_relaxed ) ? level : music.load( std::memory_order_relaxed );
            near_.store( is, std::memory_order_release );
            if ( is ) { /* else it waits for the next one */
                const float by = static_cast<float>( is ) * static_cast<float>( loud ) / ( 32768.0f * 32768.0f );
                for ( int i = 0; i < SOUND_BLOCK; i += h3::Mp3::FRAMES )
                    if ( !h3::soundMp3().play( pipe, left + i, right + i, by ) ) {
                        if ( pipe.last.load() )
                            playing.store( false, std::memory_order_release );
                        else
                            figures.dry = figures.dry + 1;
                        break;
                    }
            }
        }
        if ( const int16_t * const ring = reel.ring.load( std::memory_order_acquire ) ) {
            const uint32_t put = reel.put.load( std::memory_order_acquire );
            uint32_t got = reel.got.load( std::memory_order_relaxed );
            const int loud = music.load( std::memory_order_relaxed );
            for ( int i = 0; i < SOUND_BLOCK && got != put; ++i, ++got ) {
                const int16_t * const f = ring + ( got & ( Reel_::ROOM - 1 ) ) * 2;
                left[i] += f[0] * ( loud >> 1 ) >> 14;
                right[i] += f[1] * ( loud >> 1 ) >> 14;
            }
            reel.got.store( got, std::memory_order_release );
        }
        std::atomic_thread_fence( std::memory_order_seq_cst );
        mixing.store( false );
        for ( int i = 0; i < SOUND_BLOCK; ++i ) {
            constexpr int32_t KNEE = 24576;
            for ( int k = 0; k < 2; ++k ) {
                const int32_t v = k ? right[i] : left[i], bent = v > KNEE ? KNEE + ( ( v - KNEE ) >> 2 ) : v < -KNEE ? -KNEE + ( ( v + KNEE ) >> 2 ) : v;
                frames[2 * i + k] = static_cast<int16_t>( std::clamp<int32_t>( bent, -32768, 32767 ) );
            }
        }
    }

    /* ---- the first core ---- */
    void soundFilm( const bool begins )
    {
        if ( begins == ( reel.ring.load() != nullptr ) )
            return;
        if ( begins ) {
            reel.put = reel.got = 0;
            reel.ring.store( static_cast<int16_t *>( h3::bigAlloc( Reel_::ROOM * 4 ) ), std::memory_order_release );
            return;
        }
        int16_t * const was = reel.ring.exchange( nullptr );
        std::atomic_thread_fence( std::memory_order_seq_cst );
        while ( mixing.load() )
            ;
        h3::bigFree( was );
    }
    uint32_t soundFilmLeft()
    {
        return reel.put.load() - reel.got.load( std::memory_order_acquire );
    }
    void soundFilmPut( const int16_t * const frames, const int n )
    {
        int16_t * const ring = reel.ring.load();
        if ( !ring )
            return;
        uint32_t put = reel.put.load();
        const int fits = static_cast<int>( std::min<uint32_t>( n, Reel_::ROOM - ( put - reel.got.load( std::memory_order_acquire ) ) ) );
        for ( int i = 0; i < fits; ++i, ++put )
            memcpy( ring + ( put & ( Reel_::ROOM - 1 ) ) * 2, frames + i * 2, 4 );
        reel.put.store( put, std::memory_order_release );
    }

    uint32_t soundName( const char * const name )
    {
        return Store::hash( ".h4d", 4, Store::hash( name, static_cast<uint32_t>( strlen( name ) ), Store::hash( "sound.", 6 ) ) );
    }
    bool soundThere( const uint32_t name )
    {
        return files && files->find( name );
    }
    bool soundOpen( const Store & s )
    {
        if ( store )
            return true;
        memset( static_cast<void *>( held ), 0, sizeof held );
        pipe.ring = static_cast<uint8_t *>( h3::bigAlloc( RING ) );
        pipe.size = RING;
        out = static_cast<uint8_t *>( h3::bigAlloc( OUT ) );
        const bool flows = flow[0].prepare() && flow[1].prepare();
        uint8_t * const room = static_cast<uint8_t *>( h3::bigAlloc( STORE ) );
        if ( !pipe.ring || !out || !flows || !room ) {
            pipe.ring = nullptr;
            lastError = "no memory for the sound";
            return false;
        }
        /* the window and the state are asked for with the first bytes: now, while there is memory in one piece */
        for ( Flow & f : flow )
            if ( const Store::Entry * const e = s.find( soundName( "miscellaneous.button" ) ) )
                f.begin( s, *e ), f.read( out, 64 );
        files = &s;
        h3::soundFeeder( soundFeed );
        store = room;
        return true;
    }
    void soundLevel( const int e, const int m )
    {
        /* the ear's way */
        const auto by = []( const int l, const int gain ) {
            const int v = std::clamp( l, 0, 10 );
            return gain * v * v / 100;
        };
        effects = by( e, EFFECTS );
        music = by( m, MUSIC );
    }

    namespace
    {
        void lacks( const uint32_t name, const char * const word )
        {
            ++figures.missing;
            if ( figures.lacks != name )
                printf( "h4: there is no sound %s\n", word );
            figures.lacks = name;
            snprintf( figures.lack, sizeof figures.lack, "%s", word );
        }
        uint32_t play( const uint32_t name, const int percent, const bool round )
        {
            const int k = fetch( name );
            if ( k < 0 )
                return 0;
            /* a free channel; the same one three times is enough; else the oldest that is no loop gives way */
            Channel *free = nullptr, *old = nullptr, *same = nullptr;
            int times = 0;
            for ( Channel * c = channel; c < channel + CHANNELS - MOST_AROUND; ++c ) {
                if ( !c->on.load() ) {
                    free = c;
                    continue;
                }
                if ( !c->loop && ( !old || c->age < old->age ) )
                    old = c;
                if ( c->kept == k && !c->loop ) {
                    ++times;
                    if ( !same || c->age < same->age )
                        same = c;
                }
            }
            Channel * const c = times >= 3 ? same : free ? free : old;
            if ( !c )
                return 0;
            c->on = false;
            waitMixer();
            begin( *c, k, round, part( percent ), part( percent ) );
            return c->number;
        }
    }
    uint32_t sound( const char * const name, const int percent, const bool round )
    {
        if ( !store || !effects.load() )
            return 0;
        ++figures.asked;
        const uint32_t h = soundName( name );
        if ( !files->find( h ) )
            return lacks( h, name ), 0;
        return play( h, percent, round );
    }
    uint32_t soundOf( const char * const whose, const char * const does, const bool round )
    {
        char name[80];
        const bool might = !strncmp( whose, "hero.might_mage", 15 ); /* there are none of them */
        snprintf( name, sizeof name, "%s%s.%s", might ? "hero.might_fighter" : whose, might ? whose + 15 : "", does );
        if ( !store || !effects.load() || !soundThere( soundName( name ) ) ) /* many have none for this */
            return 0;
        return sound( name, 100, round );
    }
    void soundSpell( const char * const word )
    {
        char name[64];
        snprintf( name, sizeof name, "spell.%s", word );
        sound( soundThere( soundName( name ) ) ? name : "spell.curse" );
    }
    void soundPick()
    {
        static uint32_t seed = 1;
        seed = seed * 1103515245 + 12345 + static_cast<uint32_t>( h3::nowUs() );
        char name[32];
        snprintf( name, sizeof name, "miscellaneous.pick_up.%02d", 1 + static_cast<int>( ( seed >> 16 ) % 6 ) );
        sound( name );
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
    void soundLend( const bool away )
    {
        if ( !files || !store == away )
            return;
        if ( !away ) {
            store = static_cast<uint8_t *>( h3::bigAlloc( STORE ) );
            return;
        }
        for ( Channel & c : channel )
            c.on = false;
        waitMixer();
        memset( static_cast<void *>( held ), 0, sizeof held );
        h3::bigFree( store );
        store = nullptr;
    }
    void soundQuiet()
    {
        for ( Channel & c : channel )
            if ( c.on.load() ) {
                c.ends = true;
                c.goal = 0;
            }
    }
    void soundAround( const Around * const list, int n )
    {
        if ( !store )
            return;
        n = effects.load() ? std::min( n, MOST_AROUND ) : 0;
        bool has[MOST_AROUND] = {};
        Channel * const mine = channel + CHANNELS - MOST_AROUND;
        for ( Channel * c = mine; c < mine + MOST_AROUND; ++c ) {
            if ( !c->on.load() )
                continue;
            int to = 0;
            for ( int k = 0; k < n; ++k )
                if ( !has[k] && held[c->kept].name == list[k].name ) {
                    has[k] = true;
                    to = part( list[k].percent );
                }
            c->ends = !to;
            c->goal = to;
        }
        for ( int k = 0; k < n; ++k )
            for ( Channel * c = mine; c < mine + MOST_AROUND && !has[k]; ++c )
                if ( !c->on.load() ) { /* none is free while the last ones fade: the next time */
                    ++figures.asked;
                    if ( const int f = fetch( list[k].name ); f >= 0 )
                        begin( *c, f, true, 0, part( list[k].percent ) );
                    return; /* one at a time: the picture goes on meanwhile */
                }
    }

    namespace
    {
        void turnTo( const uint32_t track, const bool once )
        {
            if ( track == wanted && once == wantedOnce )
                return;
            wanted = track;
            wantedOnce = once;
            stands = false;
            changes = true;
            pace = once ? CUT : FADE;
            goal = 0;
            if ( track == now && !once && !nowOnce && playing.load() ) { /* it was only about to end */
                changes = false;
                goal = FULL;
            }
        }
        bool start()
        {
            const Store::Entry * const e = now ? files->find( now ) : nullptr;
            uint8_t head[19];
            return e && flow[1].begin( *files, *e ) && flow[1].read( head, 19 ) == 19 && head[0] == 1;
        }
        void bring()
        {
            const uint32_t at = pipe.put.load(), into = at & ( RING - 1 ), n = flow[1].read( pipe.ring + into, std::min( PIECE, RING - into ) );
            pipe.put.store( at + n, std::memory_order_release );
            if ( n )
                return;
            /* at its end, or the card gives nothing */
            if ( nowOnce || at == startAt || !start() )
                pipe.last = true;
            startAt = at;
        }
        void change()
        {
            changes = false;
            playing = false;
            waitMixer();
            now = wanted;
            nowOnce = wantedOnce;
            if ( !now )
                return;
            if ( !start() ) {
                ++figures.missing;
                figures.lacks = now;
                snprintf( figures.lack, sizeof figures.lack, "some music" );
                return;
            }
            pipe.put = pipe.got = 0;
            startAt = 0;
            pipe.last = false;
            h3::soundMp3().start();
            tune = nowOnce;
            pace = FADE;
            near_ = nowOnce ? FULL : 0;
            goal = FULL;
            bring();
            playing = true;
        }
    }
    void soundFeed()
    {
        static bool busy; /* reading calls alive(), and that this */
        if ( busy || !files )
            return;
        busy = true;
        if ( wantedOnce && !changes && !playing.load() )
            turnTo( base, false );
        if ( changes && ( !playing.load() || !near_.load() ) )
            change();
        else if ( playing.load() && !changes && !pipe.last.load() && pipe.room() >= PIECE ) {
            bring();
            if ( pipe.has() < RING / 4 && !pipe.last.load() )
                bring();
        }
        busy = false;
    }
    void musicPlay( const char * const name )
    {
        if ( !files )
            return;
        base = name && music.load() ? soundName( name ) : 0;
        if ( !wantedOnce ) /* a tune is heard first */
            turnTo( base, false );
    }
    void musicTune( const char * const name )
    {
        if ( !files || !name || !effects.load() )
            return;
        if ( const uint32_t h = soundName( name ); files->find( h ) ) {
            wanted = 0;
            turnTo( h, true );
        }
        else if ( strncmp( name, "combat.", 7 ) ) /* that is with the music, which one may do without */
            lacks( h, name );
    }
    void musicEnds()
    {
        if ( files && wantedOnce )
            turnTo( base, false );
    }
    void musicHold( const bool is )
    {
        stands = is;
    }
    void musicGround( const int ground )
    {
        static const char * const SONG[] = { "Water", "grass", "Rough", "Swamp", "Volcanic", "Snow", "Sand", "Dirt", "Subterranean" };
        /* as the game has it: a river sounds like water, lava like a volcano, the grounds of death and of chaos too, the other magic ones like grass */
        const int is = ground == RIVER ? WATER : ground == LAVA_RIVER || ground == MAGIC_DEATH || ground == MAGIC_CHAOS ? LAVA : ground == ICE ? SNOW : ground < 0 || ground > CAVE ? GRASS : ground;
        char name[32];
        snprintf( name, sizeof name, "terrain.%s", SONG[is] );
        musicPlay( name );
    }
    void musicBattle( const uint32_t chance )
    {
        char name[32];
        snprintf( name, sizeof name, "combat.music.%u", static_cast<unsigned>( chance % 6 + 1 ) );
        musicPlay( name );
    }
    SoundCount soundCount()
    {
        figures.now = static_cast<int>( std::count_if( channel, channel + CHANNELS, []( const Channel & c ) { return c.on.load(); } ) );
        figures.song = playing.load();
        return figures;
    }
}
