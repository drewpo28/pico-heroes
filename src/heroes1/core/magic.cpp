/*
 * pico-heroes - see h1.h: a hero's book, and what he casts on the map: the window from which it is opened, the picture of the whole
 * world and the door to another place.
 *
 * The places, the words and the rules are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them
 * down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace h1
{
    namespace
    {
        constexpr int BOOK_X = 146, BOOK_Y = 145, PAGE_W = 164, CHARM_W = 151, CHARM_H = 65, CORNER = 36, ON_PAGES = 4, SMALL = 9;

        Box room( const int x, const int y, const int w, const int h )
        {
            return { x, y, x + w, y + h };
        }
        bool inside( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1;
        }
    }

    /* ---- the book ---- */
    bool Book::open( const Agg & a, const Hero & h, const Shows what )
    {
        close();
        if ( !_pages.load( a, "book.icn" ) || !_charms.load( a, "spells.icn" ) ) {
            close();
            return false;
        }
        _hero = &h;
        _shows = what;
        _fight = what == ONLY_FIGHTS;
        _page = 0;
        return true;
    }
    void Book::close()
    {
        _pages.drop();
        _charms.drop();
        _hero = nullptr;
    }
    int Book::list( int to[SPELLS] ) const
    {
        int n = 0;
        for ( int i = 0; _hero && i < _hero->spells; ++i )
            if ( SPELL[_hero->page[i].spell].fight == _fight )
                to[n++] = i;
        return n;
    }
    Box Book::box() const
    {
        const int x = _shows == ONLY_TRAVELS ? BOOK_X - ON_MAP : BOOK_X;
        return { x, BOOK_Y, x + 348, BOOK_Y + 235 };
    }
    Box Book::boxOf( const int i ) const
    {
        const int x = box().x0;
        switch ( i ) {
        case EXIT:
            return room( x + 270, 317, 30, 63 );
        case FIGHTS:
            return _shows == ONLY_TRAVELS ? Box{} : room( x + 190, 312, 28, 58 );
        case TRAVELS_:
            return _shows == ONLY_FIGHTS ? Box{} : room( x + 218, 298, 31, 61 );
        case BEFORE:
            return room( x, BOOK_Y, CORNER, CORNER );
        case NEXT:
            return room( x + 2 * PAGE_W - CORNER, BOOK_Y, CORNER, CORNER );
        default:
            return i >= CHARMS && i < ITEMS ? room( x + ( i - CHARMS ) / 2 * CHARM_W + 8, BOOK_Y + 8 + ( i - CHARMS ) % 2 * CHARM_H, PAGE_W - 16, CHARM_H ) : Box{};
        }
    }
    int Book::at( const int x, const int y ) const
    {
        for ( int i = EXIT; i < ITEMS; ++i )
            if ( inside( boxOf( i ), x, y ) )
                return i;
        return NONE;
    }
    int Book::spellOf( const int item ) const
    {
        int all[SPELLS];
        const int n = list( all ), k = _page * ON_PAGES + item - CHARMS;
        return item < CHARMS || item >= ITEMS || k >= n ? static_cast<int>( NONE ) : _hero->page[all[k]].spell;
    }
    void Book::turn( const int item )
    {
        if ( item == FIGHTS || item == TRAVELS_ ) {
            _fight = item == FIGHTS;
            _page = 0;
        }
        else if ( item == BEFORE || item == NEXT ) {
            int all[SPELLS];
            _page = std::clamp( _page + ( item == NEXT ? 1 : -1 ), 0, std::max( list( all ) - 1, 0 ) / ON_PAGES );
        }
    }
    const char * Book::hint( const int item ) const
    {
        const bool over = spellOf( item ) != NONE;
        return item == BEFORE    ? "View previous page"
               : item == NEXT    ? "View next page"
               : item == EXIT    ? "Close Spellbook"
               : _shows == BOTH  ? ( item == TRAVELS_ ? "View adventure spells" : item == FIGHTS ? "View combat spells" : "View Spells" )
               : _shows == ONLY_TRAVELS ? ""
               : over            ? "Select Spell"
                                 : "View Combat Spells";
    }
    const char * Book::nameOf( const int item )
    {
        return item == BEFORE ? "View previous page" : item == NEXT ? "View next page" : item == TRAVELS_ ? "View adventure spells" : item == FIGHTS ? "View combat spells" : nullptr;
    }
    void Book::draw( const Canvas & c, const uint8_t dark[256], const Font & little ) const
    {
        const int x = box().x0;
        darken( c, { x + 29, BOOK_Y + 28, x + 348, BOOK_Y + 206 }, dark );
        drawMirror( c, _pages.frame( 0 ), x + PAGE_W - 1, BOOK_Y );
        h1::draw( c, _pages.frame( 0 ), x + PAGE_W, BOOK_Y );
        int all[SPELLS];
        const int n = list( all );
        for ( int i = 0; i < ON_PAGES && _page * ON_PAGES + i < n; ++i ) {
            const auto & p = _hero->page[all[_page * ON_PAGES + i]];
            const Box b = boxOf( CHARMS + i );
            char s[40];
            h1::draw( c, _charms.frame( SPELL[p.spell].icon ), b.x0 - 2 + ( PAGE_W - 44 ) / 2, b.y0 + 4 );
            snprintf( s, sizeof s, "%s[%d]", SPELL[p.spell].name, p.times );
            little.middle( c, b.x0 - 3 + PAGE_W / 2, b.y0 + 50 + SMALL, s );
        }
        static const uint8_t RIBBON[3] = { 5, 4, 3 };
        for ( const int i : { FIGHTS, TRAVELS_, EXIT } )
            if ( const Box b = boxOf( i ); !b.empty() )
                h1::draw( c, _pages.frame( RIBBON[i] ), b.x0, b.y0 );
    }

    /* ---- the rules ---- */
    bool World::tires()
    {
        constexpr int TIRES = 12;
        Hero & h = _hero[chosen];
        if ( h.left <= 0 ) {
            tale.say( false, "Your hero is too tired to cast this spell today.  Try again tomorrow." );
            return true;
        }
        h.left = static_cast<int16_t>( std::max( h.left - TIRES, 0 ) );
        return false;
    }
    void World::jump( Hero & h, const int x, const int y )
    {
        forget();
        touch( View::boxOf( _actor[chosen] ) );
        h.x = static_cast<uint8_t>( x );
        h.y = static_cast<uint8_t>( y );
        look( h.owner, x, y, h.side == WARLOCK ? 6 : 4 );
        _jumped = true;
    }
    /* the one he has left last, or the first that another hero of his player has left, comes to the first free water beside him, with the clock from the north */
    bool World::summon( const Hero & h )
    {
        int dir = 0, best = -1;
        const auto free = [&]( const int x, const int y ) {
            return Map::in( x, y ) && _map->ground( x, y ) == WATERY && !( _map->at( x, y ).second & BLOCKED ) && _map->at( x, y ).kind < 128 && heroAt( x, y ) < 0 && shipAt( x, y ) < 0;
        };
        while ( dir < 8 && !free( h.x + DX[dir], h.y + DY[dir] ) )
            ++dir;
        for ( int i = SHIPS - 1; i >= 0; --i )
            if ( const Ship & s = _ship[i]; s.is && !s.aboard && s.last != Hero::NOBODY && ( s.last == h.id || ( s.owner == h.owner && ( best < 0 || _ship[best].last != h.id ) ) ) )
                best = i;
        if ( h.sails() || dir > 7 || best < 0 )
            return false;
        _ship[best].x = static_cast<uint8_t>( h.x + DX[dir] );
        _ship[best].y = static_cast<uint8_t>( h.y + DY[dir] );
        return true;
    }
    bool World::cast( const int spell )
    {
        tale.say( false, "%s", "" );
        if ( chosen < 0 || _walking || !_hero[chosen].timesOf( spell ) || SPELL[spell].fight || spell == DIMENSION_DOOR )
            return false;
        Hero & h = _hero[chosen];
        if ( spell == IDENTIFY_HERO ) {
            _kingdom[h.owner].sees = true;
            tale.say( false, "Enemy Heroes are now fully identifiable." );
        }
        else if ( spell == SUMMON_BOAT ) {
            if ( !summon( h ) ) /* it is spent all the same */
                tale.say( false, "Summon Boat failed!!!" );
        }
        else if ( spell == TOWN_GATE ) {
            if ( tires() )
                return false;
            int town = -1, least = 2 * SIZE;
            for ( int i = 0; i < _map->towns && !h.sails(); ++i )
                if ( const int far = std::abs( _map->town[i].x - h.x ) + std::abs( _map->town[i].y - h.y ); _townOwner[i] == static_cast<int8_t>( h.owner ) && far < least ) {
                    least = far;
                    town = i;
                }
            if ( town < 0 || heroAt( _map->town[town].x, _map->town[town].y ) >= 0 ) {
                tale.say( false, "%s  Town Gate Failed!!!", town < 0 ? "No available town." : "Nearest town occupied." );
                return false;
            }
            jump( h, _map->town[town].x, _map->town[town].y );
            h.cast( spell ); /* and then the guild may give it back */
            teach( chosen, town );
            return true;
        }
        h.cast( spell );
        return true;
    }
    bool World::doorOpen()
    {
        tale.say( false, "%s", "" );
        return chosen >= 0 && !_walking && _hero[chosen].timesOf( DIMENSION_DOOR ) && !tires();
    }
    bool World::door( const int x, const int y )
    {
        tale.say( false, "%s", "" );
        if ( chosen < 0 || !Map::in( x, y ) || _map->at( x, y ).second & BLOCKED || _map->at( x, y ).kind >= 128 || heroAt( x, y ) >= 0 || shipAt( x, y ) >= 0 )
            return false;
        Hero & h = _hero[chosen];
        h.cast( DIMENSION_DOOR );
        if ( ( _map->ground( x, y ) == WATERY ) != h.sails() )
            tale.say( false, "Dimension Door failed!!!" );
        else
            jump( h, x, y );
        return true;
    }

    /* ---- the windows ---- */
    namespace
    {
        constexpr int OPT_X = 159, OPT_Y = 40, OPT_W = 322, OPT_H = 236; /* the options */
        constexpr int SIDE = 144, SIDE_X = 480, SIDE_Y = 16; /* the panel on the right */
        constexpr int DOT = 6, WORLD_X = 24, WORLD_Y = 24, GROUNDS = 62, BIG = 12, STONE_H = 262;
        constexpr Box PANEL = { SIDE_X, SIDE_Y, SIDE_X + SIDE, SIDE_Y + SIDE }, LAND = { 16, 16, 464, 464 };
        constexpr int BLINK_MS[2] = { 375, 325 };

        void paste( const Canvas & c, const uint8_t * const px, const Box & b ) /* px is as large as the box */
        {
            const Box on = b.cut( c.box );
            for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, px + ( y - b.y0 ) * ( b.x1 - b.x0 ) + on.x0 - b.x0, on.x1 - on.x0 );
        }
    }

    bool Sorcery::open( const Agg & a, World & w, const Map & m, const View & v, const Way way, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        close();
        _agg = &a;
        _world = &w;
        _map = &m;
        _view = &v;
        _relic = -1;
        _screen = screen;
        _band = band;
        _bandSize = bandSize;
        _under = static_cast<uint8_t *>( bigAlloc( W * H ) );
        if ( !_under || !darkMake( a, _dark ) || !_font.load( a, "font.icn" ) || !_little.load( a, "smalfont.icn" ) ) {
            bigFree( _under );
            _under = nullptr;
            close();
            return false;
        }
        memcpy( _under, screen, W * H );
        if ( way == BOOK_FIRST )
            bookOpen();
        else if ( way == WORLD_FIRST )
            worldOpen( NO_SPELL );
        else if ( way == PUZZLE_FIRST )
            puzzleOpen();
        else if ( way == KINGDOM_FIRST )
            kingdomOpen();
        else if ( way == DIG_FIRST )
            dig();
        else if ( way == SEER_FIRST )
            seerOpen();
        else {
            _paper = pictureLoad( a, "apanel.bmp", OPT_W, OPT_H );
            if ( _paper && _buttons.load( a, "apanel.icn" ) )
                pane( OPTIONS );
        }
        if ( _pane == NO_PANE && !_message.isOpen() )
            close();
        return isOpen();
    }
    void Sorcery::close()
    {
        pane( NO_PANE );
        if ( _message.isOpen() ) {
            const Box b = _message.box();
            _message.close();
            part( b );
        }
        bigFree( _under );
        _under = nullptr;
        _font.drop();
        _little.drop();
        _agg = nullptr;
        _pressed = _hot = NONE;
        _held = false;
    }
    Box Sorcery::paneBox() const
    {
        return _pane == OPTIONS ? room( OPT_X, OPT_Y, OPT_W, OPT_H ) : _pane == BOOK ? _book.box() : _pane == WORLD || _pane == PUZZLES || _pane == KINGDOM ? Box{ 0, 0, W, H } : _pane == SEER ? Box{ 0, 0, W, STONE_H } : _pane == DOOR ? PANEL : Box{};
    }
    /* another one, or none: what the last one covered is back, and what it needed is gone */
    void Sorcery::pane( const Pane p )
    {
        const Box was = paneBox();
        if ( p != _pane && _pane != NO_PANE ) {
            const Pane last = _pane;
            _pane = NO_PANE;
            part( was );
            if ( last == BOOK )
                _book.close();
        }
        if ( p == NO_PANE ) {
            for ( Icn * const i : { &_buttons, &_trees, &_hills, &_towns, &_flags, &_balls, &_letters } )
                i->drop();
            bigFree( _paper );
            bigFree( _tiles );
            _paper = _tiles = nullptr;
            return;
        }
        _pane = p;
        part( paneBox() );
    }
    void Sorcery::tell( const Tale & t )
    {
        if ( _message.open( *_agg, t, Message::ON_MAP ) )
            part( _message.box() );
        _held = t.held;
    }
    void Sorcery::bookOpen()
    {
        pane( NO_PANE );
        if ( _world->chosen < 0 || !_world->hero( _world->chosen ).casts( false ) ) {
            Tale t;
            t.say( false, "No spells to cast." );
            tell( t );
        }
        else if ( _book.open( *_agg, _world->hero( _world->chosen ), Book::ONLY_TRAVELS ) )
            pane( BOOK );
    }

    /* ---- the picture of the world: six points for a cell ---- */
    bool Sorcery::shows( const int layer ) const
    {
        return _what == VIEW_ALL || _what == NO_SPELL || _what == layer;
    }
    bool Sorcery::known( const int x, const int y, const int layer ) const
    {
        return _what == VIEW_ALL || ( _what == layer && layer != NO_SPELL ) || !_view->scene.dark( x, y );
    }
    void Sorcery::worldOpen( const int spell )
    {
        pane( NO_PANE );
        _what = spell;
        _blink[0] = _blink[1] = true;
        const char * const paper = spell == VIEW_RESOURCES || spell == VIEW_MINES ? "legend.bmp" : spell == VIEW_ARTIFACTS ? "viewrtfx.bmp" : spell == VIEW_TOWNS ? "viewtwns.bmp" : spell == VIEW_HEROES ? "viewhros.bmp" : "viewwrld.bmp";
        Icn ground;
        _tiles = static_cast<uint8_t *>( bigAlloc( GROUNDS * DOT * DOT ) );
        _paper = pictureLoad( *_agg, paper, SIDE, SIDE );
        if ( !_tiles || !_paper || !ground.load( *_agg, "ground6.icn" ) || ground.count() < GROUNDS || !_trees.load( *_agg, "tree6.icn" ) || !_hills.load( *_agg, "mtn6.icn" ) || !_towns.load( *_agg, "town6.icn" )
             || !_flags.load( *_agg, "flag6.icn" ) || !_balls.load( *_agg, "spheres.icn" ) || !_letters.load( *_agg, "letters.icn" ) || !_buttons.load( *_agg, "legend.icn" ) ) {
            pane( NO_PANE );
            return;
        }
        memset( _tiles, 0, GROUNDS * DOT * DOT );
        for ( int i = 0; i < GROUNDS; ++i )
            h1::draw( { _tiles + i * DOT * DOT, DOT, { 0, 0, DOT, DOT } }, ground.frame( i ), 0, 0 );
        pane( WORLD );
    }
    void Sorcery::drawWorld( const Canvas & all ) const
    {
        const Box on = LAND.cut( all.box );
        if ( on.empty() )
            return;
        const Canvas c = { all.px + ( on.y0 - all.box.y0 ) * all.stride + on.x0 - all.box.x0, all.stride, on };
        for ( int y = on.y0; y < on.y1; ++y )
            memset( c.px + ( y - on.y0 ) * c.stride, 0, on.x1 - on.x0 );
        const auto cellX = []( const int x ) { return WORLD_X + x * DOT; };
        const auto cellY = []( const int y ) { return WORLD_Y + y * DOT; };
        const auto frame = [&c]( const Icn & i, const int n, const int x, const int y ) {
            if ( n >= 0 && n < i.count() )
                h1::draw( c, i.frame( n ), x, y );
        };
        const auto near = [&]( const int x, const int y ) { /* what stands there may reach so far */
            return cellX( x ) + 4 * DOT > on.x0 && cellX( x ) - 2 * DOT < on.x1 && cellY( y ) + 3 * DOT > on.y0 && cellY( y ) - 2 * DOT < on.y1;
        };
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                const Box b = room( cellX( x ), cellY( y ), DOT, DOT ).cut( on );
                if ( b.empty() || !known( x, y ) )
                    continue;
                const Cell & k = _map->at( x, y );
                const uint8_t * const tile = _tiles + std::min( k.ground / 4, GROUNDS - 1 ) * DOT * DOT;
                for ( int py = b.y0; py < b.y1; ++py )
                    for ( int px = b.x0; px < b.x1; ++px ) {
                        const int tx = px - cellX( x ), ty = py - cellY( y );
                        c.px[( py - on.y0 ) * c.stride + px - on.x0] = tile[( k.flags & FLIP_Y ? DOT - 1 - ty : ty ) * DOT + ( k.flags & FLIP_X ? DOT - 1 - tx : tx )];
                    }
            }
        for ( int y = 0; y < SIZE; ++y )
            for ( int x = 0; x < SIZE; ++x ) {
                if ( !near( x, y ) || !known( x, y ) )
                    continue;
                const Cell & k = _map->at( x, y );
                for ( const auto & [group, sprite] : { std::pair{ k.group1, k.sprite1 }, std::pair{ k.group2, k.sprite2 } } )
                    if ( sprite != NO_SPRITE && ( group % 16 == TREES || group % 16 == MOUNTAINS ) )
                        frame( group % 16 == TREES ? _trees : _hills, sprite, cellX( x ), cellY( y ) );
            }
        for ( int i = 0; i < _map->towns && shows( VIEW_TOWNS ); ++i ) {
            const Town & t = _map->town[i];
            if ( !near( t.x, t.y ) || !known( t.x, t.y, VIEW_TOWNS ) )
                continue;
            for ( int k = 0; k < 12; ++k )
                frame( _towns, ( t.side % ANY_SIDE * 2 + t.castle ) * 12 + k, cellX( t.x - 2 + k % 4 ), cellY( t.y - 2 + k / 4 ) );
            if ( const int owner = _world->ownerOf( t ); owner >= 0 )
                for ( const int dx : { -9, 3 } )
                    frame( _flags, owner, cellX( t.x ) + dx, cellY( t.y ) ); /* its picture is six points higher by itself */
        }
        /* column by column from below; in one cell the mine first */
        const auto ball = [&]( const int stuff, const int x, const int y ) {
            frame( _balls, 4, x, y );
            frame( _letters, stuff, x, y );
        };
        for ( int x = 0; x < SIZE; ++x )
            for ( int y = SIZE - 1; y >= 0; --y ) {
                if ( !near( x, y ) )
                    continue;
                const Cell & k = _map->at( x, y );
                if ( _what == VIEW_RESOURCES && k.kind == A_RESOURCE )
                    ball( std::clamp( k.sprite1 - PILE, 0, STUFFS - 1 ), cellX( x ) - 3, cellY( y ) );
                if ( _what == VIEW_MINES || _what == VIEW_ALL )
                    for ( int i = 0; i < _map->mines; ++i )
                        if ( const Mine & m = _map->mine[i]; m.x == x && m.y == y && m.kind < STUFFS )
                            ball( m.kind, cellX( x ), cellY( y ) );
                if ( const int who = shows( VIEW_HEROES ) ? _world->heroAt( x, y ) : -1; who >= 0 && who != _world->chosen && known( x, y, VIEW_HEROES ) )
                    frame( _flags, _world->hero( who ).owner, cellX( x ), cellY( y ) );
            }
        if ( _blink[1] && shows( VIEW_ARTIFACTS ) )
            for ( int y = 0; y < SIZE; ++y )
                for ( int x = 0; x < SIZE; ++x )
                    if ( _map->at( x, y ).kind == AN_ARTIFACT && near( x, y ) && known( x, y, VIEW_ARTIFACTS ) )
                        frame( _flags, 6, cellX( x ), cellY( y ) );
        if ( _blink[0] && _world->chosen >= 0 )
            frame( _flags, 5, cellX( _world->hero( _world->chosen ).x ), cellY( _world->hero( _world->chosen ).y ) );
    }
    /* ---- what the obelisks have told: the place in the ground under wooden pieces ---- */
    void Sorcery::puzzleOpen()
    {
        pane( NO_PANE );
        _paper = pictureLoad( *_agg, "viewpuzl.bmp", SIDE, SIDE );
        if ( !_paper || !_buttons.load( *_agg, "swapbtn.icn" ) || !_balls.load( *_agg, "puzzle.icn" ) || _balls.count() < World::PUZZLE ) {
            pane( NO_PANE );
            return;
        }
        /* the place is not quite in the middle */
        const int cell = _world->buried() >= 0 ? _world->buried() : SIZE / 2 * SIZE + SIZE / 2, x = cell / SIZE, y = cell % SIZE;
        const int dx = ( x + y ) % 3 - 1;
        int dy = ( 2 * x + 5 * y ) % 3 - 1;
        if ( ( x + y ) % 3 != 1 && ( x + y ) % 2 )
            dy += ( dy > 0 ) - ( dy < 0 );
        _cornerX = std::clamp( ( x - 7 + dx ) * TILE + 16, 0, WHOLE - ( LAND.x1 - LAND.x0 ) );
        _cornerY = std::clamp( ( y - 7 + dy ) * TILE + 16, 0, WHOLE - ( LAND.y1 - LAND.y0 ) );
        _world->puzzle( _world->me, _piece );
        _barer = _world->piecesOf( _world->me );
        _bare = _world->puzzled >= 0 ? _world->puzzled : _barer;
        _world->puzzled = -1;
        _fade = 0;
        _since = 0;
        pane( PUZZLES );
    }
    void Sorcery::drawPuzzle( const Canvas & all ) const
    {
        const auto grain = []( const int x, const int y ) { /* when a point goes, 0 to 255 */
            uint32_t v = static_cast<uint32_t>( x ) * 73856093u ^ static_cast<uint32_t>( y ) * 19349663u;
            v = ( v ^ v >> 15 ) * 2246822519u;
            return static_cast<int>( ( ( v ^ v >> 13 ) * 3266489917u ) >> 24 );
        };
        const Box on = LAND.cut( all.box );
        if ( on.empty() )
            return;
        uint8_t * const to = all.px + ( on.y0 - all.box.y0 ) * all.stride + on.x0 - all.box.x0;
        const int dx = _cornerX - LAND.x0, dy = _cornerY - LAND.y0;
        _view->land( { to, all.stride, { on.x0 + dx, on.y0 + dy, on.x1 + dx, on.y1 + dy } }, _world->buried() );
        for ( int i = _fade < 256 ? _bare : _barer; i < World::PUZZLE; ++i ) {
            const Frame f = _balls.frame( _piece[i] );
            if ( i >= _barer ) {
                h1::draw( { to, all.stride, on }, f, 0, 0 );
                continue;
            }
            const Box b = room( f.x, f.y, f.w, f.h ).cut( on ); /* it goes point by point */
            for ( int y = b.y0; y < b.y1 && b.x0 < b.x1; ++y ) {
                uint8_t * const row = to + ( y - on.y0 ) * all.stride + b.x0 - on.x0;
                uint8_t was[128];
                const int w = std::min( b.x1 - b.x0, 128 );
                memcpy( was, row, w );
                h1::draw( { row, all.stride, { b.x0, y, b.x0 + w, y + 1 } }, f, 0, 0 );
                for ( int k = 0; k < w; ++k )
                    if ( grain( b.x0 + k, y ) < _fade )
                        row[k] = was[k];
            }
        }
    }

    /* ---- the summary of the kingdom ---- */
    namespace
    {
        constexpr int BANNER = 96;
    }
    void Sorcery::kingdomOpen()
    {
        pane( NO_PANE );
        char name[16];
        snprintf( name, sizeof name, "overban%d.bmp", _world->me );
        _paper = pictureLoad( *_agg, "overmain.bmp", W - BANNER, H );
        _tiles = pictureLoad( *_agg, name, BANNER, H );
        if ( _paper && _tiles && _buttons.load( *_agg, "overview.icn" ) && _buttons.count() >= 24 && _balls.load( *_agg, "resource.icn" ) && _balls.count() >= STUFFS )
            pane( KINGDOM );
        else
            pane( NO_PANE );
    }
    void Sorcery::drawKingdom( const Canvas & c ) const
    {
        const World & w = *_world;
        char s[64];
        const auto big = [&]( const int x, const int y, const char * const text ) { _font.middle( c, x, y + BIG, text ); }; /* the middle, the upper edge */
        const auto small = [&]( const int x, const int y, const char * const text ) { _little.middle( c, x, y + 8, text ); };
        const auto count = [&]( const int x, const int y, const int n ) {
            snprintf( s, sizeof s, "%d", n );
            big( x, y, s );
        };
        const auto picture = [&]( const int n, const int x, const int y ) { h1::draw( c, _buttons.frame( n ), x, y ); };
        paste( c, _tiles + 6, { 0, 0, BANNER, H } );
        paste( c, _paper + 6, { BANNER, 0, W, H } );
        static const struct
        {
            const char * name;
            int y;
        } ROW[5] = { { "Heroes", 32 }, { "Castles", 113 }, { "Towns", 201 }, { "Mines", 289 }, { "Treasury", 379 } };
        for ( const auto & r : ROW )
            big( BANNER / 2, r.y, r.name );
        snprintf( s, sizeof s, "Kingdom Overview      Month %d, Week %d, Day %d", ( w.day - 1 ) / 28 + 1, ( w.day - 1 ) / 7 % 4 + 1, ( w.day - 1 ) % 7 + 1 );
        big( BANNER + ( W - BANNER ) / 2, 7, s );

        /* of each side how many, in the original's order */
        static const uint8_t SIDES[ANY_SIDE] = { KNIGHT, BARBARIAN, SORCERESS, WARLOCK }, CASTLES[ANY_SIDE] = { 4, 6, 5, 7 };
        int at[3] = {};
        for ( int i = 0; i < ANY_SIDE; ++i ) {
            int n[3] = {};
            for ( int k = 0; k < w.heroes(); ++k )
                n[0] += w.hero( k ).owner == w.me && w.hero( k ).side == SIDES[i];
            for ( int k = 0; k < _map->towns; ++k )
                if ( w.ownerOf( _map->town[k] ) == w.me && _map->town[k].side == SIDES[i] )
                    ++n[_map->town[k].castle ? 1 : 2];
            if ( n[0] ) {
                const int x = 121 + at[0]++ * 136, y = 32;
                picture( i, x, y );
                picture( 15, x + 49, y + 35 );
                count( x + 48 + 16, y + 45, n[0] );
            }
            for ( int k = 1; k < 3; ++k )
                if ( n[k] ) {
                    const int x = 100 + at[k]++ * 136, y = ROW[k].y;
                    picture( CASTLES[i] + ( k - 1 ) * 4, x, y );
                    count( x + 66, y + 60, n[k] );
                }
        }
        for ( int stuff = 0, column = 0; stuff < STUFFS; ++stuff ) {
            int n = 0;
            for ( int k = 0; k < _map->mines; ++k )
                n += _map->mine[k].kind == stuff && w.mineOwner( k ) == w.me;
            if ( !n )
                continue;
            static const uint8_t MINE[STUFFS] = { 12, 13, 16, 17, 18, 19, 20 }; /* those from 16 on lie before the cave */
            const int x = 100 + column++ * 77, y = ROW[3].y;
            if ( MINE[stuff] >= 16 )
                picture( 14, x, y );
            picture( MINE[stuff], x, y );
            count( x + 36, 355, n );
        }
        for ( int i = 0; i < STUFFS; ++i ) {
            const Box b = i == GOLD ? room( 532, 386, 82, 25 ) : room( 124 + 68 * i, 379, 40, 32 );
            const Frame f = _balls.frame( i );
            h1::draw( c, f, b.x0 + ( b.x1 - b.x0 - f.w ) / 2 - f.x, b.y0 + ( b.y1 - b.y0 - f.h ) / 2 - f.y );
            snprintf( s, sizeof s, "%ld", static_cast<long>( w.kingdom( w.me ).funds[i] ) );
            small( ( b.x0 + b.x1 ) / 2, 411, s );
        }
        int32_t gain[STUFFS];
        w.incomeOf( w.me, gain );
        picture( 23, 255, 430 );
        small( 355, 434, "Total Gold Per Day:" );
        count( 355, 450, static_cast<int>( gain[GOLD] ) );
        const Box b = boxOf( EXIT );
        picture( 21 + ( _hot == EXIT ), b.x0, b.y0 );
    }

    /* ---- what the seer sees ---- */
    void Sorcery::seerOpen()
    {
        _world->advised = false;
        pane( NO_PANE );
        _paper = pictureLoad( *_agg, "stonebak.bmp", W, STONE_H );
        const bool ok = _paper && _flags.load( *_agg, "flag32.icn" ) && _letters.load( *_agg, "system.icn" ) && _buttons.load( *_agg, "swapbtn.icn" );
        pane( ok ? SEER : NO_PANE );
    }

    /* ---- he digs where he stands ---- */
    void Sorcery::dig()
    {
        pane( NO_PANE );
        _world->dig();
        _relic = _world->setup.mission == THE_EYE ? -1 : _world->unearthed;
        if ( *_world->tale.text )
            tell( _world->tale );
    }

    void Sorcery::step( const uint32_t ms )
    {
        constexpr uint32_t FADES = 3000;
        if ( _pane == PUZZLES && _bare < _barer && _fade < 256 && !_message.isOpen() ) {
            _since = _since ? _since : ms;
            if ( const int now = static_cast<int>( std::min<uint32_t>( ( ms - _since ) * 256 / FADES, 256 ) ); now >= _fade + 10 || now == 256 ) {
                _fade = now;
                for ( int i = _bare; i < _barer; ++i ) {
                    const Frame f = _balls.frame( _piece[i] );
                    part( room( f.x, f.y, f.w, f.h ) );
                }
            }
        }
        for ( int i = 0; i < 2 && _pane == WORLD; ++i ) {
            const bool on = ms / static_cast<uint32_t>( BLINK_MS[i] ) & 1;
            if ( on == _blink[i] )
                continue;
            _blink[i] = on;
            const auto dot = [this]( const int x, const int y ) { part( room( WORLD_X + x * DOT, WORLD_Y + y * DOT, DOT, DOT ) ); };
            if ( !i && _world->chosen >= 0 )
                dot( _world->hero( _world->chosen ).x, _world->hero( _world->chosen ).y );
            for ( int k = 0; k < SIZE * SIZE && i && shows( VIEW_ARTIFACTS ); ++k )
                if ( _map->at( k / SIZE, k % SIZE ).kind == AN_ARTIFACT && known( k / SIZE, k % SIZE, VIEW_ARTIFACTS ) )
                    dot( k / SIZE, k % SIZE );
        }
    }

    /* ---- the picture ---- */
    void Sorcery::part( Box b )
    {
        b = b.cut( { 0, 0, W, H } );
        if ( b.empty() || !_under )
            return;
        const int w = b.x1 - b.x0, most = _bandSize / w;
        for ( int y = b.y0; y < b.y1; y += most ) {
            const Canvas c = { _band, w, { b.x0, y, b.x1, std::min( y + most, b.y1 ) } };
            draw( c );
            for ( int i = y; i < c.box.y1; ++i )
                memcpy( _screen + i * W + b.x0, _band + ( i - y ) * w, w );
        }
    }
    void Sorcery::all()
    {
        if ( _pane == DOOR )
            part( PANEL );
        else
            part( { 0, 0, W, H } );
    }
    void Sorcery::draw( const Canvas & c ) const
    {
        paste( c, _under, { 0, 0, W, H } );
        if ( _pane == OPTIONS ) {
            paste( c, _paper + 6, paneBox() );
            static const uint8_t FRAME[5] = { 0, 2, 4, 6, 8 };
            for ( int i = SEE_WORLD; i <= ENOUGH; ++i ) {
                const Box b = boxOf( i );
                h1::draw( c, _buttons.frame( FRAME[i - SEE_WORLD] + ( _hot == i ) ), b.x0, b.y0 );
                if ( i == DIG && _world->chosen < 0 )
                    darken( c, b, _dark );
            }
        }
        else if ( _pane == BOOK )
            _book.draw( c, _dark, _little );
        else if ( _pane == WORLD || _pane == DOOR ) {
            if ( _pane == WORLD )
                drawWorld( c );
            paste( c, _paper + 6, PANEL );
            const Box b = boxOf( EXIT );
            h1::draw( c, _buttons.frame( _hot == EXIT ), b.x0, b.y0 );
            if ( _pane == DOOR )
                _font.block( &c, SIDE_X + SIDE / 2, 32 + BIG, SIDE, 16, "Dimension Door:\nSelect Destination" );
        }
        else if ( _pane == PUZZLES ) {
            drawPuzzle( c );
            paste( c, _paper + 6, PANEL );
            const Box b = boxOf( EXIT );
            h1::draw( c, _buttons.frame( _hot == EXIT ), b.x0, b.y0 );
        }
        else if ( _pane == KINGDOM )
            drawKingdom( c );
        else if ( _pane == SEER ) {
            paste( c, _paper + 6, paneBox() );
            drawStandings( c, *_world, _font, _flags, World::STANDINGS );
            drawMirror( c, _letters.frame( 0 ), 278, 239 );
            h1::draw( c, _letters.frame( 0 ), 279, 239 );
            _font.middle( c, 279, 240 + BIG, "Shrine - Player Rankings" );
            const Box b = boxOf( EXIT );
            h1::draw( c, _buttons.frame( _hot == EXIT ), b.x0, b.y0 );
        }
        if ( _message.isOpen() )
            _message.draw( c );
    }

    /* ---- the mouse ---- */
    Box Sorcery::boxOf( const int i ) const
    {
        if ( i == OKAY )
            return _message.isOpen() && !_held ? _message.buttonBox( 0 ) : Box{};
        if ( i >= PAGES )
            return i < ITEMS ? _book.boxOf( i - PAGES ) : Box{};
        switch ( i ) {
        case SEE_WORLD:
        case PUZZLE:
        case CAST:
        case DIG:
            return room( OPT_X + ( i - SEE_WORLD ) % 2 * 133 + 46, OPT_Y + 31 + ( i - SEE_WORLD ) / 2 * 76, 96, 56 );
        case ENOUGH:
            return room( OPT_X + 112, OPT_Y + 184, 96, 25 );
        case EXIT:
            return _pane == DOOR ? room( 512, 119, 80, 25 ) : _pane == PUZZLES ? room( 512, 123, 80, 25 ) : _pane == KINGDOM ? room( 552, 450, 80, 25 ) : _pane == SEER ? room( 550, 236, 80, 25 ) : room( 513, 130, 80, 25 );
        default:
            return {};
        }
    }
    int Sorcery::at( const int x, const int y ) const
    {
        int from = OKAY, to = OKAY;
        if ( !_message.isOpen() )
            from = _pane == OPTIONS ? SEE_WORLD : _pane == BOOK ? PAGES : EXIT, to = _pane == OPTIONS ? ENOUGH : _pane == BOOK ? ITEMS - 1 : EXIT;
        for ( int i = from; i <= to; ++i )
            if ( inside( boxOf( i ), x, y ) )
                return i;
        return NONE;
    }
    bool Sorcery::act( const int i, const bool right )
    {
        Tale t;
        t.say( false, "%s", "" );
        if ( right ) {
            static const char * const HELP[5] = { "View the entire world.", "View the obelisk puzzle.", "Cast an adventure spell.", "Dig for the Ultimate Artifact.", "Exit this menu without doing anything." };
            const int spell = spellAt( i );
            const char * const text = i >= SEE_WORLD && i <= ENOUGH ? HELP[i - SEE_WORLD] : spell >= 0 ? SPELL[spell].about : i >= PAGES ? Book::nameOf( i - PAGES ) : nullptr;
            if ( !text )
                return true;
            t.say( false, "%s", text );
            t.held = true;
            if ( spell >= 0 )
                t.show( Tale::SPELL, spell );
            tell( t );
            return true;
        }
        if ( i == OKAY && _relic >= 0 ) { /* what he has dug up */
            const Box b = _message.box();
            _message.close();
            part( b );
            t.say( false, "%s", RELIC[_relic].about );
            t.show( Tale::RELIC, _relic );
            _relic = -1;
            tell( t );
            return true;
        }
        if ( i == OKAY ) { /* it is the last thing always */
            close();
            return false;
        }
        if ( i == ENOUGH || i == EXIT || i == PAGES + Book::EXIT ) {
            close();
            return false;
        }
        if ( i == SEE_WORLD )
            worldOpen( NO_SPELL );
        else if ( i == CAST )
            bookOpen();
        else if ( i == PUZZLE )
            puzzleOpen();
        else if ( i == DIG )
            dig();
        else if ( const int spell = spellAt( i ); spell >= 0 ) {
            pane( NO_PANE );
            if ( spell == DIMENSION_DOOR ) {
                if ( _world->doorOpen() ) {
                    _paper = pictureLoad( *_agg, "woodgrai.bmp", SIDE, SIDE );
                    if ( _paper && _buttons.load( *_agg, "legend.icn" ) )
                        pane( DOOR );
                }
            }
            else if ( _world->cast( spell ) && ( spell == VIEW_ALL || spell == VIEW_RESOURCES || spell == VIEW_MINES || spell == VIEW_ARTIFACTS || spell == VIEW_TOWNS || spell == VIEW_HEROES ) )
                worldOpen( spell );
            if ( *_world->tale.text )
                tell( _world->tale );
        }
        else if ( i >= PAGES ) {
            _book.turn( i - PAGES );
            part( _book.box() );
        }
        if ( _pane == NO_PANE && !_message.isOpen() ) {
            close();
            return false;
        }
        return true;
    }
    bool Sorcery::door( const int x, const int y )
    {
        if ( _pane != DOOR || !_world->door( x, y ) )
            return true;
        if ( !*_world->tale.text ) {
            close();
            return false;
        }
        pane( NO_PANE );
        memcpy( _under, _screen, W * H ); /* the map has moved on */
        tell( _world->tale );
        return true;
    }
    bool Sorcery::mouse( const int x, const int y, const bool click, const bool held, const bool ask, const bool asks )
    {
        if ( _held ) {
            if ( !asks ) {
                const Box b = _message.box();
                _message.close();
                _held = false;
                part( b );
            }
            return true;
        }
        const int i = at( x, y );
        if ( click )
            _pressed = i;
        if ( const int hot = held && i == _pressed ? i : static_cast<int>( NONE ); hot != _hot ) {
            const int was = _hot;
            _hot = hot;
            _message.pressed = hot == OKAY ? 0 : -1;
            for ( const int k : { was, hot } )
                if ( k > NONE && k < PAGES )
                    part( boxOf( k ) );
        }
        const int done = _pressed;
        if ( done != NONE && !held ) {
            _pressed = NONE;
            if ( done == i )
                return act( i, false );
        }
        else if ( ask && !held && ( _pane == DOOR || _pane == KINGDOM || _pane == SEER ) && !_message.isOpen() )
            return act( EXIT, false );
        else if ( ask && !held && i != NONE && i != OKAY )
            return act( i, true );
        return true;
    }
    bool Sorcery::key( const uint8_t k )
    {
        if ( _held )
            return true;
        const bool enough = k == Papers::ESC || k == Papers::ENTER;
        int i = NONE;
        if ( _message.isOpen() )
            i = enough || k == ' ' ? OKAY : NONE;
        else if ( _pane == OPTIONS )
            i = enough ? ENOUGH : k == 'M' ? SEE_WORLD : k == 'C' ? CAST : k == 'P' ? PUZZLE : k == 'D' ? DIG : NONE;
        else if ( _pane == BOOK )
            i = enough ? PAGES + Book::EXIT : k == Papers::EARLIER ? PAGES + Book::BEFORE : k == Papers::LATER ? PAGES + Book::NEXT : NONE;
        else
            i = enough ? EXIT : NONE;
        return i == NONE || act( i, false );
    }
}
