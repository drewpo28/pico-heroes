/*
 * pico-heroes - see h4.h: a town's screen. Its picture is 1280 x 825 and stands behind a panel for 800 x 600: here it is half as large,
 * and the panel 4/5.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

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
        const char * const PANEL[] = { "background", "border", "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems", "lord_border", "menu_button_released", "move_up_released", "move_down_released" };

        constexpr int ART_H = 412, SEEN_H = 321, UP = ART_H - SEEN_H, PANEL_Y = 304; /* the art's lower part is seen, the panel's border lies over its end */
        enum Group_ { ART, BACK, BAR, FIRST };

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
        return ok && room;
    }
    bool TownScreen::open( Pack & p, const int type, const int ground, const char * const name, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _open = true;
        _pack = &p;
        _screen = screen;
        _canvas = canvas;
        snprintf( _name, sizeof _name, "%s", name );
        char file[80];
        const auto fail = [&] {
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        };
        snprintf( file, sizeof file, "layers.town.%s.layout", TYPES[type] );
        bool ok = load( _group[ART], file, 1, 2 );
        snprintf( file, sizeof file, "layers.town.%s.%s", TYPES[type], BACKS[ground] );
        ok = ok && load( _group[BACK], file, 1, 2 ) && load( _group[BAR], "layers.town.0800", 4, 5 );
        ok = ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.10" );
        if ( !ok )
            return fail();
        _groups = FIRST;
        const char * list = HOUSES[type];
        char what[40];
        bool instead;
        while ( next( list, what, instead ) ) {
            if ( !instead && _houses == 32 )
                break;
            House & h = _house[instead ? _houses - 1 : _houses++];
            h = {};
            h.group = -1;
            h.body = find( _group[ART], what );
            char dark[48];
            snprintf( dark, sizeof dark, "%s shadow", what );
            h.shadow = find( _group[ART], dark );
        }
        /* the ones that stay, by their names; their animations, if they have some */
        list = HOUSES[type];
        for ( int i = -1; next( list, what, instead ); ) {
            i += !instead;
            House & h = _house[i];
            h.name = nullptr;
            const char * follows = list;
            if ( !h.body || *follows == '>' || h.body->name != hashed( what ) )
                continue;
            snprintf( file, sizeof file, "animation.town.%s.%s.h4d", TYPES[type], what );
            if ( !p.store().find( hashed( file ) ) || _groups == 36 )
                continue;
            file[strlen( file ) - 4] = 0;
            Group & g = _group[_groups];
            if ( !load( g, file, 1, 2 ) ) {
                ++_groups; /* what there is of it is freed with the others */
                return fail();
            }
            h.group = static_cast<int8_t>( _groups++ );
            const Ref * const place = g.head->ref(); /* the first layer is what lies on the building's corner */
            h.dx = static_cast<int16_t>( h.body->x0 - place->x0 );
            h.dy = static_cast<int16_t>( h.body->y0 - place->y0 );
            /* where the first frame has a picture, the second layer stands for the building */
            for ( int k = 0; k < g.head->refs; ++k )
                if ( place[k].frame == 1 && place[k].y1 > place[k].y0 && g.head->refs > 1 )
                    h.base = place + 1;
        }
        if ( !p.sync() )
            return fail();
        return true;
    }

    void TownScreen::close()
    {
        for ( Group & g : _group ) {
            bigFree( g.head );
            bigFree( g.data );
        }
        _font.close();
        _small.close();
        *this = {};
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

    void TownScreen::draw( const Canvas & c )
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const auto put = [&]( const Group & g, const Ref * const r, const int y ) {
            if ( r && r->bytes )
                skinDraw( c, c.box(), *r, g.data + r->at - g.head->from, true, 0, y );
        };
        if ( c.y < SEEN_H ) {
            const Group &back = _group[BACK], &art = _group[ART];
            put( back, back.head->ref(), -UP );
            for ( int i = 0; i < _houses; ++i )
                put( art, _house[i].shadow, -UP );
            for ( int i = 0; i < _houses; ++i )
                house( c, _house[i], i == _under ? 24 : 16 );
            for ( int i = 1; i < back.head->refs; ++i ) /* what grows before the buildings */
                put( back, back.head->ref() + i, -UP );
        }
        if ( c.y + c.h > PANEL_Y ) {
            const Group & bar = _group[BAR];
            for ( const char * const name : PANEL )
                put( bar, find( bar, name ), 0 );
            const auto text = [&]( const char * const where, const Font & f, const char * const s ) {
                if ( const Ref * const r = find( bar, where ) )
                    f.draw( c, ( r->x0 + r->x1 - f.width( s ) ) / 2, ( r->y0 + r->y1 - f.height() ) / 2, s, 0xFFFF );
            };
            text( "town_name", _font, _under >= 0 ? pointed() : _name );
            for ( const char * const number : { "gold_number", "wood_number", "ore_number", "crystal_number", "sulfur_number", "mercury_number", "gems_number" } )
                text( number, _small, "0" );
        }
    }

    const char * TownScreen::pointed() const
    {
        static char text[40];
        text[0] = 0;
        if ( _under < 0 )
            return text;
        /* its name is that of its picture: the game's table of the texts comes with the rules */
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
        const int wide = 160, high = CANVAS / wide;
        for ( int y = b.y0; y < b.y1; y += high )
            for ( int x = b.x0; x < b.x1; x += wide ) {
                const Canvas c{ _canvas, x, y, std::min( wide, b.x1 - x ), std::min( high, b.y1 - y ) };
                draw( c );
                if ( h3::paletteCounting() )
                    for ( int i = 0; i < c.w * c.h; ++i )
                        h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
                else
                    toPalette( c, _screen + y * SHOW_W + x, SHOW_W );
                h3::alive();
            }
    }

    void TownScreen::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    bool TownScreen::step( const uint32_t ms, const uint32_t us )
    {
        const uint64_t from = h3::nowUs();
        bool some = false;
        for ( int n = 0; n < _houses && h3::nowUs() - from < us; ++n ) {
            _turn = ( _turn + 1 ) % _houses;
            House & h = _house[_turn];
            if ( h.group < 0 )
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
}
