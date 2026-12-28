/*
 * pico-heroes - see h4.h: what stands around the map. It is the game's own panel for 800 x 600 at 4/5 of its size, which is the whole
 * screen; where things are is told by its layers. What changes is a list of items that is made anew and compared with the one before.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace h4
{
    namespace
    {
        constexpr int NUM = 4, DEN = 5;
        const char *const FRAME = "layers.adventure.0800", *const RINGS = "layers.control.army_rings", *const SLOTS_ = "layers.icons.creature_rings", *const TOWNS_ = "layers.town.small_list",
                          *const DAY = "layers.adventure.day_scroll", *const BAR = "layers.control.vertical_scroll", *const END = "layers.button.end_turn", *const SYSTEM = "layers.button.system_menu",
                          *const GAME_ = "layers.button.game_menu", *const SPELL = "layers.button.spell", *const UNDER = "layers.button.underground", *const OVER = "layers.button.surface",
                          *const CREATURES = "layers.icons.creatures.52";
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        /* what stays in the memory; those of the frame are drawn always, in this order */
        struct Fixed
        {
            const char *group, *name;
        };
        constexpr int FRAMES = 18;
        const Fixed FIXED[] = { { FRAME, "right" }, { FRAME, "right_border" }, { FRAME, "left" }, { FRAME, "left_border" }, { FRAME, "top" }, { FRAME, "top_border" }, { FRAME, "bottom" }, { FRAME, "bottom_border" },
                                { FRAME, "resources_background" }, { FRAME, "gold_background" }, { FRAME, "gold" }, { FRAME, "wood" }, { FRAME, "ore" }, { FRAME, "crystal" }, { FRAME, "sulfur" }, { FRAME, "mercury" },
                                { FRAME, "gems" }, { DAY, "background" },
                                { DAY, "right" }, { RINGS, "army_frame" }, { RINGS, "army_frame_highlight" }, { RINGS, "empty_background" }, { RINGS, "move_bar" }, { RINGS, "mana_bar" },
                                { TOWNS_, "frame" }, { TOWNS_, "highlighted" }, { BAR, "background" }, { BAR, "thumb" }, { BAR, "up_released" }, { BAR, "down_released" }, { SLOTS_, "inset" } };
        constexpr uint16_t WHITE = 0xFFFF, INK = 0x0020, GREY = 0x8410;

        uint32_t hashed( const char * const s, const uint32_t from = 2166136261u )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ), from );
        }
        int to( const int v ) /* from the game's 800 x 600 */
        {
            return v * NUM / DEN;
        }
        Box to( const Box & b )
        {
            return { to( b.x0 ), to( b.y0 ), to( b.x1 ), to( b.y1 ) };
        }
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }
        /* in 800 x 600 */
        constexpr Box MINI_AT{ 552, 25, 700, 172 }, ARMIES_AT{ 538, 183, 622, 424 }, TOWNS_AT{ 623, 197, 761, 428 }, SLOTS_AT{ 522, 414, 757, 540 }, DAY_AT{ 515, 553, 715, 601 }, END_AT{ 726, 502, 794, 592 },
            LEVEL_AT{ 739, 101, 782, 134 }, SPELL_AT{ 739, 138, 784, 180 }, SYSTEM_AT{ 740, 21, 782, 58 }, GAME_AT{ 741, 60, 784, 100 };
        constexpr int ARMY_BY = 77, TOWN_BY = 72, BAR_A = 502, BAR_T = 752, BAR_Y = 183, BAR_T_Y = 201, BAR_END = 415;
        constexpr int FULL = 1500;
    }

    const Box Panel::WINDOW[WINDOWS] = { { 16, 16, 390, 415 }, { 16, 415, 71, 464 } };

    bool Panel::prepare( Pack & p )
    {
        bool ok = true;
        const auto group = [&]( const char * const name ) {
            Head * const h = p.group( name, NUM, DEN );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        };
        for ( const char * const g : { FRAME, RINGS, SLOTS_, TOWNS_, DAY, BAR, END, SYSTEM, GAME_, SPELL, UNDER, OVER, CREATURES, "layers.icons.creatures.52", "layers.icons.creatures.82" } )
            group( g );
        for ( const char * const s : SCHOOL ) {
            char name[48];
            for ( const int size : { 52, 82 } ) { /* the large ones for other windows: with a map there may be no memory to unpack them */
                snprintf( name, sizeof name, "layers.icons.hero.%s.%d", s, size );
                group( name );
            }
            snprintf( name, sizeof name, "layers.town.%s.adventure", s );
            group( name );
        }
        return p.sync() && ok;
    }

    bool Panel::open( Pack & p, const Map & m, const View & v, const World & w )
    {
        close();
        _pack = &p;
        _map = &m;
        _view = &v;
        _world = &w;
        static_assert( std::size( FIXED ) <= STATICS );
        const Box small_ = to( MINI_AT );
        const uint32_t cells = m.cells() * m.levels;
        _static = static_cast<Part *>( bigAlloc( STATICS * sizeof( Part ) ) );
        _picture = static_cast<Picture *>( bigAlloc( PICTURES * sizeof( Picture ) ) );
        _item = static_cast<Item *>( bigAlloc( ITEMS * sizeof( Item ) ) );
        _was = static_cast<Item *>( bigAlloc( ITEMS * sizeof( Item ) ) );
        _small = static_cast<uint16_t *>( bigAlloc( ( small_.x1 - small_.x0 ) * ( small_.y1 - small_.y0 ) * 2 ) );
        _cell = static_cast<uint8_t *>( bigAlloc( cells + 1 ) );
        if ( _static )
            memset( static_cast<void *>( _static ), 0, STATICS * sizeof( Part ) );
        if ( _picture )
            memset( static_cast<void *>( _picture ), 0, PICTURES * sizeof( Picture ) );
        if ( !_static || !_picture || !_item || !_was || !_small || !_cell ) {
            close();
            lastError = "no memory for the panel";
            return false;
        }
        const char * now = nullptr;
        Head * h = nullptr;
        bool ok = true;
        for ( const Fixed & f : FIXED ) {
            if ( f.group != now ) {
                bigFree( h );
                h = p.group( now = f.group, NUM, DEN );
            }
            _name[_statics] = hashed( f.name, hashed( f.group ) );
            ok = ok && h && partRead( p, _static[_statics++], h, hashed( f.name ) );
        }
        bigFree( h );
        ok = ok && _font.open( p.store(), "font.prose_antique.10" ) && _large.open( p.store(), "font.prose_antique.12" );
        if ( !ok ) {
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
        for ( int i = 0; i < GROUNDS; ++i )
            _ground[i] = v.meanOf( i );
        /* a player's colour is what is brightest in the flag */
        for ( int i = 0; i <= PLAYERS; ++i ) {
            const Head * const flag = i < PLAYERS ? w.flag( i ) : nullptr;
            int best = -1;
            _colour[i] = GREY;
            for ( int k = 0; flag && k < 16; ++k ) {
                const int c = flag->tint.colour[k], r = c >> 11, g = c >> 6 & 31, b = c & 31;
                const int is = ( std::max( { r, g, b } ) - std::min( { r, g, b } ) ) * 4 + std::max( { r, g, b } );
                if ( flag->tint.weight[k] && is > best )
                    best = is, _colour[i] = static_cast<uint16_t>( c );
            }
        }
        /* the date as the game puts it */
        snprintf( _date, sizeof _date, "Day %%day of Week %%week\nMonth %%month" );
        for ( Table t( p.store(), "strings.text" ); t.row(); )
            if ( t.cell( 0 ).is( "date.adventure_frame" ) ) {
                snprintf( _date, sizeof _date, "%.*s", static_cast<int>( t.cell( 1 ).n ), t.cell( 1 ).s );
                break;
            }
        return true;
    }
    void Panel::close()
    {
        for ( int i = 0; _static && i < STATICS; ++i )
            bigFree( _static[i].data );
        for ( int i = 0; _picture && i < PICTURES; ++i )
            bigFree( _picture[i].part.data );
        for ( void * const p : { static_cast<void *>( _static ), static_cast<void *>( _picture ), static_cast<void *>( _item ), static_cast<void *>( _was ), static_cast<void *>( _small ), static_cast<void *>( _cell ) } )
            bigFree( p );
        _static = nullptr;
        _picture = nullptr;
        _item = _was = nullptr;
        _small = nullptr;
        _cell = nullptr;
        _pack = nullptr;
        _statics = _items = _wases = _marks = _firstArmy = _firstTown = _armies = _towns = 0;
        _level = -1;
        _seen = _owned = 0;
        _over = {};
        _font.close();
        _large.close();
    }

    /* every fifth pixel of what is always there, a few of what comes and goes */
    void Panel::count( uint16_t * const canvas ) const
    {
        const auto add = []( const uint16_t v, const uint32_t n ) {
            if ( v )
                h3::paletteCount( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3, n );
        };
        for ( int i = 0; i < _statics; ++i ) {
            const Part & p = _static[i];
            const Box b = p.ref.box();
            for ( int y = b.y0; p.data && y < b.y1; y += CANVAS / 320 ) {
                const Canvas c{ canvas, b.x0, y, std::min( b.x1 - b.x0, 320 ), std::min( CANVAS / 320, b.y1 - y ) };
                memset( canvas, 0, c.w * c.h * sizeof *canvas );
                skinDraw( c, c.box(), p.ref, p.data, true, 0, 0 );
                for ( int k = 0; k < c.w * c.h; k += 5 )
                    add( canvas[k], 3 );
            }
        }
        const auto group = [&]( const char * const name, const int by ) {
            Head * const h = _pack->group( name, NUM, DEN );
            for ( int i = 0; h && i < h->refs; i += by ) {
                Part p;
                const Ref & r = h->ref()[i];
                if ( partRead( *_pack, p, h, r.name ) && p.data ) {
                    const Canvas c{ canvas, r.x0, r.y0, std::min( r.x1 - r.x0, 80 ), std::min( r.y1 - r.y0, 80 ) };
                    memset( canvas, 0, c.w * c.h * sizeof *canvas );
                    skinDraw( c, c.box(), p.ref, p.data, true, 0, 0 );
                    for ( int k = 0; k < c.w * c.h; k += 7 )
                        add( canvas[k], 2 );
                }
                bigFree( p.data );
            }
            bigFree( h );
            h3::alive();
        };
        group( SLOTS_, 3 );
        group( CREATURES, 6 );
        group( END, 1 );
        for ( const char * const s : SCHOOL ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", s );
            group( name, 9 );
        }
        for ( const uint16_t c : _colour )
            add( c, 60 );
        for ( const uint16_t c : _ground )
            add( c, 60 );
    }

    const Part & Panel::fixed( const char * const name ) const
    {
        static const Part none = {};
        for ( int i = 0; i < _statics; ++i )
            if ( FIXED[i].name == name || !strcmp( FIXED[i].name, name ) )
                if ( i >= FRAMES )
                    return _static[i];
        return none;
    }

    /* read when it is wanted first; what nobody wants any more makes room */
    const Part * Panel::picture( const char * const group, const uint32_t name, const bool grey )
    {
        const uint32_t id = hashed( group ) ^ name * 31u ^ ( grey ? 1u << 31 : 0 );
        Picture * free = nullptr;
        for ( int i = 0; i < PICTURES; ++i ) {
            Picture & p = _picture[i];
            if ( p.id == id ) {
                p.used = true;
                return &p.part;
            }
            if ( !p.used && ( !free || ( free->id && !p.id ) ) )
                free = &p;
        }
        if ( !free )
            return nullptr;
        bigFree( free->part.data );
        *free = {};
        Head * const h = _pack->group( group, NUM, DEN );
        const bool ok = h && partRead( *_pack, free->part, h, name );
        bigFree( h );
        if ( !ok )
            return nullptr;
        if ( grey )
            partGrey( free->part );
        free->id = id;
        free->used = true;
        return &free->part;
    }

    /* ---- the items ---- */
    Panel::Item * Panel::add( const Kind k, const Box & clip )
    {
        if ( _items == ITEMS )
            return nullptr;
        Item & i = _item[_items++];
        i.kind = k;
        i.clip = clip;
        return &i;
    }
    void Panel::put( const Part * const p, const uint32_t id, const int x, const int y, const Box & clip )
    {
        if ( !p || !p->data )
            return;
        if ( Item * const i = add( PART, p->ref.box().moved( x, y ).cut( clip ) ) ) {
            i->part = p;
            i->id = id;
            i->x = static_cast<int16_t>( x );
            i->y = static_cast<int16_t>( y );
        }
    }
    void Panel::put( const Part * const p, const uint32_t id, const int x, const int y )
    {
        put( p, id, x, y, { 0, 0, SHOW_W, SHOW_H } );
    }
    void Panel::words( const Box & at, const char * const s, const uint16_t colour, const Font & f )
    {
        const int w = f.width( s ), x = std::max( at.x0, ( at.x0 + at.x1 - w ) / 2 ), y = ( at.y0 + at.y1 - f.height() ) / 2;
        if ( Item * const i = add( WORDS, Box{ x, y - 1, x + w + 2, y + f.height() + 2 }.cut( { 0, 0, SHOW_W, SHOW_H } ) ) ) {
            i->x = static_cast<int16_t>( x );
            i->y = static_cast<int16_t>( y );
            i->colour = colour;
            i->id = &f == &_large;
            snprintf( i->s, sizeof i->s, "%s", s );
        }
    }
    void Panel::mark( const Box & b )
    {
        if ( b.empty() )
            return;
        for ( int i = 0; i < _marks; ++i ) /* those that overlap become one */
            if ( !_mark[i].cut( b ).empty() ) {
                _mark[i] = _mark[i].with( b );
                return;
            }
        if ( _marks < DIRTY )
            _mark[_marks++] = b;
        else
            _mark[DIRTY - 1] = _mark[DIRTY - 1].with( b );
    }
    bool Panel::dirty( Box & b )
    {
        if ( !_marks )
            return false;
        b = _mark[--_marks];
        return true;
    }

    /* ---- the small map: the whole picture of the map in a square ---- */
    void Panel::owners()
    {
        const Map & m = *_map;
        _owned = _world->owns;
        memset( _cell, 0, m.cells() * m.levels );
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c )
                    if ( const int i = m.index( r, c ); i >= 0 && _world->ways().blocked( { static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( l ), false } ) )
                        _cell[m.cells() * l + i] = 128;
        for ( uint32_t k = 0; k < m.things; ++k ) {
            const Thing & t = m.thing[k];
            const Head * const h = t.kind < GONE ? _view->headOf( t ) : nullptr;
            if ( !h || !( h->flagged || t.kind == A_TOWN || t.kind == ANY_TOWN ) )
                continue;
            for ( int r = 0; r < h->rows; ++r )
                for ( int c = 0; c < h->columns; ++c )
                    if ( const int i = m.index( t.row + r, t.column + c ); i >= 0 )
                        _cell[m.cells() * t.level + i] = static_cast<uint8_t>( 1 + std::min<int>( t.owner, PLAYERS ) );
        }
    }
    uint16_t Panel::colourAt( const int x, const int y, const int level ) const
    {
        const Map & m = *_map;
        const int u = x - m.size * 16, v = ( y + m.size * 8 ) * 2; /* column - row, row + column: by 32 */
        const int row = ( v - u ) >> 6, column = ( u + v ) >> 6, i = m.index( row, column );
        if ( i < 0 || _world->fog().at( row, column, level ) == Fog::DARK )
            return 0;
        const uint8_t is = _cell[m.cells() * level + i];
        if ( is & 127 )
            return _colour[( is & 127 ) - 1];
        const Cell & c = *m.cell( row, column, level );
        return lit( _ground[c.ground & 31], c.over >> 2 & 3 ? 4 : is ? 12 : 16 );
    }
    void Panel::small( const int level )
    {
        const Box b = to( MINI_AT );
        const int w = b.x1 - b.x0, h = b.y1 - b.y0;
        for ( int j = 0; j < h; ++j )
            for ( int i = 0; i < w; ++i )
                _small[j * w + i] = colourAt( ( 2 * i + 1 ) * _map->size * 16 / w, ( 2 * j + 1 ) * _map->size * 8 / h, level );
        _level = level;
        _seen = _world->changes;
        h3::alive();
    }
    void Panel::middle( const int x, const int y, int & mapX, int & mapY ) const
    {
        const Box b = to( MINI_AT );
        mapX = ( x - b.x0 ) * _map->size * 32 / ( b.x1 - b.x0 );
        mapY = ( y - b.y0 ) * _map->size * 16 / ( b.y1 - b.y0 );
    }

    /* ---- the lists ---- */
    void Panel::army( const int row, const int army )
    {
        const int x = to( ARMIES_AT.x0 ), y = to( ARMIES_AT.y0 + row * ARMY_BY );
        const auto part = [&]( const char * const name ) { put( &fixed( name ), hashed( name ), x, y ); };
        if ( army < 0 )
            return part( "empty_background" );
        const Army & a = _world->army( army );
        const Stack & s = a.stack[_world->leaderOf( a )];
        char group[48];
        uint32_t name;
        uint32_t strong = 0;
        if ( s.what & HERO ) {
            const int hero = s.what & ~HERO;
            snprintf( group, sizeof group, "layers.icons.hero.%s.52", SCHOOL[_world->schoolOf( hero )] );
            name = _world->hero( hero ).face;
        }
        else {
            snprintf( group, sizeof group, "%s", CREATURES );
            name = hashed( _world->creature( s.what ).word );
        }
        for ( const Stack & k : a.stack )
            if ( k.what != NONE )
                strong += k.what & HERO ? _world->deeds( k.what & ~HERO ).experience : k.many * _world->creature( k.what ).experience;
        put( picture( group, name ), name, x + to( 19 ), y + to( 11 ) );
        const bool lit_ = army == _world->chosen || _over == Point{ ARMY, army };
        /* how far it can go, how strong it is: from below; the strength by its logarithm */
        const auto bar = [&]( const char * const which, const int part_, const int all ) {
            const Part & p = fixed( which );
            const Box b = p.ref.box().moved( x, y );
            put( &p, hashed( which ), x, y, { b.x0, b.y1 - ( b.y1 - b.y0 ) * std::clamp( part_, 0, all ) / all, b.x1, b.y1 } );
        };
        part( lit_ ? "army_frame_highlight" : "army_frame" );
        bar( "move_bar", a.left, FULL );
        int doubled = 0; /* quarters of the logarithm: from 100 to 18000 there are 30 */
        for ( uint32_t v = 100; v < strong && doubled < 30; ++doubled )
            v += v * 19 / 100 + 1;
        bar( "mana_bar", doubled, 30 );
    }

    const char * const Panel::LAND[9] = { "grass", "grass", "rough", "swamp", "volcanic", "snow", "sand", "dirt", "subterranean" };
    int Panel::landOf( const Map & m, const Thing & t )
    {
        const Cell * const c = m.cell( t.row + 3, t.column + 3, t.level ); /* every town has 6 x 6 */
        const int ground = c ? c->ground & 31 : 1;
        return ground && ground < 9 ? ground : 1;
    }
    bool Panel::lend()
    {
        if ( !( _cell = static_cast<uint8_t *>( bigAlloc( _map->cells() * _map->levels + 1 ) ) ) ) {
            lastError = "no memory for a small map";
            return false;
        }
        owners();
        return true;
    }
    bool Panel::whole( const int level, uint16_t * const to, const int w, const int h )
    {
        const bool lent = !_cell;
        if ( lent && !lend() )
            return false;
        for ( int y = 0; y < h; ++y )
            for ( int x = 0; x < w; ++x )
                to[y * w + x] = colourAt( ( 2 * x + 1 ) * _map->size * 16 / w, ( 2 * y + 1 ) * _map->size * 8 / h, level );
        if ( lent ) {
            bigFree( _cell );
            _cell = nullptr;
        }
        return true;
    }
    bool Panel::near( const Thing & t, uint16_t * const to, const int w, const int h )
    {
        const Head * const head = _view->headOf( t );
        const bool lent = !_cell;
        if ( lent && !lend() )
            return false;
        for ( int y = 0; y < h; ++y )
            for ( int x = 0; x < w; ++x )
                to[y * w + x] = colourAt( _map->x( t.row, t.column ) + ( 2 * x - w ) * 14, _map->y( t.row, t.column ) + ( head ? head->rows * 16 : 0 ) + ( 2 * y - h ) * 7, t.level );
        if ( lent ) {
            bigFree( _cell );
            _cell = nullptr;
        }
        return true;
    }
    void Panel::town( const int row, const int thing )
    {
        const Thing & t = _map->thing[thing];
        const int x = to( TOWNS_AT.x0 ), y = to( TOWNS_AT.y0 + row * TOWN_BY );
        char group[48];
        snprintf( group, sizeof group, "layers.town.%s.adventure", SCHOOL[t.many % TOWNS] );
        const Head * const h = _view->headOf( t );
        const Box in{ x + to( 10 ), y + to( 12 ), x + to( 78 ), y + to( 60 ) };
        const auto layer = [&]( const char * const name ) { put( picture( group, hashed( name ) ), hashed( name, hashed( group ) ), in.x0 - 1, in.y0, in ); };
        layer( LAND[landOf( *_map, t )] );
        static const char * const WALLS[4] = { "", "fort", "citadel", "castle" };
        if ( t.boat & 3 )
            layer( WALLS[t.boat & 3] );
        layer( "villagehall" );
        if ( Item * const i = add( NEAR_MAP, { x + to( 81 ), y + to( 12 ), x + to( 127 ), y + to( 60 ) } ) ) {
            i->id = _world->changes + ( _world->owns << 16 );
            i->x = static_cast<int16_t>( _map->x( t.row, t.column ) );
            i->y = static_cast<int16_t>( _map->y( t.row, t.column ) + ( h ? h->rows * 16 : 0 ) );
            i->colour = t.level;
        }
        const char * const frame = _over == Point{ TOWN, thing } ? "highlighted" : "frame";
        put( &fixed( frame ), hashed( frame ), x, y );
    }

    /* the seven places of the army: columns of one and of two in turns, each ring touches the next */
    static const struct
    {
        const char *ring, *lit;
        int8_t column, row; /* half rows */
    } PLACE[STACKS] = { { "top_left", "top_left_highlight", 0, 0 },       { "bottom_left", "bottom_left_highlight", 0, 2 }, { "top", "top_highlight", 1, 0 },     { "bottom", "bottom_highlight", 1, 2 },
                        { "top", "top_highlight", 2, 0 }, { "bottom_right", "bottom_right_highlight", 2, 2 },   { "right", "right_highlight", 3, 0 } };
    static Box slotAt( const int i ) /* of its ring's 70 x 73, in 800 x 600 */
    {
        const int x = SLOTS_AT.x0 + PLACE[i].column * 58, y = SLOTS_AT.y0 + PLACE[i].row * 31;
        return { x, y, x + 82, y + 82 };
    }
    void Panel::slots()
    {
        const Army * const a = _world->chosen >= 0 ? &_world->army( _world->chosen ) : nullptr;
        for ( int i = 0; i < STACKS; ++i ) {
            const Box b = slotAt( i );
            const int x = to( b.x0 ), y = to( b.y0 );
            const Stack s = a ? a->stack[i] : Stack{ NONE, 0 };
            const bool hero = s.what != NONE && s.what & HERO;
            if ( s.what != NONE ) {
                char group[48];
                snprintf( group, sizeof group, "%s", CREATURES );
                if ( hero )
                    snprintf( group, sizeof group, "layers.icons.hero.%s.52", SCHOOL[_world->schoolOf( s.what & ~HERO )] );
                const uint32_t name = hero ? _world->hero( s.what & ~HERO ).face : hashed( _world->creature( s.what ).word );
                const bool dead = hero && _world->deeds( s.what & ~HERO ).dead;
                put( picture( group, name, dead ), name ^ ( dead ? 1 : 0 ), x + to( 15 ), y + to( 15 ) );
            }
            const char * const ring = s.what != NONE && _over == Point{ SLOT, i } ? PLACE[i].lit : PLACE[i].ring;
            put( picture( SLOTS_, hashed( ring ) ), hashed( ring ), x, y );
        }
        /* the numbers lie over all the rings: those of the upper row reach into the lower one */
        for ( int i = 0; i < STACKS; ++i ) {
            const Stack s = a ? a->stack[i] : Stack{ NONE, 0 };
            if ( s.what == NONE )
                continue;
            const bool hero = s.what & HERO;
            const Box b = slotAt( i );
            const int x = to( b.x0 ), y = to( b.y0 );
            char n[8];
            snprintf( n, sizeof n, "%d", hero ? _world->deeds( s.what & ~HERO ).level : s.many );
            put( &fixed( "inset" ), 1, x, y );
            words( { x + to( 16 ), y + to( 61 ), x + to( 68 ), y + to( 83 ) }, n, WHITE, _font );
        }
    }

    void Panel::tell( const int x, const int y, const int level )
    {
        if ( !_item )
            return;
        std::swap( _item, _was );
        _wases = _items;
        _items = 0;
        memset( static_cast<void *>( _item ), 0, ITEMS * sizeof( Item ) );
        for ( int i = 0; i < PICTURES; ++i )
            _picture[i].used = false;
        const World & w = *_world;
        /* what there is */
        _armies = _towns = 0;
        for ( int i = 0; i < w.armies() && _armies < LISTED; ++i )
            if ( const Army & a = w.army( i ); a.there && a.owner == w.eye && !a.empty() )
                _list[_armies++] = static_cast<uint16_t>( i );
        for ( uint32_t i = 0; i < _map->things && _towns < LISTED; ++i )
            if ( const Thing & t = _map->thing[i]; ( t.kind == A_TOWN || t.kind == ANY_TOWN ) && t.owner == w.eye && t.many < TOWNS )
                _town[_towns++] = static_cast<uint16_t>( i );
        _firstArmy = std::clamp( _firstArmy, 0, std::max( 0, _armies - ROWS ) );
        _firstTown = std::clamp( _firstTown, 0, std::max( 0, _towns - ROWS ) );
        /* the small map */
        if ( const bool owned = _owned != w.owns; owned || _seen != w.changes || _level != level ) {
            if ( owned )
                owners();
            small( level );
        }
        const Box map = to( MINI_AT );
        if ( Item * const i = add( SMALL_MAP, map ) )
            i->id = w.changes * 4 + w.owns * 1024 + level;
        const int all = _map->size * 32, mw = map.x1 - map.x0, mh = map.y1 - map.y0;
        const Box see{ map.x0 + x * mw / all, map.y0 + y * mh * 2 / all, map.x0 + ( x + WINDOW[0].x1 - WINDOW[0].x0 ) * mw / all + 1, map.y0 + ( y + WINDOW[0].y1 - WINDOW[0].y0 ) * mh * 2 / all + 1 };
        for ( int k = 0; k < 4; ++k )
            if ( Item * const i = add( EDGE, Box{ k == 1 ? see.x1 - 1 : see.x0, k == 3 ? see.y1 - 1 : see.y0, k == 0 ? see.x0 + 1 : see.x1, k == 2 ? see.y0 + 1 : see.y1 }.cut( map ) ) )
                i->colour = WHITE;
        /* the resources */
        static const int16_t RES[MATERIALS][3] = { { 429, 477, 555 }, { 358, 406, 555 }, { 305, 353, 556 }, { 204, 252, 556 }, { 153, 201, 556 }, { 102, 150, 556 }, { 255, 303, 556 } };
        for ( int i = 0; i < MATERIALS; ++i ) {
            char n[16];
            snprintf( n, sizeof n, "%ld", static_cast<long>( w.funds[std::min( w.eye, PLAYERS - 1 )][i] ) );
            words( to( Box{ RES[i][0], RES[i][2], RES[i][1], RES[i][2] + 18 } ), n, INK, _font );
        }
        /* the day */
        {
            char s[60] = {};
            size_t n = 0;
            const int day = w.day - 1;
            for ( const char * p = _date; *p && n < sizeof s - 8; )
                if ( const int k = !strncmp( p, "%day", 4 ) ? 1 : !strncmp( p, "%week", 5 ) ? 2 : !strncmp( p, "%month", 6 ) ? 3 : 0; k ) {
                    n += static_cast<size_t>( snprintf( s + n, 8, "%d", k == 1 ? day % 7 + 1 : k == 2 ? day / 7 % 4 + 1 : ( day / 28 + 1 ) % 10000 ) );
                    p += k == 1 ? 4 : k + 3;
                }
                else
                    s[n++] = *p++;
            const int x0 = to( DAY_AT.x0 ), y0 = to( DAY_AT.y0 );
            put( &fixed( "right" ), 2, x0, y0 );
            char * const second = strchr( s, '\n' );
            if ( second )
                *second = 0;
            const Box b{ x0 + to( 19 ), y0 + to( 7 ), x0 + to( 182 ), y0 + to( 39 ) };
            const int half = ( b.y0 + b.y1 ) / 2;
            words( { b.x0, b.y0, b.x1, second ? half : b.y1 }, s, INK, _font );
            if ( second )
                words( { b.x0, half, b.x1, b.y1 }, second + 1, INK, _font );
        }
        /* the buttons: there is nothing yet behind those that are grey */
        const auto button = [&]( const char * const group, const char * const state, const int bx, const int by ) { put( picture( group, hashed( state ) ), hashed( state, hashed( group ) ), to( bx ), to( by ) ); };
        button( SYSTEM, _over.hit == LEAVE ? "highlighted" : "released", 739, 20 );
        button( GAME_, _over.hit == GAME ? "highlighted" : "released", 741, 58 );
        button( level ? OVER : UNDER, _map->levels < 2 ? "disabled" : _over.hit == LEVEL ? "highlighted" : "released", 739, 101 );
        button( SPELL, w.caster( w.chosen ) < 0 ? "disabled" : _over.hit == SPELLS ? "highlighted" : "released", 738, 135 );
        button( END, _over.hit == END_TURN ? "highlighted" : "released", END_AT.x0, END_AT.y0 );
        /* the lists and the army */
        for ( int i = 0; i < ROWS; ++i ) {
            army( i, i + _firstArmy < _armies ? _list[i + _firstArmy] : -1 );
            if ( i + _firstTown < _towns )
                town( i, _town[i + _firstTown] );
        }
        const auto bar = [&]( const int bx, const int by, const int first, const int n ) {
            if ( n <= ROWS )
                return;
            const Part &up = fixed( "up_released" ), &down = fixed( "down_released" ), &thumb = fixed( "thumb" );
            const int x0 = to( bx ), y0 = to( by ), y1 = to( BAR_END ), top = y0 + up.ref.y1, low = y1 - ( down.ref.y1 - down.ref.y0 ), high = thumb.ref.y1 - thumb.ref.y0;
            const Part & back = fixed( "background" );
            for ( int k = top - 4; k < low + 4; k += back.ref.y1 - back.ref.y0 )
                put( &back, 3, x0, k - back.ref.y0, { 0, top - 4, SHOW_W, low + 4 } );
            put( &thumb, 4, x0, top + ( low - top - high ) * first / ( n - ROWS ) - thumb.ref.y0 );
            put( &up, 5, x0, y0 );
            put( &down, 6, x0, low - down.ref.y0 );
        };
        bar( BAR_A, BAR_Y, _firstArmy, _armies );
        bar( BAR_T, BAR_T_Y, _firstTown, _towns );
        slots();
        /* what is another than before */
        for ( int i = 0; i < std::max( _items, _wases ); ++i ) {
            const bool a = i < _items, b = i < _wases;
            if ( a && b && !memcmp( &_item[i], &_was[i], sizeof( Item ) ) )
                continue;
            if ( a )
                mark( _item[i].clip );
            if ( b )
                mark( _was[i].clip );
        }
    }

    void Panel::draw( const Canvas & c ) const
    {
        for ( int i = 0; i < FRAMES && i < _statics; ++i )
            if ( const Part & p = _static[i]; p.data ) {
                const bool day = FIXED[i].group == DAY;
                skinDraw( c, c.box(), p.ref, p.data, true, day ? to( DAY_AT.x0 ) : 0, day ? to( DAY_AT.y0 ) : 0 );
            }
        for ( int k = 0; k < _items; ++k ) {
            const Item & i = _item[k];
            const Box b = i.clip.cut( c.box() );
            if ( b.empty() )
                continue;
            if ( i.kind == PART )
                skinDraw( c, b, i.part->ref, i.part->data, true, i.x, i.y );
            else if ( i.kind == WORDS )
                ( i.id ? _large : _font ).draw( c, i.x, i.y, i.s, i.colour, i.colour == WHITE ? INK : 0xCE59 );
            else
                for ( int y = b.y0; y < b.y1; ++y )
                    for ( int x = b.x0; x < b.x1; ++x )
                        *c.at( x, y ) = i.kind == EDGE        ? i.colour
                                        : i.kind == SMALL_MAP ? _small[( y - i.clip.y0 ) * ( i.clip.x1 - i.clip.x0 ) + x - i.clip.x0]
                                                              : colourAt( i.x + ( 2 * x - i.clip.x0 - i.clip.x1 ) * 14, i.y + ( 2 * y - i.clip.y0 - i.clip.y1 ) * 7, i.colour );
        }
    }

    /* ---- the pointer ---- */
    Panel::Point Panel::at( const int x, const int y ) const
    {
        for ( const Box & b : WINDOW )
            if ( in( b, x, y ) )
                return { THE_MAP, -1 };
        if ( in( to( MINI_AT ), x, y ) )
            return { MINI, -1 };
        if ( in( to( END_AT ), x, y ) )
            return { END_TURN, -1 };
        if ( in( to( SYSTEM_AT ), x, y ) )
            return { LEAVE, -1 };
        if ( in( to( GAME_AT ), x, y ) )
            return { GAME, -1 };
        if ( in( to( LEVEL_AT ), x, y ) )
            return _map->levels > 1 ? Point{ LEVEL, -1 } : Point{};
        if ( in( to( SPELL_AT ), x, y ) )
            return _world->caster( _world->chosen ) >= 0 ? Point{ SPELLS, -1 } : Point{};
        const auto bar = [&]( const int bx, const int by, const int n, const Hit up ) {
            const Box b = to( Box{ bx, by, bx + 39, BAR_END } );
            return n > ROWS && in( b, x, y ) ? Point{ static_cast<Hit>( up + ( y > ( b.y0 + b.y1 ) / 2 ) ), -1 } : Point{};
        };
        if ( const Point p = bar( BAR_A, BAR_Y, _armies, UP_ARMIES ); p.hit )
            return p;
        if ( const Point p = bar( BAR_T, BAR_T_Y, _towns, UP_TOWNS ); p.hit )
            return p;
        const Army * const a = _world->chosen >= 0 ? &_world->army( _world->chosen ) : nullptr;
        for ( int i = 0; i < ROWS; ++i ) {
            const Box one{ ARMIES_AT.x0 + 8, ARMIES_AT.y0 + i * ARMY_BY + 6, ARMIES_AT.x1, ARMIES_AT.y0 + i * ARMY_BY + 76 }, two{ TOWNS_AT.x0, TOWNS_AT.y0 + i * TOWN_BY, TOWNS_AT.x1, TOWNS_AT.y0 + ( i + 1 ) * TOWN_BY };
            if ( i + _firstArmy < _armies && in( to( one ), x, y ) )
                return { ARMY, _list[i + _firstArmy] };
            if ( i + _firstTown < _towns && in( to( two ), x, y ) )
                return { TOWN, _town[i + _firstTown] };
        }
        for ( int i = 0; a && i < STACKS; ++i )
            if ( const Box b = slotAt( i ); a->stack[i].what != NONE && in( to( Box{ b.x0 + 15, b.y0 + 15, b.x0 + 67, b.y0 + 67 } ), x, y ) )
                return { SLOT, i };
        return {};
    }
    void Panel::point( const int x, const int y )
    {
        _over = at( x, y );
    }
    void Panel::leaving( Say & s, const int x, const int y ) const
    {
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::ASKS;
        s.x = static_cast<int16_t>( x );
        s.y = static_cast<int16_t>( y );
        snprintf( s.text, sizeof s.text, "Do you really want to quit?" );
        for ( Table t( _pack->store(), "strings.text" ); t.row(); )
            if ( t.cell( 0 ).is( "confirm_exit.adventure_frame" ) )
                snprintf( s.text, sizeof s.text, "%.*s", static_cast<int>( t.cell( 1 ).n ), t.cell( 1 ).s );
    }
    void Panel::scroll( const Hit way )
    {
        ( way < UP_TOWNS ? _firstArmy : _firstTown ) += way == UP_ARMIES || way == UP_TOWNS ? -1 : 1; /* kept within the list by tell() */
    }
    void Panel::reveal( const int army )
    {
        for ( int i = 0; i < _armies; ++i )
            if ( _list[i] == army )
                _firstArmy = std::clamp( _firstArmy, i - ROWS + 1, i );
    }
}
