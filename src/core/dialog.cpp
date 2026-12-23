/* pico-heroes3 - see dialog.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "dialog.h"

#include <cstdio>

#include "paint.h"

namespace h3
{
    using namespace paint;

    namespace
    {
        constexpr int ROW = 24, SIDE = 20, BUTTON_W = 116, BUTTON_H = 34, SHADE = 6, BAR = 12;

        int lineHeight()
        {
            return skin.small.height() + 3;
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
                        if ( good && skin.small.width( part ) > w )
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
            for ( size_t n = strlen( s ); n > 3 && skin.small.width( s ) > w; --n )
                strcpy( s + n - 3, ".." );
            skin.small.draw( x, y, s, gold );
        }
    }

    bool Dialog::open( const DialogLook & l, uint8_t * out )
    {
        const int line = lineHeight(), w = l.w - 2 * SIDE;
        int y = EDGE + 9;
        const int titleY = y;
        if ( l.title )
            y += skin.big.height() + 8;
        _textY = y;
        _textH = wrap( l.text, w, []( int, const char * ) {} ) * line;
        y += _textH ? _textH + 8 : 0;
        _rowsY = y;
        y += l.visible ? l.visible * ROW + 10 : 0;
        _helpY = y;
        _helpH = l.helpLines * line;
        y += _helpH ? _helpH + 8 : 0;
        _buttonsY = y;
        y += l.buttonCount() ? BUTTON_H + 4 : 0;
        _w = l.w;
        _h = y + EDGE + 4;
        _x = ( W - _w ) / 2;
        _y = std::max( 0, ( H - _h ) / 2 );
        const int cw = _w + SHADE, ch = std::min( _h + SHADE, H - _y );
        _base = static_cast<uint8_t *>( bigAlloc( cw * ch * 3 ) );
        _under = static_cast<uint8_t *>( bigAlloc( cw * ch ) );
        _strip = static_cast<uint8_t *>( bigAlloc( cw * std::max( { _textH, _helpH, ROW, BUTTON_H } ) * 3 ) );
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
        shadow( all );
        tile( all, skin.wall );
        dim( all, 40 );
        frame( all );
        if ( l.title )
            skin.big.middle( _x + _w / 2, _y + titleY, l.title, true );
        if ( l.visible ) {
            const Rect well = rect( _x + SIDE - 6, _y + _rowsY - 2, _w - 2 * SIDE + 12, l.visible * ROW + 4 );
            dim( well, 120 );
            for ( int x = well.x; x < well.x + well.w; ++x ) {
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
        const int cw = _w + SHADE, w = _w - 2 * EDGE;
        canvas = { _strip, _x + EDGE, _y + y, w, h };
        for ( int v = 0; v < h; ++v )
            memcpy( _strip + v * w * 3, _base + ( ( y + v ) * cw + EDGE ) * 3, w * 3 );
        paint( _y + y );
        finish( out );
    }

    /* as wide as the longer text needs, both the same */
    int Dialog::buttonW( const DialogLook & l ) const
    {
        int w = BUTTON_W;
        for ( int i = 0; i < l.buttonCount(); ++i )
            w = std::max( w, skin.small.width( l.buttons[i] ) + 24 );
        return std::min( w, ( _w - 2 * SIDE - 8 ) / 2 );
    }

    int Dialog::buttonX( const DialogLook & l, const int i ) const
    {
        const int n = l.buttonCount(), w = buttonW( l );
        return n == 1 ? _x + ( _w - w ) / 2 : i ? _x + _w - SIDE - w : _x + SIDE;
    }

    void Dialog::draw( const DialogLook & l, uint8_t * out )
    {
        if ( !_base )
            return;
        const int line = lineHeight(), w = _w - 2 * SIDE;
        piece( MOST, hash( 1, l.text ), _textY, _textH, out, [&]( const int y ) {
            wrap( l.text, w, [&]( const int n, const char * s ) { skin.small.middle( _x + _w / 2, y + n * line, s, false ); } );
        } );
        const bool barred = l.rows > l.visible;
        const int thumbH = barred ? std::max( 20, l.visible * ROW * l.visible / l.rows ) : 0;
        const int thumbY = barred ? ( l.visible * ROW - thumbH ) * l.first / ( l.rows - l.visible ) : 0;
        for ( int v = 0; v < l.visible; ++v ) {
            const int i = l.first + v;
            DialogRow r = {};
            if ( i < l.rows )
                l.row( i, r );
            const bool lit = i == l.focus && i < l.rows;
            const uint32_t sum = hash( hash( 7u + lit + thumbY * 16u, r.name ), r.value );
            piece( v, sum, _rowsY + v * ROW, ROW, out, [&]( const int y ) {
                const int x = _x + SIDE, right = x + w - ( barred ? BAR + 4 : 0 ), ty = y + ( ROW - skin.small.height() ) / 2;
                if ( lit )
                    for ( int py = y; py < y + ROW; ++py )
                        for ( int px = x - 4; px < right + 4; ++px )
                            put( px, py, 200, 150, 60, py == y || py == y + ROW - 1 ? 190 : 70 );
                const int valueW = skin.small.width( r.value );
                drawCut( x + 4, ty, r.name, right - x - 8 - ( valueW ? valueW + 12 : 0 ), lit );
                skin.small.draw( right - 4 - valueW, ty, r.value, true );
                for ( int py = y; barred && py < y + ROW; ++py ) {
                    const int t = py - y + v * ROW - thumbY;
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
                    skin.small.middle( _x + _w / 2, y + n * line, s, false );
            } );
        } );
        const int count = l.buttonCount();
        if ( count )
            piece( MOST + 2, hash( hash( 3u + l.focus - std::min( l.focus, l.rows - 1 ), l.buttons[0] ), l.buttons[1] ), _buttonsY, BUTTON_H, out, [&]( const int y ) {
                for ( int i = 0; i < count; ++i ) {
                    const Rect r = rect( buttonX( l, i ), y, buttonW( l ), BUTTON_H );
                    const bool lit = l.focus == l.rows + i;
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
            const int cw = _w + SHADE, ch = std::min( _h + SHADE, H - _y );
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
        if ( v >= _rowsY && v < _rowsY + l.visible * ROW && u >= SIDE - 6 && u < _w - SIDE + 6 ) {
            if ( l.rows > l.visible && u >= _w - SIDE - BAR - 2 )
                return TRACK;
            const int i = l.first + ( v - _rowsY ) / ROW;
            return i < l.rows ? i : NOTHING;
        }
        for ( int i = 0; i < l.buttonCount(); ++i )
            if ( v >= _buttonsY && v < _buttonsY + BUTTON_H && x >= buttonX( l, i ) && x < buttonX( l, i ) + buttonW( l ) )
                return l.rows + i;
        return NOTHING;
    }

    int Dialog::firstAt( const DialogLook & l, const int y ) const
    {
        const int all = l.visible * ROW, thumb = std::max( 20, all * l.visible / std::max( l.rows, 1 ) );
        const int most = std::max( 0, l.rows - l.visible );
        return std::max( 0, std::min( most, ( ( y - _y - _rowsY - thumb / 2 ) * most + ( all - thumb ) / 2 ) / std::max( 1, all - thumb ) ) );
    }
}
