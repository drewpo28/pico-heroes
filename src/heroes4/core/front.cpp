/*
 * pico-heroes - see front.h: the main menu, layers.menu.main.0800 before the picture of the newest addition. New Game and Options roll a menu out, as the
 * game does. What there is nothing behind yet is grey: games for several; the films are not on the card.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "front.h"
#include "table.h"
#include "trail.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    namespace
    {
        const char *const MENU = "layers.menu.main.0800", *const PICTURE_ = "bitmap_raw.menu.main.0800";
        const char * const NAME[] = { "New_Game", "Load_Game", "Network", "Options", "Quit" }, *const WORD[] = { "new_game.main_menu", "load_game.main_menu", "multiplayer.main_menu", "options.main_menu", "quit.main_menu" };
        constexpr int FROM_W = 800, FROM_H = 600;
        constexpr uint32_t EACH = 40; /* ms for a row of pixels of the credits */
        constexpr uint16_t WHITE = 0xFFFF, GREY = 0x630C;
    }

    bool Front::prepare( Pack & p )
    {
        return groups( p, &MENU, 1 );
    }

    bool Front::open( Pack & p, const World & w, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _over = NOTHING;
        _credits = false;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the main menu";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        Head * const h = p.group( MENU, 4, 5 );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        const auto box = [&]( const char * const layer ) {
            Part a = {};
            read( a, layer );
            bigFree( a.data );
            return a.ref.box();
        };
        char layer[32];
        for ( int i = 0; i < ITEMS; ++i ) {
            snprintf( layer, sizeof layer, "%s_Released", NAME[i] );
            read( _r->released[i], layer );
            snprintf( layer, sizeof layer, "%s_Highlighted", NAME[i] );
            read( _r->lit[i], layer );
            snprintf( layer, sizeof layer, "%s_Text", NAME[i] );
            _r->text[i] = box( layer );
            w.phrase( WORD[i], _r->word[i], sizeof _r->word[i] );
        }
        _r->rights = box( "Copywright_Text" );
        _r->credits = box( "Credits" );
        for ( const char * const key : { "x2_copyright.main_menu", "storm_copyright.main_menu", "copyright.main_menu" } )
            if ( ok && w.phrase( key, _r->right, sizeof _r->right ) )
                break;
        /* four pixels of five, each of what it covers; in the file blue comes first */
        uint32_t size = 0;
        uint8_t * const raw = ok ? p.store().load( PICTURE_, size ) : nullptr;
        if ( raw && size >= FROM_W * FROM_H * 3 && ( _picture = static_cast<uint16_t *>( bigAlloc( SHOW_W * SHOW_H * 2 ) ) ) ) {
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
                    _picture[y * SHOW_W + x] = static_cast<uint16_t>( v[2] >> 3 << 11 | v[1] >> 2 << 5 | v[0] >> 3 );
                }
            }
        }
        bigFree( raw );
        if ( !_picture ) /* without the additions */
            read( _r->back, "Background" );
        bigFree( h );
        ok = ok && _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.10" );
        if ( !ok )
            close();
        return ok;
    }
    void Front::close()
    {
        if ( !_r )
            return;
        _ask.close();
        _menu.close();
        for ( int i = 0; i < ITEMS; ++i ) {
            bigFree( _r->released[i].data );
            bigFree( _r->lit[i].data );
        }
        bigFree( _r->back.data );
        bigFree( _r );
        bigFree( _picture );
        bigFree( _names );
        _r = nullptr;
        _picture = nullptr;
        _names = nullptr;
        _font.close();
        _small.close();
    }

    void Front::draw( const Canvas & c ) const
    {
        const Box all = c.box();
        if ( _picture )
            for ( int y = 0; y < c.h; ++y )
                memcpy( c.px + y * c.w, _picture + ( c.y + y ) * SHOW_W + c.x, c.w * 2 );
        else {
            memset( c.px, 0, c.w * c.h * 2 );
            put( c, all, _r->back );
        }
        const auto shaded = [&]( const Font & f, const int x, const int y, const char * const s ) {
            f.draw( c, x + 1, y + 1, s, 0x0020 );
            f.draw( c, x, y, s, WHITE );
        };
        if ( _credits && _names ) {
            const Box b = _r->credits;
            const char * s = _names;
            int y = b.y1 - _up;
            /* only whole rows: a canvas cannot be cut in the middle of a letter from above */
            for ( int i = 0; i < _rows; ++i, s += strlen( s ) + 1, y += _font.height() )
                if ( y >= b.y0 && y + _font.height() < b.y1 ) /* and the shadow */
                    shaded( _font, ( b.x0 + b.x1 - _font.width( s ) ) / 2, y, s );
        }
        else
            for ( int i = 0; i < ITEMS; ++i ) {
                put( c, all, i == _over ? _r->lit[i] : _r->released[i] );
                words( c, _font, _r->text[i], _r->word[i], true, i == NETWORK ? GREY : INK, GLINT );
            }
        if ( !_r->rights.cut( all ).empty() ) {
            char text[sizeof _r->right + 8];
            const int n = wrapped( _small, _r->right, _r->rights.x1 - _r->rights.x0, text, sizeof text );
            const char * s = text;
            for ( int i = 0; i < n; ++i, s += strlen( s ) + 1 )
                if ( const int y = _r->rights.y0 + i * _small.height(); y + _small.height() <= SHOW_H )
                    shaded( _small, _r->rights.x0, y, s );
        }
        if ( _menu.is() )
            _menu.draw( c );
        if ( _ask.is() )
            _ask.draw( c );
    }
    void Front::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Front::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    void Front::count()
    {
        const int8_t was = _over;
        all();
        for ( int i = 0; i < ITEMS; ++i ) {
            _over = static_cast<int8_t>( i );
            paint( _r->lit[i].ref.box() );
        }
        _over = was;
        Notice::count( *_pack, _canvas );
        Scroll::count( *_pack, _canvas );
    }

    Front::Item Front::at( const int x, const int y ) const
    {
        for ( int i = 0; i < ITEMS; ++i )
            if ( i != NETWORK && in( _r->released[i].ref.box().with( _r->text[i] ), x, y ) )
                return static_cast<Item>( i );
        return NOTHING;
    }
    void Front::point( const int x, const int y )
    {
        Box changed;
        if ( _ask.is() ) {
            if ( _ask.point( x, y, changed ) )
                paint( changed );
            return;
        }
        if ( _menu.is() ) {
            if ( _menu.point( x, y, changed ) )
                paint( changed );
            return;
        }
        const Item i = _credits ? NOTHING : at( x, y );
        if ( i == _over )
            return;
        const int was = _over;
        _over = i;
        for ( const int k : { was, static_cast<int>( i ) } )
            if ( k >= 0 )
                paint( _r->released[k].ref.box().with( _r->lit[k].ref.box() ).with( _r->text[k] ) );
    }
    void Front::step( const uint32_t ms )
    {
        Box changed;
        if ( _menu.is() && _menu.step( ms, changed ) )
            paint( menuBox() );
        if ( !_credits )
            return;
        if ( !_since )
            _since = ms;
        const int n = static_cast<int>( ( ms - _since ) / EACH );
        if ( n < 1 )
            return;
        _since += n * EACH;
        _up += n;
        if ( _up > _rows * _font.height() + _r->credits.y1 - _r->credits.y0 )
            return unroll();
        paint( _r->credits );
    }

    void Front::rolled( const Item i )
    {
        const bool plays = i == NEW;
        const Box b = _r->released[i].ref.box();
        uint32_t off = 0;
        for ( int set = 0; plays && set < 3; ++set ) /* an addition that is not on the card */
            off |= Trail::there( *_pack, set ) ? 0 : 1u << ( Scroll::CAMPAIGNS + set );
        if ( !_menu.open( *_pack, *_world, SHOW_W - 4, b.y0, plays ? Scroll::SCENARIOS : Scroll::GAME_SETTINGS, plays ? Scroll::TUTORIAL : Scroll::CREDITS, off ) )
            return;
        paint( menuBox() );
    }
    Box Front::menuBox() const /* its shadow is outside */
    {
        const Box b = _menu.box();
        return { b.x0 - 8, b.y0 - 8, b.x1 + 8, b.y1 + 8 };
    }
    /* the menu, or the credits, are gone */
    void Front::unroll()
    {
        const Box b = _menu.is() ? menuBox() : _r->credits;
        _menu.close();
        bigFree( _names );
        _names = nullptr;
        const bool all_ = _credits;
        _credits = false;
        if ( all_ )
            all();
        else
            paint( b );
    }

    Front::Did Front::takes( const Item i )
    {
        switch ( i ) {
        case NEW:
        case OPTIONS:
            rolled( i );
            return STAYS;
        case LOAD:
            return LOADS;
        case QUIT:
            memset( static_cast<void *>( &_r->say ), 0, sizeof _r->say );
            _r->say.kind = Say::ASKS;
            _r->say.x = SHOW_W / 2;
            _r->say.y = SHOW_H / 2;
            if ( !_world->phrase( "ask_quit", _r->say.text, sizeof _r->say.text ) )
                snprintf( _r->say.text, sizeof _r->say.text, "Do you really want to quit?" );
            if ( !_ask.open( *_pack, _font, _r->say, 0, 0 ) )
                return QUITS;
            paint( _ask.box() );
            return STAYS;
        default:
            return STAYS;
        }
    }
    Front::Did Front::chosen( const Scroll::Item i )
    {
        unroll();
        if ( i >= Scroll::SCENARIOS && i <= Scroll::TUTORIAL )
            return static_cast<Did>( SCENARIOS + i - Scroll::SCENARIOS );
        if ( i == Scroll::GAME_SETTINGS )
            return SETTINGS;
        if ( i == Scroll::HIGH_SCORES )
            return SCORES;
        if ( i != Scroll::CREDITS )
            return STAYS;
        constexpr uint32_t ROOM = 12000;
        char * const whole = static_cast<char *>( bigAlloc( ROOM ) );
        _names = static_cast<char *>( bigAlloc( ROOM ) );
        _rows = _up = 0;
        _since = 0;
        if ( whole && _names ) {
            whole[0] = 0;
            for ( Table t( _pack->store(), "strings.credits" ); t.row(); )
                if ( t.cell( 0 ).is( "credits.main_menu" ) )
                    copy( whole, ROOM, t.cell( 1 ) );
            _rows = wrapped( _font, whole, _r->credits.x1 - _r->credits.x0, _names, ROOM );
        }
        bigFree( whole );
        if ( _rows ) {
            _credits = true;
            _over = NOTHING;
            all();
        }
        return STAYS;
    }
    Front::Did Front::click( const int x, const int y )
    {
        if ( _ask.is() ) {
            Box changed = {};
            const int choice = _ask.click( x, y, changed );
            if ( !changed.empty() )
                paint( changed );
            if ( choice < 0 )
                return STAYS;
            const Box b = _ask.box();
            _ask.close();
            paint( b );
            return choice ? QUITS : STAYS;
        }
        if ( _credits ) {
            unroll();
            return STAYS;
        }
        if ( _menu.is() ) {
            const Scroll::Item i = _menu.at( x, y );
            if ( i == Scroll::NOTHING && in( _menu.box(), x, y ) ) /* a grey one */
                return STAYS;
            return chosen( i );
        }
        return takes( at( x, y ) );
    }
    Front::Did Front::key( const uint8_t k )
    {
        if ( _ask.is() ) {
            if ( k != ENTER && k != ESC )
                return STAYS;
            Box changed = {};
            const int choice = _ask.key( k == ENTER, changed );
            if ( !changed.empty() )
                paint( changed );
            if ( choice < 0 )
                return STAYS;
            const Box b = _ask.box();
            _ask.close();
            paint( b );
            return choice ? QUITS : STAYS;
        }
        if ( _credits || _menu.is() ) {
            if ( k == ESC || _credits )
                unroll();
            return STAYS;
        }
        return takes( k == 'n' || k == ENTER ? NEW : k == 'l' ? LOAD : k == 'o' ? OPTIONS : k == 'q' || k == ESC ? QUIT : NOTHING );
    }
    const char * Front::wrong() const
    {
        for ( int i = 0; i < ITEMS; ++i )
            if ( !_r->released[i].data || !_r->lit[i].data || _r->text[i].empty() || !_r->word[i][0] )
                return "a button is missing";
            else if ( _font.width( _r->word[i] ) > _r->text[i].x1 - _r->text[i].x0 )
                return "a word is too long for its button";
        if ( !_picture && !_r->back.data )
            return "there is no picture";
        if ( !_r->right[0] || _r->credits.empty() )
            return "words are missing";
        if ( _menu.is() && ( _menu.box().x0 < 0 || _menu.box().x1 > SHOW_W || _menu.box().y1 > SHOW_H ) )
            return "the menu is not all on the screen";
        return nullptr;
    }
}
