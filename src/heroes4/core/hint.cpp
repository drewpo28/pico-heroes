/*
 * pico-heroes - see hint.h
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hint.h"
#include "curtain.h"
#include "skills.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    namespace
    {
        Hint * shown = nullptr; /* there is one at most */
        constexpr uint16_t YELLOW = 0xFFFB, BLACK = 0x0020;
        constexpr int EDGE = 4;
    }
    void toPaletteFast( const Canvas & c, uint8_t * out, int stride ); /* show.cpp */

    void toPalette( const Canvas & c, uint8_t * const out, const int stride )
    {
        if ( ( curtainIs() || !shown ) && curtainTakes( c, out, stride ) )
            return;
        if ( !shown || stride != SHOW_W || out < shown->_screen || out >= shown->_screen + SHOW_W * SHOW_H )
            return toPaletteFast( c, out, stride );
        const Box & b = shown->_box;
        const int at = static_cast<int>( out - shown->_screen ), x = at % SHOW_W, y = at / SHOW_W;
        const Box cut = Box{ x, y, x + c.w, y + c.h }.cut( b );
        if ( cut.empty() )
            return toPaletteFast( c, out, stride );
        for ( int j = 0; j < c.h; ++j ) { /* its pixels go by their place in the canvas, so each row may go for itself */
            const auto row = [&]( const int from, const int till, uint8_t * const to ) {
                if ( till > from )
                    toPaletteFast( { c.px + j * c.w + from, c.x + from, c.y + j, till - from, 1 }, to, SHOW_W );
            };
            uint8_t * const to = out + j * SHOW_W;
            if ( y + j < cut.y0 || y + j >= cut.y1 ) {
                row( 0, c.w, to );
                continue;
            }
            row( 0, cut.x0 - x, to );
            row( cut.x0 - x, cut.x1 - x, shown->_below + ( y + j - b.y0 ) * ( b.x1 - b.x0 ) + cut.x0 - b.x0 );
            row( cut.x1 - x, c.w, to + cut.x1 - x );
        }
    }

    bool Hint::open( const Font & f, const char * const text, const int x, const int y, uint8_t * const screen, uint16_t * const canvas, Pack * const paper )
    {
        close();
        if ( !text || !*text )
            return false;
        struct Work
        {
            Frame box, paper;
            char rows[1600];
        };
        Work * const w = static_cast<Work *>( bigAlloc( sizeof( Work ) ) );
        if ( !w )
            return false;
        memset( static_cast<void *>( w ), 0, sizeof *w );
        const int n = wrapped( f, text, WIDE, w->rows, sizeof w->rows );
        bool ok = !paper || ( frameRead( *paper, w->box, "layers.dialog.generic" ) && frameRead( *paper, w->paper, n * f.height() < 48 ? "layers.text_background.small" : "layers.text_background.large" ) );
        int wide = 0, i = 0;
        for ( const char * p = w->rows; i < n; ++i, p += strlen( p ) + 1 )
            wide = std::max( wide, f.width( p ) );
        const auto around = []( const Frame & a, const Box & b ) { return Box{ b.x0 - ( a.inside.x0 - a.all.x0 ), b.y0 - ( a.inside.y0 - a.all.y0 ), b.x1 + a.all.x1 - a.inside.x1, b.y1 + a.all.y1 - a.inside.y1 }; };
        Box words = { 0, 0, wide, n * f.height() }, page = {};
        _box = { -EDGE, -EDGE, words.x1 + EDGE, words.y1 + EDGE };
        if ( paper ) {
            page = around( w->paper, words );
            _box = around( w->box, page );
        }
        const int high = _box.y1 - _box.y0;
        int left = x, top = y >= high ? y - high : y + 16; /* above the pointer, or below it */
        left = std::max( 0, std::min( left, SHOW_W - ( _box.x1 - _box.x0 ) ) );
        top = std::max( 0, std::min( top, SHOW_H - high ) );
        const int dx = left - _box.x0, dy = top - _box.y0;
        words = words.moved( dx, dy );
        page = page.moved( dx, dy );
        _box = _box.moved( dx, dy ).cut( { 0, 0, SHOW_W, SHOW_H } );
        const int w_ = _box.x1 - _box.x0, h_ = _box.y1 - _box.y0;
        _mine = ok ? static_cast<uint8_t *>( bigAlloc( 2 * w_ * h_ ) ) : nullptr;
        ok = _mine;
        if ( ok ) {
            _below = _mine + w_ * h_;
            _screen = screen;
            _paper = paper;
            const int most = std::min( h_, CANVAS / w_ );
            for ( int from = _box.y0; from < _box.y1; from += most ) {
                const Canvas c{ canvas, _box.x0, from, w_, std::min( most, _box.y1 - from ) };
                for ( int k = 0; k < c.w * c.h; ++k )
                    c.px[k] = paper ? 0 : YELLOW;
                if ( paper ) {
                    frameDraw( c, w->box, _box );
                    frameDraw( c, w->paper, page );
                }
                else
                    for ( int j = 0; j < c.h; ++j )
                        for ( int k = 0; k < c.w; ++k )
                            if ( !k || k == c.w - 1 || from + j == _box.y0 || from + j == _box.y1 - 1 )
                                c.px[j * c.w + k] = BLACK;
                const char * p = w->rows;
                for ( int k = 0; k < n; ++k, p += strlen( p ) + 1 )
                    if ( const int at = words.y0 + k * f.height(); at < c.y + c.h && at + f.height() > c.y )
                        f.draw( c, ( words.x0 + words.x1 - f.width( p ) ) / 2, at, p, BLACK, paper ? GLINT : 0 );
                toPaletteFast( c, _mine + ( from - _box.y0 ) * w_, w_ );
            }
            for ( int j = 0; j < h_; ++j ) {
                uint8_t * const to = screen + ( _box.y0 + j ) * SHOW_W + _box.x0;
                memcpy( _below + j * w_, to, w_ );
                memcpy( to, _mine + j * w_, w_ );
            }
            shown = this;
        }
        frameDrop( w->box );
        frameDrop( w->paper );
        bigFree( w );
        return ok;
    }
    void Hint::close()
    {
        if ( !_mine )
            return;
        shown = nullptr;
        const int w = _box.x1 - _box.x0;
        for ( int j = _box.y0; j < _box.y1; ++j )
            memcpy( _screen + j * SHOW_W + _box.x0, _below + ( j - _box.y0 ) * w, w );
        bigFree( _mine );
        _mine = _below = nullptr;
        _paper = false;
    }

    /* ---- the words ---- */
    /* of the table of all windows' buttons: the name, or what it is for. Of two the later one counts */
    bool World::advice( const char * const window, const char * const item, const bool held, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        for ( Table t( *_store, "table.interface" ); t.row(); )
            if ( t.cell( 0 ).is( window ) && t.cell( 1 ).is( item ) )
                copy( to, room, t.cell( held ? 3 : 2 ) );
        return to[0];
    }
    /* a hero, or so many of a creature */
    void World::tellStack( const Stack & s, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        if ( s.what == NONE )
            return;
        if ( !( s.what & HERO ) ) {
            snprintf( to, room, "%d %s", s.many, s.many == 1 ? _creature[s.what].one : _creature[s.what].name );
            return;
        }
        const int hero = s.what & ~HERO;
        char hits[32], points[32];
        phrase( "hit_points.dialog", hits, sizeof hits );
        phrase( "spell_points.dialog", points, sizeof points );
        const int most = healthOf( hero );
        snprintf( to, room, "%s\n%d/%d %s\n%d/%d %s", _map->hero[hero].name, most - _deeds[hero].hurt, most, hits, _deeds[hero].points, mostPoints( hero ), points );
    }
    void World::tellCreature( const int what, const bool held, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        if ( !held )
            return static_cast<void>( snprintf( to, room, "%s", _creature[what].name ) );
        for ( Table t( *_store, "table.creatures" ); t.row(); )
            if ( t.cell( 0 ).is( _creature[what].word ) && t.number( 5 ) )
                copy( to, room, t.longer.n ? t.longer : t.last() );
    }
    void World::tellRelic( const int relic, const bool held, char * const to, const uint32_t room ) const
    {
        nameOf( relic, false, to, room );
        const uint32_t n = static_cast<uint32_t>( strlen( to ) );
        if ( !held || n + 2 >= room )
            return;
        char * const more = to + n + 1;
        more[0] = 0;
        if ( relic & ( A_SCROLL | A_PARCHMENT ) ) {
            phrase( relic & A_SCROLL ? "scroll_help.artifact" : "parchment_help.artifact", more, room - n - 1 );
            replaced( more, room - n - 1, "%spell_name", told( relic & 0xFF ).name );
        }
        else {
            Table t( *_store, "table.artifacts" );
            for ( int i = -2; t.row(); ++i )
                if ( i == relic )
                    copy( more, room - n - 1, t.cell( 7 ) );
        }
        if ( more[0] )
            to[n] = '\n';
    }
    void World::tellGift( const uint32_t gift, const bool held, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        for ( Table t( *_store, "table.creature_abilities" ); gift && t.row(); )
            if ( Store::hash( t.cell( 0 ).s, t.cell( 0 ).n ) == gift )
                copy( to, room, t.cell( held ? 2 : 1 ) );
    }
    void World::tellMastery( const int k, const int well, const bool held, char * const to, const uint32_t room ) const
    {
        tell( *_store, { nullptr, nullptr, nullptr, false, k, well }, held, to, room );
    }
    /* "Mullich/Level: 1/Class: Knight/Alignment: Life", as the list of the armies tells it */
    void World::tellLeader( const Army & a, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        const int k = leaderOf( a );
        if ( k < 0 || a.stack[k].what == NONE )
            return;
        const Stack & s = a.stack[k];
        char n[16], word[48];
        if ( !( s.what & HERO ) ) {
            phrase( "army_list_right_click_creature.misc", to, room );
            snprintf( n, sizeof n, "%d", s.many );
            replaced( to, room, "%number", n );
            replaced( to, room, "%name", s.many == 1 ? _creature[s.what].one : _creature[s.what].name );
            return;
        }
        const int hero = s.what & ~HERO;
        static const char * const KEY[TOWNS] = { "life.town", "order.town", "death.town", "chaos.town", "nature.town", "might.town" };
        phrase( "army_list_right_click_hero.misc", to, room );
        snprintf( n, sizeof n, "%d", _deeds[hero].level );
        replaced( to, room, "%level", n );
        char key[24];
        snprintf( key, sizeof key, "%s", skill::CLASS[std::min<int>( _map->hero[hero].trade, skill::CLASSES - 1 )] );
        if ( !phrase( key, word, sizeof word ) )
            snprintf( word, sizeof word, "%s", key );
        replaced( to, room, "%class", word );
        phrase( KEY[schoolOf( hero )], word, sizeof word );
        replaced( to, room, "%align", word );
        replaced( to, room, "%name", _map->hero[hero].name );
    }
    /* "Adventure Map [row,column]: "; how long that is */
    uint32_t World::tellSpot( const Spot & s, char * const to, const uint32_t room ) const
    {
        phrase( "adventure_coordinates.misc", to, room );
        for ( const int is : { s.row, s.column } ) {
            char n[8];
            snprintf( n, sizeof n, "%d", is );
            char * const at = strstr( to, "%i" );
            const uint32_t have = static_cast<uint32_t>( strlen( to ) ), wide = static_cast<uint32_t>( strlen( n ) );
            if ( !at || have + wide - 2 >= room )
                break;
            memmove( at + wide, at + 2, strlen( at + 2 ) + 1 );
            memcpy( at, n, wide );
        }
        const uint32_t have = static_cast<uint32_t>( strlen( to ) );
        if ( have && have + 1 < room && to[have - 1] != ' ' )
            return to[have] = ' ', to[have + 1] = 0, have + 1;
        return have;
    }
    /* the ground there, or that nobody was there yet */
    void World::tellGround( const Spot & s, const bool held, char * const to, const uint32_t room ) const
    {
        static const char * const LAND[] = { "water", "grass", "rough", "swamp", "volcanic", "snow", "sand", "dirt", "subterranean" };
        static const char * const OTHER[] = { "water_river", "lava_river", "ice_river", "all.special", "life.special", "order.special", "death.special", "chaos.special", "nature.special", "combat.special" };
        const Cell * const c = _map->cell( s.row, s.column, s.level );
        char key[48];
        if ( !c )
            snprintf( key, sizeof key, "off_the_map" );
        else if ( fog().at( s.row, s.column, s.level ) == Fog::DARK )
            snprintf( key, sizeof key, "unexplored%s", held ? "" : ".misc" );
        else if ( c->over & 3 )
            snprintf( key, sizeof key, "Road_%d", c->over & 3 );
        else if ( const int rock = c->over >> 2 & 3 )
            snprintf( key, sizeof key, "rock.%s.terrain", rock == 1 ? "cave" : "stone" );
        else if ( const int ground = c->ground & 31; ground < 9 )
            snprintf( key, sizeof key, "%s_%d", LAND[ground], ( c->ground >> 5 & 1 ) + 1 );
        else
            snprintf( key, sizeof key, "%s", OTHER[std::min( ground - 9, 9 )] );
        if ( held )
            snprintf( key + strlen( key ), sizeof key - strlen( key ), ".description" );
        phrase( key, to, room );
    }
    /* what stands on the map: its name, or what it is good for */
    void World::tellThing( const Thing & t, const bool held, char * const to, const uint32_t room )
    {
        to[0] = 0;
        if ( const int town = townOf( t ); town >= 0 && !held ) {
            char type[48];
            static const char * const KEY[TOWNS] = { "haven", "academy", "necropolis", "asylum", "preserve", "stronghold" };
            advice( "kingdom_trade", KEY[std::min<int>( _town[town].type, TOWNS - 1 )], false, type, sizeof type );
            phrase( "named_object_balloon_help", to, room );
            replaced( to, room, "%name", _town[town].name );
            replaced( to, room, "%type", type );
            return;
        }
        const Place * const p = _map->placeOf( t );
        if ( !p )
            return;
        if ( !held ) {
            nameOf( t, to, room );
            const uint32_t n = static_cast<uint32_t>( strlen( to ) );
            if ( const char * const why = n && n + 2 < room ? useOf( *p ) : nullptr ) {
                to[n] = ' ';
                phrase( why, to + n + 1, room - n - 1 );
            }
            return;
        }
        void * const room_ = _table ? nullptr : bigAlloc( sizeof( Table ) );
        Table * const mine = room_ ? new ( room_ ) Table( *_store, "table.adventure object" ) : nullptr;
        if ( mine )
            _table = mine;
        useful( *p, to, room );
        if ( mine ) {
            mine->~Table();
            bigFree( mine );
            _table = nullptr;
        }
        if ( strstr( to, "%object_name" ) ) {
            char name[96];
            nameOf( t, name, sizeof name );
            replaced( to, room, "%object_name", name );
        }
        if ( strstr( to, "%artifact_list" ) ) { /* a shop: what it sells, as its window tells */
            uint16_t has[WARES];
            char list[400] = "";
            wares( static_cast<int>( p - _map->place ), has );
            for ( const uint16_t w : has )
                if ( w != NONE ) {
                    const size_t n = strlen( list );
                    snprintf( list + n, sizeof list - n, "%s", n ? ", " : "" );
                    nameOf( w, true, list + strlen( list ), static_cast<uint32_t>( sizeof list - strlen( list ) ) );
                }
            replaced( to, room, "%artifact_list", list );
        }
        if ( strstr( to, "%material_name" ) ) { /* a pile is called as what it is of */
            char name[96];
            nameOf( t, name, sizeof name );
            replaced( to, room, "%material_name", name );
        }
    }
}
