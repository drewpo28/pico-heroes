/*
 * pico-heroes - see figure.h. Which acts follow on one another, and how many stand in a window, is as in the game: they wait two seconds, then do
 * something by chance, mostly walk for six, and wait again.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "figure.h"
#include "window.h"

#include <cmath>
#include <cstdio>

namespace h4
{
    Pack * figures H3_COLD = nullptr;
    namespace
    {
        uint8_t alive H3_COLD = 0; /* so many know where their pictures are in the file */
        const char * const DOES[] = { "base_frame", "wait", "fidget", "prewalk", "walk", "postwalk", "melee", "ranged", "flinch", "block", "cast_spell" };
        constexpr int SOUTHWEST = 4, WIDE = 280 /* the window the places are told for */, DEN_ = 32, IN_BATTLE = 15;
        struct Stands_
        {
            int16_t x, y, w, h; /* its middle twice */
        };
        const Stands_ PLACE[3][3] = { { { 280, 280, 280, 280 } }, { { 165, 219, 165, 165 }, { 395, 351, 165, 165 } }, { { 407, 210, 101, 100 }, { 149, 268, 101, 100 }, { 339, 386, 101, 100 } } };
        constexpr uint32_t RING_ = 192 * 1024;
    }

    void Figures::free( Stand & s )
    {
        if ( s.what )
            --alive;
        _ring.close(); /* it knows of the heads */
        for ( int i = 0; i < DOINGS; ++i )
            bigFree( s.head[i] );
        s = {};
    }
    void Figures::drop( const int i )
    {
        if ( _stand[i].what )
            free( _stand[i] );
    }
    void Figures::close()
    {
        for ( int i = 0; i < MOST; ++i )
            drop( i );
        _ring.close();
    }
    Head * Figures::head( Stand & s, const int doing )
    {
        if ( !s.head[doing] && s.sequence[doing] ) {
            s.head[doing] = figures->sequence( s.sequence[doing], s.num, DEN_ );
            if ( !s.head[doing] )
                s.sequence[doing] = 0; /* it cannot do that */
        }
        return s.head[doing];
    }

    bool Figures::set( const int i, const char * const name, const Box & in, const int most )
    {
        Stand & s = _stand[i];
        const uint32_t what = hashed( name ) | 1;
        if ( s.what == what && s.in.x0 == in.x0 && s.in.y0 == in.y0 )
            return s.many;
        drop( i );
        if ( !figures )
            return false;
        const char * const why = lastError;
        if ( !alive )
            figures->room( 6u << 20 );
        s.what = what;
        s.in = in;
        ++alive;
        char file[84];
        snprintf( file, sizeof file, "combat_actor.%s", name );
        uint32_t size = 0;
        if ( uint8_t * const p = figures->store().load( file, size ) ) {
            Bytes b( p, size );
            const uint32_t version = b.u16();
            s.foot = static_cast<uint8_t>( b.u8() );
            b.take( ( version >= 2 ? 1 : 0 ) + ( version >= 3 ? 6 : 0 ) + ( version >= 6 ? DIRECTIONS * 3 * 4 : 0 ) );
            for ( uint32_t n = b.u16(); n-- && b.ok; ) {
                const Word is = word( b );
                const uint32_t fps = b.u8();
                if ( version >= 5 )
                    b.u8();
                int k = 0;
                while ( k < DOINGS && !is.is( DOES[k] ) )
                    ++k;
                for ( int d = 0; d < DIRECTIONS; ++d )
                    if ( const Word to = word( b ); k < DOINGS && d == SOUTHWEST && to.n ) {
                        const uint32_t hash = Store::hash( ".h4d", 4, Store::hash( to.s, to.n, hashed( "actor_sequence." ) ) );
                        s.sequence[k] = figures->store().find( hash ) ? hash : 0;
                        s.fps[k] = static_cast<uint8_t>( std::max<uint32_t>( fps, 1 ) );
                    }
            }
            bigFree( p );
        }
        const float by = std::min( 0.8f, static_cast<float>( std::min( in.x1 - in.x0, in.y1 - in.y0 ) ) / WIDE );
        s.num = static_cast<uint8_t>( std::max( 1L, lroundf( by * DEN_ ) ) );
        if ( s.num == IN_BATTLE + 1 ) /* so large they are in battles, and may be there already */
            s.num = IN_BATTLE;
        Head * const h = head( s, s.sequence[WALKS] ? WALKS : WAITS );
        for ( uint32_t room = RING_; h && !_ring.size() && room >= RING_ / 4; room /= 2 )
            _ring.open( room );
        if ( !h || !_ring.size() ) {
            lastError = why; /* it is no fault: a face is shown */
            return false;
        }
        Box all = {};
        for ( int k = 0; k < h->refs; ++k )
            if ( h->ref()[k].what == PICTURE )
                all = all.with( h->ref()[k].box() );
        int n = most;
        for ( ; n > 1; --n )
            if ( PLACE[n - 1][0].w * by >= all.x1 - all.x0 && PLACE[n - 1][0].h * by >= all.y1 - all.y0 )
                break;
        for ( int k = 0; k < n; ++k ) {
            const Stands_ & p = PLACE[n - 1][k];
            s.x[k] = static_cast<int16_t>( in.x0 + lroundf( p.x * by / 2 ) );
            s.y[k] = static_cast<int16_t>( in.y0 + lroundf( p.y * by / 2 - s.foot * 16 * by ) + ( all.y1 - all.y0 ) / 2 );
        }
        s.many = static_cast<uint8_t>( n );
        s.since = _now;
        begins( s, WAITS );
        lastError = why;
        if ( !s.head[s.shown] ) { /* no memory for what it does first: nothing of it would be seen */
            drop( i );
            return false;
        }
        return true;
    }

    /* ---- what they do ---- */
    void Figures::begins( Stand & s, int doing )
    {
        s.act = static_cast<uint8_t>( doing );
        Head * const h = head( s, doing );
        s.shown = h ? s.act : static_cast<uint8_t>( STANDS );
        if ( !h )
            head( s, STANDS ); /* then it only stands */
        s.frame = 0;
        const uint32_t frames = h ? std::max<uint32_t>( h->frames, 1 ) : 1, lasts = doing == WAITS ? 2 : doing == WALKS ? 6 : 0, fps = std::max<uint32_t>( s.fps[doing], 1 );
        s.times = static_cast<uint8_t>( std::clamp<uint32_t>( ( fps * lasts + frames - 1 ) / frames, 1, 255 ) );
    }
    void Figures::next( Stand & s )
    {
        Head * const h = s.head[s.shown];
        if ( s.shown != STANDS && h && s.frame + 1 < h->frames ) {
            ++s.frame;
            return;
        }
        s.frame = 0;
        if ( s.shown != STANDS && s.act != SETS_OFF && s.act != WALKS && head( s, STANDS ) ) {
            s.shown = STANDS;
            return;
        }
        if ( --s.times ) {
            s.shown = head( s, s.act ) ? s.act : static_cast<uint8_t>( STANDS );
            return;
        }
        if ( s.act == SETS_OFF || s.act == WALKS )
            return begins( s, s.act + 1 );
        static const uint8_t MAY[10] = { GUARDS, CONJURES, FIDGETS, FLINCHES, STRIKES, SHOOTS, WAITS, SETS_OFF, SETS_OFF, SETS_OFF };
        _chance = _chance * 1664525u + 1013904223u;
        const int now = s.act == WAITS ? MAY[( _chance >> 8 ) % 10] : static_cast<int>( WAITS );
        begins( s, head( s, now ) ? now : static_cast<int>( WAITS ) );
    }
    Box Figures::seen( const Stand & s ) const
    {
        Box all = {};
        if ( Head * const h = s.head[s.shown] )
            for ( int i = 0; i < h->refs; ++i )
                if ( const Ref & r = h->ref()[i]; !r.frame || r.frame == s.frame + 1 )
                    for ( int k = 0; k < s.many; ++k )
                        all = all.with( r.box().moved( s.x[k], s.y[k] ) );
        return all.cut( s.in );
    }
    bool Figures::step( const uint32_t ms, Box & changed )
    {
        _now = ms;
        for ( int n = 0; n < MOST; ++n ) {
            _turn = ( _turn + 1 ) % MOST;
            Stand & s = _stand[_turn];
            const uint32_t lasts = 1000u / std::max<uint32_t>( s.fps[s.act], 1 );
            if ( !s.many || ms - s.since < lasts )
                continue;
            s.since = ms - s.since > 3 * lasts ? ms : s.since + lasts;
            const Box was = seen( s );
            next( s );
            changed = was.with( seen( s ) );
            return !changed.empty();
        }
        return false;
    }
    void Figures::draw( const Canvas & c, const int i )
    {
        const Stand & s = _stand[i];
        const Box clip = s.in.cut( c.box() );
        Head * const h = s.many ? s.head[s.shown] : nullptr;
        if ( !h || clip.empty() )
            return;
        for ( const int what : { SHADOW, PICTURE } )
            for ( int k = 0; k < h->refs; ++k ) {
                Ref & r = h->ref()[k];
                if ( r.what != what || ( r.frame && r.frame != s.frame + 1 ) )
                    continue;
                for ( int m = 0; m < s.many; ++m )
                    if ( !r.box().moved( s.x[m], s.y[m] ).cut( clip ).empty() )
                        if ( const uint8_t * const data = _ring.get( *figures, r ) )
                            skinDraw( c, clip, r, data, true, s.x[m], s.y[m] );
            }
    }
}
