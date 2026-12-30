/*
 * pico-heroes - see board.h. The window is layers.dialog.load_game, 4/5 as large as all the others; its bar has nothing to do.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "board.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    bool Board::open( Pack & p, const char * const title, const Line * const lines, const int many, const char * const yes, const char * const no, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        fill( title, lines, many, yes, no );
        _screen = screen;
        _canvas = canvas;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the settings";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        Head * h = p.group( "layers.dialog.load_game", 4, 5 );
        bool ok = h;
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        const auto box = [&]( const char * const layer ) {
            Part a = {};
            read( a, layer );
            bigFree( a.data );
            return a.ref.box();
        };
        read( _r->back, "Background" );
        _r->title = box( "title" );
        for ( int i = 0; i < LINES; ++i ) {
            char layer[12];
            snprintf( layer, sizeof layer, "line %02d", i + 1 );
            _r->line[i] = box( layer );
        }
        _r->name = box( "file_name" ).moved( -_r->line[0].x0, -_r->line[0].y0 );
        _r->value = box( "file_time" ).moved( -_r->line[0].x0, -_r->line[0].y0 );
        const Box right = box( "load_location" ), left = box( "cancel_location" ), bar = box( "scrollbar_location" );
        bigFree( h );
        h = p.group( "layers.button.large", 4, 5 );
        ok = ok && h;
        read( _r->button, "Released" );
        _r->words = box( "released_text" );
        bigFree( h );
        const Box one = _r->button.ref.box();
        _r->yes = one.moved( right.x0 - one.x0, right.y0 - one.y0 );
        _r->no = one.moved( left.x0 - one.x0, left.y0 - one.y0 );
        _r->words = _r->words.moved( -one.x0, -one.y0 );
        h = p.group( "layers.control.vertical_scroll", 4, 5 );
        ok = ok && h;
        const char * const PIECE[] = { "Background", "Up_Released", "Down_Released" };
        for ( int i = 0; i < 3; ++i )
            read( _r->bar[i], PIECE[i] );
        bigFree( h );
        const auto to = []( Part & a, const int x, const int y ) {
            const Box b = a.ref.box().moved( x - a.ref.x0, y - a.ref.y0 );
            a.ref.x0 = static_cast<int16_t>( b.x0 ), a.ref.y0 = static_cast<int16_t>( b.y0 ), a.ref.x1 = static_cast<int16_t>( b.x1 ), a.ref.y1 = static_cast<int16_t>( b.y1 );
        };
        to( _r->bar[1], bar.x0, bar.y0 );
        to( _r->bar[2], bar.x0, bar.y1 - ( _r->bar[2].ref.y1 - _r->bar[2].ref.y0 ) );
        _r->track = { bar.x0, _r->bar[1].ref.y1, _r->bar[1].ref.x1, _r->bar[2].ref.y0 };
        to( _r->bar[0], bar.x0, _r->track.y0 );
        ok = ok && _large.open( p.store(), "font.prose_antique.24" ) && _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" );
        if ( !ok )
            close();
        return ok;
    }
    void Board::fill( const char * const title, const Line * const lines, const int many, const char * const yes, const char * const no )
    {
        _title = title;
        _line = lines;
        _many = std::min( many, LINES );
        _chosen = 0;
        _yes = yes;
        _no = no;
    }
    void Board::close()
    {
        if ( !_r )
            return;
        _ask.close();
        for ( Part * const a : { &_r->back, &_r->button, &_r->bar[0], &_r->bar[1], &_r->bar[2] } )
            bigFree( a->data );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
        _small.close();
    }

    Box Board::row( const int i ) const
    {
        return _r->name.with( _r->value ).moved( _r->line[i].x0, _r->line[i].y0 );
    }
    void Board::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        put( c, all_, _r->back );
        words( c, _large, _r->title, _title, true, INK, GLINT );
        for ( int i = 0; i < _many; ++i ) {
            if ( !reaches( c, row( i ) ) )
                continue;
            const Box name = _r->name.moved( _r->line[i].x0, _r->line[i].y0 ), value = _r->value.moved( _r->line[i].x0, _r->line[i].y0 );
            const bool on = i == _chosen;
            for ( const Box & b : { name, value } ) {
                const Box in_ = on ? b.cut( all_ ) : Box{};
                for ( int y = in_.y0; y < in_.y1; ++y ) {
                    uint16_t * p = c.at( in_.x0, y );
                    for ( int x = in_.x0; x < in_.x1; ++x, ++p )
                        *p = mix( *p, 25, 8 ); /* as the chosen game is */
                }
            }
            const uint16_t colour = on ? 0xFFFF : INK, shade = on ? INK : GLINT;
            words( c, _font, { name.x0 + 3, name.y0, name.x1, name.y1 }, _line[i].name, false, colour, shade );
            words( c, _small, value, _line[i].value, true, colour, shade );
        }
        const int tile = _r->bar[0].ref.y1 - _r->bar[0].ref.y0;
        for ( int y = -1; tile > 1 && y < _r->track.y1 - _r->track.y0; y += tile - 1 )
            put( c, _r->track.cut( all_ ), _r->bar[0], 0, y );
        put( c, all_, _r->bar[1] );
        put( c, all_, _r->bar[2] );
        const auto button = [&]( const Box & b, const char * const s ) {
            if ( !s )
                return;
            put( c, all_, _r->button, b.x0 - _r->button.ref.x0, b.y0 - _r->button.ref.y0 );
            words( c, _small, _r->words.moved( b.x0, b.y0 ), s, true, INK, GLINT );
        };
        button( _r->yes, _yes );
        button( _r->no, _no );
        if ( _ask.is() )
            _ask.draw( c );
    }
    void Board::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Board::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    void Board::again( const int i )
    {
        if ( i >= 0 && i < _many )
            paint( row( i ) );
    }
    int Board::at( const int x, const int y ) const
    {
        for ( int i = 0; i < _many; ++i )
            if ( in( row( i ), x, y ) )
                return i;
        return in( _r->yes, x, y ) ? static_cast<int>( YES ) : _no && in( _r->no, x, y ) ? static_cast<int>( NO ) : static_cast<int>( NOTHING );
    }
    void Board::choose( const int i )
    {
        const int was = _chosen, is = std::clamp( i, 0, std::max( 0, _many - 1 ) );
        if ( is == was )
            return;
        _chosen = is;
        again( was );
        again( is );
    }

    bool Board::ask( const Say & s )
    {
        if ( !_ask.open( *_pack, _small, s, 0, 0 ) )
            return false;
        paint( _ask.box() );
        return true;
    }
    void Board::point( const int x, const int y )
    {
        Box changed = {};
        if ( _ask.is() && _ask.point( x, y, changed ) )
            paint( changed );
    }
    bool Board::answers( const int choice )
    {
        if ( choice < 0 )
            return false;
        const Box b = _ask.box();
        _ask.close();
        paint( b );
        return true;
    }
    int Board::clicked( const int x, const int y )
    {
        Box changed = {};
        const int is = _ask.click( x, y, changed );
        if ( !changed.empty() )
            paint( changed );
        return is;
    }
    int Board::keyed( const bool yes )
    {
        Box changed = {};
        return _ask.key( yes, changed );
    }

    const char * Board::wrong() const
    {
        for ( const Part * const a : { &_r->back, &_r->button, &_r->bar[0], &_r->bar[1], &_r->bar[2] } )
            if ( !a->data )
                return "a picture is missing";
        for ( const Box & b : _r->line )
            if ( b.empty() )
                return "a line has no place";
        for ( int i = 0; i < _many; ++i )
            if ( _font.width( _line[i].name ) > _r->name.x1 - _r->name.x0 - 3 || _small.width( _line[i].value ) > _r->value.x1 - _r->value.x0 )
                return "a line is too long";
        for ( const char * const s : { _yes, _no } )
            if ( s && _small.width( s ) > _r->words.x1 - _r->words.x0 )
                return "a button's word is too long";
        return _large.width( _title ) > _r->title.x1 - _r->title.x0 ? "the title is too long" : nullptr;
    }
}
