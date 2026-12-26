/*
 * pico-heroes - the first screen, see start.h.
 *
 * It is put together in 24 bits (paint.h): four games' pictures share 256 colours here. The game that is not
 * chosen is dimmed.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "start.h"

#include "paint.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    using namespace paint;

    namespace
    {
        /* with the frames around them */
        constexpr Rect place[START_ITEMS] = { { 20, 42, 294, 190 }, { 326, 42, 294, 190 }, { 20, 240, 294, 190 }, { 326, 240, 294, 190 }, { 230, 438, 180, 32 } };
        Canvas page;
        bool has[START_ITEMS];
        int drawn = -1;

        struct Art /* where Heroes IV's picture is: far behind in a list of 19000 names */
        {
            uint32_t archive, at, packed, size; /* archive: how large it is */
        };
        struct Kept /* what the page is kept with; the palette and the pixels follow */
        {
            uint32_t magic, facts;
            Art art;
            uint8_t has[8];
        };
        constexpr uint32_t MAGIC = 0x31505348; /* another number when the page is drawn otherwise */
        constexpr uint32_t COLOURS = sizeof palette + sizeof shade + sizeof blendTo;
        Kept kept;
        bool fresh;

        uint32_t factsOf( const StartFacts & f )
        {
            uint32_t h = 2166136261u;
            const auto add = [&h]( const void * const p, const size_t n ) {
                for ( size_t i = 0; i < n; ++i )
                    h = ( h ^ static_cast<const uint8_t *>( p )[i] ) * 16777619u;
            };
            const auto file = [&]( const char * const name ) {
                File * const i = name ? fileOpen( name, false ) : nullptr;
                const uint32_t size = i ? fileSize( i ) : 0;
                if ( i )
                    fileClose( i );
                add( &size, sizeof size );
            };
            for ( const char * const i : { f.need2, f.need3, f.version } )
                add( i ? i : "", i ? strlen( i ) + 1 : 1 );
            const int32_t numbers[] = { f.maps1, f.maps2, f.maps3, f.maps4, f.heroes3 != nullptr, skin.frame != nullptr, static_cast<int32_t>( skin.big.size ), static_cast<int32_t>( skin.small.size ) };
            add( numbers, sizeof numbers );
            file( f.heroes1 );
            file( f.need2 ? nullptr : f.heroes2 );
            file( f.heroes4 );
            return h;
        }

        /* how bright a pixel is with this choice, of 256; the chosen one's frame glows */
        int light( const int item, const int chosen, const Rect & r, const int x, const int y )
        {
            if ( item == START_ITEMS )
                return 256;
            const int edge = std::min( { x - r.x, y - r.y, r.x + r.w - 1 - x, r.y + r.h - 1 - y } );
            if ( item == chosen )
                return edge < EDGE ? 300 : 256;
            return item == START_BOARD ? 200 : 140;
        }

        void colour( const uint8_t * p, const int bright, int c[3] )
        {
            for ( int k = 0; k < 3; ++k )
                c[k] = std::min( p[k] * bright >> 8, 255 );
        }

        void count( const Rect & r, const int item )
        {
            for ( int y = r.y; y < r.y + r.h; ++y ) {
                for ( int x = r.x; x < r.x + r.w; ++x )
                    for ( const int chosen : { item, -1 } ) {
                        int c[3];
                        colour( at( x, y ), light( item, chosen, r, x, y ), c );
                        paletteCount( c[0], c[1], c[2], 1 );
                    }
                if ( !( y & 15 ) )
                    alive();
            }
        }

        void convert( uint8_t * out, const Rect & r, const int item, const int chosen )
        {
            for ( int y = r.y; y < r.y + r.h; ++y ) {
                for ( int x = r.x; x < r.x + r.w; ++x ) {
                    int c[3];
                    colour( at( x, y ), light( item, chosen, r, x, y ), c );
                    out[y * W + x] = shown( x, y, c );
                }
                if ( !( y & 15 ) )
                    alive();
            }
        }
    }

    namespace
    {
        bool artFind( File * const f, Art & a )
        {
            static const char NAME[] = "bitmap_raw.menu.main.0800.h4d";
            constexpr uint32_t PIECE = 16384;
            uint8_t head[8];
            uint8_t * const room = static_cast<uint8_t *>( bigAlloc( PIECE ) );
            bool ok = room && fileRead( f, 0, head, 8 ) && !memcmp( head, "H4R\5", 4 );
            uint32_t from = ok ? le( head + 4 ) : 0, n = 0, p = 0;
            const auto take = [&]( void * const to, const uint32_t many ) {
                for ( uint32_t i = 0; i < many && ok; ++i ) {
                    if ( p == n ) {
                        from += n;
                        n = from < a.archive ? std::min( PIECE, a.archive - from ) : 0;
                        p = 0;
                        if ( !( ok = n && fileRead( f, from, room, n ) ) )
                            break;
                        alive();
                    }
                    static_cast<uint8_t *>( to )[i] = room[p++];
                }
            };
            const auto number = [&]( const uint32_t bytes ) {
                uint8_t b[4] = {};
                take( b, bytes );
                return le( b );
            };
            bool found = false;
            for ( uint32_t left = number( 4 ); left-- && ok && !found; ) {
                uint8_t e[16];
                take( e, 16 );
                for ( int k = 0; k < 3 && ok; ++k ) {
                    char word[sizeof NAME] = {};
                    uint32_t len = number( 2 );
                    const uint32_t part = std::min<uint32_t>( len, sizeof word - 1 );
                    take( word, part );
                    if ( !k )
                        found = len == sizeof NAME - 1 && !strcmp( word, NAME );
                    for ( uint8_t none; ok && len > part; --len )
                        take( &none, 1 );
                }
                a.at = le( e );
                a.packed = le( e + 4 );
                a.size = le( e + 8 );
                found = number( 4 ) == 3 && found && ok;
            }
            bigFree( room );
            return found;
        }
        bool art4( const char * const archive, Art & a, Picture & to )
        {
            File * const f = archive ? fileOpen( archive, false ) : nullptr;
            if ( !f )
                return false;
            const uint32_t size = fileSize( f );
            for ( int turn = 0; turn < 2 && !to.raw; ++turn ) {
                if ( a.archive != size || turn ) { /* another game's, or it is not there */
                    a.archive = size;
                    if ( !artFind( f, a ) )
                        break;
                }
                constexpr uint32_t MOST = 4u << 20;
                uint8_t * const in = a.packed < MOST && a.size < MOST && a.at < size ? static_cast<uint8_t *>( bigAlloc( a.packed + 1 ) ) : nullptr;
                to.raw = in ? static_cast<uint8_t *>( bigAlloc( a.size + 1 ) ) : nullptr;
                const bool ok = to.raw && fileRead( f, a.at, in, a.packed ) && inflateAll( in, a.packed, to.raw, a.size, true ) && a.size > 16;
                bigFree( in );
                /* three bytes a pixel, red first; Picture has blue first there */
                to.w = ok ? static_cast<int>( le( to.raw + 8 ) ) : 0;
                to.h = ok ? static_cast<int>( le( to.raw + 4 ) ) : 0;
                if ( ok && to.w > 0 && to.w <= 2048 && to.h > 0 && to.h <= 2048 && a.size >= 16 + static_cast<uint32_t>( to.w * to.h * 3 ) ) {
                    for ( uint8_t *p = to.raw + 16, *const end = p + to.w * to.h * 3; p < end; p += 3 )
                        std::swap( p[0], p[2] );
                    to.px = to.raw + 16;
                    to.pal = nullptr;
                }
                else
                    to.drop();
                alive();
            }
            fileClose( f );
            return to.raw;
        }

        /* all of its width, and of its height what fits; from: how far down of what is left over, in hundredths */
        void wide( const Rect & r, const Picture & p, const int from )
        {
            const int sh = std::min( p.h, p.w * r.h / r.w );
            p.draw( r, 0, ( p.h - sh ) * from / 100, p.w, sh );
        }
    }

    bool startLoad( const StartFacts & f )
    {
        startDrop();
        page = { static_cast<uint8_t *>( bigAlloc( W * H * 3 ) ), 0, 0, W, H };
        canvas = page;
        if ( !page.px || !paletteBegin() ) {
            startDrop();
            lastError = "no memory for the first screen";
            return false;
        }
        /* as it was the last time, when nothing has changed */
        const uint32_t facts = factsOf( f );
        fresh = true;
        if ( !f.read || !f.read( &kept, sizeof kept ) || kept.magic != MAGIC )
            kept = {};
        else if ( kept.facts == facts )
            if ( void * const colours = bigAlloc( COLOURS ) ) {
                if ( f.read( colours, COLOURS ) && f.read( page.px, W * H * 3 ) ) {
                    paletteBack( colours );
                    memcpy( has, kept.has, sizeof has );
                    fresh = false;
                    return true;
                }
                bigFree( colours );
            }
        kept.magic = MAGIC;
        kept.facts = facts;
        const Font & big = skin.big, & small = skin.small;
        Agg agg;
        Picture wall;
        const bool two = !f.need2 && agg.open( f.heroes2 );

        /* the wall: HoMM2's stone, HoMM3's leather, or a plain brown */
        const Rect all = { 0, 0, W, H };
        if ( two && agg.picture( "STONEBAK.ICN", wall ) )
            wall.draw( all, 0, 0, wall.w, wall.h );
        else
            tile( all, skin.wall );
        wall.drop();
        for ( int y = 0; y < H; ++y ) /* darker to the sides, as if lit from the middle */
            for ( int x = 0; x < W; ++x ) {
                const int dx = ( x - W / 2 ) * 256 / ( W / 2 ), dy = ( y - H / 2 ) * 256 / ( H / 2 );
                put( x, y, 0, 0, 0, std::min( 200, 60 + ( dx * dx + dy * dy ) / 900 ) );
            }
        alive();
        frame( all );
        big.middle( W / 2, 14, "Choose your game", true );

        static const char * const title[4] = { "Heroes I", "Heroes II", "Heroes III", "Heroes IV" };
        const char * const files[4] = { "HEROES.AGG", f.need2 ? f.need2 : f.heroes2, f.need3 ? f.need3 : "H3bitmap.lod", "/heroes4/data/heroes4.h4r" };
        const int maps[4] = { f.maps1, f.maps2, f.maps3, f.maps4 };
        for ( int i = 0; i < 4; ++i ) { /* one picture at a time: they are large */
            Picture art;
            Agg one;
            if ( i == START_HEROES1 )
                has[i] = f.heroes1 && one.open( f.heroes1, true ) && one.bitmap( "heroes.bmp", art );
            else if ( i == START_HEROES2 )
                has[i] = two && agg.picture( "HEROES.ICN", art );
            else if ( i == START_HEROES3 )
                has[i] = !f.need3 && f.heroes3 && art.pcx( *f.heroes3, "gamselbk.pcx" );
            else
                has[i] = f.heroes4 && art4( f.heroes4, kept.art, art );
            shadow( place[i] );
            const Rect r = inside( place[i] );
            if ( has[i] ) {
                static const int8_t from[4] = { 60, 0, 0, 0 };
                wide( r, art, from[i] );
            }
            else {
                dim( r, 170 );
                big.middle( r.x + r.w / 2, r.y + 40, title[i], true );
                small.middle( r.x + r.w / 2, r.y + 80, i == START_HEROES1 ? "Not playable yet" : "Not on the card. Copy", false );
                if ( i != START_HEROES1 )
                    small.middle( r.x + r.w / 2, r.y + 102, files[i], false );
            }
            art.drop();
            one.close();
            frame( place[i] );
            if ( has[i] ) { /* a plate with its name and what there is to play */
                const Rect plate = { r.x, static_cast<int16_t>( r.y + r.h - 24 ), r.w, 24 };
                dim( plate, 185 );
                for ( int x = plate.x; x < plate.x + plate.w; ++x )
                    put( x, plate.y, 190, 150, 70 );
                char s[40];
                snprintf( s, sizeof s, "%d maps", maps[i] );
                if ( i == START_HEROES1 )
                    snprintf( s, sizeof s, "not playable yet" );
                const int y = plate.y + ( plate.h - small.height() ) / 2 + 1;
                small.draw( plate.x + 10, y, title[i], true );
                small.draw( plate.x + plate.w - 10 - small.width( s ), y, s, false );
            }
            alive();
        }
        has[START_BOARD] = true;
        const Rect & b = place[START_BOARD];
        shadow( b );
        dim( b, 110 );
        frame( b );
        small.middle( b.x + b.w / 2, b.y + ( b.h - small.height() ) / 2 + 1, "Board settings", true );
        small.draw( W - 24 - small.width( f.version ), b.y + 9, f.version, false );

        agg.close();

        count( all, START_ITEMS );
        for ( int i = 0; i < START_ITEMS; ++i )
            count( place[i], i );
        paletteEnd( false );
        memcpy( kept.has, has, sizeof has );
        return true;
    }

    bool startNew()
    {
        return page.px && fresh;
    }

    bool startKeep( bool ( *const write )( const void *, uint32_t ) )
    {
        void * const colours = page.px ? paletteKeep() : nullptr;
        const bool ok = colours && write( &kept, sizeof kept ) && write( colours, COLOURS ) && write( page.px, W * H * 3 );
        bigFree( colours );
        fresh = false;
        return ok;
    }

    void startDrop()
    {
        bigFree( page.px );
        page.px = nullptr;
        drawn = -1;
    }

    bool startHas( const StartItem i )
    {
        return has[i];
    }

    void startDraw( uint8_t * out, const StartItem chosen )
    {
        if ( !page.px || drawn == chosen )
            return;
        canvas = page;
        if ( drawn < 0 )
            convert( out, { 0, 0, W, H }, START_ITEMS, chosen );
        for ( int i = 0; i < START_ITEMS; ++i )
            if ( drawn < 0 || i == drawn || i == chosen )
                convert( out, place[i], i, chosen );
        drawn = chosen;
    }

    void startTouch()
    {
        drawn = -1;
    }

    int startAt( const int x, const int y )
    {
        for ( int i = 0; i < START_ITEMS; ++i )
            if ( x >= place[i].x && x < place[i].x + place[i].w && y >= place[i].y && y < place[i].y + place[i].h )
                return i;
        return -1;
    }
}
