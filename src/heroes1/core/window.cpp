/*
 * pico-heroes - see h1.h: the game's window with a text, and shadows.
 *
 * Its measures are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026
 * OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace h1
{
    bool darkMake( const Agg & a, uint8_t to[256] )
    {
        uint8_t rgb[256][3];
        if ( !paletteRead( a, rgb ) )
            return false;
        /* the game's own shade (found in a video of it): five steps down the row of its colour, and no further than its end; what is in no row: the nearest to a colour 44 darker */
        constexpr int STEPS = 5;
        static const uint8_t ENDS[] = { 31, 63, 87, 111, 135, 159, 183, 207 };
        const uint8_t * end = ENDS;
        for ( int i = 1; i <= ENDS[sizeof ENDS - 1]; ++i ) {
            end += i > *end;
            to[i] = static_cast<uint8_t>( std::min<int>( i + STEPS, *end ) );
        }
        to[0] = 0;
        for ( int i = ENDS[sizeof ENDS - 1] + 1; i < 256; ++i ) {
            int best = 0, least = 1 << 30;
            for ( int k = 0; k < 256; ++k ) {
                const auto off = [&]( const int c ) { return rgb[k][c] - std::max( rgb[i][c] - 44, 0 ); };
                const int r = off( 0 ), g = off( 1 ), b = off( 2 ), d = r * r * 3 + g * g * 6 + b * b;
                if ( d < least && !( k >= WATER && k < WATER + WATERS ) && !( k >= FOAM && k < FOAM + FOAMS ) ) { /* those change */
                    best = k;
                    least = d;
                }
            }
            to[i] = static_cast<uint8_t>( best );
        }
        return true;
    }
    void darken( const Canvas & c, const Box & b, const uint8_t dark[256] )
    {
        const Box on = b.cut( c.box );
        for ( int y = on.y0; y < on.y1; ++y )
            for ( uint8_t *p = c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, *const end = p + ( on.x1 - on.x0 ); p < end; ++p )
                *p = dark[*p];
    }
    void H3_FAST( drawShade )( const Canvas & c, const Frame & f, const int left, const int top, const bool mirror, const uint8_t dark[256] )
    {
        const Box & b = c.box;
        const int start = mirror ? left - f.x : left + f.x;
        int x = start, y = top + f.y;
        if ( y >= b.y1 || y + f.h <= b.y0 )
            return;
        for ( const uint8_t * p = f.code;; ) {
            const int n = *p++;
            if ( !n ) {
                if ( ++y >= b.y1 )
                    return;
                x = start;
            }
            else if ( n == 0x80 )
                return;
            else {
                const int many = n > 0x80 ? n - 0x80 : n;
                if ( n < 0x80 && y >= b.y0 ) {
                    const int from = std::max( mirror ? x - many + 1 : x, b.x0 ), to = std::min( mirror ? x + 1 : x + many, b.x1 );
                    uint8_t * const line = c.px + ( y - b.y0 ) * c.stride - b.x0;
                    for ( int i = from; i < to; ++i )
                        line[i] = dark[line[i]];
                }
                x += mirror ? -many : many;
            }
        }
    }

    int Font::block( const Canvas * const c, const int x, int base, const int width_, const int step, const char * s, const uint8_t colour ) const
    {
        int lines = 0;
        for ( bool more = true; more; ++lines, base += step ) {
            char line[96];
            int n = 0, fits = 0;
            const char * next = nullptr;
            for ( const char * p = s;; ++p ) {
                if ( !*p || *p == '\n' || *p == ' ' || n == sizeof line - 1 ) {
                    line[n] = 0;
                    if ( fits && width( line ) > width_ )
                        break;
                    fits = n;
                    next = *p ? p + 1 : p;
                    if ( !*p || *p == '\n' || n == sizeof line - 1 )
                        break;
                }
                line[n++] = *p;
            }
            more = next[0] || next[-1] == '\n';
            line[fits] = 0;
            if ( c )
                middle( *c, x, base, line, colour );
            s = next;
        }
        return lines;
    }

    uint8_t * pictureLoad( const Agg & a, const char * const name, const int w, const int h )
    {
        uint32_t size = 0;
        uint8_t * const p = a.load( name, size );
        if ( p && size >= static_cast<uint32_t>( 6 + w * h ) && static_cast<int>( le2( p + 2 ) ) == w )
            return p;
        if ( p )
            lastError = "a picture of HEROES.AGG is not one";
        bigFree( p );
        return nullptr;
    }

    namespace
    {
        constexpr int TOP = 77, STRIP = 45, BOTTOM = 48, HALF = 151, LINE = 16, TEXT_X = HALF, TEXT_Y = 52, TEXT_W = 240, ASCENT = 12, SMALL_ASCENT = 9;
        constexpr int BUTTONS_ROOM = 39, OKAY_X = 102, YES_X = 31, NO_X = 173, BUTTON_W = 96, BUTTON_H = 25, CAPTION = 12;
        /* for each picture how high the window is made for it, and the box it is drawn in */
        struct
        {
            uint8_t room, w, h;
        } constexpr BOXES[17] = { { 44, 38, 32 }, { 44, 38, 32 }, { 44, 38, 32 }, { 44, 38, 32 }, { 44, 38, 32 }, { 44, 38, 32 }, { 26, 76, 26 }, { 76, 76, 76 },
                                  { 52, 38, 40 }, { 55, 50, 55 }, { 28, 64, 28 }, { 57, 64, 57 }, { 62, 64, 62 }, { 59, 64, 59 }, { 76, 64, 64 }, { 111, 111, 105 }, { 63, 58, 55 } };
        constexpr int RELIC_PLATE = 7, FACE_PLATE = 4, SHIELD_PLATE = 4;
    }

    void Message::captionOf( const int i, char to[24] ) const
    {
        const int kind = _tale.icon[i], n = static_cast<int>( _tale.value[i] );
        *to = 0;
        if ( kind < STUFFS && n )
            snprintf( to, 24, n > 0 ? "%d" : "%d/day", std::abs( n ) );
        else if ( kind == Tale::LEARNT )
            snprintf( to, 24, "%d", n );
        else if ( kind == Tale::SPELL )
            snprintf( to, 24, "%s", SPELL[n].name );
    }
    bool Message::open( const Agg & a, const Tale & t, const int x, const int y )
    {
        close();
        _tale = t;
        bool ok = darkMake( a, _dark ) && _font.load( a, "font.icn" ) && _little.load( a, "smalfont.icn" ) && _frame.load( a, "buybuild.icn" ) && _buttons.load( a, t.asks ? "system.icn" : "newgame.icn" );
        _tallest = 0;
        for ( int i = 0; i < t.icons && ok; ++i ) {
            const int kind = t.icon[i];
            char name[16] = "resource.icn";
            if ( kind == Tale::PORTRAIT ) {
                ok = _plate.load( a, "surrendr.icn" );
                snprintf( name, sizeof name, "port%04d.icn", static_cast<int>( t.value[i] ) );
            }
            else if ( kind == Tale::RELIC ) {
                ok = _plate.load( a, name );
                snprintf( name, sizeof name, "artifact.icn" );
            }
            else if ( kind == Tale::SHIELD )
                snprintf( name, sizeof name, "brcrest.icn" );
            else if ( kind >= Tale::SPELL )
                snprintf( name, sizeof name, kind == Tale::SPELL ? "spells.icn" : "expmrl.icn" );
            ok = ok && _icon[i].load( a, name );
            _tallest = std::max<int>( _tallest, BOXES[kind].room );
        }
        if ( !ok ) {
            close();
            return false;
        }
        const int all = _font.block( nullptr, 0, 0, TEXT_W, LINE, _tale.text ) * LINE + ( t.held ? 0 : BUTTONS_ROOM ) + ( _tallest ? _tallest + 12 : 0 );
        _strips = std::clamp( ( all - 12 ) / STRIP, t.held ? 0 : 1, 7 );
        _height = TOP + _strips * STRIP + BOTTOM;
        _x = x - 8;
        _y = ( y >= 0 ? y : std::min( ( 480 - _height ) / 2, 28 ) ) + 1;
        _open = true;
        return true;
    }
    void Message::close()
    {
        for ( Icn * const i : { &_frame, &_buttons, &_plate, &_icon[0], &_icon[1] } )
            i->drop();
        _font.drop();
        _little.drop();
        _open = false;
        pressed = -1;
    }
    Box Message::box() const
    {
        return { _x, _y, _x + 306, _y + _height + 15 };
    }
    Box Message::buttonBox( const int i ) const
    {
        const int x = _x + ( !_tale.asks ? OKAY_X : i ? NO_X : YES_X ), y = _y + _height - BOTTOM;
        return { x, y, x + BUTTON_W, y + BUTTON_H };
    }
    int Message::buttonAt( const int x, const int y ) const
    {
        for ( int i = 0; i < buttons(); ++i )
            if ( const Box b = buttonBox( i ); x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1 )
                return i;
        return -1;
    }
    void Message::sheet( const Canvas & c, const Icn & buybuild, const uint8_t dark[256], const int x, const int y, const int strips )
    {
        darken( c, { x + 28, y + 43, x + 306, y + TOP + strips * STRIP + BOTTOM + 15 }, dark );
        const auto piece = [&]( const int i, const int down ) {
            const Frame f = buybuild.frame( i );
            h1::draw( c, f, x + HALF - f.x, y + down - f.y );
            drawMirror( c, f, x + HALF - 1 + f.x, y + down - f.y );
        };
        piece( 0, 0 );
        for ( int i = 0; i < strips; ++i )
            piece( 1, TOP + i * STRIP );
        piece( 2, TOP + strips * STRIP );
    }
    void Message::draw( const Canvas & c ) const
    {
        sheet( c, _frame, _dark, _x, _y, _strips );
        _font.block( &c, _x + TEXT_X, _y + TEXT_Y + ASCENT, TEXT_W, LINE, _tale.text );
        /* the pictures stand on one line, a lower one in the middle of the higher */
        for ( int i = 0; i < _tale.icons; ++i ) {
            const int kind = _tale.icon[i], value = static_cast<int>( _tale.value[i] );
            char caption[24];
            captionOf( i, caption );
            const int high = BOXES[kind].h + ( *caption ? CAPTION : 0 ), middle = _x + 8 + ( _tale.icons < 2 ? 143 : i ? 190 : 95 ), x = middle - BOXES[kind].w / 2;
            const int y = _y + _height + 4 - high - 27 - ( _tale.held ? 0 : BUTTONS_ROOM ) - 1 - ( _tallest > high ? ( _tallest - high ) / 2 : 0 );
            if ( kind == Tale::PORTRAIT ) {
                h1::draw( c, _plate.frame( FACE_PLATE ), x, y );
                h1::draw( c, _icon[i].frame( 0 ), x + 5, y + 5 );
            }
            else if ( kind == Tale::SHIELD ) {
                h1::draw( c, _icon[i].frame( SHIELD_PLATE ), x, y );
                h1::draw( c, _icon[i].frame( value ), x + 4, y + 4 );
            }
            else if ( kind == Tale::RELIC ) {
                h1::draw( c, _plate.frame( RELIC_PLATE ), x, y );
                h1::draw( c, _icon[i].frame( value ), x + 6, y + 6 );
            }
            else
                h1::draw( c, _icon[i].frame( kind < STUFFS ? kind : kind == Tale::SPELL ? SPELL[value].icon : kind - Tale::GOOD_LUCK ), x, y );
            if ( *caption )
                _little.middle( c, middle, y + high - 10 + SMALL_ASCENT, caption );
            if ( i && _tale.either )
                _little.middle( c, _x + 8 + 143, y + 30 + SMALL_ASCENT, "or" );
        }
        for ( int i = 0; i < buttons(); ++i ) {
            const Box b = buttonBox( i );
            h1::draw( c, _buttons.frame( ( _tale.asks ? 5 + 2 * i : 23 ) + ( pressed == i ) ), b.x0, b.y0 );
        }
    }

    /* ---- hiring: the places of recruit0.bin, and of recruit1.bin when it costs more than gold ---- */
    static constexpr int BRIEF_H = 165;
    bool Hire::open( const Agg & a, const int kind, const int available, const int32_t cost[STUFFS], const int most, const bool brief )
    {
        close();
        _brief = brief;
        _kind = kind;
        _available = available;
        _most = most;
        _rare = -1;
        many = 0;
        std::copy( cost, cost + STUFFS, _cost );
        for ( int i = 0; i < GOLD; ++i )
            if ( cost[i] )
                _rare = i;
        const bool ok = darkMake( a, _dark ) && _buttons.load( a, "recruit.icn" ) && _bodies.load( a, "monsters.icn" ) && _piles.load( a, "resource.icn" ) && _plates.load( a, "townwind.icn" ) && _font.load( a, "font.icn" )
                        && _little.load( a, "smalfont.icn" );
        _back = ok ? pictureLoad( a, brief ? "recruit2.bmp" : "recruit.bmp", W, brief ? BRIEF_H : H ) : nullptr;
        if ( !_back )
            close();
        return _back;
    }
    void Hire::close()
    {
        for ( Icn * const i : { &_buttons, &_bodies, &_piles, &_plates } )
            i->drop();
        _font.drop();
        _little.drop();
        bigFree( _back );
        _back = nullptr;
        pressed = NONE;
    }
    Box Hire::buttonBox( const int i ) const
    {
        static const uint8_t AT[BUTTONS][2] = { { 207, 140 }, { 207, 155 }, { 236, 142 }, { 36, 245 }, { 189, 245 } };
        static const uint8_t FRAMES[BUTTONS] = { 0, 2, 4, 8, 6 };
        const Frame f = _buttons.frame( FRAMES[i] );
        const int x = X + AT[i][0] + f.x, y = Y + AT[i][1] + f.y;
        return { x, y, x + f.w, y + f.h };
    }
    int Hire::buttonAt( const int x, const int y ) const
    {
        for ( int i = 0; i < BUTTONS; ++i )
            if ( const Box b = buttonBox( i ); x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1 )
                return i;
        return NONE;
    }
    bool Hire::press( const int button )
    {
        many = button == MORE ? std::min( many + 1, _most ) : button == LESS ? std::max( many - 1, 0 ) : button == MOST ? _most : button == CANCEL ? 0 : many;
        return button == OKAY || button == CANCEL;
    }
    void Hire::shade( const Canvas & c ) const
    {
        const int h = _brief ? BRIEF_H : H;
        darken( c, { X + 16, Y + h, X + W + 16, Y + h + 16 }, _dark );
        darken( c, { X + W, Y + 16, X + W + 16, Y + h }, _dark );
    }
    void Hire::draw( const Canvas & c ) const
    {
        const Box on = Box{ X, Y, X + W, Y + ( _brief ? BRIEF_H : H ) }.cut( c.box );
        for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
            memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, _back + 6 + ( y - Y ) * W + on.x0 - X, on.x1 - on.x0 );
        char t[40];
        snprintf( t, sizeof t, "Recruit %s", BREED[_kind].name );
        t[8] = static_cast<char>( t[8] - 'a' + 'A' );
        _font.middle( c, X + W / 2, Y + 20 + ASCENT, t );
        h1::draw( c, _bodies.frame( _kind ), X + 47, Y + 46 );
        snprintf( t, sizeof t, "Available: %d", _available );
        _little.middle( c, X + 37 + 45, Y + 121 + SMALL_ASCENT, t );
        h1::draw( c, _plates.frame( 3 ), X + 140, Y + 49 );
        const auto price = [&]( const int stuff, const int x, const int y, const int middle, const int base, const int32_t n ) {
            h1::draw( c, _piles.frame( stuff ), X + x, Y + y );
            snprintf( t, sizeof t, "%d", static_cast<int>( n ) );
            _little.middle( c, X + middle, Y + base + SMALL_ASCENT, t );
        };
        const int side = _rare < 0 ? 0 : 20, down = _rare < 0 ? 0 : 5;
        price( GOLD, 166 - side, 74, 206 - side, 99, _cost[GOLD] );
        if ( _rare >= 0 )
            price( _rare, 226, 67, 246, 99, _cost[_rare] );
        if ( _brief )
            return;
        _font.middle( c, X + W / 2, Y + 180 + ASCENT, "Total resource cost:" );
        price( GOLD, 123 - side, 198 + down, 163 - side, 223 + down, _cost[GOLD] * many );
        if ( _rare >= 0 )
            price( _rare, 183, 196, 203, 228, _cost[_rare] * many );
        _little.text( c, X + 125 - _little.width( "Number to buy:" ), Y + 148 + SMALL_ASCENT, "Number to buy:" );
        h1::draw( c, _plates.frame( 4 ), X + 136, Y + 145 );
        snprintf( t, sizeof t, "%d", many );
        _font.middle( c, X + 136 + 34, Y + 145 + ASCENT, t );
        static const uint8_t FRAMES[BUTTONS] = { 0, 2, 4, 8, 6 };
        for ( int i = 0; i < BUTTONS; ++i ) {
            const Box b = buttonBox( i );
            const Frame f = _buttons.frame( FRAMES[i] + ( pressed == i ) );
            h1::draw( c, f, b.x0 - _buttons.frame( FRAMES[i] ).x, b.y0 - _buttons.frame( FRAMES[i] ).y );
        }
    }

    /* ---- dividing ---- */
    bool Divide::open( const Agg & a, const int kind, const char * const from, const char * const to, const int most )
    {
        close();
        _open = _frame.load( a, "buybuild.icn" ) && _plates.load( a, "townwind.icn" ) && _buttons.load( a, "system.icn" );
        if ( !_open )
            close();
        many = 0;
        _most = most;
        snprintf( _text, sizeof _text, "Move how many %s troops from %s to %s?", BREED[kind].name, from, to );
        return _open;
    }
    void Divide::close()
    {
        for ( Icn * const i : { &_frame, &_plates, &_buttons } )
            i->drop();
        _open = false;
    }
    Box Divide::boxOf( const int i ) const
    {
        if ( !_open )
            return {};
        if ( i >= OKAY ) {
            const int x = X + ( i == OKAY ? 23 : 165 ), y = Y + 168;
            return { x, y, x + BUTTON_W, y + BUTTON_H };
        }
        const Frame f = _plates.frame( i == MORE ? 5 : 7 );
        const int x = X + 179, y = Y + ( i == MORE ? 115 : 130 );
        return { x, y, x + f.w, y + f.h };
    }
    void Divide::draw( const Canvas & c, const uint8_t dark[256], const Font & font, const int hot ) const
    {
        char s[12];
        Message::sheet( c, _frame, dark, X - 8, Y + 1, 2 );
        font.block( &c, X + 143, Y + 53 + ASCENT, 240, LINE, _text );
        h1::draw( c, _plates.frame( 4 ), X + 110, Y + 120 );
        snprintf( s, sizeof s, "%d", many );
        font.middle( c, X + 110 + 34, Y + 120 + ASCENT, s );
        for ( int i = MORE; i <= CANCEL; ++i ) {
            static const uint8_t FRAMES[ITEMS] = { 5, 7, 9, 11 };
            const Box b = boxOf( i );
            const Frame f = ( i < OKAY ? _plates : _buttons ).frame( FRAMES[i] + ( hot == i ) );
            h1::draw( c, f, b.x0 - f.x, b.y0 - f.y );
        }
    }
    bool Divide::change( const int i )
    {
        const int was = many;
        many = std::clamp( many + ( i == MORE ? 1 : i == LESS ? -1 : 0 ), 0, _most );
        return many != was;
    }
    int Divide::key( const uint8_t k )
    {
        if ( k >= '0' && k <= '9' )
            many = std::min( many * 10 + k - '0', _most );
        else if ( k == Papers::BACK )
            many /= 10;
        return k == Papers::UP ? MORE : k == Papers::DOWN ? LESS : k == Papers::ENTER ? OKAY : k == Papers::ESC ? CANCEL : NONE;
    }
}
