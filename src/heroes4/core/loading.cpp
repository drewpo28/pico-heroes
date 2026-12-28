/*
 * pico-heroes - see loading.h: the picture that is seen while a map, the list of them or the game itself is loaded. The game has a small window
 * with a bar for that (icons.progress_bar); here the bar stands under the main menu's picture or one of the campaigns'.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "loading.h"
#include "curtain.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    namespace
    {
        const char * const NAMES[] = {
            "ambush", "attack_castle", "campaign1a", "campaign1b", "campaign1c", "campaign1d", "campaign1e", "campaign2a", "campaign2b", "campaign2c",
            "campaign2d", "campaign2e", "campaign3a", "campaign3b", "campaign3c", "campaign3d", "campaign3e", "campaign3f", "campaign4a", "campaign4b",
            "campaign4c", "campaign4d", "campaign5a", "campaign5b", "campaign5c", "campaign5d", "campaign6a", "campaign6b", "campaign6c", "campaign6d", "chaos",
            "chaos_intro", "chaos_outro", "dead_black_dragon", "dead_hero", "death_intro", "death_outro", "defend_castle", "dwarf_vs_spellcaster", "erutana",
            "erutanb", "erutanc", "erutanepi", "hills", "last_stand", "life_intro", "life_outro", "magic_vs_magic", "might_intro", "might_outro", "mongoa",
            "mongob", "mongoc", "mongoepi", "mysterioa", "mysteriob", "mysterioc", "mysterioepi", "nature_intro", "nature_outro", "order_intro", "order_outro",
            "pirate_battle", "spazza", "spazzb", "spazzc", "spazzepi", "swordfight", "tarkina", "tarkinb", "tarkinc", "tarkinepi", "tunnel", "wowepi", "wowpro",
        };
        static_assert( sizeof NAMES / sizeof *NAMES == Loading::PICTURES );
        const char *const PICTURE_ = "bitmap_raw.menu.main.0800", *const BAR = "layers.icons.progress_bar", *const FRAME = "frame 001";
        constexpr int FROM_W = 800, FROM_H = 600;
        constexpr int TOP = 26, MARGIN = 10, STRIP = 404; /* the campaigns' picture; the words over the menu's */
        constexpr uint16_t GOLD_ = 0xFF36, EDGE = 0xBC8A, DARK_ = 0x0020;
        uint16_t * menu = nullptr;

        void edged( const Canvas & c, const Box & b ) /* a line around it */
        {
            const Box is = b.cut( c.box() );
            for ( int y = is.y0; y < is.y1; ++y )
                for ( int x = is.x0; x < is.x1; ++x )
                    if ( x == b.x0 || x == b.x1 - 1 || y == b.y0 || y == b.y1 - 1 )
                        *c.at( x, y ) = EDGE;
        }
    }

    const uint16_t * menuPicture( const Store & s )
    {
        if ( menu )
            return menu;
        /* four pixels of five, each of what it covers; in the file blue comes first */
        uint32_t size = 0;
        uint8_t * const raw = s.load( PICTURE_, size );
        if ( raw && size >= FROM_W * FROM_H * 3 && ( menu = static_cast<uint16_t *>( bigAlloc( SHOW_W * SHOW_H * 2 ) ) ) ) {
            const uint8_t * const px = raw + size - FROM_W * FROM_H * 3;
            for ( int y = 0; y < SHOW_H; ++y ) {
                if ( !( y & 31 ) )
                    h3::alive();
                const int j = y * 5 / 4, down = ( y & 3 ) + 1; /* sixteenths: 4 - part of the next, and that part */
                for ( int x = 0; x < SHOW_W; ++x ) {
                    const int i = x * 5 / 4, right = ( x & 3 ) + 1;
                    const uint8_t * const a = px + ( j * FROM_W + i ) * 3, *const b = a + FROM_W * 3;
                    uint32_t v[3];
                    for ( int k = 0; k < 3; ++k )
                        v[k] = ( ( a[k] * ( 5 - right ) + a[k + 3] * right ) * ( 5 - down ) + ( b[k] * ( 5 - right ) + b[k + 3] * right ) * down ) / 25;
                    menu[y * SHOW_W + x] = static_cast<uint16_t>( v[2] >> 3 << 11 | v[1] >> 2 << 5 | v[0] >> 3 );
                }
            }
        }
        bigFree( raw );
        return menu;
    }
    void menuPictureDrop()
    {
        bigFree( menu );
        menu = nullptr;
    }

    const char * Loading::name( const int which )
    {
        return NAMES[static_cast<unsigned>( which ) % PICTURES];
    }
    int Loading::of( const char * const name )
    {
        for ( int i = 0; i < PICTURES; ++i )
            if ( hashed( NAMES[i] ) == hashed( name ) )
                return i;
        return -1;
    }

    bool Loading::open( Pack & p, const int which, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _screen = screen;
        _canvas = canvas;
        _done = _from = 0;
        _to = 100;
        _whole = false;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r )
            return false;
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _menu = which == MENU ? menuPicture( p.store() ) : nullptr;
        if ( which != MENU )
            menuPictureDrop();
        bool ok = _large.open( p.store(), "font.prose_antique.20" ) && _small.open( p.store(), "font.prose_antique.14" );
        Head * h = ok ? p.group( BAR, 1, 1 ) : nullptr;
        ok = h && partRead( p, _r->bar, h, hashed( "green" ) );
        bigFree( h );
        if ( which != MENU ) {
            char file[80];
            snprintf( file, sizeof file, "layers.campaign_splashscreens.426x340.%s", name( which ) );
            if ( Head * const g = ok ? p.group( file, 1, 1 ) : nullptr ) { /* without it: only the bar */
                partRead( p, _r->picture, g, hashed( FRAME ) );
                bigFree( g );
            }
        }
        if ( !ok || !_r->bar.data ) {
            close();
            return false;
        }
        Box b = _r->bar.ref.box();
        b = { b.x0 - 1, b.y0 - 1, b.x1 + 1, b.y1 + 1 };
        const int x = ( SHOW_W - ( b.x1 - b.x0 ) ) / 2 - b.x0, y = SHOW_H - MARGIN - b.y1;
        _bar = b.moved( x, y );
        _fill = _r->bar.ref.box().moved( x, y );
        if ( ( _fill.x1 - _fill.x0 ) * ( _fill.y1 - _fill.y0 ) > static_cast<int>( sizeof _r->full ) ) {
            close();
            return false;
        }
        return true;
    }
    void Loading::close()
    {
        if ( !_r )
            return;
        bigFree( _r->picture.data );
        bigFree( _r->bar.data );
        bigFree( _r );
        bigFree( _strip );
        _r = nullptr;
        _strip = nullptr;
        _top = 0;
        _menu = nullptr;
        _large.close();
        _small.close();
    }

    bool Loading::lighter()
    {
        if ( !_r || !_menu || _strip )
            return false;
        _top = _bar.y0 - 54;
        _strip = static_cast<uint16_t *>( bigAlloc( ( SHOW_H - _top ) * SHOW_W * 2 ) );
        if ( _strip )
            memcpy( _strip, _menu + _top * SHOW_W, ( SHOW_H - _top ) * SHOW_W * 2 );
        _menu = _strip;
        menuPictureDrop();
        return true;
    }

    void Loading::draw( const Canvas & c ) const
    {
        const Box all = c.box();
        if ( _menu )
            for ( int y = 0; y < c.h; ++y ) {
                uint16_t * const to = c.px + y * c.w;
                if ( c.y + y < _top )
                    memset( to, 0, c.w * 2 );
                else
                    memcpy( to, _menu + ( c.y + y - _top ) * SHOW_W + c.x, c.w * 2 );
                for ( int x = 0; x < c.w && c.y + y >= STRIP; ++x )
                    to[x] = mix( to[x], DARK_, 9 );
            }
        else
            memset( c.px, 0, c.w * c.h * 2 );
        if ( _r->picture.data ) {
            const Box b = _r->picture.ref.box();
            const int x = ( SHOW_W - ( b.x1 - b.x0 ) ) / 2 - b.x0, y = TOP - b.y0;
            edged( c, Box{ b.x0 - 2, b.y0 - 2, b.x1 + 2, b.y1 + 2 }.moved( x, y ) );
            put( c, all, _r->picture, x, y );
        }
        const Box line{ 10, _bar.y0 - 26, SHOW_W - 10, _bar.y0 - 4 }, title = _r->more[0] ? line.moved( 0, -24 ) : line;
        h4::words( c, _large, title.moved( 1, 1 ), _r->title, true, DARK_, DARK_ );
        h4::words( c, _large, title, _r->title, true, GOLD_, DARK_ );
        h4::words( c, _small, line, _r->more, true, GOLD_, DARK_ );
        const Box is = _bar.cut( all );
        for ( int j = is.y0; j < is.y1; ++j )
            std::fill( c.at( is.x0, j ), c.at( is.x0, j ) + std::max( is.x1 - is.x0, 0 ), DARK_ );
        if ( _whole )
            put( c, all, _r->bar, _fill.x0 - _r->bar.ref.x0, _fill.y0 - _r->bar.ref.y0 );
        edged( c, _bar );
    }
    void Loading::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Loading::count()
    {
        const Room & r = *_r;
        const bool some = r.title[0];
        if ( !some )
            snprintf( _r->title, sizeof _r->title, "Heroes of Might and Magic" );
        _whole = true;
        paint( { 0, 0, SHOW_W, SHOW_H } );
        _whole = false;
        if ( !some )
            _r->title[0] = 0;
    }
    void Loading::all()
    {
        const int wide = _fill.x1 - _fill.x0;
        _whole = true;
        paint( _fill );
        for ( int y = _fill.y0; y < _fill.y1; ++y )
            memcpy( _r->full + ( y - _fill.y0 ) * wide, curtainAt( _screen ) + y * SHOW_W + _fill.x0, wide );
        _whole = false;
        paint( { 0, 0, SHOW_W, SHOW_H } );
        const int was = _done;
        _done = 0;
        const int from = _from, to = _to;
        _from = 0, _to = 100;
        step( static_cast<uint32_t>( was ), static_cast<uint32_t>( wide ) );
        _from = from, _to = to;
    }
    void Loading::words( const char * const title, const char * const more )
    {
        if ( !_r )
            return;
        snprintf( _r->title, sizeof _r->title, "%s", title );
        snprintf( _r->more, sizeof _r->more, "%s", more );
        paint( { 0, _bar.y0 - 54, SHOW_W, _bar.y0 } );
    }
    void Loading::part( const int from, const int to )
    {
        _from = from;
        _to = to;
        step( 0, 1 );
    }
    void Loading::step( const uint32_t done, const uint32_t all )
    {
        if ( !_r )
            return;
        const int wide = _fill.x1 - _fill.x0;
        const int now = static_cast<int>( wide * ( _from + static_cast<uint64_t>( _to - _from ) * std::min( done, all ) / std::max<uint32_t>( all, 1 ) ) / 100 );
        for ( int y = _fill.y0; y < _fill.y1 && now > _done; ++y )
            memcpy( curtainAt( _screen ) + y * SHOW_W + _fill.x0 + _done, _r->full + ( y - _fill.y0 ) * wide + _done, now - _done );
        _done = std::max( _done, now );
    }
}
