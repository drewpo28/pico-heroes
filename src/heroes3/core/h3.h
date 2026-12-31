/*
 * pico-heroes - the original game's files, sprites and pictures; the same code runs on the
 * board and on the PC (host/).
 *
 * A sprite's pixels never stay in PSRAM for good: a DEF is packed once into the swap file on
 * the card, and its frames come back one at a time into a cache of a fixed size.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>

#ifndef H3_FAST /* the board puts the drawing loops in SRAM */
#define H3_FAST( name ) name
#endif
#ifndef H3_COLD /* and big things used once a screen in PSRAM */
#define H3_COLD
#endif

namespace h3
{
    /* ---- what the platform gives (src/heroes3/board/platform.cpp, host/platform.cpp) ---- */
    struct File;
    File * fileOpen( const char * name, uint32_t size ); /* 0: to read; else made, or grown, to that size at once (fileSize() tells what it got) */
    constexpr uint32_t SWAP_BYTES = 96u << 20; /* all of the archive packed is 86 MB */
    void fileClose( File * );
    uint32_t fileSize( File * );
    bool fileRead( File *, uint32_t at, void * to, uint32_t n );
    bool fileStream( File *, uint32_t at, void * to, uint32_t n ); /* the same for sounds: no sign of the card, scratch() stays */
    bool fileWrite( File *, uint32_t at, const void * from, uint32_t n );
    bool fileSync( File * ); /* what was written is on the card now */
    void * bigAlloc( size_t n ); /* PSRAM; nullptr when there is none left */
    void bigFree( void * p );
    void bigPut( void * to, const void * from, size_t n ); /* memcpy() into it, almost four times as fast: past the cache */
    void * bigPast( void * p, size_t n ); /* the same memory past the cache, which forgets it: from now on only so */
    void * scratch( size_t n ); /* fast memory, good until the next fileRead() */
    uint64_t nowUs();
    void nextFrame(); /* the last row of the picture is out just now: colours that were set before are there */
    void alive(); /* called from long jobs: feeds the watchdog and the music */

    struct Stats
    {
        uint64_t readUs, inflateUs, packUs, writeUs, pageUs, paletteUs, remapUs;
        uint32_t readBytes, inflatedBytes, packedBytes, pageBytes, pages, drawnPx;
    };
    extern Stats stats;
    extern const char * lastError;

    /* only the beginning: how many bytes came out */
    uint32_t inflateSome( const uint8_t * in, uint32_t inSize, uint8_t * out, uint32_t outSize );
    bool inflateAll( const uint8_t * in, uint32_t inSize, uint8_t * out, uint32_t outSize, bool gzip );

    /* ---- LOD archives ---- */
    class Lod
    {
    public:
        bool open( const char * name );
        void close();
        bool has( const char * name ) const
        {
            return find( name ) >= 0;
        }
        uint8_t * load( const char * name, uint32_t & size ) const; /* bigFree() it */
        /* the same in pieces of PIECE bytes, but for the last one: neither what is packed nor what comes out lies in the memory
         * at once. to: false stops it, and false comes back */
        static constexpr uint32_t PIECE = 24576;
        bool pour( const char * name, void * with, bool ( *to )( void * with, const uint8_t * p, uint32_t n ) ) const;
        int find( const char * name ) const; /* its number, -1: no such */
        bool begin( const char * name, void * to, uint32_t n ) const; /* only the first bytes, of one that lies unpacked */
        uint32_t count() const
        {
            return _count;
        }
        uint32_t stamp() const; /* another archive, another number */

    private:
        struct Entry
        {
            char name[16];
            uint32_t offset, size, type, packed;
        };
        File * _file = nullptr;
        Entry * _dir = nullptr; /* sorted by name, as the archives are */
        uint32_t _count = 0;
    };

    /* ---- the palette: one for a whole screen, made of the colours its sprites use ---- */
    constexpr int PAL_BLACK = 0, PAL_PLAYER = 1, PAL_WHITE = 255; /* 1..8: red blue tan green orange purple teal pink */
    constexpr int PAL_NEUTRAL = 9, PAL_FREE = 10;
    extern uint8_t palette[256][3];
    extern uint8_t shade[2][256];    /* a colour under a light and a heavy shadow */
    /* for the scaled picture */
    extern uint32_t blendRgb[256];   /* 6 bits a channel and BLEND_LOW, in fields of 10: red << 20 | green << 10 | blue */
    constexpr int BLEND_LOW = 8;
    extern uint8_t blendTo[32768];   /* back, by 5 bits a channel */
    bool paletteBegin();
    void paletteCount( int r, int g, int b, uint32_t n );
    bool paletteFits(); /* is there memory for paletteEnd() to choose the colours? Without it the picture has none */
    void paletteEnd( bool withMix );
    uint8_t paletteNearest( int r, int g, int b );
    uint8_t paletteQuick( int r, int g, int b ); /* the same by 5 bits a channel, remembered */
    float palettePsnr(); /* over all counted pixels */
    bool paletteCounting(); /* between paletteBegin() and paletteEnd() */
    void * paletteKeep(); /* all of it, for a screen shown for a while over this one; nullptr: no memory */
    void paletteBack( void * kept ); /* and frees it */

    /* ---- where things are drawn: a piece of the 800x600 screen ---- */
    struct Band
    {
        uint8_t * px; /* SRAM */
        int stride;
        int x, y, w, h; /* what of the screen it holds */
        Band cut( int cx, int cy, int cw, int ch ) const;
    };

    /* ---- sprites ---- */
    struct Frame
    {
        int16_t x, y; /* of the box inside the full size: must be kept, or creatures float */
        uint16_t w, h;
        uint32_t swapAt, bytes;
        uint32_t cached; /* offset in the cache + 1 */
    };
    struct Group
    {
        uint16_t id, first, count;
    };
    struct Sprite
    {
        char name[16];
        uint16_t fullW, fullH, frames, groups;
        Frame * frame;
        Group * group;
        uint8_t rgb[256][3];
        uint8_t lut[256]; /* the sprite's colour -> the screen's */
        bool flows;       /* its lut changes: the cache keeps the sprite's own colours. Set before it is drawn */
        const Group * find( int id ) const;
    };
    struct Look
    {
        bool mirrorX = false, mirrorY = false;
        uint8_t flag = 0; /* the owner's colour; 0: flags are not drawn */
    };

    /* The swap file keeps every sprite ever loaded, packed, and a table of where they are:
     * the archive is read and unpacked once. Another archive: it starts empty. */
    bool swapOpen( const char * name, const Lod & lod );
    bool swapSync();     /* writes the table: what was packed since is there the next time */
    void swapForget();   /* everything is packed anew */
    uint32_t swapUsed();
    /* something made ready once, in the place of a sprite that is never packed: n bytes. false: not there, or no room */
    bool swapKept( int sprite, void * to, uint32_t n );
    bool swapKeep( int sprite, const void * from, uint32_t n );
    void spritesDrop();  /* a new screen: all sprites leave the memory */
    int spritesMark();   /* a screen over this one: what is loaded from now on is its own */
    void spritesRelease( int mark ); /* and leaves; empties the cache */
    bool cacheSize( uint32_t bytes ); /* empties it; 0 gives the memory back */
    /* bigAlloc() for what is loaded: when there is no room, makeRoom gives back one thing after another that can be had again
     * (step 0, 1, ...; false: that was all; -1: a sprite is to be drawn and the cache is gone, it is made again). Not from within a drawing of a sprite */
    void * roomAlloc( size_t n );
    extern bool ( *makeRoom )( int step );
    uint32_t cacheSize();
    Sprite * spriteLoad( const Lod & lod, const char * name ); /* once a name; nullptr if there is none */
    void spritesRemap(); /* after paletteEnd(); those since the mark */
    int spriteCount();
    uint32_t spriteTables(); /* bytes of frame tables */
    uint32_t spriteBytes( const Sprite & s );
    /* x, y: the corner of the full size */
    void draw( const Band & b, Sprite & s, int frame, int x, int y, const Look & look = Look() );
    /* only the flag of a sprite, brought down to the line edge, if all of it is above */
    /* only the flag of a picture, over what is before it */
    void flagOver( const Band & b, Sprite & s, int frame, int x, int y, uint8_t colour );
    void flagInside( const Band & b, Sprite & s, int frame, int x, int y, uint8_t colour, int edge );
    bool spriteHit( Sprite & s, int frame, int x, int y ); /* is there anything at this point of the full size */

    /* The last 32 colours of many windows' pictures are a player's; in the files they are the second one's. From now on
     * they are this one's in all that is loaded; -1: as they are */
    void liveryOf( const Lod & pictures, int player );
    void livery( uint8_t * pal ); /* of 256 colours, in place: if it is such a one */

    /* ---- whole pictures (PCX), 8 bits a pixel in PSRAM ---- */
    struct Image
    {
        int w = 0, h = 0;
        uint8_t * px = nullptr;
        uint8_t * raw = nullptr; /* till remap(): deep: 15 bits a pixel, else 8 and the palette behind them */
        uint32_t size = 0, got = 0; /* of the file */
        bool deep = false, holes = false; /* holes: its cyan is not drawn */
        bool load( const Lod & lod, const char * name, bool withHoles = false );
        bool piece( const uint8_t * p, uint32_t n );
        void remap();
        void drop();
        void draw( const Band & b, int x, int y ) const;
    };
}
