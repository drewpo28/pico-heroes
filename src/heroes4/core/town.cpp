/*
 * pico-heroes - see h4.h: a town's screen. Its picture is 1280 x 825 and stands behind a panel for 800 x 600: here it is half as large,
 * and the panel 4/5.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hint.h"
#include "table.h"
#include "curtain.h"
#include "sound.h"
#include "yard.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace h4
{
    namespace
    {
        const char * const TYPES[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        /* the buildings, the far ones first; > stands in the place of the one before it */
        const char * const HOUSES[TOWNS] = {
            "village hall|>town hall|>city hall|grail|fort|>citadel|>castle|caravan|prison|guardhouse|ballista works|barracks|monastary|knight chapter|altar of light|blacksmith|stables|abbey|seminary|"
            "mage guild 1|>mage guild 2|>mage guild 3|>mage guild 4|>mage guild 5|nature library|order library|squire guild|archery range|shipyard|tavern",
            "fort|>citadel|>castle|village hall|>town hall|>city hall|grail|prison|caravan|dragon factory|cloud castle|golden pavilion|altar of wishes|golem factory|mage tower|treasury|blacksmith|"
            "mage guild 1|>mage guild 2|>mage guild 3|>mage guild 4|>mage guild 5|life library|death library|tavern|university|dwarven mines|halfling burrow|shipyard",
            "village hall|>town hall|>city hall|fort|>citadel|>castle|caravan|prison|grail|barrow mound|kennels|mansion|spawn pit|dragon graveyard|temple of the damned|blacksmith|"
            "mage guild 1|>mage guild 2|>mage guild 3|>mage guild 4|>mage guild 5|order library|chaos library|cemetery|torture chamber|skeleton transformer|necromancy amplifier|tavern|shipyard",
            "grail|village hall|>town hall|>city hall|fort|>citadel|>castle|statuary garden|labyrinth|nightmare|lava tube|hydra pond|dragon cave|caravan|prison|orc camp|training grounds|blacksmith|"
            "nature library|mage guild 1|>mage guild 2|>mage guild 3|>mage guild 4|>mage guild 5|death library|academy|bandit gen|tavern|shipyard|mana vortex",
            "village hall|>town hall|>city hall|fort|>citadel|>castle|shipyard|caravan|prison|blacksmith|grail|rainbow|unicorn glade|griffin cliffs|magic forest|funeral pyre|homestead|tiger den|"
            "mage guild 1|>mage guild 2|>mage guild 3|>mage guild 4|>mage guild 5|chaos library|life library|grove|wolf den|fae trees|tavern|creature portal",
            "grail|village hall|>town hall|>city hall|fort|>citadel|>castle|shipyard|caravan|prison|cliff nest|behemoth crag|ogre fort|cyclops cave|nomad camp|harpy nest|breeding pit|training grounds|"
            "arena|berserker|centaur stables|blacksmith|magic dampener|tavern"
        };
        /* what it stands on, by the ground of the map */
        const char * const BACKS[GROUNDS] = { "sand", "grass", "rough", "swamp", "volcanic", "snow", "sand", "dirt", "subterranean", "sand", "volcanic", "snow", "grass", "grass", "grass", "grass", "grass", "grass", "grass" };
        const char * const PANEL[] = { "background", "border", "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems", "menu_button_released", "move_up_released", "move_down_released" };

        constexpr int ART_H = 412, SEEN_H = 321, UP = ART_H - SEEN_H, PANEL_Y = 304; /* the art's lower part is seen, the panel's border lies over its end */
        enum Group_ { ART, BACK, BAR, FIRST };
        const char *const RINGS = "layers.icons.creature_rings", *const HALF = "layers.button.split", *const OK = "layers.button.ok", *const SMALL = "layers.town.small_list", *const SCROLL = "layers.control.vertical_scroll";
        /* in the panel's 800 x 600: the first ring of the two rows, the towns' list */
        constexpr int RING_X = 287, RING_Y = 411, RING_BY = 58, ROW_BY_ = 62, LIST_X = 62, LIST_Y = 410, LIST_BY = 72;
        constexpr uint16_t WHITE = 0xFFFF, INK = 0x0020;
        constexpr int YARDS = 100; /* a row of the menu: a window of Yard */
        enum Button { B_MENU = 1, B_UP, B_DOWN, B_HALF, B_OK, B_TOWN, B_TOWN2, B_BACK, B_ON, B_LORD };
        constexpr Box AT[] = { {}, { 208, 535, 284, 579 }, { 212, 487, 286, 533 }, { 218, 431, 290, 484 }, { 710, 452, 768, 530 }, { 714, 547, 790, 591 }, { LIST_X, LIST_Y, LIST_X + 138, LIST_Y + 71 },
                               { LIST_X, LIST_Y + LIST_BY, LIST_X + 138, LIST_Y + LIST_BY + 71 }, { 18, 414, 58, 446 }, { 18, 550, 58, 584 }, { 741, 384, 787, 426 } };
        int to( const int v )
        {
            return v * 4 / 5;
        }
        Box to( const Box & b )
        {
            return { to( b.x0 ), to( b.y0 ), to( b.x1 ), to( b.y1 ) };
        }
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }

        uint32_t hashed( const char * const s, const uint32_t from = 2166136261u )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ), from );
        }
        /* one of several between |; false: there are no more */
        bool next( const char *& p, char ( &to )[40], bool & instead )
        {
            if ( !*p )
                return false;
            instead = *p == '>';
            p += instead;
            size_t n = 0;
            for ( ; *p && *p != '|'; ++p )
                if ( n + 1 < sizeof to )
                    to[n++] = *p;
            to[n] = 0;
            p += *p == '|';
            return true;
        }
    }

    bool TownScreen::load( Group & g, const char * const name, const int num, const int den )
    {
        g.head = _pack->group( name, num, den );
        g.data = g.head ? static_cast<uint8_t *>( bigAlloc( g.head->size + 4 ) ) : nullptr;
        if ( g.head && !g.data )
            lastError = "no memory for a town";
        return g.data && _pack->read( g.head->from, g.data, g.head->size );
    }

    const Ref * TownScreen::find( const Group & g, const char * const name ) const
    {
        const uint32_t h = hashed( name );
        for ( int i = 0; i < g.head->refs; ++i )
            if ( g.head->ref()[i].name == h )
                return g.head->ref() + i;
        return nullptr;
    }

    bool TownScreen::prepare( Pack & p, void ( *const told )( int ) )
    {
        bool ok = true;
        void * const room = bigAlloc( sizeof( TownScreen ) );
        for ( int i = 0; i < TOWNS && room; ++i ) {
            char file[64];
            snprintf( file, sizeof file, "layers.town.%s.layout", TYPES[i] );
            if ( p.has( file, 1, 2 ) )
                continue;
            if ( told )
                told( i );
            TownScreen * const town = new ( room ) TownScreen;
            ok = town->open( p, i, 1, "", nullptr, nullptr ) && ok;
            town->close();
            h3::alive();
        }
        bigFree( room );
        for ( const char * const g : { RINGS, HALF, OK, SMALL, SCROLL } ) {
            Head * const h = p.group( g, 4, 5 );
            ok = ok && h;
            bigFree( h );
        }
        return ok && room && Deal::prepare( p );
    }
    bool TownScreen::grounds( Pack & p, const World & w, const Map & m )
    {
        for ( int i = 0; i < w.towns(); ++i ) {
            const Town & t = w.town( i );
            char file[64];
            snprintf( file, sizeof file, "layers.town.%s.%s", TYPES[t.type], BACKS[Panel::landOf( m, w.where( t ) )] );
            if ( p.has( file, 1, 2 ) )
                continue;
            Head * const h = p.group( file, 1, 2 );
            bigFree( h );
            h3::alive();
            if ( !h )
                return false;
        }
        return true;
    }
    bool TownScreen::open( Pack & p, const int type, const int ground, const char * const name, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        if ( begin( p, type, ground, name, screen, canvas ) && houses() && p.sync() )
            return true;
        const char * const why = lastError;
        close();
        lastError = why;
        return false;
    }
    bool TownScreen::open( Pack & p, World & w, Panel & panel, const int town, uint8_t * const screen, uint16_t * const canvas )
    {
        if ( opens( p, w, panel, town, screen, canvas ) )
            return true;
        soundLend( true ); /* beside the largest maps */
        _lent = opens( p, w, panel, town, screen, canvas );
        if ( !_lent )
            soundLend( false );
        return _lent;
    }
    bool TownScreen::opens( Pack & p, World & w, Panel & panel, const int town, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        const Town & t = w.town( town );
        bool ok = begin( p, t.type, Panel::landOf( panel.map(), w.where( t ) ), t.name, screen, canvas );
        void * const room = ok ? bigAlloc( sizeof( Extra ) ) : nullptr;
        if ( room )
            _x = new ( room ) Extra{};
        else if ( ok )
            lastError = "no memory for a town";
        ok = room != nullptr;
        _world = ok ? &w : nullptr;
        _panel = &panel;
        _town = town;
        const auto group = [&]( const char * const name, const auto & loads ) {
            Head * const h = ok ? p.group( name, 4, 5 ) : nullptr;
            ok = h && loads( h );
            bigFree( h );
        };
        group( RINGS, [&]( const Head * const h ) {
            static const char * const NAME[6] = { "top_left", "top", "top_right", "bottom_left", "bottom", "bottom_right" };
            char lit[32];
            for ( int i = 0; i < 6; ++i ) {
                snprintf( lit, sizeof lit, "%s_highlight", NAME[i] );
                if ( !partRead( p, _x->ring[i][0], h, hashed( NAME[i] ) ) || !partRead( p, _x->ring[i][1], h, hashed( lit ) ) )
                    return false;
            }
            return partRead( p, _x->inset, h, hashed( "inset" ) );
        } );
        const auto button = [&]( Part ( *const to )[3] ) {
            return [&p, to]( const Head * const h ) { return partRead( p, ( *to )[0], h, hashed( "released" ) ) && partRead( p, ( *to )[1], h, hashed( "highlighted" ) ) && partRead( p, ( *to )[2], h, hashed( "disabled" ) ); };
        };
        group( HALF, button( ok ? &_x->half : nullptr ) );
        group( OK, button( ok ? &_x->ok : nullptr ) );
        group( SMALL, [&]( const Head * const h ) { return partRead( p, _x->frame[0], h, hashed( "frame" ) ) && partRead( p, _x->frame[1], h, hashed( "highlighted" ) ); } );
        group( SCROLL, [&]( const Head * const h ) { return partRead( p, _x->arrow[0], h, hashed( "up_released" ) ) && partRead( p, _x->arrow[1], h, hashed( "down_released" ) ); } );
        if ( ok ) {
            w.arrive( town );
            for ( int i = 0, n = 0; i < w.towns(); ++i ) /* the list is where this town is */
                if ( w.where( w.town( i ) ).owner == w.me ) {
                    if ( i == town )
                        _firstTown = std::max( 0, n - 1 );
                    ++n;
                }
        }
        ok = ok && houses() && faces() && p.sync();
        if ( !ok ) {
            const char * const why = lastError;
            close();
            lastError = why;
        }
        return ok;
    }
    bool TownScreen::begin( Pack & p, const int type, const int ground, const char * const name, uint8_t * const screen, uint16_t * const canvas )
    {
        _open = true;
        _pack = &p;
        _type = type;
        _screen = screen;
        _canvas = canvas;
        snprintf( _name, sizeof _name, "%s", name );
        char file[80];
        snprintf( file, sizeof file, "layers.town.%s.layout", TYPES[type] );
        bool ok = load( _group[ART], file, 1, 2 );
        snprintf( file, sizeof file, "layers.town.%s.%s", TYPES[type], BACKS[ground] );
        ok = ok && load( _group[BACK], file, 1, 2 ) && load( _group[BAR], "layers.town.0800", 4, 5 );
        return ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.10" );
    }

    /* of those that stand in one place the last that is built; what has no number is always there */
    bool TownScreen::houses()
    {
        const uint64_t built = _world ? _world->town( _town ).built : ~uint64_t{ 0 };
        const char * list = HOUSES[_type];
        char what[40], file[80];
        bool instead, none = true;
        _houses = 0;
        _under = -1;
        for ( Group & g : _group )
            g.used = false;
        while ( next( list, what, instead ) ) {
            none = instead ? none : true; /* nothing stands in this place yet */
            int building = 255;
            for ( int b = 0; b < BUILDINGS; ++b )
                if ( const char * const w = World::wordOf( _type, b ); w && hashed( w ) == hashed( what ) )
                    building = b;
            if ( ( building < BUILDINGS && !( built >> building & 1 ) ) || ( none && _houses == 32 ) )
                continue;
            House & h = _house[none ? _houses++ : _houses - 1];
            none = false;
            h = {};
            h.group = -1;
            h.building = static_cast<uint8_t>( building );
            h.body = find( _group[ART], what );
            char dark[48];
            snprintf( dark, sizeof dark, "%s shadow", what );
            h.shadow = find( _group[ART], dark );
        }
        /* their animations, if they have some */
        list = HOUSES[_type];
        while ( next( list, what, instead ) )
            for ( int i = 0; i < _houses; ++i ) {
                House & h = _house[i];
                if ( !h.body || h.body->name != hashed( what ) )
                    continue;
                snprintf( file, sizeof file, "animation.town.%s.%s.h4d", TYPES[_type], what );
                const uint32_t name = hashed( file );
                if ( !_pack->store().find( name ) )
                    continue;
                int k = FIRST, room = -1;
                for ( ; k < 36 && ( !_group[k].head || _group[k].name != name ); ++k )
                    if ( !_group[k].head && room < 0 )
                        room = k;
                if ( k == 36 && room < 0 )
                    continue;
                if ( k == 36 ) {
                    file[strlen( file ) - 4] = 0;
                    if ( !load( _group[k = room], file, 1, 2 ) )
                        return false; /* what there is of it is freed with the others */
                    _group[k].name = name;
                }
                Group & g = _group[k];
                g.used = true;
                h.group = static_cast<int8_t>( k );
                const Ref * const place = g.head->ref(); /* the first layer is what lies on the building's corner */
                h.dx = static_cast<int16_t>( h.body->x0 - place->x0 );
                h.dy = static_cast<int16_t>( h.body->y0 - place->y0 );
                /* where the first frame has a picture, the second layer stands for the building */
                for ( int n = 0; n < g.head->refs; ++n )
                    if ( place[n].frame == 1 && place[n].y1 > place[n].y0 && g.head->refs > 1 )
                        h.base = place + 1;
            }
        for ( int k = FIRST; k < 36; ++k )
            if ( Group & g = _group[k]; !g.used ) {
                bigFree( g.head );
                bigFree( g.data );
                g = {};
            }
        if ( !_x )
            return true;
        memset( _x->title, 0, sizeof _x->title );
        Table t( _pack->store(), "table.buildings" );
        t.row();
        for ( int type = -1; t.row(); )
            if ( !t.cell( 0 ).n && t.cell( 1 ).n )
                ++type;
            else if ( type == _type )
                for ( int i = 0; i < _houses; ++i )
                    if ( const char * const w = World::wordOf( _type, _house[i].building ); w && t.cell( 0 ).is( w ) )
                        copy( _x->title[i], sizeof _x->title[i], t.cell( 1 ) );
        return true;
    }

    /* the pictures of who is there, and of the towns in the list */
    bool TownScreen::faces()
    {
        bool ok = true;
        char group[48];
        const auto read = [&]( Part & to, const uint32_t name ) {
            Head * const h = _pack->group( group, 4, 5 );
            ok = h && partRead( *_pack, to, h, name ) && ok;
            bigFree( h );
        };
        for ( int row = 0; row < 2; ++row )
            for ( int i = 0; i < STACKS; ++i ) {
                const Stack s = _world->stackOf( _town, row, i );
                const bool hero = s.what != NONE && s.what & HERO;
                const uint32_t name = s.what == NONE ? 0 : hero ? _world->hero( s.what & ~HERO ).face : hashed( _world->creature( s.what ).word );
                Part & to = _x->face[row][i];
                if ( name == _x->faceIs[row][i] )
                    continue;
                bigFree( to.data );
                to = {};
                _x->faceIs[row][i] = name;
                if ( hero )
                    snprintf( group, sizeof group, "layers.icons.hero.%s.52", TYPES[faceIn( *_pack, *_world, s.what & ~HERO )] );
                else
                    snprintf( group, sizeof group, "layers.icons.creatures.52" );
                if ( name )
                    read( to, name );
            }
        const int lord = _world->governor( _town );
        if ( const uint32_t name = lord >= 0 ? _world->hero( lord ).face : 0; name != _x->lordIs ) {
            bigFree( _x->lord.data );
            _x->lord = {};
            _x->lordIs = name;
            snprintf( group, sizeof group, "layers.icons.hero.%s.52", TYPES[lord >= 0 ? faceIn( *_pack, *_world, lord ) : 0] );
            if ( name )
                read( _x->lord, name );
        }
        for ( int i = 0, n = -_firstTown; i < _world->towns(); ++i ) {
            const Town & t = _world->town( i );
            if ( _world->where( t ).owner != _world->me || n++ < 0 || n > 2 )
                continue;
            const int walls = _world->where( t ).boat & 3;
            const uint32_t is = 1u + static_cast<uint32_t>( i * 64 + ( t.today ? 32 : 0 ) + t.type * 4 + walls );
            if ( is == _x->viewIs[n - 1] )
                continue;
            _x->viewIs[n - 1] = is;
            ok = ok && _panel->near( _world->where( t ), _x->near[n - 1], NEAR_W, NEAR_H );
            static const char * const WALLS[4] = { "", "fort", "citadel", "castle" };
            snprintf( group, sizeof group, "layers.town.%s.adventure", TYPES[t.type] );
            for ( int k = 0; k < 3; ++k ) {
                Part & to = _x->view[n - 1][k];
                bigFree( to.data );
                to = {};
                if ( k == 0 || ( k == 1 && walls ) )
                    read( to, hashed( k == 0 ? Panel::LAND[Panel::landOf( _panel->map(), _world->where( t ) )] : WALLS[walls] ) );
            }
        }
        return ok;
    }

    void TownScreen::close()
    {
        for ( Group & g : _group ) {
            bigFree( g.head );
            bigFree( g.data );
        }
        if ( _x ) {
            _x->deal.close();
            _x->notice.close();
            const auto drop = []( auto & parts ) {
                for ( Part & p : parts )
                    bigFree( p.data );
            };
            for ( auto & two : _x->ring )
                drop( two );
            for ( auto & row : _x->face )
                drop( row );
            for ( auto & town : _x->view )
                drop( town );
            drop( _x->half );
            drop( _x->ok );
            bigFree( _x->lord.data );
            drop( _x->frame );
            drop( _x->arrow );
            bigFree( _x->inset.data );
            _x->~Extra();
            bigFree( _x );
        }
        _font.close();
        _small.close();
        const bool lent = _lent;
        *this = {};
        if ( lent )
            soundLend( false );
    }

    void TownScreen::house( const Canvas & c, const House & h, const int light )
    {
        const auto put = [&]( const Group & g, const Ref * const r, const int x, const int y ) {
            if ( r && r->bytes )
                skinDraw( c, c.box(), *r, g.data + r->at - g.head->from, true, x, y - UP, light );
        };
        if ( h.group < 0 )
            return put( _group[ART], h.body, 0, 0 );
        const Group & g = _group[h.group];
        if ( h.base )
            put( g, h.base, h.dx, h.dy );
        else
            put( _group[ART], h.body, 0, 0 );
        for ( int i = 0; i < g.head->refs; ++i )
            if ( g.head->ref()[i].frame == h.frame + 1 )
                put( g, g.head->ref() + i, h.dx, h.dy );
    }

    Box TownScreen::boxOf( const House & h ) const
    {
        Box b = h.body ? h.body->box() : Box{};
        if ( h.group >= 0 ) {
            const Head & g = *_group[h.group].head;
            b = b.with( Box{ g.x0, g.y0, g.x1, g.y1 }.moved( h.dx, h.dy ) );
        }
        return b.moved( 0, -UP );
    }

    Box TownScreen::freshAt() const
    {
        const House & h = _house[_fresh];
        return ( h.shadow ? boxOf( h ).with( h.shadow->box().moved( 0, -UP ) ) : boxOf( h ) ).cut( { 0, 0, SHOW_W, SEEN_H } );
    }
    /* what stands there now, and what of it is new */
    bool TownScreen::grows()
    {
        uint64_t was = 0;
        for ( int i = 0; i < _houses; ++i )
            if ( _house[i].building < BUILDINGS )
                was |= uint64_t{ 1 } << _house[i].building;
        const bool ok = houses();
        _fresh = -1;
        for ( int i = 0; i < _houses; ++i )
            if ( _house[i].building < BUILDINGS && !( was >> _house[i].building & 1 ) && _house[i].body )
                _fresh = static_cast<int8_t>( i );
        _freshness = 0;
        _freshSince = 0;
        return ok;
    }

    void TownScreen::draw( const Canvas & c )
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Deal * const deal = _x && _x->deal.is() ? &_x->deal : nullptr;
        const Box all{ 0, 0, SHOW_W, SHOW_H };
        if ( deal && deal->box().cut( all ).x1 - deal->box().x0 == SHOW_W && deal->box().y1 - deal->box().y0 >= SHOW_H - 1 && !_x->notice.is() )
            return deal->draw( c ); /* it is all there is to be seen */
        const auto put = [&]( const Group & g, const Ref * const r, const int y ) {
            if ( r && r->bytes )
                skinDraw( c, c.box(), *r, g.data + r->at - g.head->from, true, 0, y );
        };
        if ( c.y < SEEN_H ) {
            const Group &back = _group[BACK], &art = _group[ART];
            put( back, back.head->ref(), -UP );
            /* one that was built just now comes out of the air: what is behind it stands in the canvas' other half meanwhile */
            const Box fresh = _fresh < 0 ? Box{} : freshAt().cut( c.box() );
            uint16_t * const behind = c.px + c.w * c.h;
            const auto comes = [&]( const auto & draws ) {
                if ( fresh.empty() || 2 * c.w * c.h > CANVAS )
                    return draws();
                memcpy( behind, c.px, c.w * c.h * sizeof *behind );
                draws();
                for ( int y = fresh.y0; y < fresh.y1; ++y ) {
                    uint16_t * const p = c.at( fresh.x0, y );
                    const uint16_t * const b = behind + ( p - c.px );
                    for ( int x = 0; x < fresh.x1 - fresh.x0; ++x )
                        if ( p[x] != b[x] )
                            p[x] = mix( b[x], p[x], static_cast<uint32_t>( _freshness ) );
                }
            };
            for ( int i = 0; i < _houses; ++i )
                if ( i == _fresh )
                    comes( [&] { put( art, _house[i].shadow, -UP ); } );
                else
                    put( art, _house[i].shadow, -UP );
            for ( int i = 0; i < _houses; ++i )
                if ( i == _fresh )
                    comes( [&] { house( c, _house[i], i == _under ? 24 : 16 ); } );
                else
                    house( c, _house[i], i == _under ? 24 : 16 );
            for ( int i = 1; i < back.head->refs; ++i ) /* what grows before the buildings */
                put( back, back.head->ref() + i, -UP );
        }
        if ( c.y + c.h > PANEL_Y - 4 ) { /* something of it stands two rows above its border: a piece that ends just there would be without it */
            const Group & bar = _group[BAR];
            for ( const char * const name : PANEL )
                put( bar, find( bar, name ), 0 );
            const auto text = [&]( const char * const where, const Font & f, const char * const s ) {
                if ( const Ref * const r = find( bar, where ) )
                    f.draw( c, ( r->x0 + r->x1 - f.width( s ) ) / 2, ( r->y0 + r->y1 - f.height() ) / 2, s, 0x0020, 0xCE59 );
            };
            text( "town_name", _font, _under >= 0 || _button ? pointed() : _name );
            static const char * const NUMBER[MATERIALS] = { "gold_number", "wood_number", "ore_number", "crystal_number", "sulfur_number", "mercury_number", "gems_number" };
            for ( int k = 0; k < MATERIALS; ++k ) {
                char s[16];
                const Ref * const at = find( bar, NUMBER[k] );
                shorten( _world ? _world->funds[_world->me][k] : 0, _small, at ? at->x1 - at->x0 : 60, s, sizeof s );
                text( NUMBER[k], _small, s );
            }
            if ( _x )
                panel( c );
        }
        if ( deal )
            deal->draw( c );
        if ( _x )
            _x->notice.draw( c );
    }

    const char * TownScreen::pointed() const
    {
        static char text[40];
        text[0] = 0;
        if ( _under < 0 ) { /* a town of the list */
            int n = _button - B_TOWN + _firstTown;
            for ( int i = 0; _x && ( _button == B_TOWN || _button == B_TOWN2 ) && i < _world->towns(); ++i )
                if ( _world->where( _world->town( i ) ).owner == _world->me && !n-- )
                    return _world->town( i ).name;
            return _x ? _name : text;
        }
        if ( _x )
            return _x->title[_under];
        /* without a World its name is that of its picture */
        for ( const char * const list : HOUSES ) {
            const char * p = list;
            char what[40];
            bool instead;
            while ( next( p, what, instead ) )
                if ( hashed( what ) == _house[_under].body->name ) {
                    snprintf( text, sizeof text, "%s", what );
                    text[0] = static_cast<char>( text[0] - 32 );
                    return text;
                }
        }
        return text;
    }

    void TownScreen::paint( Box b )
    {
        b = b.cut( { 0, 0, SHOW_W, SHOW_H } );
        const Change change( b, _screen, 60000 ); /* not for what moves: each would wait for the beam */
        const int wide = 160, high = CANVAS / wide / ( _fresh >= 0 ? 2 : 1 );
        for ( int y = b.y0; y < b.y1; y += high )
            for ( int x = b.x0; x < b.x1; x += wide ) {
                const Canvas c{ _canvas, x, y, std::min( wide, b.x1 - x ), std::min( high, b.y1 - y ) };
                draw( c );
                h4::strip.draw( c );
                if ( h3::paletteCounting() )
                    for ( int i = 0; i < c.w * c.h; ++i )
                        h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
                else
                    toPalette( c, _screen + y * SHOW_W + x, SHOW_W );
                h3::alive();
            }
    }

    void TownScreen::strip()
    {
        paint( { 0, 0, SHOW_W, Strip::HIGH } );
    }
    void TownScreen::all()
    {
        if ( _x && h3::paletteCounting() ) {
            Notice::count( *_pack, _canvas );
            Deal::count( *_pack, _type, _canvas );
        }
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    bool TownScreen::step( const uint32_t ms, const uint32_t us )
    {
        const uint64_t from = h3::nowUs();
        bool some = false;
        const bool window = _x && ( _x->deal.is() || _x->notice.is() ); /* the town stands meanwhile */
        if ( Box b; _x && _x->deal.is() && !_x->notice.is() && _x->deal.step( ms, b ) ) {
            paint( b );
            some = true;
        }
        if ( _fresh >= 0 && !window ) {
            constexpr uint32_t LASTS = 900;
            if ( !_freshSince )
                _freshSince = ms | 1;
            const int is = static_cast<int>( std::min<uint32_t>( ( ms - _freshSince ) * 15 / LASTS, 15 ) );
            if ( is != _freshness ) {
                _freshness = static_cast<int8_t>( is );
                const Box b = freshAt();
                if ( is == 15 )
                    _fresh = -1; /* it stands there like the others */
                paint( b );
                some = true;
            }
        }
        for ( int n = 0; n < _houses && !window && h3::nowUs() - from < us; ++n ) {
            _turn = ( _turn + 1 ) % _houses;
            House & h = _house[_turn];
            if ( h.group < 0 || _turn == _fresh )
                continue;
            const Head & g = *_group[h.group].head;
            const int frame = g.frames ? static_cast<int>( ms * g.fps / 1000 % g.frames ) : 0;
            if ( frame == h.frame )
                continue;
            /* only what the two frames cover */
            Box b = {};
            for ( int i = 0; i < _group[h.group].head->refs; ++i ) {
                const Ref & r = _group[h.group].head->ref()[i];
                if ( r.frame == frame + 1 || r.frame == h.frame + 1 )
                    b = b.with( r.box() );
            }
            h.frame = static_cast<uint8_t>( frame );
            b = b.moved( h.dx, h.dy - UP );
            b.y1 = std::min( b.y1, SEEN_H );
            paint( b );
            some = true;
        }
        return some;
    }

    int TownScreen::at( const int x, const int y ) const
    {
        for ( int i = _houses; i-- && y < PANEL_Y; ) {
            const House & h = _house[i];
            if ( h.body && h.body->bytes && skinSeen( *h.body, _group[ART].data + h.body->at - _group[ART].head->from, true, x, y + UP ) )
                return i;
        }
        return -1;
    }

    void TownScreen::point( const int x, const int y )
    {
        if ( _x && ( _x->deal.is() || _x->notice.is() ) ) {
            Box changed;
            if ( _x->notice.is() ? _x->notice.point( x, y, changed ) : _x->deal.point( x, y, changed ) )
                paint( changed );
            return;
        }
        if ( const int b = _x ? button( x, y ) : 0; b != _button ) {
            const int was = _button;
            _button = b;
            for ( const int i : { was, b } )
                if ( i ) {
                    const Box b_ = to( AT[i] );
                    paint( { b_.x0 - 2, b_.y0 - 2, b_.x1 + 2, b_.y1 + 2 } );
                }
            if ( const Ref * const r = was >= B_TOWN || b >= B_TOWN ? find( _group[BAR], "town_name" ) : nullptr )
                paint( r->box() );
        }
        const int is = at( x, y );
        if ( is == _under )
            return;
        const int was = _under;
        _under = is;
        for ( const int i : { was, is } )
            if ( i >= 0 )
                paint( boxOf( _house[i] ).cut( { 0, 0, SHOW_W, SEEN_H } ) );
        if ( const Ref * const r = find( _group[BAR], "town_name" ) )
            paint( r->box() );
    }

    /* ---- the panel: the garrison above, the army at the gate below, the player's towns ---- */
    const Deal & TownScreen::deal() const
    {
        return _x->deal;
    }
    const Notice & TownScreen::notice() const
    {
        return _x->notice;
    }
    Box TownScreen::slot( const int row, const int i )
    {
        const int x = RING_X + 12 + i * RING_BY, y = RING_Y + 10 + row * ROW_BY_;
        return to( Box{ x, y, x + RING_BY, y + ROW_BY_ } );
    }
    int TownScreen::button( const int x, const int y ) const
    {
        int mine = 0;
        for ( int i = 0; i < _world->towns(); ++i )
            mine += _world->where( _world->town( i ) ).owner == _world->me;
        for ( int i = B_LORD; i; --i )
            if ( in( to( AT[i] ), x, y ) && ( i != B_LORD || _x->lord.data ) && ( i != B_BACK || _firstTown > 0 ) && ( i != B_ON || _firstTown + 2 < mine ) && ( i < B_TOWN || i > B_TOWN2 || _firstTown + i - B_TOWN < mine ) )
                return i;
        return 0;
    }
    void TownScreen::panel( const Canvas & c )
    {
        const auto put = [&]( const Part & p, const int x, const int y ) {
            if ( p.data )
                skinDraw( c, c.box(), p.ref, p.data, true, x, y );
        };
        static const char * const LIT[3] = { "menu_button_highlighted", "move_up_highlighted", "move_down_highlighted" };
        const Group & bar = _group[BAR];
        if ( _button >= B_MENU && _button <= B_DOWN )
            if ( const Ref * const r = find( bar, LIT[_button - B_MENU] ); r && r->bytes )
                skinDraw( c, c.box(), *r, bar.data + r->at - bar.head->from, true, 0, 0 );
        if ( _x->lord.data ) {
            put( _x->lord, to( AT[B_LORD].x0 ), to( AT[B_LORD].y0 ) );
            if ( const Ref * const r = find( bar, "lord_border" ); r && r->bytes )
                skinDraw( c, c.box(), *r, bar.data + r->at - bar.head->from, true, 0, 0 );
        }
        const Box half = to( AT[B_HALF] ), ok = to( AT[B_OK] );
        put( _x->half[_half || _button == B_HALF], half.x0, half.y0 );
        put( _x->ok[_button == B_OK], ok.x0, ok.y0 );
        for ( int row = 0; row < 2; ++row )
            for ( int i = 0; i < STACKS; ++i ) {
                const int x = to( RING_X + i * RING_BY ), y = to( RING_Y + row * ROW_BY_ );
                put( _x->face[row][i], x + to( 15 ), y + to( 15 ) );
                put( _x->ring[row * 3 + ( !i ? 0 : i == STACKS - 1 ? 2 : 1 )][_pick == row * STACKS + i], x, y );
            }
        for ( int row = 0; row < 2; ++row ) /* the numbers over all rings */
            for ( int i = 0; i < STACKS; ++i ) {
                const int x = to( RING_X + i * RING_BY ), y = to( RING_Y + row * ROW_BY_ );
                const Stack s = _world->stackOf( _town, row, i );
                if ( s.what == NONE )
                    continue;
                put( _x->inset, x, y );
                if ( s.what & HERO ) {
                    heroBars( c, c.box(), x, y, _world->barsOf( s.what & ~HERO ) );
                    continue;
                }
                char n[8];
                shorten( s.many, _small, NUMBER_W, n, sizeof n );
                _small.draw( c, x + ( to( 16 ) + to( 68 ) - _small.width( n ) ) / 2, y + ( to( 61 ) + to( 83 ) - _small.height() ) / 2, n, INK, 0xCE59 );
            }
        int n = -_firstTown;
        for ( int i = 0; i < _world->towns(); ++i ) {
            if ( _world->where( _world->town( i ) ).owner != _world->me )
                continue;
            if ( n >= 0 && n < 2 ) {
                const int x = to( LIST_X ), y = to( LIST_Y + n * LIST_BY );
                const Box inside{ x + to( 10 ), y + to( 12 ), x + to( 78 ), y + to( 60 ) };
                for ( int k = 0; k < 2; ++k )
                    if ( const Part & p = _x->view[n][k]; p.data )
                        skinDraw( c, inside.cut( c.box() ), p.ref, p.data, true, inside.x0 - 1, inside.y0 );
                townBars( c, inside, inside.x0, inside.y0, _world->progress( _world->town( i ) ) );
                const Box near = Box{ 0, 0, NEAR_W, NEAR_H }.moved( x + to( 81 ), y + to( 12 ) ), seen = near.cut( c.box() );
                for ( int v = seen.y0; v < seen.y1; ++v )
                    for ( int u = seen.x0; u < seen.x1; ++u )
                        *c.at( u, v ) = _x->near[n][( v - near.y0 ) * NEAR_W + u - near.x0];
                put( _x->frame[i == _town || _button == B_TOWN + n], x, y );
                put( _x->view[n][2], x, y );
            }
            ++n;
        }
        const auto arrow = [&]( const Part & p, const int b ) { put( p, to( AT[b].x0 ) - p.ref.x0, to( AT[b].y0 ) - p.ref.y0 ); };
        if ( _firstTown > 0 )
            arrow( _x->arrow[0], B_BACK );
        if ( n > 2 )
            arrow( _x->arrow[1], B_ON );
    }

    /* ---- what a click does ---- */
    void TownScreen::ask( const Say::Kind kind )
    {
        Say & s = _x->say;
        s.kind = kind;
        s.x = SHOW_W / 2;
        s.y = 400;
        if ( _x->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _x->notice.box() );
    }
    void TownScreen::tells( const char * const title, const char * const text )
    {
        memset( static_cast<void *>( &_x->say ), 0, sizeof( Say ) );
        snprintf( _x->say.title, sizeof _x->say.title, "%s", title );
        snprintf( _x->say.text, sizeof _x->say.text, "%s", text );
        _asked = 0;
        ask( Say::TELLS );
    }
    void TownScreen::deals( const Deal::Kind k, const int what )
    {
        if ( _x->deal.open( *_pack, *_world, _town, k, what ) )
            paint( _x->deal.box() );
        else
            tells( _name, lastError );
    }
    /* who is there has changed */
    void TownScreen::moved()
    {
        _pick = -1;
        _half = false;
        faces();
    }

    void TownScreen::changes()
    {
        if ( _x )
            moved();
    }
    /* a window of the caravans or of the governor: over the town, or why not */
    void TownScreen::yard( const int kind )
    {
        char text[500];
        if ( kind == Yard::CELLS ) { /* there may be room for them now */
            _world->releases( _town );
            _world->arrive( _town );
            moved();
            low();
            if ( Say & s = _x->say; _world->unheard( s ) ) {
                snprintf( text, sizeof text, "%.499s", s.text );
                return tells( _name, text );
            }
        }
        if ( Yard::may( *_world, static_cast<Yard::Kind>( kind ), _town, text, sizeof text ) )
            _yard = static_cast<int8_t>( kind );
        else
            tells( _name, text );
    }

    void TownScreen::visit( const int b )
    {
        const Town & t = _world->town( _town );
        const bool mine = _world->where( t ).owner == _world->me, guest = _world->guests( _town );
        char name[40], text[400];
        if ( b == VILLAGE_HALL || b == TOWN_HALL || b == CITY_HALL )
            return deals( Deal::HALL, 0 );
        if ( b == FORT || b == CITADEL || b == CASTLE ) {
            bool some = false;
            for ( int d = 0; d <= DWELLINGS; ++d )
                some = some || _world->livesIn( _town, d ) >= 0;
            if ( some )
                return deals( Deal::WALLS, 0 );
            _world->phrase( "town.castle_no_dwellings", text, sizeof text );
            return tells( _name, text );
        }
        if ( b >= DWELLING && b < DWELLING + DWELLINGS )
        {
            musicTune( "dialogue.recruit" );
            return deals( Deal::HIRE, b - DWELLING );
        }
        if ( ( b >= GUILD && b < GUILD + 5 ) || b == LIBRARY || b == LIBRARY + 1 ) {
            _reads = true;
            return;
        }
        if ( b == PORTAL )
            return deals( Deal::HIRE, SUMMONED );
        if ( ( b == SEMINARY || b == UNIVERSITY ) && ( mine || guest ) ) {
            _learns = true;
            return;
        }
        if ( b == SMITHY && ( mine || guest ) ) {
            for ( int i = 0; i < 2 * STACKS && !_sells; ++i )
                _sells = _world->customer( _town, i / STACKS, i % STACKS ).what != NONE;
            if ( _sells )
                return;
            _world->phrase( "no_armies_for_blacksmith.text", text, sizeof text );
            return tells( _name, text );
        }
        if ( b == CARAVAN && ( mine || guest ) )
            return yard( Yard::MENU );
        if ( b == PRISON && mine )
            return yard( Yard::CELLS );
        if ( b == TRANSFORMER && ( mine || guest ) )
            return transformer();
        _world->titleOf( t.type, b, name, sizeof name, text, sizeof text );
        if ( b == TAVERN && mine ) {
            if ( !t.tavern )
                return deals( Deal::HERO_, 0 );
            _world->phrase( t.tavern == 1 ? "town_tavern_tomorrow.misc" : "town_tavern_empty.misc", text, sizeof text );
            if ( char * const p = strstr( text, "%days" ) ) {
                char rest[80];
                snprintf( rest, sizeof rest, "%s", p + 5 );
                snprintf( p, sizeof text - static_cast<size_t>( p - text ), "%d%s", t.tavern, rest );
            }
        }
        else if ( b == SHIPYARD && ( mine || guest ) ) {
            Spot at{};
            const bool room = _world->shipAt( _town, at ), rich = _world->funds[_world->me][GOLD] >= World::SHIP_GOLD && _world->funds[_world->me][WOOD] >= World::SHIP_WOOD;
            _world->phrase( !room ? "town_no_place_for_boat.misc" : !rich ? "town_no_money_for_boat.misc" : "town_buy_boat.misc", text, sizeof text );
            if ( room && rich ) {
                Say & s = _x->say;
                memset( static_cast<void *>( &s ), 0, sizeof s );
                snprintf( s.title, sizeof s.title, "%s", name );
                snprintf( s.text, sizeof s.text, "%s", text );
                s.icons = 2;
                s.icon[0].well = s.icon[1].well = 0;
                s.icon[0].framed = s.icon[1].framed = false;
                s.icon[0].set = s.icon[1].set = Say::MATERIAL;
                s.icon[0].name = hashed( "gold" );
                s.icon[1].name = hashed( "wood" );
                snprintf( s.icon[0].words, sizeof s.icon[0].words, "%ld", static_cast<long>( World::SHIP_GOLD ) );
                snprintf( s.icon[1].words, sizeof s.icon[1].words, "%ld", static_cast<long>( World::SHIP_WOOD ) );
                _asked = SHIPYARD;
                return ask( Say::ASKS );
            }
        }
        tells( name, text );
    }

    /* the grail is brought: shall it stay? */
    void TownScreen::greets()
    {
        const int gift = _x && _world->where( _world->town( _town ) ).owner == _world->me ? _world->brings( _town ) : -1;
        if ( gift < 0 )
            return;
        const bool has = _world->town( _town ).built >> GRAIL & 1;
        Say & s = _x->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        char name[56], house[40];
        _world->phrase( has ? "grail_already_built.text" : "grail_offer.text", s.text, sizeof s.text );
        _world->nameOf( _world->gift( static_cast<uint32_t>( gift ) ).relic, false, name, sizeof name );
        snprintf( s.title, sizeof s.title, "%s", name );
        _world->titleOf( _type, GRAIL, house, sizeof house );
        while ( strstr( s.text, "%artifact" ) )
            replaced( s.text, sizeof s.text, "%artifact", name );
        while ( strstr( s.text, "%building_name" ) )
            replaced( s.text, sizeof s.text, "%building_name", house );
        _asked = has ? 0 : GRAIL;
        ask( has ? Say::TELLS : Say::ASKS );
    }
    /* the undead transformer: the game's window with those of the garrison and of the army at the gate who may become undead */
    void TownScreen::transformer()
    {
        Say & s = _x->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        _world->phrase( "skeleton_transformer_title.misc", s.title, sizeof s.title );
        _world->phrase( "skeleton_transformer_text.misc", s.text, sizeof s.text );
        for ( int i = 0; i < 2 * STACKS && s.icons < static_cast<int>( sizeof s.icon / sizeof *s.icon ); ++i ) {
            if ( _world->transforms( _town, i / STACKS, i % STACKS, false ) < 0 )
                continue;
            const Stack k = _world->stackOf( _town, i / STACKS, i % STACKS );
            Say::Icon & to = s.icon[s.icons];
            to.set = Say::CREATURE;
            to.name = hashed( _world->creature( k.what ).word );
            snprintf( to.words, sizeof to.words, "%d", k.many );
            s.of[s.icons++] = static_cast<int16_t>( i );
        }
        _asked = 0;
        if ( !s.icons )
            return ask( Say::TELLS );
        _world->phrase( "skeleton_transformer_max_button.misc", s.row[0], sizeof s.row[0] );
        s.layout = Say::TRANSFORM;
        _asked = TRANSFORMER;
        ask( Say::CHOOSES );
    }
    void TownScreen::answer( const int choice )
    {
        if ( choice < 0 )
            return;
        const int asked = _asked;
        const int of = choice > 0 && _x->say.kind == Say::CHOOSES && asked != TRANSFORMER ? _x->say.of[choice - 1] : -1;
        const Box b = _x->notice.box();
        _x->notice.close();
        _asked = 0;
        paint( b );
        if ( asked == TRANSFORMER ) {
            bool some = false, few = false;
            for ( int i = 0; choice > 1 && i < _x->say.icons; ++i )
                if ( ( choice - 1 ) >> i & 1 ) {
                    const int n = _world->transforms( _town, _x->say.of[i] / STACKS, _x->say.of[i] % STACKS, true );
                    some = some || n > 0;
                    few = few || !n;
                }
            if ( some ) {
                moved();
                all();
            }
            if ( few ) {
                char title[48], text[100];
                _world->phrase( "skeleton_transformer_title.misc", title, sizeof title );
                _world->phrase( "skeleton_transformer_transform_denied.misc", text, sizeof text );
                tells( title, text );
            }
            return;
        }
        if ( of >= YARDS )
            yard( of - YARDS );
        else if ( of >= 0 )
            visit( of );
        else if ( asked == GRAIL && choice ) {
            _world->houses( _town );
            grows();
            all();
        }
        else if ( asked == SHIPYARD && choice ) {
            char name[40], text[100];
            if ( !_world->buyShip( _town ) )
                return;
            _world->titleOf( _type, SHIPYARD, name, sizeof name );
            _world->phrase( "town_ship_built.misc", text, sizeof text );
            low();
            tells( name, text );
        }
    }

    void TownScreen::drag( const int x, const int y )
    {
        Box b;
        if ( _x && _x->deal.is() && !_x->notice.is() && _x->deal.drag( x, y, b ) )
            paint( b );
    }

    TownScreen::Click TownScreen::key( const bool yes )
    {
        if ( !_x )
            return yes ? STAYS : LEAVES;
        if ( _x->notice.is() ) {
            Box b;
            const int choice = _x->notice.key( yes, b );
            if ( !b.empty() )
                paint( b );
            answer( choice );
            return STAYS;
        }
        if ( !_x->deal.is() ) {
            if ( _pick < 0 )
                return LEAVES;
            _pick = -1;
            _half = false;
            low();
            return STAYS;
        }
        Box b;
        const Deal::Answer a = _x->deal.key( yes, b );
        return after( a, b );
    }
    /* what a window of the town has done */
    TownScreen::Click TownScreen::after( const Deal::Answer a, const Box & b )
    {
        if ( a == Deal::STAYS ) {
            if ( !b.empty() )
                paint( b );
            return STAYS;
        }
        const Deal::Kind kind = _x->deal.kind();
        if ( a == Deal::SHUT || ( kind != Deal::WALLS ) )
            _x->deal.close();
        if ( a == Deal::DEALT ) {
            if ( kind == Deal::STRUCTURE )
                grows();
            _world->arrive( _town );
            moved();
            all();
        }
        else {
            moved();
            paint( b );
            low();
        }
        return STAYS;
    }

    TownScreen::Click TownScreen::click( const int x, const int y, const bool half )
    {
        if ( !_x )
            return _under < 0 ? LEAVES : STAYS;
        Box b;
        if ( _x->notice.is() ) {
            const int choice = _x->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            answer( choice );
            return STAYS;
        }
        if ( _x->deal.is() ) {
            const Deal::Answer a = _x->deal.click( x, y, b );
            return after( a, b );
        }
        if ( const int is = at( x, y ); is >= 0 ) {
            visit( _house[is].building );
            return STAYS;
        }
        int mine = 0;
        const int which = button( x, y );
        switch ( which ) {
        case B_OK:
            return LEAVES;
        case B_UP:
        case B_DOWN:
            if ( _world->moveAll( _town, which == B_DOWN ) ) {
                _world->arrive( _town );
                moved();
                low();
            }
            return STAYS;
        case B_LORD:
            yard( Yard::LORD );
            return STAYS;
        case B_HALF:
            _half = !_half;
            low();
            return STAYS;
        case B_BACK:
        case B_ON:
            _firstTown += which == B_ON ? 1 : -1;
            faces();
            low();
            return STAYS;
        case B_TOWN:
        case B_TOWN2:
            for ( int i = 0; i < _world->towns(); ++i )
                if ( _world->where( _world->town( i ) ).owner == _world->me && mine++ == _firstTown + which - B_TOWN )
                    _other = i;
            return _other >= 0 && _other != _town ? ELSEWHERE : STAYS;
        case B_MENU: {
            Say & s = _x->say;
            memset( static_cast<void *>( &s ), 0, sizeof s );
            snprintf( s.title, sizeof s.title, "%s", _name );
            const uint64_t built = _world->town( _town ).built;
            const auto row = [&]( const char * const key, const int of ) {
                _world->phrase( key, s.row[s.rows], sizeof s.row[0] );
                s.of[s.rows++] = static_cast<int16_t>( of );
            };
            row( "town_purchase_building.misc", VILLAGE_HALL );
            if ( built >> FORT & 1 )
                row( "town_hire_creature.misc", FORT );
            if ( built >> TAVERN & 1 )
                row( "town_hire_hero.misc", TAVERN );
            if ( built >> SHIPYARD & 1 )
                row( "town_build_ship.misc", SHIPYARD );
            if ( built >> SMITHY & 1 )
                row( "town_use_blacksmith.misc", SMITHY );
            if ( built >> CARAVAN & 1 ) {
                row( "town_create_caravan.misc", YARDS + Yard::CREATE );
                row( "town_view_caravans.misc", YARDS + Yard::VIEW );
                row( "town_handle_arriving_caravans.misc", YARDS + Yard::ARRIVED );
            }
            if ( built >> TRANSFORMER & 1 )
                row( "town_skeleton_transformer.misc", TRANSFORMER );
            row( "town_choose_lord.misc", YARDS + Yard::LORD );
            row( "town_prison.misc", YARDS + Yard::CELLS );
            ask( Say::CHOOSES );
            return STAYS;
        }
        default:
            break;
        }
        for ( int row = 0; row < 2; ++row )
            for ( int i = 0; i < STACKS; ++i ) {
                if ( !in( slot( row, i ), x, y ) )
                    continue;
                const int is = row * STACKS + i, was = _pick;
                if ( was < 0 || was == is ) {
                    _pick = was < 0 && _world->stackOf( _town, row, i ).what != NONE ? is : -1;
                    _half = _pick >= 0 && ( _half || half );
                    low();
                    return STAYS;
                }
                const Stack from = _world->stackOf( _town, was / STACKS, was % STACKS );
                if ( ( _half || half ) && from.many > 1 && !( from.what & HERO ) ) {
                    if ( _world->mayMove( _town, was / STACKS, was % STACKS, row, i, 1 ) )
                        deals( Deal::SPLIT, ( was / STACKS ) << 9 | ( was % STACKS ) << 6 | row << 3 | i );
                    return STAYS;
                }
                _world->move( _town, was / STACKS, was % STACKS, row, i );
                _world->arrive( _town );
                moved();
                low();
                return STAYS;
            }
        return STAYS;
    }
    void TownScreen::hint( const int x, const int y, const bool held, char * const text, const uint32_t room ) const
    {
        text[0] = 0;
        if ( !_x )
            return;
        if ( _x->notice.is() )
            return static_cast<void>( h4::tell( _pack->store(), _x->notice.tip( x, y ), held, text, room ) );
        if ( _x->deal.is() )
            return _x->deal.hint( x, y, held, text, room );
        const auto tell = [&]( const char * const item, const char * const of = "town_screen" ) { _world->advice( of, item, held, text, room ); };
        switch ( const int b = button( x, y ) ) {
        case B_MENU:
            return tell( "main_menu" );
        case B_UP:
            return tell( "move_adjacent_to_garrison", "shared" );
        case B_DOWN:
            return tell( "move_garrison_to_adjacent", "shared" );
        case B_HALF:
            return tell( "split" );
        case B_OK:
            return tell( "ok", "shared" );
        case B_LORD:
            return tell( "governer" );
        case B_TOWN:
        case B_TOWN2: {
            int n = b - B_TOWN + _firstTown;
            for ( int i = 0; i < _world->towns(); ++i )
                if ( _world->where( _world->town( i ) ).owner == _world->me && !n-- )
                    snprintf( text, room, "%s", _world->town( i ).name );
            return;
        }
        default:
            break;
        }
        for ( int row = 0; row < 2; ++row )
            for ( int i = 0; i < STACKS; ++i )
                if ( const int rx = RING_X + i * RING_BY + 12, ry = RING_Y + row * ROW_BY_ + 10; in( to( Box{ rx, ry, rx + RING_BY, ry + ROW_BY_ } ), x, y ) )
                    if ( const Stack s = _world->stackOf( _town, row, i ); s.what != NONE )
                        return _world->tellStack( s, text, room );
        static const char * const FUND[] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
        for ( const char * const f : FUND ) { /* a heap's layer may be far wider than the heap (sulfur's is 201 pixels): the place is that of its number, and what stands above it */
            char number[24];
            snprintf( number, sizeof number, "%s_number", f );
            if ( const Ref * const r = find( _group[BAR], number ); r && in( Box{ r->x0, r->y0 - 28, r->x1, r->y1 }, x, y ) )
                return tell( f, "shared" );
        }
        if ( const int is = at( x, y ); is >= 0 ) {
            char name[48];
            _world->titleOf( _type, _house[is].building, name, sizeof name, held ? text : nullptr, room );
            if ( !held )
                snprintf( text, room, "%s", name );
        }
    }
}
