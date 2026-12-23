/*
 * pico-heroes2 - host bench: the heap and the sprite cache in one block of H2_HEAP bytes,
 * and the accounting. The design is in docs/plan.md.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "image.h"
#include "h2mem.h"

static std::recursive_mutex & mtx() { static std::recursive_mutex m; return m; }
#define LOCK std::lock_guard<std::recursive_mutex> lk( mtx() )

// ---------- arena: boundary tags, best fit ----------
struct Blk { uint32_t size; uint32_t prev; Blk *nx, *pv; }; // size includes 8 B header, bit0 = used
static uint8_t *A; static uint32_t AS; static Blk fl;
static size_t live, liveMax;
static uint8_t * bnd, * bndMax; // heap below, sprite pixels above; moves both ways
static inline Blk * nextB( Blk * b ) { return (Blk *)( (uint8_t *)b + ( b->size & ~1u ) ); }
static void fadd( Blk * b ) { b->nx = fl.nx; b->pv = &fl; fl.nx->pv = b; fl.nx = b; }
static void frem( Blk * b ) { b->nx->pv = b->pv; b->pv->nx = b->nx; }
static void arenaInit() {
    const char * e = getenv( "H2_HEAP" );
    AS = e ? strtoul( e, 0, 0 ) : 768u << 20;
    A = (uint8_t *)mmap( 0, AS, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0 );
    if ( A == MAP_FAILED ) abort();
    fl.nx = fl.pv = &fl;
    Blk * b = (Blk *)A; b->size = AS - 16; b->prev = 0; fadd( b );
    Blk * end = nextB( b ); end->size = 1; end->prev = b->size; bnd = bndMax = A;
}
static void * arenaAlloc( size_t n, bool hi, uint8_t * above = nullptr, bool any = false ) {
    if ( !A ) arenaInit();
    uint32_t need = ( n + 8 + 7 ) & ~7u; if ( need < 24 ) need = 24;
    Blk * best = nullptr;
    for ( Blk * b = fl.nx; b != &fl; b = b->nx )
        if ( b->size >= need && ( hi ? (uint8_t *)b + b->size - need >= ( above ? above : bnd ) : ( any || (uint8_t *)b + need <= bnd ) ) && ( !best || ( hi ? b > best : b < best ) ) ) best = b;
    if ( !best ) return nullptr;
    frem( best );
    if ( hi && best->size - need >= 32 ) { // pixels are carved from the top end
        const uint32_t rest = best->size - need; best->size = rest; fadd( best );
        Blk * r = nextB( best ); r->size = need; r->prev = rest; nextB( r )->prev = need; best = r;
    }
    else if ( best->size - need >= 32 ) {
        uint32_t rest = best->size - need; best->size = need;
        Blk * r = nextB( best ); r->size = rest; r->prev = need; nextB( r )->prev = rest; fadd( r );
    }
    live += best->size; if ( live > liveMax ) liveMax = live;
    best->size |= 1;
    return (uint8_t *)best + 8;
}
static void arenaFree( void * p ) {
    Blk * b = (Blk *)( (uint8_t *)p - 8 );
    if ( !( b->size & 1 ) ) { fprintf( stderr, "double free\n" ); abort(); }
    b->size &= ~1u; live -= b->size;
    memset( p, 0xDD, b->size - 8 );
    Blk * n = nextB( b );
    if ( !( n->size & 1 ) ) { frem( n ); b->size += n->size; }
    if ( b->prev ) { Blk * q = (Blk *)( (uint8_t *)b - b->prev ); if ( !( q->size & 1 ) ) { frem( q ); q->size += b->size; b = q; } }
    nextB( b )->prev = b->size; fadd( b );
}

// ---------- pager (its tables and the "disk" copy live outside the arena) ----------
struct Ent { fheroes2::Image * img; uint32_t size, tick; uint8_t * disk; bool dirty, res; };
static Ent * E; static uint32_t eN = 1, eCap, lastSlot; static uint32_t * freeS; static uint32_t freeN;
static uint32_t tickNow; static size_t resBytes, regBytes, regMax; static uint32_t regCnt;
static uint64_t inB, outB, aggB; static uint32_t inN, evN, aggN; static size_t aggMax; static std::string aggMaxName;
static size_t floorMax, phLiveMax; static uint32_t stale;
static uint64_t frInB; static uint32_t frInN; static uint64_t frMaxB; static uint32_t frMaxN;
static uint32_t hist[8]; static uint64_t frames;
static bool inAlloc;
static size_t imgOther;
static void upd() { size_t f = live - resBytes; if ( f > floorMax ) floorMax = f; if ( live > phLiveMax ) phLiveMax = live; }

static size_t blkSz( size_t n ) { size_t v = ( n + 15 ) & ~7u; return v < 24 ? 24 : v; }
static const uint32_t PIN = getenv( "H2_PIN" ) ? atoi( getenv( "H2_PIN" ) ) : 1; // sprites touched this recently may have raw pointers out
static bool evictOne() {
    uint32_t best = 0; uint32_t age = 0;
    for ( uint32_t i = 1; i < eN; ++i ) if ( E[i].img && E[i].res ) { uint32_t a = tickNow - E[i].tick; if ( a > PIN && a > age ) { age = a; best = i; } }
    if ( !best ) return false;
    Ent & e = E[best]; auto & d = e.img->h2data();
    if ( !e.disk ) { e.disk = (uint8_t *)malloc( e.size ); e.dirty = true; }
    if ( e.dirty ) { memcpy( e.disk, d.get(), e.size ); outB += e.size; e.dirty = false; }
    else if ( memcmp( e.disk, d.get(), e.size ) ) { ++stale; memcpy( e.disk, d.get(), e.size ); }
    e.res = false; resBytes -= blkSz( e.size ); ++evN; d.reset();
    return true;
}
static void die( size_t n ) {
    fprintf( stderr, "\nOOM: request %zu, live %zu, evictable resident %zu, floor %zu, heap %u\n", n, live, resBytes, live - resBytes, AS );
    int ln = 0; for ( Blk * b = (Blk *)A; b->size > 1; b = nextB( b ) ) { // runs of free / used
        static uint32_t used; if ( b->size & 1 ) { used += b->size & ~1u; } 
        if ( !( b->size & 1 ) && b->size > 8192 && ln++ < 40 ) { fprintf( stderr, "  used %uK then free %uK at %uK, next used blk %u\n", used >> 10, b->size >> 10, (uint32_t)( (uint8_t *)b - A ) >> 10, nextB( b )->size & ~1u ); used = 0; } }
    void * bt[40]; int k = backtrace( bt, 40 ); backtrace_symbols_fd( bt, k, 2 ); _exit( 42 );
}
// ---------- profile of live non-sprite blocks, by call chain (H2_PROF=1, H2_PROFAT=bytes) ----------
struct Rec { uint32_t size; void * pc[14]; };
template <class T> struct MA { typedef T value_type; MA() {} template <class U> MA( const MA<U> & ) {} T * allocate( size_t n ) { return (T *)malloc( n * sizeof( T ) ); } void deallocate( T * p, size_t ) { free( p ); }
    template <class U> bool operator==( const MA<U> & ) const { return true; } template <class U> bool operator!=( const MA<U> & ) const { return false; } };
static std::map<void *, Rec, std::less<void *>, MA<std::pair<void * const, Rec>>> * recs;
static const bool prof = getenv( "H2_PROF" );
extern "C" char __executable_start;
static void profDump( const char * why ) {
    if ( !recs ) return;
    std::map<void *, bool, std::less<void *>, MA<std::pair<void * const, bool>>> ev;
    for ( uint32_t i = 1; i < eN; ++i ) if ( E[i].img && E[i].res ) ev[E[i].img->h2data().get()] = true;
    static int no; char fn[200]; snprintf( fn, sizeof fn, "%s/prof%02d_%s.txt", getenv( "H2_SHOTS" ), no++, why );
    FILE * f = fopen( fn, "w" );
    for ( auto & kv : *recs ) { if ( ev.count( kv.first ) ) continue; fprintf( f, "%u", kv.second.size ); for ( void * q : kv.second.pc ) if ( q ) fprintf( f, " %x", (unsigned)( (char *)q - &__executable_start ) ); fputc( 10, f ); }
    fclose( f );
}
static __attribute__( ( noinline ) ) void profAdd( void * p, size_t n ) {
    if ( !recs ) recs = new ( malloc( sizeof *recs ) ) std::decay_t<decltype( *recs )>;
    Rec r{}; r.size = ( n + 15 ) & ~7u; if ( r.size < 24 ) r.size = 24;
    void ** fp = (void **)__builtin_frame_address( 0 ); int k = 0;
    while ( k < 14 && fp && (uintptr_t)fp > 0xff000000u && !( (uintptr_t)fp & 3 ) ) { r.pc[k++] = fp[1]; void ** nx = (void **)fp[0]; if ( nx <= fp ) break; fp = nx; }
    ( *recs )[p] = r;
}
static uint32_t cmpN, mvN, strayN; static uint64_t mvB;
static bool pinned( const Ent & e ) { return tickNow - e.tick <= PIN; }
static bool moveUp( Ent & e ) {
    auto & d = e.img->h2data(); uint8_t * o = d.get();
    uint8_t * q = (uint8_t *)arenaAlloc( e.size, true, o + e.size );
    if ( !q ) return false;
    memcpy( q, o, e.size ); d.reset( q ); ++mvN; mvB += e.size; return true;
}
static void compact() { // slide the sprites to the top, drop the boundary to the end of the heap part
    ++cmpN; static uint32_t * o; static uint32_t cap; uint32_t k = 0;
    if ( cap < eN ) { cap = eCap; o = (uint32_t *)realloc( o, cap * 4 ); }
    for ( uint32_t i = 1; i < eN; ++i ) if ( E[i].img && E[i].res ) o[k++] = i;
    std::sort( o, o + k, []( uint32_t a, uint32_t b ) { return E[a].img->h2data().get() > E[b].img->h2data().get(); } );
    for ( uint32_t i = 0; i < k; ++i ) if ( !pinned( E[o[i]] ) ) moveUp( E[o[i]] );
    std::sort( o, o + k, []( uint32_t a, uint32_t b ) { return E[a].img->h2data().get() < E[b].img->h2data().get(); } );
    uint32_t i = 0; uint8_t * top = A;
    for ( Blk * b = (Blk *)A; b->size > 1; b = nextB( b ) ) {
        if ( !( b->size & 1 ) ) continue;
        if ( i < k && E[o[i]].img->h2data().get() == (uint8_t *)b + 8 ) { ++i; continue; }
        top = (uint8_t *)nextB( b );
    }
    bnd = top;
}
static void * loAlloc( size_t n ) {
    void * p = arenaAlloc( n, false );
    while ( !p ) { // raise the boundary: the lowest hole that fits below every movable sprite
        uint32_t low = 0;
        for ( uint32_t i = 1; i < eN; ++i ) if ( E[i].img && E[i].res && !pinned( E[i] ) && ( !low || E[i].img->h2data().get() < E[low].img->h2data().get() ) ) low = i;
        uint8_t * lim = low ? E[low].img->h2data().get() : A + AS;
        p = arenaAlloc( n, false, nullptr, true );
        if ( p && (uint8_t *)p < lim ) { uint8_t * e = (uint8_t *)nextB( (Blk *)( (uint8_t *)p - 8 ) ); if ( e > bnd ) bnd = e; if ( bnd > bndMax ) bndMax = bnd; break; }
        if ( p ) { arenaFree( p ); p = nullptr; }
        if ( !low ) die( n );
        if ( !moveUp( E[low] ) && !evictOne() ) die( n );
    }
    return p;
}
// small objects: 4K pages of one size class, cut from 32K chunks; no per-block header
static uint8_t * pgCls; static void * smFree[17]; static uint8_t * smPg, * smEnd; static size_t smPages;
static bool isSmall( void * p ) { return pgCls && (uint8_t *)p >= A && (uint8_t *)p < A + AS && pgCls[(uint32_t)( (uint8_t *)p - A ) >> 12]; }
static void * smAlloc( size_t n ) {
    const uint32_t c = n ? ( n + 7 ) >> 3 : 1;
    if ( !smFree[c] ) {
        if ( smPg == smEnd ) {
            uint8_t * q = (uint8_t *)loAlloc( 36864 - 8 );
            smPg = A + ( ( ( q - A ) + 4095 ) & ~4095u ); smEnd = A + ( ( ( q - A ) + 36856 ) & ~4095u );
            if ( !pgCls ) pgCls = (uint8_t *)calloc( ( AS >> 12 ) + 1, 1 );
        }
        pgCls[( smPg - A ) >> 12] = c; ++smPages;
        for ( uint32_t o = 0; o + c * 8 <= 4096; o += c * 8 ) { *(void **)( smPg + o ) = smFree[c]; smFree[c] = smPg + o; }
        smPg += 4096;
    }
    void * r = smFree[c]; smFree[c] = *(void **)r; return r;
}
static void smRelease( void * p ) { const uint32_t c = pgCls[(uint32_t)( (uint8_t *)p - A ) >> 12]; memset( p, 0xDD, c * 8 ); *(void **)p = smFree[c]; smFree[c] = p; }
static void * hiAlloc( size_t n ) {
    void * p; size_t freed = 0; bool packed = false;
    while ( !( p = arenaAlloc( n, true ) ) ) {
        const size_t was = resBytes;
        if ( ( freed > 2 * n + 65536 || AS - live > n + 1048576 ) && !packed ) { compact(); packed = true; continue; }
        if ( evictOne() ) { freed += was - resBytes; if ( freed > 4 * n + 262144 ) { packed = false; freed = 0; } continue; }
        compact(); if ( ( p = arenaAlloc( n, true ) ) ) break;
        if ( ( p = arenaAlloc( n, false, nullptr, true ) ) ) { ++strayN; break; }
        die( n );
    }
    return p;
}
static void * xalloc( size_t n, bool hi ) {
    LOCK; void * p = hi ? hiAlloc( n ) : n <= 128 ? smAlloc( n ) : loAlloc( n );
    upd();
    if ( prof ) {
        profAdd( p, n );
        static size_t at = getenv( "H2_PROFAT" ) ? strtoul( getenv( "H2_PROFAT" ), 0, 0 ) : 0;
        if ( at && live - resBytes > at ) { at = live - resBytes + 700000; profDump( "peak" ); }
    }
    return p;
}
void * operator new( size_t n ) { return xalloc( n, false ); }
void * operator new[]( size_t n ) { return xalloc( n, false ); }
void * operator new( size_t n, const std::nothrow_t & ) noexcept { return xalloc( n, false ); }
void * operator new[]( size_t n, const std::nothrow_t & ) noexcept { return xalloc( n, false ); }
void operator delete( void * p ) noexcept { if ( p ) { LOCK; if ( prof && recs ) recs->erase( p ); isSmall( p ) ? smRelease( p ) : arenaFree( p ); } }
void operator delete[]( void * p ) noexcept { operator delete( p ); }
void operator delete( void * p, size_t ) noexcept { operator delete( p ); }
void operator delete[]( void * p, size_t ) noexcept { operator delete( p ); }

void h2pgRegister( fheroes2::Image & img ) {
    LOCK;
    if ( img._pg || img.empty() ) return;
    uint32_t sz = img.width() * img.height() * ( img.singleLayer() ? 1 : 2 );
    if ( sz < 64 ) return;
    { auto & d = img.h2data(); uint8_t * q = (uint8_t *)xalloc( sz, true ); memcpy( q, d.get(), sz ); d.reset( q ); }
    uint32_t s;
    if ( freeN ) s = freeS[--freeN];
    else {
        if ( eN >= eCap ) { eCap = eCap ? eCap * 2 : 4096; E = (Ent *)realloc( E, eCap * sizeof( Ent ) ); freeS = (uint32_t *)realloc( freeS, eCap * 4 ); }
        s = eN++;
    }
    E[s] = { &img, sz, ++tickNow, nullptr, true, true }; img._pg = s;
    resBytes += blkSz( sz ); regBytes += sz; ++regCnt; if ( regBytes > regMax ) regMax = regBytes;
}
void h2pgDrop( uint32_t & slot ) {
    LOCK;
    Ent & e = E[slot]; if ( e.res ) resBytes -= blkSz( e.size );
    regBytes -= e.size; --regCnt; free( e.disk ); e.img = nullptr; e.disk = nullptr; freeS[freeN++] = slot;
    if ( lastSlot == slot ) lastSlot = 0;
    slot = 0; upd();
}
void h2pgMoved( uint32_t slot, fheroes2::Image * now ) { if ( slot ) { LOCK; E[slot].img = now; } }
void h2pgTouch( uint32_t s, bool write ) {
    LOCK;
    if ( s != lastSlot ) { E[s].tick = ++tickNow; lastSlot = s; }
    if ( !E[s].res ) {
        const uint32_t sz = E[s].size;
        uint8_t * p = (uint8_t *)xalloc( sz, true );
        memcpy( p, E[s].disk, sz ); E[s].img->h2data().reset( p ); E[s].res = true; resBytes += blkSz( sz );
        ++inN; inB += sz; ++frInN; frInB += sz;
    }
    if ( write ) E[s].dirty = true;
}
void h2aggRead( const char * name, size_t n ) { LOCK; aggB += n; ++aggN; frInB += n; ++frInN; if ( n > aggMax ) { aggMax = n; aggMaxName = name; } }

// ---------- frames, screenshots, time ----------
static uint8_t pal[768]; static const uint8_t * lastPx; static int lw, lh;
static std::string curPhase = "init"; static int shotEvery, shotNo;
void h2palette( const uint8_t * p ) { memcpy( pal, p, 768 ); }
void h2shot( const char * name ) {
    if ( !lastPx || !getenv( "H2_SHOTS" ) ) return;
    char fn[300]; snprintf( fn, sizeof fn, "%s/%s.ppm", getenv( "H2_SHOTS" ), name );
    FILE * f = fopen( fn, "wb" ); if ( !f ) return;
    fprintf( f, "P6\n%d %d\n255\n", lw, lh );
    for ( int i = 0; i < lw * lh; ++i ) fwrite( pal + lastPx[i] * 3, 1, 3, f );
    fclose( f );
}
void h2frame( const uint8_t * px, int w, int h, int, int, int, int ) {
    lastPx = px; lw = w; lh = h; ++frames;
    uint32_t k = frInB / 1024; int b = k == 0 ? 0 : k < 16 ? 1 : k < 64 ? 2 : k < 128 ? 3 : k < 256 ? 4 : k < 512 ? 5 : k < 1024 ? 6 : 7; ++hist[b];
    if ( frInB > frMaxB ) { frMaxB = frInB; frMaxN = frInN; }
    frInB = 0; frInN = 0;
    static int every = getenv( "H2_EVERY" ) ? atoi( getenv( "H2_EVERY" ) ) : 0;
    static const int townEvery = 30; const bool town = !curPhase.compare( 0, 4, "town" );
    if ( every && frames % ( town ? townEvery : every ) == 0 && shotNo < 150 ) { char n[64]; snprintf( n, sizeof n, "f%02d_%s", shotNo++, curPhase.c_str() ); h2shot( n ); }
}
static uint64_t skewUs;
void h2delay( uint32_t ms ) { skewUs += ms * 1000ull; }
uint64_t h2skewMs() { return skewUs / 1000; }
std::chrono::steady_clock::time_point std::chrono::steady_clock::now() noexcept {
    timespec t; clock_gettime( CLOCK_MONOTONIC, &t );
    return time_point( std::chrono::nanoseconds( t.tv_sec * 1000000000ll + t.tv_nsec + skewUs * 1000 ) );
}
void h2phase( const char * name ) {
    LOCK; profDump( curPhase.c_str() );
    printf( "%-14s | live %6.0fK peak %6.0fK | floor(peak, no sprites) %5.0fK | sprites reg %6.0fK in %5u, resident %6.0fK | in %u/%.0fK evict %u wr %.0fK stale %u | agg %u/%.0fK max %.0fK %s\n",
            curPhase.c_str(), live / 1024., phLiveMax / 1024., floorMax / 1024., regBytes / 1024., regCnt, resBytes / 1024., inN, inB / 1024., evN, outB / 1024., stale, aggN,
            aggB / 1024., aggMax / 1024., aggMaxName.c_str() );
    printf( "%-14s   frames %llu, load per frame: 0:%u <16K:%u <64K:%u <128K:%u <256K:%u <512K:%u <1M:%u more:%u, max %.0fK in %u\n", "", (unsigned long long)frames, hist[0],
            hist[1], hist[2], hist[3], hist[4], hist[5], hist[6], hist[7], frMaxB / 1024., frMaxN );
    printf( "%-14s   heap part up to %uK, compactions %u, moved %u/%.0fK, strays %u\n", "", (unsigned)( bndMax - A ) >> 10, cmpN, mvN, mvB / 1024., strayN );
    bndMax = bnd; cmpN = mvN = strayN = 0; mvB = 0;
    fflush( stdout );
    phLiveMax = live; floorMax = live - resBytes; inN = evN = aggN = 0; inB = outB = aggB = 0; aggMax = 0; aggMaxName.clear(); frames = 0; memset( hist, 0, sizeof hist ); frMaxB = 0;
    frMaxN = 0; curPhase = name;
}
