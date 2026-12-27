/*
 * pico-heroes - DEF sprites: packed into the swap file, drawn from the cache.
 *
 * A packed frame: a 16-bit offset for each row, then runs: the top two bits say what, the rest
 * how many pixels (see Op). The colours in the file are the sprite's own; they become the
 * screen's when a frame comes into the cache, so a new palette needs no new file, and what was
 * packed once serves all screens.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstring>
#include <strings.h>

#include "h3.h"
#include "paint.h"

namespace h3
{
    namespace
    {
        enum Op : uint8_t
        {
            SKIP = 0,
            COPY = 1, /* 1..63 colours follow */
            SHADOW = 2, /* bit 5: the heavy one; 1..31 */
            FLAG = 3
        };

        constexpr int MAX_SPRITES = 1024, MAX_W = 1024;
        Sprite ** sprites;
        int count, own; /* own: the first of the screen on top, see spritesMark() */
        uint32_t tables;
        /* the swap file: a header, the table by the sprite's number in the archive, then for each
         * sprite its frames and a record of what else is to be known */
        struct Where
        {
            uint32_t at, bytes; /* of the record; 0: not packed yet */
        };
        struct Record /* frames, groups after it */
        {
            char name[16];
            uint16_t fullW, fullH, frames, groups;
            uint8_t rgb[256][3];
            uint32_t used[256]; /* pixels of each colour, for the palette */
        };
        constexpr uint32_t MAGIC = 0x33573348, TABLE_AT = 512; /* "H3W3": change it with the format */
        File * swap;
        uint32_t swapEnd, swapStamp, whereCount;
        Where * where;
        bool unsaved, begun; /* begun: anew, the table in the file is not this one's */

        uint32_t dataAt()
        {
            return ( TABLE_AT + whereCount * sizeof( Where ) + 511 ) & ~511u;
        }

        uint8_t * cache;
        uint32_t cacheBytes, head, next, lapEnd;
        struct Slot
        {
            Frame * owner;
            uint32_t bytes; /* with this header */
        };

        inline uint32_t le32( const uint8_t * p )
        {
            return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>( p[3] ) << 24;
        }
        inline uint32_t le16( const uint8_t * p )
        {
            return p[0] | p[1] << 8;
        }

        /* the low colours are marks, not colours; an artist's palette may have real ones there */
        enum Kind : uint8_t
        {
            PLAIN,
            CLEAR,
            LIGHT,
            HEAVY,
            OWNER
        };
        void kinds( const uint8_t rgb[256][3], const uint32_t type, Kind kind[256] )
        {
            static const uint8_t marks[8][3] = { { 0, 255, 255 }, { 255, 150, 255 }, { 255, 100, 255 }, { 255, 50, 255 },
                                                 { 255, 0, 255 }, { 255, 255, 0 }, { 180, 0, 255 }, { 0, 255, 0 } };
            static const Kind what[8] = { CLEAR, LIGHT, LIGHT, HEAVY, HEAVY, OWNER, HEAVY, LIGHT }; /* OWNER: of a creature in a battle its outline */
            memset( kind, PLAIN, 256 );
            for ( int i = 0; i < 8; ++i ) {
                bool same = true;
                for ( int k = 0; k < 3; ++k )
                    same = same && std::abs( rgb[i][k] - marks[i][k] ) < 9;
                if ( same )
                    kind[i] = what[i];
            }
            if ( type != 0x45 )
                kind[0] = CLEAR;
        }

        /* one row of a frame: from its source to w bytes; false: the data ends before it */
        struct RowReader
        {
            const uint8_t * base;
            const uint8_t * end;
            uint32_t format;
            int w;
            const uint8_t * at; /* formats 0 and 2 go on from row to row */
            bool row( const int y, uint8_t * to )
            {
                if ( format == 0 ) {
                    if ( at + w > end )
                        return false;
                    memcpy( to, at, w );
                    at += w;
                    return true;
                }
                if ( format == 1 ) {
                    if ( base + y * 4 + 4 > end )
                        return false;
                    at = base + le32( base + y * 4 );
                }
                else if ( format == 3 ) {
                    const uint8_t * o = base + y * 2 * ( w / 32 );
                    if ( o + 2 > end )
                        return false;
                    at = base + le16( o );
                }
                for ( int x = 0; x < w; ) {
                    if ( at + 2 > end || at < base )
                        return false;
                    int code = *at++, n;
                    bool literal;
                    if ( format == 1 ) {
                        n = *at++ + 1;
                        literal = code == 0xFF;
                    }
                    else {
                        n = ( code & 31 ) + 1;
                        code >>= 5;
                        literal = code == 7;
                    }
                    if ( n > w - x )
                        n = w - x;
                    if ( literal ) {
                        if ( at + n > end )
                            return false;
                        memcpy( to + x, at, n );
                        at += n;
                    }
                    else
                        memset( to + x, code, n );
                    x += n;
                }
                return true;
            }
        };

        uint32_t packRow( const uint8_t * row, const int w, const Kind * kind, uint32_t * used, uint8_t * to )
        {
            uint8_t * p = to;
            int end = w;
            while ( end && kind[row[end - 1]] == CLEAR )
                --end;
            for ( int x = 0; x < end; ) {
                const Kind k = kind[row[x]];
                const int most = k == LIGHT || k == HEAVY ? 31 : 63;
                int n = 1;
                while ( x + n < end && n < most && kind[row[x + n]] == k )
                    ++n;
                switch ( k ) {
                case CLEAR:
                    *p++ = static_cast<uint8_t>( n );
                    break;
                case LIGHT:
                case HEAVY:
                    *p++ = static_cast<uint8_t>( SHADOW << 6 | ( k == HEAVY ? 32 : 0 ) | n );
                    break;
                case OWNER:
                    *p++ = static_cast<uint8_t>( FLAG << 6 | n );
                    break;
                default:
                    *p++ = static_cast<uint8_t>( COPY << 6 | n );
                    for ( int i = 0; i < n; ++i ) {
                        ++used[row[x + i]];
                        *p++ = row[x + i];
                    }
                }
                x += n;
            }
            *p++ = 0; /* the row's end */
            return static_cast<uint32_t>( p - to );
        }

        void evict( const uint32_t at )
        {
            const Slot * s = reinterpret_cast<const Slot *>( cache + at );
            if ( s->owner ) /* its sprite may have gone */
                s->owner->cached = 0;
        }

        /* room for n bytes at the head of the ring; the oldest frames go */
        uint32_t room( const uint32_t n )
        {
            if ( head + n > cacheBytes ) {
                for ( ; next < lapEnd; next += reinterpret_cast<const Slot *>( cache + next )->bytes )
                    evict( next );
                lapEnd = head;
                head = next = 0;
            }
            while ( next < lapEnd && next < head + n ) {
                evict( next );
                next += reinterpret_cast<const Slot *>( cache + next )->bytes;
            }
            const uint32_t at = head;
            head += n;
            if ( next < head )
                next = head;
            if ( lapEnd < head )
                lapEnd = head;
            return at;
        }

        void H3_FAST( recolour )( uint8_t * p, const uint8_t * const end, const uint8_t * lut )
        {
            while ( p < end ) {
                const uint8_t op = *p++;
                if ( op >> 6 == COPY )
                    for ( int n = op & 63; n; --n, ++p )
                        *p = lut[*p];
            }
        }

        /* where a row begins, after the table of them. A frame of more than 64 KB has only the lower halves of the numbers: its
         * rows are about the same length, so a small one in the lower half of the picture is a large one */
        inline uint32_t rowAt( const uint8_t * const data, const Frame & f, const int i )
        {
            const uint32_t at = data[i * 2] | static_cast<uint32_t>( data[i * 2 + 1] ) << 8;
            return f.h * 2u + at + ( f.bytes > 65536u + f.h * 2u && i > f.h >> 1 && at < 32768 ? 65536u : 0u );
        }

        const uint8_t * fetch( Sprite & s, Frame & f )
        {
            if ( f.cached )
                return cache + f.cached - 1 + sizeof( Slot );
            const uint32_t n = ( f.bytes + sizeof( Slot ) + 7 ) & ~7u;
            if ( !cache && makeRoom ) /* a loading took it, and nobody has given it back */
                makeRoom( -1 );
            if ( !cache || n > cacheBytes )
                return nullptr;
            const uint64_t t = nowUs();
            const uint32_t at = room( n );
            Slot * slot = reinterpret_cast<Slot *>( cache + at );
            slot->owner = &f;
            slot->bytes = n;
            uint8_t * data = cache + at + sizeof( Slot );
            const bool ok = fileRead( swap, f.swapAt, data, f.bytes );
            f.cached = at + 1;
            if ( !ok ) {
                memset( data, 0, f.bytes ); /* row offsets 0: an op of nothing */
                lastError = "swap read failed";
            }
            else if ( !s.flows )
                recolour( data + f.h * 2, data + f.bytes, s.lut );
            stats.pageUs += nowUs() - t;
            stats.pageBytes += f.bytes;
            ++stats.pages;
            return data;
        }

        template <bool MIRROR>
        void H3_FAST( drawRow )( const uint8_t * p, uint8_t * line, int x, const int w, const uint8_t flag )
        {
            /* line is the band's row, x where the frame's left (mirrored: right) pixel falls in it */
            for ( ;; ) {
                const uint8_t op = *p++;
                if ( !op )
                    return;
                const int kind = op >> 6;
                const int n = kind == SHADOW ? op & 31 : op & 63;
                int from = MIRROR ? x - n + 1 : x;
                int lo = from < 0 ? 0 : from;
                const int hi = from + n > w ? w : from + n;
                if ( lo < hi ) {
                    if ( kind == COPY ) {
                        if ( MIRROR )
                            for ( const uint8_t * q = p + ( x - lo ); lo < hi; )
                                line[lo++] = *q--;
                        else {
                            const uint8_t * q = p + ( lo - from );
                            uint8_t * d = line + lo;
                            int left = hi - lo;
                            for ( ; left >= 4; left -= 4, d += 4, q += 4 ) {
                                uint32_t v;
                                __builtin_memcpy( &v, q, 4 );
                                __builtin_memcpy( d, &v, 4 );
                            }
                            while ( left-- )
                                *d++ = *q++;
                        }
                    }
                    else if ( kind == SHADOW ) {
                        const uint8_t * t = shade[op >> 5 & 1];
                        for ( ; lo < hi; ++lo )
                            line[lo] = t[line[lo]];
                    }
                    else if ( kind == FLAG && flag )
                        while ( lo < hi )
                            line[lo++] = flag;
                }
                if ( kind == COPY )
                    p += n;
                x += MIRROR ? -n : n;
            }
        }
    }

    /* the same for a sprite that flows: tiles, which have neither shadows nor flags */
    template <bool MIRROR>
    static void drawFlow( const uint8_t * p, uint8_t * const line, int x, const int w, const uint8_t * const lut )
    {
        while ( const uint8_t op = *p++ ) {
            const int kind = op >> 6, n = kind == SHADOW ? op & 31 : op & 63;
            if ( kind == COPY ) {
                const int from = std::max( 0, MIRROR ? x - w + 1 : -x ), to = std::min( n, MIRROR ? x + 1 : w - x );
                uint8_t * const d = line + x;
                for ( int i = from; i < to; ++i )
                    d[MIRROR ? -i : i] = lut[p[i]];
                p += n;
            }
            x += MIRROR ? -n : n;
        }
    }

    const Group * Sprite::find( const int id ) const
    {
        for ( int i = 0; i < groups; ++i )
            if ( group[i].id == id )
                return &group[i];
        return nullptr;
    }

    bool swapOpen( const char * name, const Lod & lod )
    {
        if ( !swap )
            swap = fileOpen( name, SWAP_BYTES );
        whereCount = lod.count();
        swapStamp = lod.stamp();
        bigFree( where );
        where = static_cast<Where *>( bigAlloc( whereCount * sizeof( Where ) ) );
        if ( !swap || !where ) {
            lastError = swap ? "no memory for the swap's table" : "no swap file";
            return false;
        }
        uint32_t head[4];
        unsaved = begun = false;
        if ( fileRead( swap, 0, head, sizeof head ) && head[0] == MAGIC && head[1] == swapStamp && head[2] == whereCount
             && fileRead( swap, TABLE_AT, where, whereCount * sizeof( Where ) ) )
            swapEnd = head[3];
        else
            swapForget();
        return true;
    }

    bool swapSync()
    {
        if ( !unsaved )
            return true;
        const uint64_t t = nowUs();
        const uint32_t head[4] = { MAGIC, swapStamp, whereCount, swapEnd };
        /* The board may be reset at any moment. The end first: were it the old one beside the new table, the next
         * sprites would be written over those the table has */
        const uint32_t none[4] = {};
        bool ok = !begun || ( fileWrite( swap, 0, none, sizeof none ) && fileSync( swap ) && fileWrite( swap, TABLE_AT, where, whereCount * sizeof( Where ) ) && fileSync( swap ) );
        ok = ok && fileWrite( swap, 0, head, sizeof head ) && fileSync( swap ) && fileWrite( swap, TABLE_AT, where, whereCount * sizeof( Where ) )
                        && fileSync( swap );
        stats.writeUs += nowUs() - t;
        unsaved = !ok;
        begun = begun && !ok;
        if ( !ok )
            lastError = "swap write failed";
        return ok;
    }

    void swapForget()
    {
        memset( where, 0, whereCount * sizeof( Where ) );
        swapEnd = dataAt();
        unsaved = begun = true;
    }

    void spritesDrop()
    {
        for ( int i = 0; i < count; ++i )
            bigFree( sprites[i] );
        count = own = 0;
        tables = 0;
        head = next = lapEnd = 0;
    }

    int spritesMark()
    {
        const int before = own;
        own = count;
        return before;
    }

    void spritesRelease( const int mark )
    {
        while ( count > own ) {
            Sprite * s = sprites[--count];
            for ( int f = 0; f < s->frames; ++f )
                if ( s->frame[f].cached )
                    reinterpret_cast<Slot *>( cache + s->frame[f].cached - 1 )->owner = nullptr;
            tables -= static_cast<uint32_t>( sizeof( Sprite ) + s->frames * sizeof( Frame ) + s->groups * sizeof( Group ) );
            bigFree( s );
        }
        own = mark;
    }

    uint32_t swapUsed()
    {
        return swapEnd;
    }

    bool swapKept( const int sprite, void * to, const uint32_t n )
    {
        return swap && where && sprite >= 0 && where[sprite].bytes == n && fileRead( swap, where[sprite].at, to, n );
    }

    bool swapKeep( const int sprite, const void * from, const uint32_t n )
    {
        if ( !swap || !where || sprite < 0 || !fileWrite( swap, swapEnd, from, n ) )
            return false;
        where[sprite] = { swapEnd, n };
        swapEnd += n;
        unsaved = true;
        return swapSync();
    }

    bool cacheSize( const uint32_t bytes )
    {
        for ( int i = 0; i < count; ++i )
            for ( int f = 0; f < sprites[i]->frames; ++f )
                sprites[i]->frame[f].cached = 0;
        head = next = lapEnd = 0;
        if ( bytes != cacheBytes ) {
            bigFree( cache );
            cache = bytes ? static_cast<uint8_t *>( bigAlloc( bytes ) ) : nullptr;
            cacheBytes = cache ? bytes : 0;
            if ( !cache && bytes )
                lastError = "no memory for the sprite cache";
        }
        return cache || !bytes;
    }

    uint32_t cacheSize()
    {
        return cacheBytes;
    }

    int spriteCount()
    {
        return count;
    }

    uint32_t spriteTables()
    {
        return tables;
    }

    uint32_t spriteBytes( const Sprite & s )
    {
        uint32_t n = 0;
        for ( int i = 0; i < s.frames; ++i )
            if ( !i || s.frame[i].swapAt > s.frame[i - 1].swapAt )
                n += s.frame[i].bytes;
        return n;
    }

    /* from the archive into the swap */
    static bool pack( const Lod & lod, const char * name, Where & w )
    {
        uint32_t size = 0;
        uint8_t * def = lod.load( name, size );
        if ( !def )
            return false;
        const uint64_t t0 = nowUs();
        const uint64_t w0 = stats.writeUs;
        const uint8_t * end = def + size;
        const uint32_t type = le32( def ), blocks = size >= 784 ? le32( def + 12 ) : 0;
        /* how many frames, and is the file whole */
        uint32_t frames = 0;
        const uint8_t * p = def + 784;
        bool ok = blocks > 0 && blocks <= 64;
        for ( uint32_t b = 0; ok && b < blocks; ++b ) {
            ok = p + 16 <= end;
            const uint32_t n = ok ? le32( p + 4 ) : 0;
            ok = ok && n <= 1024 && p + 16 + n * 17 <= end;
            frames += n;
            p += 16 + n * 17;
        }
        const uint32_t bytes = static_cast<uint32_t>( sizeof( Record ) + frames * sizeof( Frame ) + blocks * sizeof( Group ) );
        Record * s = ok ? static_cast<Record *>( roomAlloc( bytes ) ) : nullptr;
        /* the packed form is never longer than this; the most of what one frame of the game needs */
        constexpr uint32_t ROOM = 512 * 1024;
        uint8_t * out = s ? static_cast<uint8_t *>( roomAlloc( ROOM ) ) : nullptr;
        if ( !out ) {
            lastError = ok ? "no memory" : "bad DEF";
            bigFree( s );
            bigFree( def );
            return false;
        }
        memset( s, 0, bytes );
        strncpy( s->name, name, sizeof s->name - 1 );
        s->fullW = static_cast<uint16_t>( le32( def + 4 ) );
        s->fullH = static_cast<uint16_t>( le32( def + 8 ) );
        Frame * frame = reinterpret_cast<Frame *>( s + 1 );
        Group * group = reinterpret_cast<Group *>( frame + frames );
        s->groups = static_cast<uint16_t>( blocks );
        memcpy( s->rgb, def + 16, 768 );
        static Kind kind[256];
        kinds( s->rgb, type, kind );

        static uint8_t row[MAX_W] H3_COLD;
        static uint8_t packed[MAX_W * 2 + 2] H3_COLD;
        uint32_t fill = 0;
        uint32_t * from = static_cast<uint32_t *>( roomAlloc( ( frames + 1 ) * sizeof( uint32_t ) ) ); /* frames used twice are packed once */
        ok = from != nullptr;
        const auto flush = [&]() {
            const uint64_t t = nowUs();
            const bool good = !fill || fileWrite( swap, swapEnd, out, fill );
            stats.writeUs += nowUs() - t;
            stats.packedBytes += fill;
            swapEnd += fill;
            fill = 0;
            if ( !good )
                lastError = "swap write failed";
            return good;
        };
        p = def + 784;
        for ( uint32_t b = 0; ok && b < blocks; ++b ) {
            const uint32_t n = le32( p + 4 );
            group[b] = { static_cast<uint16_t>( le32( p ) ), s->frames, static_cast<uint16_t>( n ) };
            const uint8_t * offsets = p + 16 + n * 13;
            for ( uint32_t i = 0; ok && i < n; ++i ) {
                const uint32_t at = le32( offsets + i * 4 );
                Frame & f = frame[s->frames];
                from[s->frames] = at;
                int twin = -1;
                for ( int j = 0; j < s->frames && twin < 0; ++j )
                    if ( from[j] == at )
                        twin = j;
                ++s->frames;
                if ( twin >= 0 ) {
                    f = frame[twin];
                    continue;
                }
                if ( at + 32 > size ) {
                    ok = false;
                    lastError = "bad DEF frame";
                    break;
                }
                const uint8_t * h = def + at;
                uint32_t w = le32( h + 16 ), rows = le32( h + 20 );
                int left = static_cast<int32_t>( le32( h + 24 ) ), top = static_cast<int32_t>( le32( h + 28 ) );
                RowReader r = { h + 32, end, le32( h + 4 ), 0, nullptr };
                if ( r.format == 1 && w > le32( h + 8 ) && rows > le32( h + 12 ) ) { /* a few old files have a short header */
                    left = top = 0;
                    w = le32( h + 8 );
                    rows = le32( h + 12 );
                    r.base -= 16;
                }
                r.w = static_cast<int>( w );
                r.at = r.format == 2 ? r.base + le16( r.base ) : r.base;
                if ( w > MAX_W || rows > 1024 || r.format > 3 ) {
                    ok = false;
                    lastError = "bad DEF frame";
                    break;
                }
                if ( fill + rows * 2 + rows * ( w + w / 16 + 4 ) > ROOM )
                    ok = flush();
                f = { static_cast<int16_t>( left ), static_cast<int16_t>( top ), static_cast<uint16_t>( w ), static_cast<uint16_t>( rows ), swapEnd + fill, 0, 0 };
                uint32_t len = rows * 2;
                for ( uint32_t y = 0; y < rows; ++y ) {
                    if ( !r.row( static_cast<int>( y ), row ) )
                        memset( row, 0, w );
                    const uint32_t got = packRow( row, static_cast<int>( w ), kind, s->used, packed );
                    if ( fill + len + got > ROOM ) {
                        ok = false;
                        lastError = "DEF frame too big";
                        break;
                    }
                    const uint16_t o = static_cast<uint16_t>( len - rows * 2 );
                    memcpy( out + fill + y * 2, &o, 2 );
                    memcpy( out + fill + len, packed, got );
                    len += got;
                }
                f.bytes = len;
                if ( ok && len > 65535 ) { /* is each row found? */
                    for ( uint32_t y = 0, at = rows * 2; y < rows && ok; ++y ) {
                        ok = rowAt( out + fill, f, static_cast<int>( y ) ) == at;
                        for ( ; out[fill + at]; ++at )
                            at += out[fill + at] >> 6 == COPY ? out[fill + at] & 63 : 0;
                        ++at;
                    }
                    if ( !ok )
                        lastError = "DEF frame too big";
                }
                fill += len;
            }
            p += 16 + n * 17;
        }
        const uint64_t t1 = nowUs();
        stats.packUs += t1 - t0 - ( stats.writeUs - w0 );
        ok = ok && flush();
        const uint64_t t2 = nowUs();
        ok = ok && fileWrite( swap, swapEnd, s, bytes );
        stats.writeUs += nowUs() - t2;
        if ( ok ) {
            w = { swapEnd, bytes };
            swapEnd += bytes;
            unsaved = true;
        }
        bigFree( from );
        bigFree( out );
        bigFree( def );
        bigFree( s );
        alive();
        return ok;
    }

    static void remap( Sprite & s )
    {
        for ( int c = 0; c < 256; ++c )
            s.lut[c] = paletteQuick( s.rgb[c][0], s.rgb[c][1], s.rgb[c][2] );
    }

    Sprite * spriteLoad( const Lod & lod, const char * name )
    {
        if ( !sprites )
            sprites = static_cast<Sprite **>( bigAlloc( MAX_SPRITES * sizeof( Sprite * ) ) );
        if ( !sprites )
            return nullptr;
        for ( int i = own; i < count; ++i )
            if ( !strcasecmp( sprites[i]->name, name ) )
                return sprites[i];
        if ( count == MAX_SPRITES ) {
            lastError = "too many sprites";
            return nullptr;
        }
        const int number = lod.find( name );
        if ( number < 0 || static_cast<uint32_t>( number ) >= whereCount ) {
            lastError = "not in the archive";
            return nullptr;
        }
        Where & w = where[number];
        if ( !w.at && !pack( lod, name, w ) )
            return nullptr;
        const uint32_t extra = w.bytes - sizeof( Record ), bytes = static_cast<uint32_t>( sizeof( Sprite ) + extra );
        Record * r = static_cast<Record *>( roomAlloc( w.bytes ) );
        Sprite * s = static_cast<Sprite *>( roomAlloc( bytes ) );
        const uint64_t t = nowUs();
        bool ok = r && s;
        if ( !ok )
            lastError = "no memory";
        else if ( !fileRead( swap, w.at, r, w.bytes ) || strcasecmp( r->name, name ) || extra != r->frames * sizeof( Frame ) + r->groups * sizeof( Group ) ) {
            lastError = "bad swap file";
            w = {}; /* packed again the next time */
            unsaved = true;
            ok = false;
        }
        stats.readUs += nowUs() - t;
        stats.readBytes += w.bytes;
        if ( ok ) {
            memset( s, 0, sizeof( Sprite ) );
            memcpy( s->name, r->name, sizeof s->name );
            s->fullW = r->fullW;
            s->fullH = r->fullH;
            s->frames = r->frames;
            s->groups = r->groups;
            s->frame = reinterpret_cast<Frame *>( s + 1 );
            s->group = reinterpret_cast<Group *>( s->frame + s->frames );
            livery( r->rgb[0] );
            memcpy( s->rgb, r->rgb, sizeof s->rgb );
            memcpy( s->frame, r + 1, extra );
            for ( int i = 0; i < 256; ++i )
                if ( r->used[i] )
                    paletteCount( r->rgb[i][0], r->rgb[i][1], r->rgb[i][2], r->used[i] );
            tables += bytes;
            sprites[count++] = s;
            if ( !paletteCounting() )
                remap( *s );
        }
        else
            bigFree( s );
        bigFree( r );
        return ok ? s : nullptr;
    }

    void spritesRemap()
    {
        for ( int i = own; i < count; ++i ) {
            remap( *sprites[i] );
            alive();
        }
    }

    Band Band::cut( const int cx, const int cy, const int cw, const int ch ) const
    {
        const int l = std::max( x, cx ), t = std::max( y, cy );
        const int r = std::min( x + w, cx + cw ), b = std::min( y + h, cy + ch );
        return { px + ( t - y ) * stride + ( l - x ), stride, l, t, std::max( 0, r - l ), std::max( 0, b - t ) };
    }

    void H3_FAST( draw )( const Band & b, Sprite & s, const int frame, const int x, const int y, const Look & look )
    {
        Frame & f = s.frame[frame];
        const int left = x + ( look.mirrorX ? s.fullW - f.x - f.w : f.x ) - b.x;
        const int top = y + ( look.mirrorY ? s.fullH - f.y - f.h : f.y ) - b.y;
        if ( left >= b.w || left + f.w <= 0 || top >= b.h || top + f.h <= 0 )
            return;
        const uint8_t * data = fetch( s, f );
        if ( !data )
            return;
        const int from = top < 0 ? -top : 0, to = top + f.h > b.h ? b.h - top : f.h;
        for ( int i = from; i < to; ++i ) {
            const uint8_t * p = data + rowAt( data, f, look.mirrorY ? f.h - 1 - i : i );
            uint8_t * line = b.px + ( top + i ) * b.stride;
            if ( s.flows )
                look.mirrorX ? drawFlow<true>( p, line, left + f.w - 1, b.w, s.lut ) : drawFlow<false>( p, line, left, b.w, s.lut );
            else if ( look.mirrorX )
                drawRow<true>( p, line, left + f.w - 1, b.w, look.flag );
            else
                drawRow<false>( p, line, left, b.w, look.flag );
        }
    }

    void flagOver( const Band & b, Sprite & s, const int frame, const int x, const int y, const uint8_t colour )
    {
        Frame & f = s.frame[frame];
        const int top = y + f.y - b.y, to = std::min<int>( f.h, b.h - top );
        const uint8_t * const data = b.w > 0 && to > 0 ? fetch( s, f ) : nullptr;
        for ( int i = std::max( 0, -top ); data && i < to; ++i ) {
            int at = x + f.x - b.x;
            for ( const uint8_t * p = data + rowAt( data, f, i ); *p && at < b.w; ) {
                const uint8_t op = *p++;
                const int kind = op >> 6, n = kind == SHADOW ? op & 31 : op & 63;
                for ( int k = std::max( 0, -at ); kind == FLAG && k < n && at + k < b.w; ++k )
                    b.px[( top + i ) * b.stride + at + k] = colour;
                at += n;
                if ( kind == COPY )
                    p += n;
            }
        }
    }

    void flagInside( const Band & b, Sprite & s, const int frame, const int x, const int y, const uint8_t colour, const int edge )
    {
        Frame & f = s.frame[frame];
        const uint8_t * const data = fetch( s, f );
        if ( !data )
            return;
        int down = 0;
        bool found = false;
        for ( int turn = 0; turn < 2; ++turn ) /* where it is, then drawn */
            for ( int i = 0; i < f.h; ++i ) {
                const int row = y + f.y + i + down - b.y;
                int at = x + f.x - b.x;
                for ( const uint8_t * p = data + rowAt( data, f, i ); *p; ) {
                    const uint8_t op = *p++;
                    const int kind = op >> 6, n = kind == SHADOW ? op & 31 : op & 63;
                    if ( kind == FLAG && !turn ) {
                        if ( y + f.y + i >= edge )
                            return; /* seen where it is */
                        down = found ? down : edge + 2 - ( y + f.y + i );
                        found = true;
                    }
                    for ( int k = std::max( 0, -at ); turn && kind == FLAG && row >= 0 && row < b.h && k < n && at + k < b.w; ++k )
                        b.px[row * b.stride + at + k] = colour;
                    at += n;
                    if ( kind == COPY )
                        p += n;
                }
                if ( turn && y + f.y + i >= edge )
                    break;
            }
    }

    bool spriteHit( Sprite & s, const int frame, const int x, const int y )
    {
        Frame & f = s.frame[frame];
        const int at = x - f.x, row = y - f.y;
        const uint8_t * data = at >= 0 && at < f.w && row >= 0 && row < f.h ? fetch( s, f ) : nullptr;
        if ( !data )
            return false;
        const uint8_t * p = data + rowAt( data, f, row );
        for ( int to = 0; *p; ) {
            const uint8_t op = *p++;
            const int kind = op >> 6, n = kind == SHADOW ? op & 31 : op & 63;
            to += n;
            if ( at < to )
                return kind == COPY || kind == FLAG;
            if ( kind == COPY )
                p += n;
        }
        return false;
    }

    /* ---- pictures ---- */

    /* the colour of the holes in the game's pictures */
    static bool isHole( const uint8_t * rgb )
    {
        return !rgb[0] && rgb[1] == 255 && rgb[2] == 255;
    }

    static uint8_t dress[2][32][3] H3_COLD; /* the file's, the player's */
    static bool dressed;

    void liveryOf( const Lod & pictures, const int player )
    {
        dressed = false;
        uint32_t n = 0;
        uint8_t * const p = player >= 0 && player < 8 && player != 1 ? pictures.load( "players.pal", n ) : nullptr;
        if ( p && n >= 24 + 8 * 32 * 4 ) {
            for ( int i = 0; i < 32; ++i ) {
                memcpy( dress[0][i], p + 24 + ( 32 + i ) * 4, 3 );
                memcpy( dress[1][i], p + 24 + ( player * 32 + i ) * 4, 3 );
            }
            dressed = true;
        }
        bigFree( p );
        paint::skinDress();
    }

    void livery( uint8_t * const pal )
    {
        if ( dressed && !memcmp( pal + 224 * 3, dress[0], sizeof dress[0] ) )
            memcpy( pal + 224 * 3, dress[1], sizeof dress[1] );
    }

    bool Image::load( const Lod & lod, const char * name, const bool withHoles )
    {
        drop();
        holes = withHoles;
        size = got = 0;
        if ( !lod.pour( name, this, []( void * const to, const uint8_t * p, const uint32_t n ) { return static_cast<Image *>( to )->piece( p, n ); } ) || got != size ) {
            if ( raw && got != size ) /* else it is said already: there was no memory for it */
                lastError = "bad PCX";
            drop();
            return false;
        }
        const uint32_t n = static_cast<uint32_t>( w * h );
        if ( !deep ) {
            static uint32_t used[256] H3_COLD;
            const uint8_t * const p = raw;
            livery( raw + n );
            memset( used, 0, sizeof used );
            for ( uint32_t i = 0; i < n; ++i )
                ++used[p[i]];
            for ( int i = 0; i < 256; ++i )
                if ( used[i] && !( holes && isHole( p + n + i * 3 ) ) )
                    paletteCount( p[n + i * 3], p[n + i * 3 + 1], p[n + i * 3 + 2], used[i] );
        }
        alive();
        return true;
    }

    /* one of 24 bits is kept in 15: neither the counting nor the search for the nearest colour looks at more */
    bool Image::piece( const uint8_t * p, uint32_t n )
    {
        if ( !raw ) { /* the first one */
            if ( n < 12 )
                return false;
            w = static_cast<int>( le32( p + 4 ) );
            h = static_cast<int>( le32( p + 8 ) );
            const uint32_t all = static_cast<uint32_t>( w * h );
            deep = le32( p ) != all;
            size = deep ? all * 3 : all + 768;
            got = 0;
            raw = w > 0 && h > 0 && w <= 4096 && h <= 4096 ? static_cast<uint8_t *>( roomAlloc( deep ? all * 2 : size ) ) : nullptr;
            if ( !raw ) {
                lastError = "no memory for a picture";
                return false;
            }
            p += 12;
            n -= 12;
        }
        n = std::min( n, size - got ); /* some have more behind them */
        if ( !deep )
            memcpy( raw + got, p, n );
        else { /* PIECE is made of threes, and so is the header */
            uint16_t * to = reinterpret_cast<uint16_t *>( raw ) + got / 3;
            for ( const uint8_t * const end = p + n / 3 * 3; p < end; ) { /* the neighbours are often alike, and the counters are in PSRAM */
                const uint8_t * const first = p;
                const uint32_t v = ( p[0] | p[1] << 8 | p[2] << 16 ) & 0xF8F8F8;
                const uint16_t is = static_cast<uint16_t>( ( p[2] >> 3 ) << 10 | ( p[1] >> 3 ) << 5 | p[0] >> 3 );
                uint32_t run = 0;
                do
                    ++run, p += 3, *to++ = is;
                while ( p < end && ( ( p[0] | p[1] << 8 | p[2] << 16 ) & 0xF8F8F8 ) == v );
                paletteCount( first[2], first[1], first[0], run );
            }
        }
        got += n;
        return true;
    }

    void Image::remap()
    {
        if ( !raw )
            return;
        const uint32_t n = static_cast<uint32_t>( w * h );
        const uint8_t * p = raw;
        px = raw; /* over itself: a pixel is never longer than it was, and there may be no room for both */
        if ( deep ) {
            uint32_t was = ~0u;
            uint8_t is = 0;
            const uint16_t * const from = reinterpret_cast<const uint16_t *>( raw );
            for ( uint32_t i = 0; i < n; ++i ) {
                const uint32_t v = from[i];
                if ( v != was )
                    is = paletteQuick( v >> 10 << 3, ( v >> 5 & 31 ) << 3, ( v & 31 ) << 3 );
                was = v;
                px[i] = is;
                if ( !( i & 16383 ) )
                    alive();
            }
            if ( uint8_t * const half = static_cast<uint8_t *>( bigAlloc( n ) ) ) { /* without it, it only keeps more than it needs */
                memcpy( half, px, n );
                bigFree( px );
                px = half;
            }
        }
        else {
            uint8_t lut[256];
            for ( int i = 0; i < 256; ++i )
                lut[i] = holes && isHole( p + n + i * 3 ) ? PAL_BLACK : paletteQuick( p[n + i * 3], p[n + i * 3 + 1], p[n + i * 3 + 2] ); /* that gives no PAL_BLACK */
            for ( uint32_t i = 0; i < n; ++i )
                px[i] = lut[px[i]];
        }
        raw = nullptr;
        alive();
    }

    void Image::drop()
    {
        bigFree( raw );
        bigFree( px );
        raw = px = nullptr;
        w = h = 0;
    }

    void Image::draw( const Band & b, const int x, const int y ) const
    {
        const Band c = b.cut( x, y, w, h );
        if ( px && c.w && holes )
            for ( int i = 0; i < c.h; ++i )
                for ( int k = 0; k < c.w; ++k )
                    if ( const uint8_t v = px[( c.y + i - y ) * w + c.x + k - x]; v != PAL_BLACK )
                        c.px[i * c.stride + k] = v;
        if ( px && c.w && !holes )
            for ( int i = 0; i < c.h; ++i )
                memcpy( c.px + i * c.stride, px + ( c.y + i - y ) * w + ( c.x - x ), c.w );
    }
}
