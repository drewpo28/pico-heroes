/* pico-heroes - see dialog.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "dialog.h"

#include <cstdio>

#include "paint.h"

namespace h3
{
    using namespace paint;

    namespace
    {
        constexpr int BUTTON_W = 116, SHADE = 6, BAR = 12;

        /* what the window is written with */
        const Font & letters()
        {
            return skin.frame ? skin.text : skin.small;
        }
        void middle( const Font & f, const int x, const int y, const char * s, const bool gold )
        {
            skin.frame ? f.plain( x - f.width( s ) / 2, y, s, gold ) : f.middle( x, y, s, gold );
        }
        /* the game's texts have what is yellow in braces: from one line to the next */
        int wide( const char * s )
        {
            char part[128];
            size_t n = 0;
            for ( ; *s && n + 1 < sizeof part; ++s )
                if ( *s != '{' && *s != '}' )
                    part[n++] = *s;
            part[n] = 0;
            return letters().width( part );
        }
        void spoken( int x, const int y, const char * s, bool & lit )
        {
            x -= wide( s ) / 2;
            while ( *s ) {
                char part[128];
                const size_t n = std::min( strcspn( s, "{}" ), sizeof part - 1 );
                memcpy( part, s, n );
                part[n] = 0;
                if ( n )
                    skin.frame ? letters().plain( x, y, part, lit ) : letters().draw( x, y, part, lit );
                x += letters().width( part );
                s += n;
                if ( *s == '{' || *s == '}' )
                    lit = *s++ == '{';
            }
        }
        void border( const Rect & r, const int alpha )
        {
            for ( int x = r.x; x < r.x + r.w; ++x )
                for ( const int y : { r.y + 0, r.y + r.h - 1 } )
                    put( x, y, SKIN_YELLOW[0], SKIN_YELLOW[1], SKIN_YELLOW[2], alpha );
            for ( int y = r.y + 1; y < r.y + r.h - 1; ++y )
                for ( const int x : { r.x + 0, r.x + r.w - 1 } )
                    put( x, y, SKIN_YELLOW[0], SKIN_YELLOW[1], SKIN_YELLOW[2], alpha );
        }

        int lineHeight()
        {
            return letters().height() + ( skin.frame ? 1 : 3 );
        }

        Rect rect( const int x, const int y, const int w, const int h )
        {
            return { static_cast<int16_t>( x ), static_cast<int16_t>( y ), static_cast<int16_t>( w ), static_cast<int16_t>( h ) };
        }

        /* line( number, text ) for each; how many there are */
        template <class F>
        int wrap( const char * s, const int w, F line )
        {
            char part[128];
            int n = 0;
            while ( s && *s ) {
                int len = 0, good = 0;
                for ( ;; ) {
                    const char c = s[len];
                    if ( !c || c == '\n' || c == ' ' ) {
                        memcpy( part, s, len );
                        part[len] = 0;
                        if ( good && wide( part ) > w )
                            break;
                        good = len;
                        if ( c != ' ' )
                            break;
                    }
                    if ( ++len >= static_cast<int>( sizeof part ) ) {
                        good = good ? good : len - 1;
                        break;
                    }
                }
                memcpy( part, s, good );
                part[good] = 0;
                line( n++, part );
                s += good;
                if ( *s == ' ' || *s == '\n' )
                    ++s;
            }
            return n;
        }

        uint32_t hash( uint32_t h, const char * s )
        {
            for ( ; s && *s; ++s )
                h = ( h ^ static_cast<uint8_t>( *s ) ) * 16777619u;
            return h * 16777619u;
        }

        void light( const Rect & r, const int of256 )
        {
            for ( int y = r.y; y < r.y + r.h; ++y )
                for ( int x = r.x; x < r.x + r.w; ++x ) {
                    uint8_t * p = at( x - canvas.x, y - canvas.y );
                    for ( int k = 0; k < 3; ++k )
                        p[k] = static_cast<uint8_t>( std::min( 255, p[k] * of256 >> 8 ) );
                }
        }

        /* cut with dots when it is too long */
        void drawCut( const int x, const int y, char * s, const int w, const bool gold )
        {
            for ( size_t n = strlen( s ); n > 3 && letters().width( s ) > w; --n )
                strcpy( s + n - 3, ".." );
            skin.frame ? skin.text.plain( x, y, s, gold ) : skin.small.draw( x, y, s, gold );
        }
    }

    bool Dialog::open( const DialogLook & l, uint8_t * out )
    {
        const int line = lineHeight();
        _own = skin.frame != nullptr;
        _edge = _own ? 12 : EDGE;
        _side = _own ? 26 : 20;
        _rowH = _own ? 20 : 24;
        _buttonH = _own ? SKIN_BUTTON_H : 34;
        const Font & title = _own ? l.visible ? skin.small : skin.text : skin.big;
        _w = l.w ? l.w : _own && !l.visible ? 308 : 400;
        const auto lines = [&] { return wrap( l.text, _w - 2 * _side, []( int, const char * ) {} ); };
        while ( _own && !l.w && !l.visible && _w < 480 && lines() > 9 )
            _w += 52;
        int y = _own ? _side : _edge + 9;
        const int titleY = y;
        if ( l.title )
            y += title.height() + ( _own ? 10 : 8 );
        _textY = y;
        _textH = lines() * line;
        y += _textH ? _textH + 8 : 0;
        _rowsY = y;
        y += l.visible ? l.visible * _rowH + 10 : 0;
        _helpY = y;
        _helpH = l.helpLines * line;
        y += _helpH ? _helpH + 8 : 0;
        y += _own && l.buttonCount() ? 6 : 0;
        _buttonsY = y;
        y += l.buttonCount() ? _buttonH + 4 : 0;
        _h = y + _edge + ( _own && l.buttonCount() ? 6 : _own ? 10 : 4 );
        if ( _own ) {
            _w = std::max( ( _w + 3 ) & ~3, 104 );
            _h = std::clamp( ( _h + 3 ) & ~3, 104, H + 0 );
        }
        _x = ( W - _w ) / 2;
        _y = std::max( 0, ( H - _h ) / 2 );
        const int cw = _cw = _w + ( _own ? 0 : SHADE ), ch = _ch = std::min( _h + ( _own ? 0 : SHADE ), H - _y );
        _base = static_cast<uint8_t *>( roomAlloc( cw * ch * 3 ) );
        _under = static_cast<uint8_t *>( roomAlloc( cw * ch ) );
        _strip = static_cast<uint8_t *>( roomAlloc( cw * std::max( { _textH, _helpH, _rowH, _buttonH } ) * 3 ) );
        if ( !_base || !_under || !_strip ) {
            close( nullptr );
            lastError = "no memory for a window";
            return false;
        }
        canvas = { _base, _x, _y, cw, ch };
        for ( int v = 0; v < ch; ++v ) {
            const uint8_t * from = out + ( _y + v ) * W + _x;
            memcpy( _under + v * cw, from, cw );
            uint8_t * to = _base + v * cw * 3;
            for ( int u = 0; u < cw; ++u, to += 3 )
                memcpy( to, palette[from[u]], 3 );
        }
        const Rect all = rect( _x, _y, _w, _h );
        if ( _own )
            windowDraw( all );
        else {
            shadow( all );
            tile( all, skin.wall );
            dim( all, 40 );
            frame( all );
        }
        if ( l.title )
            middle( title, _x + _w / 2, _y + titleY, l.title, true );
        if ( l.visible ) {
            const Rect well = rect( _x + _side - 6, _y + _rowsY - 2, _w - 2 * _side + 12, l.visible * _rowH + 4 );
            dim( well, _own ? 70 : 120 );
            if ( _own )
                border( well, 110 );
            for ( int x = well.x; !_own && x < well.x + well.w; ++x ) {
                put( x, well.y, 0, 0, 0, 200 );
                put( x, well.y + well.h - 1, 190, 150, 70, 120 );
            }
        }
        for ( uint32_t & i : _sum )
            i = 0;
        finish( out );
        draw( l, out );
        return true;
    }

    /* a piece of the window from the empty one and what paint() puts there */
    template <class F>
    void Dialog::piece( const int i, uint32_t sum, const int y, const int h, uint8_t * out, F paint )
    {
        sum |= 1;
        if ( !h || _sum[i] == sum )
            return;
        _sum[i] = sum;
        const int cw = _cw, w = _w - 2 * _edge;
        canvas = { _strip, _x + _edge, _y + y, w, h };
        for ( int v = 0; v < h; ++v )
            memcpy( _strip + v * w * 3, _base + ( ( y + v ) * cw + _edge ) * 3, w * 3 );
        paint( _y + y );
        finish( out );
    }

    /* as wide as the longer text needs, both the same */
    int Dialog::buttonW( const DialogLook & l ) const
    {
        if ( _own )
            return SKIN_BUTTON_W;
        int w = BUTTON_W;
        for ( int i = 0; i < l.buttonCount(); ++i )
            w = std::max( w, skin.small.width( l.buttons[i] ) + 24 );
        return std::min( w, ( _w - 2 * _side - 8 ) / 2 );
    }

    int Dialog::buttonX( const DialogLook & l, const int i ) const
    {
        const int n = l.buttonCount(), w = buttonW( l );
        if ( _own && n == 2 )
            return _x + _w / 2 + ( i ? 13 : -13 - w );
        return n == 1 ? _x + ( _w - w ) / 2 : i ? _x + _w - _side - w : _x + _side;
    }

    void Dialog::draw( const DialogLook & l, uint8_t * out )
    {
        if ( !_base )
            return;
        const int line = lineHeight(), w = _w - 2 * _side;
        piece( MOST, hash( 1, l.text ), _textY, _textH, out, [&]( const int y ) {
            bool lit = false;
            wrap( l.text, w, [&]( const int n, const char * s ) { spoken( _x + _w / 2, y + n * line, s, lit ); } );
        } );
        const bool barred = l.rows > l.visible;
        const int thumbH = barred ? std::max( 20, l.visible * _rowH * l.visible / l.rows ) : 0;
        const int thumbY = barred ? ( l.visible * _rowH - thumbH ) * l.first / ( l.rows - l.visible ) : 0;
        for ( int v = 0; v < l.visible; ++v ) {
            const int i = l.first + v;
            DialogRow r = {};
            if ( i < l.rows )
                l.row( i, r );
            const bool lit = i == l.focus && i < l.rows;
            const uint32_t sum = hash( hash( 7u + lit + thumbY * 16u, r.name ), r.value );
            piece( v, sum, _rowsY + v * _rowH, _rowH, out, [&]( const int y ) {
                const int x = _x + _side, right = x + w - ( barred ? BAR + 4 : 0 ), ty = y + ( _rowH - letters().height() ) / 2;
                if ( lit && _own )
                    border( rect( x - 4, y, right - x + 8, _rowH ), 256 );
                else if ( lit )
                    for ( int py = y; py < y + _rowH; ++py )
                        for ( int px = x - 4; px < right + 4; ++px )
                            put( px, py, 200, 150, 60, py == y || py == y + _rowH - 1 ? 190 : 70 );
                const int valueW = letters().width( r.value );
                drawCut( x + 4, ty, r.name, right - x - 8 - ( valueW ? valueW + 12 : 0 ), lit );
                _own ? skin.text.plain( right - 4 - valueW, ty, r.value, true ) : skin.small.draw( right - 4 - valueW, ty, r.value, true );
                for ( int py = y; barred && py < y + _rowH; ++py ) {
                    const int t = py - y + v * _rowH - thumbY;
                    for ( int px = 0; px < BAR; ++px ) {
                        const int bx = x + w + 2 - BAR + px;
                        if ( t < 0 || t >= thumbH )
                            put( bx, py, 0, 0, 0, 110 );
                        else {
                            const int edge = std::min( { px, BAR - 1 - px, t, thumbH - 1 - t } );
                            const int k = edge == 0 ? 60 : edge == 1 ? 230 : 150;
                            put( bx, py, k * 250 >> 8, k * 200 >> 8, k * 96 >> 8 );
                        }
                    }
                }
            } );
        }
        piece( MOST + 1, hash( 1, l.help ), _helpY, _helpH, out, [&]( const int y ) {
            wrap( l.help, w, [&]( const int n, const char * s ) {
                if ( n < l.helpLines )
                    middle( letters(), _x + _w / 2, y + n * line, s, false );
            } );
        } );
        const int count = l.buttonCount();
        if ( count )
            piece( MOST + 2, hash( hash( 3u + l.focus - std::min( l.focus, l.rows - 1 ) + 8 * ( l.pressed + 1 ), l.buttons[0] ), l.buttons[1] ), _buttonsY, _buttonH, out, [&]( const int y ) {
                for ( int i = 0; i < count; ++i ) {
                    const Rect r = rect( buttonX( l, i ), y, buttonW( l ), _buttonH );
                    const bool lit = l.focus == l.rows + i;
                    if ( _own ) {
                        buttonDraw( r.x, r.y, i && count > 1, l.pressed == i ? 1 : lit && count > 1 ? 3 : 0 );
                        continue;
                    }
                    dim( r, lit ? 70 : 130 );
                    frame( r );
                    skin.small.middle( r.x + r.w / 2, r.y + ( r.h - skin.small.height() ) / 2 + 1, l.buttons[i], true );
                    light( r, lit ? 310 : 200 );
                }
            } );
    }

    void Dialog::close( uint8_t * out )
    {
        if ( out && _base ) {
            const int cw = _cw, ch = _ch;
            for ( int v = 0; v < ch; ++v )
                memcpy( out + ( _y + v ) * W + _x, _under + v * cw, cw );
        }
        bigFree( _base );
        bigFree( _under );
        bigFree( _strip );
        _base = _under = _strip = nullptr;
    }

    int Dialog::at( const DialogLook & l, const int x, const int y ) const
    {
        const int u = x - _x, v = y - _y;
        if ( v >= _rowsY && v < _rowsY + l.visible * _rowH && u >= _side - 6 && u < _w - _side + 6 ) {
            if ( l.rows > l.visible && u >= _w - _side - BAR - 2 )
                return TRACK;
            const int i = l.first + ( v - _rowsY ) / _rowH;
            return i < l.rows ? i : NOTHING;
        }
        for ( int i = 0; i < l.buttonCount(); ++i )
            if ( v >= _buttonsY && v < _buttonsY + _buttonH && x >= buttonX( l, i ) && x < buttonX( l, i ) + buttonW( l ) )
                return l.rows + i;
        return NOTHING;
    }

    int Dialog::firstAt( const DialogLook & l, const int y ) const
    {
        const int all = l.visible * _rowH, thumb = std::max( 20, all * l.visible / std::max( l.rows, 1 ) );
        const int most = std::max( 0, l.rows - l.visible );
        return std::max( 0, std::min( most, ( ( y - _y - _rowsY - thumb / 2 ) * most + ( all - thumb ) / 2 ) / std::max( 1, all - thumb ) ) );
    }
}
