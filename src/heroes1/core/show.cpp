/*
 * pico-heroes - see h1.h: the game's screen. The map is drawn a band at a time in fast memory and copied out whole, so that nothing
 * half drawn is seen; scrolled, what stays is moved and only the new edge is drawn.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h1
{
    constexpr Box Show::WINDOW, Show::SMALL, Show::STATUS;

    namespace
    {
        constexpr int BUTTON_W = 48, BUTTON_H = 36, ACROSS = 3, BUTTONS_X = 480, BUTTONS_Y = 320;
        constexpr int DOT = 2; /* a cell on the small map */
        constexpr uint8_t RADAR = 191, NOBODYS = 10, CHOSEN = 226;
        constexpr uint8_t OWNERS[PLAYERS] = { 79, 105, 200, 129 }; /* blue, green, red, yellow */
        /* the two lists: four lines of 48 x 24 each, in frames of 56 x 32 */
        constexpr int HEROES_X = 484, TOWNS_X = 556, LINES_Y = 180, LINE = 32, LINES = 4, LINE_W = 48, LINE_H = 24;
        constexpr int SHELF_X = 480, SHELF_Y = 176, SHELF_W = 144, SHELF_H = 128;
        /* what they are scrolled with: an arrow above and below, between them a thumb; the frame has one drawn in each already */
        constexpr int STRIP_X[2] = { 532, 604 }, STRIP_W = 24, ARROW = 18, THUMB_X = 8, THUMB_W = 8, THUMB_H = 17, THUMB_WAY = SHELF_H - 2 * ARROW - THUMB_H - 1, DRAWN_Y[2] = { 246, 229 };
        /* the small map's colours: water, grass, snow, swamp, rock, desert, dirt; 20 tiles each. Under a mountain or a tree the one 3 further */
        constexpr uint8_t GROUND[7] = { 82, 99, 7, 180, 26, 123, 55 };
        constexpr int SHADE = 3;
    }

    bool Show::open( const Agg & a, const View & v, const Map & m, const World & w, uint8_t * const screen, uint8_t * const band )
    {
        close();
        _agg = &a;
        _view = &v;
        _map = &m;
        _world = &w;
        _screen = screen;
        _band = band;
        _small = static_cast<uint8_t *>( bigAlloc( SIZE * SIZE ) );
        _shelf = static_cast<uint8_t *>( bigAlloc( SHELF_W * SHELF_H ) );
        const bool ok = _shelf && _faces.load( a, "miniport.icn" ) && _faces.count() >= HEROES && _plate.load( a, "portxtra.icn" ) && _steps.load( a, "mobility.icn" ) && _steps.count() > 25
                        && _places.load( a, "locators.icn" ) && _places.count() >= 20 && _crests.load( a, "smcrest.icn" ) && _crests.count() >= PLAYERS * ANY_SIDE && _bodies.load( a, "mons32.icn" )
                        && _bodies.count() >= CREATURES && _all.load( a, "ressmall.icn" ) && _piles.load( a, "resource.icn" ) && _piles.count() >= STUFFS && _small && _buttons.load( a, "advbtns.icn" ) && _buttons.count() >= 2 * BUTTONS && _radar.load( a, "radar.icn" ) && _radar.count() > 1 && _stone.load( a, "stonback.icn" )
                        && _sun.load( a, "sunmoon.icn" ) && _sun.count() > 4 && _font.load( a, "font.icn" ) && _little.load( a, "smalfont.icn" ) && _scroll.load( a, "scroll.icn" ) && _scroll.count() > 4 && _glass.load( a, "hourglas.icn" ) && _glass.count() > SAND && _shields.load( a, "brcrest.icn" ) && _shields.count() >= PLAYERS;
        uint32_t size = 0;
        _logo = ok ? a.load( "herologo.til", size ) : nullptr;
        if ( !ok || !darkMake( a, _dark ) || !_logo || size < 6u + ( SMALL.x1 - SMALL.x0 ) * ( SMALL.y1 - SMALL.y0 ) ) {
            close();
            return false;
        }
        _x = _y = 0;
        _first[0] = _first[1] = 0;
        _shown = _shownTown = -1;
        _tick = 0;
        _pressed = NONE;
        _status = AUTO;
        _dim = 0;
        smallMake();
        return true;
    }
    void Show::close()
    {
        bigFree( _small );
        bigFree( _shelf );
        bigFree( _logo );
        _small = _shelf = _logo = nullptr;
        for ( Icn * const i : { &_buttons, &_radar, &_stone, &_sun, &_faces, &_plate, &_steps, &_places, &_crests, &_bodies, &_all, &_piles, &_scroll, &_glass, &_shields } )
            i->drop();
        _font.drop();
        _little.drop();
        _view = nullptr;
    }

    /* ---- the map ---- */
    void H3_FAST( Show::part )( const Box & b )
    {
        const int w = b.x1 - b.x0;
        if ( w <= 0 )
            return;
        const int rows = VIEW * BAND / w;
        for ( int y = b.y0; y < b.y1; y += rows ) {
            const int h = std::min( rows, b.y1 - y );
            _view->draw( { _band, w, { _x + b.x0, _y + y, _x + b.x1, _y + y + h } }, _tick );
            for ( int j = 0; j < h; ++j )
                memcpy( _screen + ( WINDOW.y0 + y + j ) * W + WINDOW.x0 + b.x0, _band + j * w, w );
        }
    }

    void H3_FAST( Show::go )( int x, int y )
    {
        x = std::clamp( x, 0, WHOLE - VIEW );
        y = std::clamp( y, 0, WHOLE - VIEW );
        const int dx = x - _x, dy = y - _y;
        if ( !dx && !dy )
            return;
        _x = x;
        _y = y;
        const int ax = std::abs( dx ), ay = std::abs( dy );
        if ( ax >= VIEW || ay >= VIEW )
            part( { 0, 0, VIEW, VIEW } );
        else {
            uint8_t * const corner = _screen + WINDOW.y0 * W + WINDOW.x0;
            const int n = VIEW - ay;
            for ( int i = 0; i < n; ++i ) {
                const int j = dy > 0 ? i : n - 1 - i; /* the row it comes to, from the side it comes from */
                uint8_t * const to = corner + ( dy > 0 ? j : j + ay ) * W;
                memmove( to + ( dx < 0 ? ax : 0 ), to + dy * W + ( dx > 0 ? ax : 0 ), VIEW - ax );
            }
            const int y0 = dy < 0 ? ay : 0, y1 = dy > 0 ? VIEW - ay : VIEW;
            if ( ay )
                part( dy > 0 ? Box{ 0, y1, VIEW, VIEW } : Box{ 0, 0, VIEW, y0 } );
            if ( ax )
                part( dx > 0 ? Box{ VIEW - ax, y0, VIEW, y1 } : Box{ 0, y0, ax, y1 } );
        }
        small();
    }

    void Show::repaint( const Box & b )
    {
        part( Box{ b.x0 - _x, b.y0 - _y, b.x1 - _x, b.y1 - _y }.cut( { 0, 0, VIEW, VIEW } ) );
    }

    void H3_FAST( Show::step )( uint32_t tick )
    {
        if ( tick == _tick )
            return;
        const uint32_t asked = tick == _tick + 1 ? tick : tick & ~1u; /* after a gap the slow ones have moved too */
        _tick = tick;
        buttons();
        const Box on = { 0, 0, VIEW, VIEW };
        const int x0 = std::max( _x / TILE - 1, 0 ), y0 = _y / TILE, x1 = std::min( ( _x + VIEW - 1 ) / TILE, SIZE - 1 ), y1 = std::min( ( _y + VIEW - 1 ) / TILE + 1, SIZE - 1 );
        for ( int y = y0; y <= y1; ++y )
            for ( int x = x0; x <= x1; ++x ) {
                Box b;
                if ( !_view->moves( x, y, asked, b ) )
                    continue;
                b = Box{ b.x0 - _x, b.y0 - _y, b.x1 - _x, b.y1 - _y }.cut( on );
                if ( b.empty() )
                    continue;
                part( b );
                ++redrawn;
            }
    }

    /* ---- the small map ---- */
    void Show::smallMake()
    {
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                const Cell & c = _map->at( x, y );
                const int group = c.group1 % 16;
                const bool under = c.sprite1 != NO_SPRITE && ( group == MOUNTAINS || group == TREES );
                _small[y * SIZE + x] = static_cast<uint8_t>( GROUND[std::min( c.ground / 20, 6 )] + ( under ? SHADE : 0 ) );
            }
        const auto block = [this]( const int x, const int y, const int w, const int h, const int owner ) {
            for ( int j = std::max( y, 0 ); j < std::min( y + h, SIZE ); ++j )
                for ( int i = std::max( x, 0 ); i < std::min( x + w, SIZE ); ++i )
                    _small[j * SIZE + i] = owner < 0 ? NOBODYS : OWNERS[owner];
        };
        for ( int i = 0; i < _map->towns; ++i )
            block( _map->town[i].x - 2, _map->town[i].y - 1, 4, 2, _world->ownerOf( _map->town[i] ) );
        for ( int i = 0; i < _map->mines; ++i )
            block( _map->mine[i].x, _map->mine[i].y, 2, 1, _world->mineOwner( i ) );
        for ( int i = 0; i < _world->heroes(); ++i ) /* one's own is where the dashes are */
            if ( const Hero & h = _world->hero( i ); h.owner != _world->me )
                block( h.x, h.y, 1, 1, -1 );
        if ( _view->scene.seen )
            for ( int y = 0; y < SIZE; ++y )
                for ( int x = 0; x < SIZE; ++x )
                    if ( _view->scene.dark( x, y ) )
                        _small[y * SIZE + x] = 0;
    }

    void Show::small()
    {
        constexpr int SIDE = SIZE * DOT, ROWS = VIEW * BAND / SIDE;
        static_assert( ROWS >= SIDE, "the small map is drawn at once" );
        if ( _status == RIVAL ) {
            for ( int y = 0; y < SIDE; ++y )
                memcpy( _screen + ( SMALL.y0 + y ) * W + SMALL.x0, _logo + 6 + y * SIDE, SIDE );
            return;
        }
        for ( int y = 0; y < SIDE; ++y ) {
            uint8_t * const to = _band + y * SIDE;
            const uint8_t * const from = _small + y / DOT * SIZE;
            for ( int x = 0; x < SIDE; ++x )
                to[x] = from[x / DOT];
        }
        /* the dashes go around the 28 points the window is */
        drawPlain( { _band, SIDE, { 0, 0, SIDE, SIDE } }, _radar.frame( 1 ), _x * DOT / TILE - 1, _y * DOT / TILE - 1, RADAR );
        for ( int y = 0; y < SIDE; ++y )
            memcpy( _screen + ( SMALL.y0 + y ) * W + SMALL.x0, _band + y * SIDE, SIDE );
    }
    bool Show::smallAt( const int x, const int y, int & toX, int & toY )
    {
        if ( x < SMALL.x0 || y < SMALL.y0 || x >= SMALL.x1 || y >= SMALL.y1 )
            return false;
        toX = std::clamp( ( x - SMALL.x0 ) * TILE / DOT - VIEW / 2, 0, WHOLE - VIEW );
        toY = std::clamp( ( y - SMALL.y0 ) * TILE / DOT - VIEW / 2, 0, WHOLE - VIEW );
        return true;
    }

    /* ---- the rest ---- */
    void Show::button( const int i )
    {
        const int x = BUTTONS_X + i % ACROSS * BUTTON_W, y = BUTTONS_Y + i / ACROSS * BUTTON_H;
        const Canvas c = { _screen, W, { 0, 0, W, H } };
        h1::draw( c, _buttons.frame( i * 2 + ( i == _pressed ) ), x, y );
        if ( _dim >> i & 1 )
            darken( c, { x, y, x + BUTTON_W, y + BUTTON_H }, _dark );
    }
    unsigned Show::dim() const
    {
        const bool idle = _status == RIVAL;
        return ( idle || _world->nextHero( _world->chosen ) < 0 ) << NEXT_HERO | ( idle || !_world->mayGo() ) << MOVE;
    }
    void Show::buttons()
    {
        const unsigned was = _dim;
        _dim = dim();
        for ( int i = 0; i < BUTTONS; ++i )
            if ( ( was ^ _dim ) >> i & 1 )
                button( i );
    }
    int Show::buttonAt( const int x, const int y )
    {
        const int i = ( x - BUTTONS_X ) / BUTTON_W, j = ( y - BUTTONS_Y ) / BUTTON_H;
        return x < BUTTONS_X || y < BUTTONS_Y || i >= ACROSS || j * ACROSS + i >= BUTTONS ? NONE : j * ACROSS + i;
    }
    void Show::press( const int i )
    {
        const int was = _pressed;
        if ( i == was )
            return;
        _pressed = i;
        if ( was != NONE )
            button( was );
        if ( i != NONE )
            button( i );
    }
    /* ---- the lists ---- */
    int Show::heroAt( const int x, const int y )
    {
        return x >= HEROES_X && x < HEROES_X + LINE_W && y >= SHELF_Y && y < SHELF_Y + LINES * LINE ? ( y - SHELF_Y ) / LINE : -1;
    }
    int Show::townAt( const int x, const int y )
    {
        return x >= TOWNS_X && x < TOWNS_X + LINE_W && y >= SHELF_Y && y < SHELF_Y + LINES * LINE ? ( y - SHELF_Y ) / LINE : -1;
    }
    int Show::heroOf( int line ) const
    {
        line = line < 0 ? line : line + _first[0];
        for ( int i = 0; i < _world->heroes() && line >= 0; ++i )
            if ( _world->hero( i ).owner == _world->me && !line-- )
                return i;
        return -1;
    }
    int Show::townOf( int line ) const
    {
        line = line < 0 ? line : line + _first[1];
        for ( int i = 0; i < _map->towns && line >= 0; ++i )
            if ( _world->ownerOf( _map->town[i] ) == _world->me && !line-- )
                return i;
        return -1;
    }
    int Show::most( const int list ) const /* the last line that may be the uppermost */
    {
        int n = 0;
        for ( int i = 0; i < _world->heroes() && !list; ++i )
            n += _world->hero( i ).owner == _world->me;
        for ( int i = 0; i < _map->towns && list; ++i )
            n += _world->ownerOf( _map->town[i] ) == _world->me;
        return std::max( n - LINES, 0 );
    }
    bool Show::scroll( const int x, const int y )
    {
        for ( int i = 0; i < 2; ++i ) {
            if ( x < STRIP_X[i] || x >= STRIP_X[i] + STRIP_W || y < SHELF_Y || y >= SHELF_Y + SHELF_H )
                continue;
            const int last = most( i ), at = y - SHELF_Y, was = _first[i];
            const int to = at < ARROW ? was - 1 : at >= SHELF_H - ARROW ? was + 1 : ( ( at - ARROW - THUMB_H / 2 ) * last + THUMB_WAY / 2 ) / THUMB_WAY;
            _first[i] = std::clamp( to, 0, last );
            if ( _first[i] != was )
                lists();
            return true;
        }
        return false;
    }
    void Show::lists()
    {
        if ( _world->chosen != _shown ) { /* who is chosen anew is seen */
            _shown = _world->chosen;
            int line = 0;
            for ( int i = 0; i < _shown; ++i )
                line += _world->hero( i ).owner == _world->me;
            if ( _shown >= 0 )
                _first[0] = std::clamp( _first[0], line - LINES + 1, line );
        }
        if ( _world->chosenTown != _shownTown ) {
            _shownTown = _world->chosenTown;
            int line = 0;
            for ( int i = 0; i < _shownTown; ++i )
                line += _world->ownerOf( _map->town[i] ) == _world->me;
            if ( _shownTown >= 0 )
                _first[1] = std::clamp( _first[1], line - LINES + 1, line );
        }
        for ( int i = 0; i < 2; ++i )
            _first[i] = std::clamp( _first[i], 0, most( i ) );
        for ( int y = 0; y < SHELF_H; ++y )
            memcpy( _screen + ( SHELF_Y + y ) * W + SHELF_X, _shelf + y * SHELF_W, SHELF_W );
        const Canvas all = { _screen, W, { 0, 0, W, H } };
        for ( int i = 0; i < 2; ++i ) {
            const Frame f = _scroll.frame( 4 );
            h1::draw( all, f, STRIP_X[i] + THUMB_X - f.x, SHELF_Y + ARROW + ( most( i ) ? _first[i] * THUMB_WAY / most( i ) : 0 ) - f.y );
        }
        const auto ring = [this]( const int x, const int y ) {
            for ( int k = 0; k < LINE + 24; ++k ) {
                uint8_t * const corner = _screen + ( y - 4 ) * W + x - 4;
                corner[k] = corner[( LINE - 1 ) * W + k] = CHOSEN;
                if ( k < LINE )
                    corner[k * W] = corner[k * W + LINE + 23] = CHOSEN;
            }
        };
        for ( int i = 0; i < LINES; ++i ) {
            const int y = LINES_Y + i * LINE;
            if ( const int n = heroOf( i ); n >= 0 ) {
                const Hero & h = _world->hero( n );
                drawMirror( all, _plate.frame( 0 ), HEROES_X + 1 + 45, y + 1 );
                const int steps = std::max( h.left * 22 / 60, 0 );
                h1::draw( all, _steps.frame( !_world->canGo( h ) ? 0 : steps > 30 ? 25 : steps > 26 ? 24 : std::min( steps, 23 ) ), HEROES_X + 1, y + 1 );
                h1::draw( all, _faces.frame( h.id ), HEROES_X + 8, y + 1 );
                if ( n == _world->chosen )
                    ring( HEROES_X, y );
            }
            if ( const int n = townOf( i ); n >= 0 ) {
                const Town & t = _map->town[n];
                const Box b = { TOWNS_X, y, TOWNS_X + LINE_W, y + LINE_H };
                h1::draw( { _screen + b.y0 * W + b.x0, W, b }, _places.frame( ( t.castle ? 16 : 12 ) + t.side ), b.x0 - 3, b.y0 - 3 );
                if ( n == _world->chosenTown && _world->chosen < 0 )
                    ring( TOWNS_X, y );
            }
        }
    }

    /* ---- the window at the lower right ---- */
    void Show::status( const Status s, const int what, const int much, const char * const note )
    {
        const bool turns = ( s == RIVAL ) != ( _status == RIVAL );
        _status = s;
        _what = what;
        _much = much;
        snprintf( _note, sizeof _note, "%s", note ? note : "" );
        if ( turns ) {
            small();
            buttons();
        }
        statusDraw();
    }
    void Show::statusDraw()
    {
        static const char * const STUFF[STUFFS] = { "wood", "mercury", "ore", "sulfur", "crystal", "gems", "gold" };
        const Canvas c = { _screen + STATUS.y0 * W + STATUS.x0, W, STATUS };
        const int middle = ( STATUS.x0 + STATUS.x1 ) / 2;
        h1::draw( c, _stone.frame( 0 ), STATUS.x0, STATUS.y0 );
        const Hero * const h = _world->chosen >= 0 ? &_world->hero( _world->chosen ) : nullptr;
        const Status s = _status != AUTO ? _status : h ? ARMY : FUNDS;
        char t[64];
        if ( s == ARMY && h ) {
            h1::draw( c, _crests.frame( h->owner * ANY_SIDE + CREST[h->side] ), STATUS.x0 + 16, STATUS.y0 + 4 );
            _little.middle( c, STATUS.x0 + 27, STATUS.y0 + 36, HERO_NAMES[h->id] );
            int n = 0, k = 0;
            for ( const Stack & a : h->army )
                n += a.many > 0;
            const int above = std::max( n - 3, 0 ), below = n - above; /* two beside the crest, three under it; the last one first */
            for ( int j = STACKS - 1; j >= 0; --j ) {
                const Stack & a = h->army[j];
                if ( a.many <= 0 )
                    continue;
                const bool up = k < above;
                const int i = up ? k : k - above, of = up ? above : below, x = STATUS.x0 + ( up ? 93 : 68 ) + ( 2 * i - of + 1 ) * 25, bottom = STATUS.y0 + ( up ? 35 : 70 );
                const Frame f = _bodies.frame( a.kind );
                h1::draw( c, f, x - f.w / 2 - f.x, bottom - f.h - f.y );
                snprintf( t, sizeof t, "%d", a.many );
                const int wide = _little.width( t );
                _little.text( c, std::min( x + 11 + wide / 2, STATUS.x1 - wide - 1 ), bottom, t );
                ++k;
            }
        }
        else if ( s == DATE ) {
            const int n = _world->day - 1, of = n % 7, week = n / 7 % 4;
            h1::draw( c, _sun.frame( of ? 0 : week + 1 ), STATUS.x0, STATUS.y0 ); /* the sun, or the moon a week begins with */
            snprintf( t, sizeof t, "Month: %d  Week: %d", n / 28 + 1, week + 1 );
            _little.middle( c, middle - 1, STATUS.y0 + 39, t );
            snprintf( t, sizeof t, "Day: %d", of + 1 );
            _font.middle( c, middle - 1, STATUS.y0 + 59, t );
        }
        else if ( s == RIVAL ) { /* another one's turn: his crest, and the sand runs once */
            const Frame glass = _glass.frame( 0 );
            const int x = STATUS.x0 + ( STATUS.x1 - STATUS.x0 - glass.w ) / 2, y = STATUS.y0 + ( STATUS.y1 - STATUS.y0 - glass.h ) / 2 + 2;
            h1::draw( c, glass, x, y );
            h1::draw( c, _shields.frame( std::clamp( _what, 0, PLAYERS - 1 ) ), x + 2, y + 2 );
            h1::draw( c, _glass.frame( std::clamp( _much, 1, static_cast<int>( SAND ) ) ), x + 66, y + 2 );
        }
        else if ( s == FIND ) {
            _little.middle( c, middle, STATUS.y0 + 13, "You find a small" );
            snprintf( t, sizeof t, "quantity of %s.", STUFF[std::clamp( _what, 0, STUFFS - 1 )] );
            _little.middle( c, middle, STATUS.y0 + 23, t );
            const Frame f = _piles.frame( std::clamp( _what, 0, STUFFS - 1 ) );
            h1::draw( c, f, middle - f.w / 2 - f.x, STATUS.y0 + 43 - f.h / 2 - f.y );
            snprintf( t, sizeof t, "%d", _much );
            _little.middle( c, middle, STATUS.y0 + 67, t );
        }
        else if ( s == NOTE ) {
            const char * const second = strchr( _note, '\n' );
            snprintf( t, sizeof t, "%.*s", second ? static_cast<int>( second - _note ) : 63, _note );
            _little.middle( c, middle, STATUS.y0 + ( second ? 34 : 40 ), t );
            if ( second )
                _little.middle( c, middle, STATUS.y0 + 46, second + 1 );
        }
        else {
            const Kingdom & k = _world->kingdom( _world->me );
            h1::draw( c, _all.frame( 0 ), STATUS.x0, STATUS.y0 );
            int castles = 0, towns = 0;
            for ( int i = 0; i < _map->towns; ++i )
                if ( _world->ownerOf( _map->town[i] ) == _world->me )
                    ++( _map->town[i].castle ? castles : towns );
            const struct
            {
                int x, y, n;
            } numbers[] = { { 25, 38, castles }, { 80, 38, towns }, { 121, 38, k.funds[GOLD] }, { 14, 67, k.funds[WOOD] }, { 37, 67, k.funds[MERCURY] }, { 60, 67, k.funds[ORE] }, { 83, 67, k.funds[SULFUR] },
                            { 107, 67, k.funds[CRYSTAL] }, { 130, 67, k.funds[GEMS] } };
            for ( const auto & i : numbers ) {
                snprintf( t, sizeof t, "%d", i.n );
                _little.middle( c, STATUS.x0 + i.x, STATUS.y0 + i.y, t );
            }
        }
    }

    void Show::tell()
    {
        smallMake();
        small();
        lists();
        buttons();
        statusDraw();
    }

    void Show::all()
    {
        uint32_t size = 0;
        uint8_t * const frame = _agg->load( "bord.bmp", size );
        if ( frame && size >= 6u + W * H && le2( frame + 2 ) == W && le2( frame + 4 ) == H )
            memcpy( _screen, frame + 6, W * H );
        else
            memset( _screen, 0, W * H );
        bigFree( frame );
        for ( int y = 0; y < SHELF_H; ++y )
            memcpy( _shelf + y * SHELF_W, _screen + ( SHELF_Y + y ) * W + SHELF_X, SHELF_W );
        for ( int i = 0; i < 2; ++i ) /* without their thumbs: the groove as it is beside them */
            for ( int y = 0; y < THUMB_H; ++y )
                memcpy( _shelf + ( DRAWN_Y[i] - SHELF_Y + y ) * SHELF_W + STRIP_X[i] + THUMB_X - SHELF_X, _shelf + ( DRAWN_Y[i] - SHELF_Y + y - THUMB_H - 1 ) * SHELF_W + STRIP_X[i] + THUMB_X - SHELF_X, THUMB_W );
        part( { 0, 0, VIEW, VIEW } );
        _dim = dim();
        for ( int i = 0; i < BUTTONS; ++i )
            button( i );
        tell();
    }
}
