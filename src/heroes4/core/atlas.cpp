/*
 * pico-heroes - see atlas.h. The game's own window of 800 x 600, 4/5 as large. The map is put together of parts of LOOK_W x LOOK_H pixels, those in the
 * middle first; until then one sees the small map there, as large.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "atlas.h"
#include "curtain.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    namespace
    {
        const char *const WHOLE = "layers.dialog.view_world", *const SIGNS = "layers.icons.view_world", *const LENS = "layers.button.magnify", *const OK = "layers.button.ok", *const DOWN = "layers.button.underground", *const UP = "layers.button.surface";
        const char * const STATE[3] = { "released", "pressed", "disabled" };
        constexpr int ABOVE = 255; /* the mountains of the first rows reach so far out of the map */
        /* the signs in the file; the first seven are the flags, as the players are counted */
        const char * const ICON[21] = { "red", "blue", "green", "orange", "purple", "teal", "grey", "army", "artifacts", "dwellings", "town", "subterranean_gates", "teleporters", "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems", "random" };
        constexpr int FLAGS = 7, FIRST_HEAP = 13;
        /* what each of them means: the layer of the sign, that of its word, the word itself, the sign, whether it has a flag */
        const struct
        {
            const char *sign, *text, *word;
            uint8_t icon;
            bool flag;
        } LEGEND[20] = { { "towns", "town_text", "Town", 10, true },           { "armies", "army_text", "Army", 7, true },
                         { "teleporters", "teleporter_text", "Teleporter", 12, false }, { "gates", "gate_text", "Gate", 11, false },
                         { "dwellings", "dwelling_text", "Dwelling", 9, true }, { "artifacts", "artifact_text", "Artifact", 8, false },
                         { "gold_mine", "gold_mine_text", "Gold_Mine", 13, true }, { "gold", "gold_text", "Gold", 13, false },
                         { "crystal_mine", "crystal_mine_text", "Crystal_Mine", 16, true }, { "crystal", "crystal_text", "Crystal", 16, false },
                         { "gem_mine", "gem_mine_text", "Gem_Mine", 19, true }, { "gems", "gems_text", "Gems", 19, false },
                         { "sulfur_mine", "sulfur_mine_text", "Sulfur_Mine", 17, true }, { "sulfur", "sulfur_text", "Sulfur", 17, false },
                         { "alchemist's_lab", "alchemist's_lab_text", "Alchemist's_Lab", 18, true }, { "mercury", "mercury_text", "Mercury", 18, false },
                         { "ore_mine", "ore_mine_text", "Ore_Mine", 15, true }, { "ore", "ore_text", "Ore", 15, false },
                         { "sawmill", "sawmill_text", "Sawmill", 14, true },   { "wood", "wood_text", "Wood", 14, false } };
        Box reaches_( const Box & sign ) /* some of the pictures are larger */
        {
            return { sign.x0 - 4, sign.y0 - 4, sign.x1 + 8, sign.y1 + 8 };
        }
        uint16_t of( const uint8_t * const c )
        {
            return static_cast<uint16_t>( ( c[0] >> 3 ) << 11 | ( c[1] >> 2 ) << 5 | c[2] >> 3 );
        }
    }

    bool Atlas::prepare( Pack & p )
    {
        const char * const names[] = { WHOLE, SIGNS, LENS, OK, DOWN, UP };
        return groups( p, names, sizeof names / sizeof *names );
    }

    bool Atlas::open( Pack & p, const Map & m, const World & w, View & v, Panel & panel, const int x, const int y, const int level, uint8_t * const screen, uint16_t * const canvas )
    {
        static_assert( LOOK_W % 128 == 0 && LOOK_H % 64 == 0 && 128 * 64 <= CANVAS );
        close();
        _pack = &p;
        _map = &m;
        _world = &w;
        _view = &v;
        _screen = screen;
        _canvas = canvas;
        _ok = true;
        _r = static_cast<Room *>( h3::roomAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _marks = w.marks( _r->mark, MARKS );
        if ( Head * const h = p.group( WHOLE, 4, 5 ) ) {
            const auto at = [&]( const char * const layer ) {
                for ( int i = 0; i < h->refs; ++i )
                    if ( h->ref()[i].name == hashed( layer ) )
                        return h->ref()[i].box();
                _ok = false;
                return Box{};
            };
            _r->pane = at( "adventure_window" );
            _r->mini_ = at( "mini_map" );
            _r->okayAt = at( "close_button" );
            _r->levelAt = at( "underground" );
            _r->zoomAt[0] = at( "magnify_1" );
            _r->zoomAt[1] = at( "magnify_2" );
            _r->zoomAt[2] = at( "magnify_4" );
            bigFree( h );
        }
        else
            _ok = false;
        const int w_ = _r->mini_.x1 - _r->mini_.x0, h_ = _r->mini_.y1 - _r->mini_.y0;
        _ok = _ok && w_ <= MINI && h_ <= MINI;
        for ( int l = 0; _ok && l < m.levels; ++l )
            _ok = panel.whole( l, _r->mini[l], w_, h_ );
        if ( !_ok ) {
            const char * const why = lastError ? lastError : "the view of the world is not there";
            close();
            lastError = why;
            return false;
        }
        /* its colours: a part of the map around the place, and the small one */
        _level = level;
        _zoom = 2;
        for ( int l = 0; l < m.levels; ++l )
            for ( int i = 0; i < w_ * h_; ++i )
                h3::paletteCount( ( _r->mini[l][i] >> 11 ) << 3, ( _r->mini[l][i] >> 5 & 63 ) << 2, ( _r->mini[l][i] & 31 ) << 3, 2 );
        const Box b{ x - 384, y - 256, x + 384, y + 256 };
        v.look( b, level );
        for ( int j = b.y0; j < b.y1; j += 64 )
            for ( int i = b.x0; i < b.x1; i += 128 ) {
                const Canvas c{ canvas, i, j, 128, 64 };
                v.draw( c );
                for ( int k = 0; k < 128 * 64; k += 2 )
                    h3::paletteCount( ( c.px[k] >> 11 ) << 3, ( c.px[k] >> 5 & 63 ) << 2, ( c.px[k] & 31 ) << 3, 1 );
                h3::alive();
            }
        const Box now = view();
        _x = x - ( now.x1 - now.x0 ) / 2;
        _y = y - ( now.y1 - now.y0 ) / 2;
        return true;
    }

    /* the background is large: it is only there while the window is drawn once */
    bool Atlas::frame()
    {
        Part back = {};
        Font font;
        char words_[20][28] = {};
        Box sign[20], text[20];
        const auto read = [this]( Head * const h, Part & to, const char * const layer ) { _ok = _ok && h && partRead( *_pack, to, h, hashed( layer ) ); };
        Head * h = _pack->group( WHOLE, 4, 5 );
        read( h, back, "background" );
        for ( int k = 0; h && k < 20; ++k )
            for ( int i = 0; i < h->refs; ++i ) {
                const uint32_t name = h->ref()[i].name;
                if ( name == hashed( LEGEND[k].sign ) )
                    sign[k] = h->ref()[i].box();
                else if ( name == hashed( LEGEND[k].text ) )
                    text[k] = h->ref()[i].box();
            }
        bigFree( h );
        h = _pack->group( SIGNS, 4, 5 );
        for ( int i = 0; i < ICONS; ++i )
            read( h, _r->icon[i], ICON[i] );
        bigFree( h );
        h = _pack->group( LENS, 4, 5 );
        for ( int z = 0; z < 3; ++z )
            for ( int s = 0; s < 2; ++s ) {
                char layer[16];
                snprintf( layer, sizeof layer, "%d_%s", 1 << z, STATE[s] );
                read( h, _r->zoom[z][s], layer );
            }
        bigFree( h );
        for ( int k = 0; k < 2; ++k ) {
            h = _pack->group( k ? UP : DOWN, 4, 5 );
            for ( int s = 0; s < 3; ++s )
                read( h, _r->other[k][s], STATE[s] );
            bigFree( h );
        }
        h = _pack->group( OK, 4, 5 );
        read( h, _r->okay[0], "released" );
        read( h, _r->okay[1], "highlighted" );
        bigFree( h );
        _ok = _ok && font.open( _pack->store(), "font.prose_antique.12" );
        for ( int k = 0; k < 20; ++k ) {
            char key[48];
            snprintf( key, sizeof key, "%s.View_World", LEGEND[k].word );
            _ok = _world->phrase( key, words_[k], sizeof words_[k] ) && _ok;
        }
        _r->sideAt = _r->zoomAt[0].with( _r->zoomAt[2] );
        _r->sideAt.x1 = _r->sideAt.x0 + 56;
        _r->sideAt.y1 = _r->sideAt.y1 + 10;
        _r->lowAt = { _r->levelAt.x0, _r->levelAt.y0, _r->levelAt.x0 + 48, _r->levelAt.y0 + 38 };
        if ( _ok && !( _pic = static_cast<uint8_t *>( h3::roomAlloc( static_cast<uint32_t>( ( _r->pane.x1 - _r->pane.x0 ) * ( _r->pane.y1 - _r->pane.y0 ) ) ) ) ) ) {
            lastError = "no memory for the view of the world";
            _ok = false;
        }
        if ( _ok ) {
            for ( const auto & k : { std::make_pair( _r->side, _r->sideAt ), std::make_pair( _r->low, _r->lowAt ) } ) {
                const Canvas c{ k.first, k.second.x0, k.second.y0, k.second.x1 - k.second.x0, k.second.y1 - k.second.y0 };
                put( c, c.box(), back );
            }
            for ( int turn = 0; turn < 2; ++turn ) {
                pieces( { 0, 0, SHOW_W, SHOW_H }, _screen, _canvas, [&]( const Canvas & c ) {
                    memset( c.px, 0, c.w * c.h * sizeof *c.px );
                    put( c, c.box(), back );
                    for ( int k = 0; k < 20; ++k ) {
                        if ( LEGEND[k].flag )
                            put( c, c.box(), _r->icon[FLAGS - 1], sign[k].x0, sign[k].y0 );
                        put( c, c.box(), _r->icon[LEGEND[k].icon], sign[k].x0, sign[k].y0 );
                        if ( !reaches( c, text[k] ) )
                            continue;
                        char rows[60];
                        const int n = wrapped( font, words_[k], text[k].x1 - text[k].x0 + 2, rows, sizeof rows );
                        int y = ( text[k].y0 + text[k].y1 - n * ( font.height() - 1 ) ) / 2;
                        const char * r = rows;
                        for ( int i = 0; i < n; ++i, y += font.height() - 1, r += strlen( r ) + 1 )
                            font.draw( c, text[k].x0, y, r, INK, GLINT );
                    }
                    if ( h3::paletteCounting() ) { /* they are seen only later */
                        for ( const Part & i : _r->icon )
                            put( c, c.box(), i, c.x + ( &i - _r->icon ) % 7 * 22, c.y + ( &i - _r->icon ) / 7 * 20 );
                    }
                } );
                if ( !turn )
                    h3::paletteEnd( true );
            }
        }
        else
            h3::paletteEnd( true );
        bigFree( back.data );
        font.close();
        if ( !_ok ) {
            const char * const why = lastError ? lastError : "the view of the world is not there";
            close();
            lastError = why;
            return false;
        }
        Box & u = _r->underAt;
        u = _r->okay[0].ref.box().with( _r->okay[1].ref.box() ).moved( _r->okayAt.x0, _r->okayAt.y0 ).cut( { 0, 0, SHOW_W, SHOW_H } );
        u.x1 = std::min( u.x1, u.x0 + 72 );
        u.y1 = std::min( u.y1, u.y0 + 48 );
        for ( int j = u.y0; j < u.y1; ++j )
            memcpy( _r->under + ( j - u.y0 ) * 72, curtainAt( _screen ) + j * SHOW_W + u.x0, static_cast<size_t>( u.x1 - u.x0 ) );
        _parts = 0;
        go( _x, _y );
        return true;
    }

    void Atlas::close()
    {
        if ( !_r )
            return;
        for ( Part & p : _r->icon )
            bigFree( p.data );
        for ( auto & z : _r->zoom )
            for ( Part & p : z )
                bigFree( p.data );
        for ( auto & z : _r->other )
            for ( Part & p : z )
                bigFree( p.data );
        for ( Part & p : _r->okay )
            bigFree( p.data );
        bigFree( _pic );
        bigFree( _r );
        _pic = nullptr;
        _r = nullptr;
        _holds = 0;
        _over = 0;
    }

    /* ---- where one is; all but the marks is counted in pixels of the smaller picture ---- */
    Box Atlas::view() const
    {
        return Box{ 0, 0, _r->pane.x1 - _r->pane.x0, _r->pane.y1 - _r->pane.y0 }.moved( _x, _y );
    }
    void Atlas::go( int x, int y )
    {
        const int w = _r->pane.x1 - _r->pane.x0, h = _r->pane.y1 - _r->pane.y0, wide = _map->size * 32 / _zoom, top = -ABOVE / _zoom, high = _map->size * 16 / _zoom;
        x = w < wide ? std::clamp( x, 0, wide - w ) : ( wide - w ) / 2;
        y = h < high - top ? std::clamp( y, top, high - h ) : top + ( high - top - h ) / 2;
        const int dx = x - _x, dy = y - _y;
        if ( _parts && !dx && !dy )
            return;
        const int before = across();
        const Box was = view();
        uint32_t old[sizeof _r->done / sizeof *_r->done];
        memcpy( old, _r->done, sizeof old );
        const int cw = LOOK_W / _zoom, ch = LOOK_H / _zoom, wasX = was.x0 >= 0 ? was.x0 / cw : -( ( cw - 1 - was.x0 ) / cw ), wasY = was.y0 >= 0 ? was.y0 / ch : -( ( ch - 1 - was.y0 ) / ch ), had = _parts;
        _x = x;
        _y = y;
        memset( _r->done, 0, sizeof _r->done );
        _next = 0;
        const Box now = view();
        const int first = ( h + ch - 1 ) / ch + 1;
        _parts = across() * first;
        if ( had && abs( dx ) < w && abs( dy ) < h ) { /* what stays is moved; a part that was not seen whole is drawn again */
            for ( int j = dy > 0 ? 0 : h - 1; dy > 0 ? j < h : j >= 0; j += dy > 0 ? 1 : -1 )
                if ( j + dy >= 0 && j + dy < h )
                    memmove( _pic + j * w + std::max( 0, -dx ), _pic + ( j + dy ) * w + std::max( 0, dx ), static_cast<size_t>( w - abs( dx ) ) );
            for ( int k = 0; k < _parts; ++k ) {
                const Box b = partAt( k );
                const int column = ( b.x0 - wasX * cw ) / cw, row = ( b.y0 - wasY * ch ) / ch, i = row * before + column;
                if ( b.x0 < wasX * cw || b.y0 < wasY * ch || column >= before || i >= had || !( old[i >> 5] >> ( i & 31 ) & 1 ) )
                    continue;
                const Box seen = b.cut( now );
                if ( seen.x0 >= was.x0 && seen.x1 <= was.x1 && seen.y0 >= was.y0 && seen.y1 <= was.y1 )
                    _r->done[k >> 5] |= 1u << ( k & 31 );
            }
        }
        /* where nothing is ready: the small map */
        const int mw = _r->mini_.x1 - _r->mini_.x0, mh = _r->mini_.y1 - _r->mini_.y0;
        for ( int k = 0; k < _parts; ++k ) {
            if ( ready( k ) )
                continue;
            const Box b = partAt( k ).cut( now );
            for ( int j = b.y0; j < b.y1; ++j )
                for ( int i = b.x0; i < b.x1; ++i ) {
                    const int u = i * _zoom * mw / ( _map->size * 32 ), v = j * _zoom * mh / ( _map->size * 16 );
                    const uint16_t c = i < 0 || j < 0 || u >= mw || v >= mh ? 0 : _r->mini[_level][v * mw + u];
                    _pic[( j - now.y0 ) * w + i - now.x0] = h3::paletteQuick( ( c >> 11 ) << 3, ( c >> 5 & 63 ) << 2, ( c & 31 ) << 3 );
                }
            h3::alive();
        }
    }
    int Atlas::across() const
    {
        const int cw = LOOK_W / _zoom;
        return ( _r->pane.x1 - _r->pane.x0 + cw - 1 ) / cw + 1;
    }
    Box Atlas::partAt( const int part ) const
    {
        const int cw = LOOK_W / _zoom, ch = LOOK_H / _zoom;
        const int column = ( _x >= 0 ? _x / cw : -( ( cw - 1 - _x ) / cw ) ) + part % across(), row = ( _y >= 0 ? _y / ch : -( ( ch - 1 - _y ) / ch ) ) + part / across();
        return { column * cw, row * ch, ( column + 1 ) * cw, ( row + 1 ) * ch };
    }
    void Atlas::turns( const int zoom, const int level )
    {
        if ( zoom == _zoom && level == _level )
            return;
        const int w = _r->pane.x1 - _r->pane.x0, h = _r->pane.y1 - _r->pane.y0, x = ( _x + w / 2 ) * _zoom, y = ( _y + h / 2 ) * _zoom;
        _zoom = zoom;
        _level = level;
        _parts = 0;
        go( x / zoom - w / 2, y / zoom - h / 2 );
        all();
    }

    /* ---- the map ---- */
    void Atlas::draw( const int part )
    {
        const Box now = view(), whole = partAt( part ), b = whole.cut( now );
        _r->done[part >> 5] |= 1u << ( part & 31 );
        if ( b.empty() )
            return;
        _view->look( { whole.x0 * _zoom, whole.y0 * _zoom, whole.x1 * _zoom, whole.y1 * _zoom }, _level );
        const int uw = 128 / _zoom, uh = 64 / _zoom, by = _zoom * _zoom, shift = by == 4 ? 2 : by == 16 ? 4 : 6;
        /* always the same pieces, wherever the window begins */
        for ( int y = whole.y0; y < whole.y1; y += uh )
            for ( int x = whole.x0; x < whole.x1; x += uw ) {
                const Box seen = Box{ x, y, x + uw, y + uh }.cut( b );
                if ( seen.empty() )
                    continue;
                const Canvas c{ _canvas, x * _zoom, y * _zoom, 128, 64 };
                memset( c.px, 0, 128 * 64 * sizeof *c.px ); /* at the map's very edge some pixels are nobody's */
                _view->draw( c );
                const Canvas to{ _canvas, seen.x0, seen.y0, seen.x1 - seen.x0, seen.y1 - seen.y0 };
                uint16_t * out = _canvas; /* never before what is still to be read */
                for ( int j = 0; j < to.h; ++j )
                    for ( int i = 0; i < to.w; ++i ) {
                        uint32_t red = 0, green = 0, blue = 0;
                        const uint16_t * p = _canvas + ( j + seen.y0 - y ) * _zoom * c.w + ( i + seen.x0 - x ) * _zoom;
                        for ( int r = 0; r < _zoom; ++r, p += c.w )
                            for ( int k = 0; k < _zoom; ++k ) {
                                red += p[k] >> 11;
                                green += p[k] >> 5 & 63;
                                blue += p[k] & 31;
                            }
                        *out++ = static_cast<uint16_t>( red >> shift << 11 | green >> shift << 5 | blue >> shift );
                    }
                toPalette( to, _pic + ( seen.y0 - now.y0 ) * ( now.x1 - now.x0 ) + seen.x0 - now.x0, now.x1 - now.x0 );
                h3::alive();
            }
        show( b.moved( _r->pane.x0 - _x, _r->pane.y0 - _y ) );
    }
    bool Atlas::step( const uint32_t us )
    {
        if ( !_r )
            return false;
        const uint64_t from = h3::nowUs();
        do {
            /* the one nearest to the middle */
            const Box now = view();
            int best = -1, least = 1 << 30;
            for ( int k = 0; k < _parts; ++k ) {
                const Box b = partAt( k );
                if ( ready( k ) || b.cut( now ).empty() )
                    continue;
                const int far = abs( b.x0 + b.x1 - now.x0 - now.x1 ) + abs( b.y0 + b.y1 - now.y0 - now.y1 );
                if ( far < least )
                    best = k, least = far;
            }
            if ( best < 0 )
                return false;
            draw( best );
        } while ( h3::nowUs() - from < us );
        return true;
    }

    /* ---- the window ---- */
    Box Atlas::signAt( const World::Mark & m ) const
    {
        /* it stands with its lower edge on the place; in its picture's 24 x 26 of the original */
        constexpr int W = 20, H = 22;
        const auto down = [this]( const int v ) { return v >= 0 ? v / _zoom : -( ( _zoom - 1 - v ) / _zoom ); };
        const int x = down( m.x ) - _x + _r->pane.x0 - W / 2, y = down( m.y ) - _y + _r->pane.y0 - H;
        return { x, y, x + W, y + H };
    }
    void Atlas::signs( const Canvas & c ) const
    {
        for ( int i = 0; i < _marks; ++i ) {
            const World::Mark & m = _r->mark[i];
            const Box b = signAt( m );
            if ( m.level != _level || reaches_( b ).cut( c.box() ).empty() )
                continue;
            if ( m.flag )
                put( c, c.box(), _r->icon[std::min<int>( m.owner, FLAGS - 1 )], b.x0, b.y0 );
            put( c, c.box(), _r->icon[m.icon], b.x0, b.y0 );
        }
    }
    /* the pixels without a sign are as they are; the others are mixed anew */
    void Atlas::show( Box b )
    {
        b = b.cut( _r->pane );
        const int w = _r->pane.x1 - _r->pane.x0;
        constexpr int WIDE = 128, HIGH = 64;
        for ( int y = b.y0; y < b.y1; y += HIGH )
            for ( int x = b.x0; x < b.x1; x += WIDE ) {
                const Canvas c{ _canvas, x, y, std::min( WIDE, b.x1 - x ), std::min( HIGH, b.y1 - y ) };
                const uint8_t * const from = _pic + ( y - _r->pane.y0 ) * w + x - _r->pane.x0;
                uint8_t * const to = curtainAt( _screen ) + y * SHOW_W + x;
                bool any = false;
                for ( int i = 0; i < _marks && !any; ++i )
                    if ( _r->mark[i].level == _level ) {
                        const Box s = signAt( _r->mark[i] );
                        any = !reaches_( s ).cut( c.box() ).empty();
                    }
                if ( any ) {
                    for ( int j = 0; j < c.h; ++j )
                        for ( int i = 0; i < c.w; ++i )
                            c.px[j * c.w + i] = of( h3::palette[from[j * w + i]] );
                    signs( c );
                }
                for ( int j = 0; j < c.h; ++j ) {
                    memcpy( to + j * SHOW_W, from + j * w, static_cast<size_t>( c.w ) );
                    for ( int i = 0; any && i < c.w; ++i )
                        if ( const uint16_t v = c.px[j * c.w + i]; v != of( h3::palette[from[j * w + i]] ) )
                            to[j * SHOW_W + i] = h3::paletteQuick( ( v >> 11 ) << 3 | v >> 13, ( v >> 5 & 63 ) << 2 | ( v >> 9 & 3 ), ( v & 31 ) << 3 | ( v >> 2 & 7 ) );
                }
                h3::alive();
            }
    }
    void Atlas::small()
    {
        const Box & b = _r->mini_;
        const int w = b.x1 - b.x0, h = b.y1 - b.y0;
        const Box v = view();
        const int wide = _map->size * 32, high = _map->size * 16;
        const Box in{ std::max( 0, v.x0 * _zoom * w / wide ), std::max( 0, v.y0 * _zoom * h / high ), std::min( w, v.x1 * _zoom * w / wide ), std::min( h, v.y1 * _zoom * h / high ) };
        for ( int y = 0; y < h; y += 64 ) {
            const Canvas c{ _canvas, b.x0, b.y0 + y, w, std::min( 64, h - y ) };
            memcpy( c.px, _r->mini[_level] + y * w, c.w * c.h * sizeof *c.px );
            for ( int j = 0; j < c.h; ++j )
                for ( int i = 0; i < w; ++i ) {
                    const int k = j + y;
                    if ( i >= in.x0 && i < in.x1 && k >= in.y0 && k < in.y1 && ( i == in.x0 || i == in.x1 - 1 || k == in.y0 || k == in.y1 - 1 ) )
                        c.px[j * w + i] = 0xFFFF;
                }
            toPalette( c, _screen + c.y * SHOW_W + c.x, SHOW_W );
        }
    }
    void Atlas::button( const int b )
    {
        const auto over = [this]( const uint16_t * const back, const Box & at, const auto & draws ) {
            const Canvas c{ _canvas, at.x0, at.y0, at.x1 - at.x0, at.y1 - at.y0 };
            memcpy( c.px, back, c.w * c.h * sizeof *c.px );
            draws( c );
            toPalette( c, _screen + at.y0 * SHOW_W + at.x0, SHOW_W );
        };
        if ( b >= B_1 && b <= B_4 )
            over( _r->side, _r->sideAt, [this]( const Canvas & c ) {
                for ( int z = 0; z < 3; ++z )
                    put( c, c.box(), _r->zoom[z][_zoom == 8 >> z], _r->zoomAt[z].x0, _r->zoomAt[z].y0 );
            } );
        else if ( b == B_LEVEL )
            over( _r->low, _r->lowAt, [this]( const Canvas & c ) { put( c, c.box(), _r->other[_level][_map->levels > 1 ? 0 : 2], _r->levelAt.x0, _r->levelAt.y0 ); } );
        else if ( b == B_OK ) {
            const Part & p = _r->okay[_over == B_OK];
            const Box & at = _r->underAt;
            const Canvas c{ _canvas, at.x0, at.y0, at.x1 - at.x0, at.y1 - at.y0 };
            for ( int i = 0; i < c.w * c.h; ++i )
                c.px[i] = of( h3::palette[_r->under[i / c.w * 72 + i % c.w]] );
            put( c, c.box(), p, _r->okayAt.x0, _r->okayAt.y0 );
            toPalette( c, _screen + at.y0 * SHOW_W + at.x0, SHOW_W );
        }
    }
    void Atlas::all()
    {
        show( _r->pane );
        small();
        button( B_1 );
        button( B_LEVEL );
        button( B_OK );
    }

    int Atlas::at( const int x, const int y ) const
    {
        for ( int z = 0; z < 3; ++z )
            if ( in( _r->zoomAt[z], x, y ) )
                return B_1 + z;
        return in( _r->okayAt, x, y ) ? B_OK : _map->levels > 1 && in( _r->levelAt, x, y ) ? B_LEVEL : B_NONE;
    }
    bool Atlas::point( const int x, const int y )
    {
        const int was = _over;
        _over = _r ? at( x, y ) : 0;
        if ( _over == was || ( _over != B_OK && was != B_OK ) )
            return false;
        button( B_OK );
        return true;
    }
    Atlas::Did Atlas::click( const int x, const int y )
    {
        const int b = at( x, y );
        if ( b == B_OK )
            return CLOSES;
        if ( b == B_LEVEL )
            turns( _zoom, !_level );
        else if ( b )
            turns( 8 >> ( b - B_1 ), _level );
        else if ( in( _r->pane, x, y ) )
            _holds = 1, _fromX = x, _fromY = y;
        else if ( in( _r->mini_, x, y ) ) {
            _holds = 2;
            drag( x, y );
        }
        return STAYS;
    }
    void Atlas::drag( const int x, const int y )
    {
        if ( !_r || !_holds )
            return;
        const int wasX = _x, wasY = _y;
        if ( _holds == 1 ) {
            go( _x + _fromX - x, _y + _fromY - y );
            _fromX = x;
            _fromY = y;
        }
        else {
            const Box & b = _r->mini_;
            go( ( x - b.x0 ) * _map->size * 32 / ( b.x1 - b.x0 ) / _zoom - ( _r->pane.x1 - _r->pane.x0 ) / 2, ( y - b.y0 ) * _map->size * 16 / ( b.y1 - b.y0 ) / _zoom - ( _r->pane.y1 - _r->pane.y0 ) / 2 );
        }
        if ( _x != wasX || _y != wasY ) {
            show( _r->pane );
            small();
        }
    }
    void Atlas::drop()
    {
        _holds = 0;
    }
    Atlas::Did Atlas::key( const uint8_t k )
    {
        const int wasX = _x, wasY = _y;
        switch ( k ) {
        case '\n':
        case 27: return CLOSES;
        case '1':
        case '2':
        case '4': turns( 8 / ( k - '0' ), _level ); return STAYS;
        case 'u':
            if ( _map->levels > 1 )
                turns( _zoom, !_level );
            return STAYS;
        case '<': go( _x - 64, _y ); break;
        case '>': go( _x + 64, _y ); break;
        case '^': go( _x, _y - 64 ); break;
        case 'v': go( _x, _y + 64 ); break;
        default: return STAYS;
        }
        if ( _x != wasX || _y != wasY ) {
            show( _r->pane );
            small();
        }
        return STAYS;
    }
    void Atlas::renew()
    {
        _parts = 0;
        go( _x, _y );
    }
    const char * Atlas::wrong() const
    {
        if ( _parts > static_cast<int>( sizeof _r->done ) * 8 )
            return "too many parts of the map";
        for ( int i = 0; i < _marks; ++i )
            if ( _r->mark[i].icon < FLAGS || _r->mark[i].icon >= ICONS || !_r->icon[_r->mark[i].icon].data )
                return "a sign is not there";
        return _view->missing ? "a picture of the map is missing" : nullptr;
    }
}
