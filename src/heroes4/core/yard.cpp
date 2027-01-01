/*
 * pico-heroes - see yard.h. The game's own windows, 4/5 as large.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "yard.h"
#include "sheet.h"
#include "window.h"

#include <cstdio>
#include <new>

namespace h4
{
    namespace
    {
        const char *const RINGS = "layers.icons.creature_rings", *const SEATS = "layers.control.creature_select", *const FLAGS = "layers.icons.flags.55", *const PENNONS = "layers.icons.flags.38", *const SCROLL = "layers.control.vertical_scroll", *const BARS = "layers.town.graph";
        const char *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel", *const CLOSE = "layers.button.close", *const BUY = "layers.button.buy", *const HALF = "layers.button.split", *const HALF1 = "layers.button.split_single",
                          *const IN = "layers.button.move_caravan_to_garrison", *const OUT = "layers.button.move_caravan_to_visiting", *const DOWN = "layers.button.move_garrison_down", *const UP = "layers.button.move_up";
        const char * const WHOLE[] = { "layers.dialog.choose_lord", "layers.dialog.caravan_initial", "layers.dialog.caravan_create", "layers.dialog.caravan_view", "layers.dialog.caravan_arrival", "layers.dialog.prison", "layers.dialog.garrison" };
        constexpr int RING_BY = 58, LINE_BY = 65;
        constexpr uint16_t PALE = 0xCE59;
        const char * const COLOUR[PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
        constexpr int to( const int v )
        {
            return v * 4 / 5;
        }
        /* the layers of each window, as draw() asks for them */
        enum { SINGLE, DOUBLE, NEW, TEXT_BACK, BUY_BACK, TITLE1, TITLE2, FRAME, FRAME_ON, NAME_BACK, TARGET, FROM, FROM_ON, FROM_OFF, INTO, INTO_ON, INTO_OFF, LOAD1, LOAD2, LOAD, BACK, SEND, LOAD1_OFF, LOAD2_OFF, LOAD_OFF, BACK_OFF };
        const char * const CREATES[] = { "Single_Ring_Background", "Double_Ring_Background", "Caravan_Ring_Background", "text scroll", "buy_text_scroll", "Garrison_Text_Background", "Caravan_Text_Background", "Location_1_Frame", "Location_1_Frame_Highlighted",
                                         "Location_1_Name_Background", "Target_Town_Frame", "From_Town_Released", "From_Town_Pressed", "From_Town_Disabled", "To_Town_Released", "To_Town_Pressed", "To_Town_Disabled", "Move_To_Caravan_Double_1_Released",
                                         "Move_To_Caravan_Double_2_Released", "Move_To_Caravan_Single_Released", "Move_Back_Released", "Transport_Released", "Move_To_Caravan_Double_1_Disabled", "Move_To_Caravan_Double_2_Disabled", "Move_To_Caravan_Single_Disabled",
                                         "Move_Back_Disabled" };
        /* of what is built: in the order of the picture's rows */
        const char * const KINDS[3] = { "misc", "magic", "creatures" };
    }

    bool Yard::prepare( Pack & p )
    {
        const char * const names[] = { WHOLE[0], WHOLE[1], WHOLE[2], WHOLE[3], WHOLE[4], WHOLE[5], WHOLE[6], RINGS, SEATS, FLAGS, PENNONS, SCROLL, BARS, OK, CANCEL, CLOSE, BUY, HALF, HALF1, IN, OUT, DOWN, UP, "layers.icons.creatures.52", "layers.icons.creatures.82" };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const s : SCHOOL )
            for ( const char * const f : { "layers.town.%s.caravan", "layers.icons.hero.%s.52", "layers.icons.hero.%s.82" } ) {
                char name[48];
                snprintf( name, sizeof name, f, s );
                const char * const one = name;
                ok = groups( p, &one, 1 ) && ok;
            }
        return ok;
    }

    /* ---- its parts ---- */
    const Part * Yard::part( const char * const group, const uint32_t name )
    {
        const uint32_t id = hashed( group ) * 31 + name;
        int i = 0;
        while ( i < PARTS && _r->id[i] && _r->id[i] != id )
            ++i;
        if ( i == PARTS ) {
            lastError = "too many pictures in a window";
            _ok = false;
            return nullptr;
        }
        if ( _r->id[i] )
            return &_r->part[i];
        Head * const h = _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[i], h, name ) && _ok;
        bigFree( h );
        _r->id[i] = id;
        h3::alive();
        return &_r->part[i];
    }
    const Part * Yard::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    const Part * Yard::faceOf( const Stack & s, const int size )
    {
        char name[48];
        snprintf( name, sizeof name, "layers.icons.creatures.%d", size );
        if ( !( s.what & HERO ) )
            return part( name, _world->creature( s.what ).word );
        const int hero = s.what & ~HERO;
        const uint32_t face = _world->hero( hero ).face;
        for ( int i = 0; i < TOWNS && _ok; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.%d", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS], size );
            Head * const h = _pack->group( name, 4, 5 );
            bool has = false;
            for ( int k = 0; h && k < h->refs; ++k )
                has = has || h->ref()[k].name == face;
            bigFree( h );
            if ( has )
                return part( name, face );
        }
        return nullptr;
    }
    Box Yard::box( Head * const h, const char * const layer )
    {
        for ( int i = 0; h && i < h->refs; ++i )
            if ( h->ref()[i].name == hashed( layer ) )
                return h->ref()[i].box().moved( _dx, _dy );
        lastError = layer;
        _ok = false;
        return {};
    }
    Yard::Button * Yard::button( Head * const h, const char * const layer, const uint8_t id, const Part * const up, const Part * const off )
    {
        for ( Button & b : _r->button )
            if ( !b.id ) {
                const Box at = box( h, layer );
                b = { up && up->data ? Box{ 0, 0, up->ref.x1 - up->ref.x0, up->ref.y1 - up->ref.y0 }.moved( at.x0, at.y0 ) : at, up, off, id, false };
                return &b;
            }
        _ok = false;
        return nullptr;
    }
    void Yard::purge()
    {
        for ( int i = _fixed; i < PARTS; ++i ) {
            bigFree( _r->part[i].data );
            _r->part[i] = {};
            _r->id[i] = 0;
        }
        for ( Line & l : _r->line )
            l.back = l.what = l.flag = nullptr;
        for ( auto & row : _r->face )
            for ( const Part *& f : row )
                f = nullptr;
        _r->large = nullptr;
    }

    /* ---- it opens ---- */
    bool Yard::may( const World & w, const Kind k, const int town, char * const why, const size_t size )
    {
        why[0] = 0;
        if ( k == POST )
            return town >= 0 && town & World::SITE;
        uint16_t who[2 * STACKS];
        uint32_t any;
        bool some = k == MENU || ( k == LORD && w.nobles( town, who ) ) || ( k == CREATE && ( !w.guests( town ) || w.gateOf( town ) >= 0 ) && ( w.stations( town, true, &any, 1 ) || w.stations( town, false, &any, 1 ) ) );
        some = some || ( k == CELLS && w.captives( town, who, 1 ) );
        for ( int i = 0; i < w.caravans() && ( k == VIEW || k == ARRIVED ); ++i ) {
            const Caravan & c = w.caravan( i );
            some = some || ( k == ARRIVED ? c.town == town && c.owner == w.me && w.arrived( c ) : town >= 0 ? c.town == town : c.owner == w.me || w.where( w.town( c.town ) ).owner == w.me );
        }
        if ( some )
            return true;
        w.phrase( k == LORD ? "town.no_lords" : k == CREATE ? !w.guests( town ) ? "caravan.no_other_locations" : w.gateOf( town ) < 0 ? "caravan.no_owned_troops" : "caravan.no_other_locations_allied" : k == ARRIVED ? "caravan_arrivals.no_arrivals" : k == CELLS ? "town_prison_no_prisoners.misc" : town < 0 ? "caravan_view.no_caravans_global" : "caravan_view.no_caravans_town", why, size );
        if ( town >= 0 )
            replaced( why, size, "%town", w.town( town ).name );
        return false;
    }
    bool Yard::open( Pack & p, World & w, Panel & panel, const Kind k, const int town, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _panel = &panel;
        _town = town;
        _screen = screen;
        _canvas = canvas;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r || !w.yard() ) {
            lastError = "no memory for a window";
            bigFree( _r );
            _r = nullptr;
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->notice ) Notice;
        new ( &_r->deal ) Deal;
        _ok = _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _tiny.open( p.store(), "font.prose_antique.10" )
              && _huge.open( p.store(), "font.prose_antique.30" );
        _from = k;
        if ( _ok && turns( k ) )
            return true;
        const char * const why = lastError ? lastError : "the pictures of a window are not there";
        close();
        lastError = why;
        return false;
    }
    void Yard::close()
    {
        if ( !_r )
            return;
        if ( _world->loaded() && _origin >= 0 )
            _world->unload( _origin );
        _world->hires( -1 );
        _r->notice.close();
        _r->deal.close();
        _r->deal.~Deal();
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_large, &_font, &_small, &_tiny, &_huge } )
            f->close();
        _origin = -1;
    }
    /* everything of the last window goes, but not what is told */
    bool Yard::turns( const Kind k )
    {
        _fixed = 0;
        purge();
        memset( static_cast<void *>( _r->button ), 0, sizeof _r->button );
        memset( static_cast<void *>( _r->line ), 0, sizeof _r->line );
        memset( _r->layer, 0, sizeof _r->layer );
        memset( _r->rowAt, 0, sizeof _r->rowAt );
        memset( _r->label, 0, sizeof _r->label );
        memset( _r->days, 0, sizeof _r->days );
        _r->words[0] = _r->head[0] = 0;
        _r->track = {};
        _r->thumb = _r->inset = _r->seat[0] = _r->seat[1] = nullptr;
        _kind = k;
        _many = _first = _on = 0;
        _pick = -1;
        _half = false;
        _then = 0;
        _was[0] = _was[1] = 0;
        _origin = k == ARRIVED || k == POST ? _town : -1;
        return lay();
    }
    bool Yard::lay()
    {
        Head * const h = _pack->group( WHOLE[_kind], 4, 5 );
        _dx = _dy = 0;
        if ( h ) {
            const Box all_ = box( h, "Background" );
            _dx = ( SHOW_W - all_.x1 ) / 2;
            _dy = ( SHOW_H - all_.y1 ) / 2;
        }
        _r->back = part( WHOLE[_kind], "Background" );
        _r->title = box( h, "Title" );
        _ok = _ok && h && ( _kind == LORD ? lords( h ) : _kind == MENU ? menu( h ) : _kind == CREATE ? creates( h ) : _kind == VIEW ? views( h ) : _kind == CELLS ? cells( h ) : _kind == POST ? posts( h ) : arrivals( h ) );
        if ( _ok && ( _kind == CREATE ? std::max( _count[0], _count[1] ) : _many ) > _seen ) {
            _r->track = box( h, "Scrollbar" );
            _r->thumb = part( SCROLL, "Thumb" );
            const Part *const up = part( SCROLL, "Up_Released" ), *const down = part( SCROLL, "Down_Released" );
            button( h, "Scrollbar", B_UP, up );
            if ( Button * const b = button( h, "Scrollbar", B_DOWN, down ) )
                b->at = b->at.moved( 0, _r->track.y1 - b->at.y1 );
        }
        bigFree( h );
        if ( !_ok )
            return false;
        for ( int i = 0; i < PARTS && _r->id[i]; ++i )
            _fixed = i + 1;
        lines();
        return _ok;
    }

    bool Yard::menu( Head * const h )
    {
        _seen = 1;
        _world->phrase( "caravan_initial.title", _r->head, sizeof _r->head );
        _world->phrase( "caravan_initial.text", _r->words, sizeof _r->words );
        _r->text = box( h, "text" );
        static const struct
        {
            const char *layer, *text, *key;
            uint8_t id;
        } ARE[] = { { "Create_Released", "create_text", "caravan_initial.create_text", B_CREATE }, { "View_Released", "view_text", "caravan_initial.view_text", B_VIEW }, { "Arrived_Released", "arrived_text", "caravan_initial.arrived_text", B_ARRIVED } };
        for ( int i = 0; i < 3; ++i ) {
            button( h, ARE[i].layer, ARE[i].id, part( WHOLE[MENU], ARE[i].layer ) );
            _r->labelAt[i] = box( h, ARE[i].text );
            _world->phrase( ARE[i].key, _r->label[i], sizeof _r->label[i] );
        }
        button( h, "close_button", B_OK, part( CLOSE, "Released" ) );
        return _ok;
    }
    bool Yard::lords( Head * const h )
    {
        uint16_t who[2 * STACKS];
        _many = _world->nobles( _town, who );
        std::copy( who, who + _many, _r->who );
        _seen = LINES;
        if ( !_many ) {
            lastError = "nobody can govern the town";
            return false;
        }
        _world->phrase( "choose_lord.title", _r->head, sizeof _r->head );
        _world->phrase( "choose_lord.text", _r->words, sizeof _r->words );
        replaced( _r->words, sizeof _r->words, "%town_name", _world->town( _town ).name );
        _r->text = box( h, "Text" );
        _r->layer[NAME_BACK] = part( WHOLE[LORD], "Text_Background" );
        button( h, "OK_Button", B_OK, part( OK, "Released" ) );
        button( h, "Cancel_Button", B_CANCEL, part( CANCEL, "Released" ) );
        _r->seat[0] = part( SEATS, "Ring_Released" );
        _r->seat[1] = part( SEATS, "Ring_Pressed" );
        for ( int i = 0; i < LINES; ++i ) {
            char name[12];
            snprintf( name, sizeof name, "Hero_%d", i + 1 );
            const Box b = box( h, name );
            _r->line[i].at = b;
            _lineX[i] = b.x0 - _r->line[0].at.x0;
            _lineY[i] = b.y0 - _r->line[0].at.y0;
        }
        _r->faceAt = box( h, "Hero_Portrait" );
        _r->days_[0] = box( h, "Hero_Name" );
        _r->days_[1] = box( h, "Nobility_Skill" );
        _r->days_[2] = box( h, "Town_Name" );
        return _ok;
    }
    bool Yard::creates( Head * const h )
    {
        _seen = LINES;
        for ( int side = 0; side < 2; ++side )
            _count[side] = _world->stations( _town, !side, _r->place[side], PLACES );
        if ( !_count[0] && !_count[1] ) {
            lastError = "a caravan has nowhere to go";
            return false;
        }
        _side = !_count[0];
        _many = _count[_side];
        _world->phrase( "caravan.title", _r->head, sizeof _r->head );
        for ( size_t i = 0; i < sizeof CREATES / sizeof *CREATES; ++i )
            _r->layer[i] = part( WHOLE[CREATE], CREATES[i] );
        button( h, "Ok_button", B_OK, part( OK, "Released" ) );
        button( h, "Cancel_button", B_CANCEL, part( CANCEL, "Released" ) );
        button( h, "Buy_button", B_BUY, part( BUY, "Released" ), part( BUY, "Disabled" ) );
        button( h, "Double_Split_Button", B_HALF, part( HALF, "Released" ), part( HALF, "Pressed" ) );
        button( h, "From_Town_Released", B_FROM, _r->layer[FROM], _r->layer[FROM_OFF] );
        button( h, "To_Town_Released", B_TO, _r->layer[INTO], _r->layer[INTO_OFF] );
        button( h, CREATES[LOAD1], B_LOAD, _r->layer[LOAD1], _r->layer[LOAD1_OFF] );
        button( h, CREATES[LOAD2], B_LOAD2, _r->layer[LOAD2], _r->layer[LOAD2_OFF] );
        button( h, CREATES[BACK], B_BACK, _r->layer[BACK], _r->layer[BACK_OFF] );
        button( h, CREATES[SEND], B_SEND, _r->layer[SEND], part( WHOLE[CREATE], "Transport_Disabled" ) );
        static const char *const LABEL[] = { "Garrison_text", "Caravan_Text", "From_Town_Text", "To_Town_Text" }, *const KEY[] = { "caravan.garrison_title", "caravan.new_caravan_title", "caravan.from_town_text", "caravan.to_town_text" };
        for ( int i = 0; i < 4; ++i ) {
            _r->labelAt[i] = box( h, LABEL[i] );
            _world->phrase( KEY[i], _r->label[i], sizeof _r->label[i] );
        }
        _r->text = box( h, "Text" );
        _r->days_[0] = box( h, "Buy_Text" );
        _r->faceAt = box( h, "Buy_Portrait" );
        _r->rowAt[0] = box( h, "Garrison" );
        _r->rowAt[2] = box( h, "Caravan" );
        const Box one = box( h, "Location_1" );
        for ( int i = 0; i < LINES; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Location_%d", i + 1 );
            const Box b = box( h, name );
            _lineX[i] = b.x0 - one.x0;
            _lineY[i] = b.y0 - one.y0;
            _r->line[i].at = box( h, "Location_1_picture" ).moved( _lineX[i], _lineY[i] );
            _r->line[i].map = box( h, "Location_1_map" ).moved( _lineX[i], _lineY[i] );
        }
        _r->days_[1] = box( h, "Location_1_Name" );
        _r->days_[2] = box( h, "Target_town_Name" );
        Line & mine = _r->line[LINES];
        mine.at = box( h, "Target_town_picture" );
        mine.map = box( h, "Target_town_map" );
        for ( int i = 0; i < 3; ++i )
            part( BARS, KINDS[i] );
        /* the rings: one row; the upper one of two; the lower one */
        static const char * const NAME[3][3] = { { "Left", "Middle", "Right" }, { "Top_Left", "Top", "Top_Right" }, { "Bottom_Left", "Bottom", "Bottom_Right" } };
        for ( int k = 0; k < 3; ++k )
            for ( int i = 0; i < 3; ++i ) {
                char is[28];
                snprintf( is, sizeof is, "%s_Highlight", NAME[k][i] );
                _r->ring[k][i] = part( RINGS, NAME[k][i] );
                _r->lit[k][i] = part( RINGS, is );
            }
        _r->inset = part( RINGS, "inset" );
        return _ok;
    }
    /* those that go there: the player's own first, then what else is on its way */
    bool Yard::views( Head * const h )
    {
        _seen = 3;
        const World & w = *_world;
        for ( const bool own : { true, false } )
            for ( int i = 0; i < w.caravans() && _many < PLACES; ++i ) {
                const Caravan & c = w.caravan( i );
                if ( ( c.owner == w.me ) == own && ( _town >= 0 ? c.town == _town : own || w.where( w.town( c.town ) ).owner == w.me ) )
                    _r->who[_many++] = static_cast<uint16_t>( i );
            }
        if ( !_many ) {
            lastError = "there are no caravans";
            return false;
        }
        w.phrase( _town >= 0 ? "caravan_view.title_town" : "caravan_view.title_global", _r->head, sizeof _r->head );
        for ( const char * const word : { "%Town", "%town" } )
            replaced( _r->head, sizeof _r->head, word, _town >= 0 ? w.town( _town ).name : "" );
        static const char * const ARE[] = { "Days_Background", "Number_background", "Rings_Background", "location_scroll" };
        for ( int i = 0; i < 4; ++i )
            _r->layer[i] = part( WHOLE[VIEW], ARE[i] );
        _r->layer[4] = part( WHOLE[VIEW], "title scroll" );
        button( h, "Close_Button", B_OK, part( OK, "Released" ) );
        const Box one = box( h, "Caravan_1" ), rings = box( h, "Caravan_rings" );
        for ( int i = 0; i < 3; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Caravan_%d", i + 1 );
            const Box b = box( h, name );
            _lineX[i] = b.x0 - one.x0;
            _lineY[i] = b.y0 - one.y0;
            _r->line[i].at = box( h, "Flag_1" ).moved( _lineX[i], _lineY[i] );
            _r->rowAt[3 + i] = rings.moved( _lineX[i], _lineY[i] );
        }
        _r->days_[0] = box( h, "Days_Text" );
        _r->days_[1] = box( h, "Days_subtext" );
        _r->days_[2] = box( h, "Location" );
        static const char * const NAME[3] = { "Left", "Middle", "Right" };
        for ( int i = 0; i < 3; ++i )
            _r->ring[0][i] = _r->lit[0][i] = part( RINGS, NAME[i] );
        return _ok;
    }
    /* who sits there: seven of them in a column, and the chosen one at large */
    bool Yard::cells( Head * const h )
    {
        _seen = LINES_MOST;
        _many = _world->captives( _town, _r->who, PLACES );
        if ( !_many ) {
            lastError = "nobody is in the prison";
            return false;
        }
        _world->phrase( "town_prison_prison_title.misc", _r->head, sizeof _r->head );
        button( h, "Close_Button", B_OK, part( CLOSE, "Released" ) );
        const Box all_ = box( h, "Imprisoned_Heroes" ), one = box( h, "Hero_1_Flag" );
        for ( int i = 0; i < _seen; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Hero_%d_Flag", i + 1 );
            const Box b = box( h, name );
            _lineX[i] = all_.x0;
            _lineY[i] = all_.y0 + b.y0 - one.y0;
            _r->line[i].map = b;
            _r->line[i].at = Box{ to( 12 ), to( 12 ), to( 70 ), to( 70 ) }.moved( _lineX[i], _lineY[i] );
        }
        static const char * const NAME[3] = { "Vertical_Top", "Vertical_Middle", "Vertical_Bottom" };
        for ( int i = 0; i < 3; ++i ) {
            char is[28];
            snprintf( is, sizeof is, "%s_Highlight", NAME[i] );
            _r->ring[0][i] = part( RINGS, NAME[i] );
            _r->lit[0][i] = part( RINGS, is );
        }
        _r->faceAt = box( h, "Hero_Portrait" );
        _r->labelAt[3] = box( h, "Hero_Flag" );
        _r->days_[0] = box( h, "Hero_Name" );
        _r->days_[1] = box( h, "Hero_Class" );
        _r->days_[2] = box( h, "Hero_Level" );
        return _ok;
    }
    bool Yard::arrivals( Head * const h )
    {
        _seen = 3;
        const World & w = *_world;
        for ( int i = 0; i < w.caravans() && _many < PLACES; ++i )
            if ( const Caravan & c = w.caravan( i ); c.owner == w.me && c.town == _town && w.arrived( c ) )
                _r->who[_many++] = static_cast<uint16_t>( i );
        w.phrase( "caravan_arrivals.title", _r->head, sizeof _r->head );
        w.phrase( "caravan_arrivals.text", _r->words, sizeof _r->words );
        replaced( _r->words, sizeof _r->words, "%town", w.town( _town ).name );
        _two = w.gateOf( _town ) >= 0;
        _r->text = box( h, "Text" );
        _r->layer[0] = part( WHOLE[ARRIVED], "Caravan_Background" );
        _r->layer[1] = part( WHOLE[ARRIVED], _two ? "Double_Garrison_Background" : "Single_Garrison_Background" );
        _r->layer[2] = part( WHOLE[ARRIVED], "Text Scroll" );
        _r->layer[3] = part( WHOLE[ARRIVED], "title scroll" );
        button( h, "OK_Button", B_OK, part( OK, "Released" ) );
        if ( _two ) {
            button( h, "Move_Garrison_Button", B_TO_GATE, part( DOWN, "Released" ) );
            button( h, "Move_Visiting_Button", B_TO_TOWN, part( UP, "Released" ) );
        }
        const Box one = box( h, "Caravan_1" ), rings = box( h, "Caravan_Rings" );
        for ( int i = 0; i < 3; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Caravan_%d", i + 1 );
            const Box b = box( h, name );
            _lineX[i] = b.x0 - one.x0;
            _lineY[i] = b.y0 - one.y0;
            _r->rowAt[3 + i] = rings.moved( _lineX[i], _lineY[i] );
            if ( Button * const in = button( h, "Move_Caravan_To_Garrison_button", static_cast<uint8_t>( B_IN + i ), part( IN, "Released" ) ) )
                in->at = in->at.moved( _lineX[i], _lineY[i] );
            if ( Button * const out = _two ? button( h, "Move_Caravan_To_Visiting_button", static_cast<uint8_t>( B_OUT + i ), part( OUT, "Released" ) ) : nullptr )
                out->at = out->at.moved( _lineX[i], _lineY[i] );
        }
        _r->rowAt[0] = box( h, _two ? "Double_Garrison_Rings" : "Single_Garrison_Rings" );
        _r->rowAt[1] = _r->rowAt[0].moved( 0, to( LINE_BY ) );
        static const char * const NAME[3][3] = { { "Left", "Middle", "Right" }, { "Top_Left", "Top", "Top_Right" }, { "Bottom_Left", "Bottom", "Bottom_Right" } };
        for ( int k = 0; k < 3; ++k )
            for ( int i = 0; i < 3; ++i ) {
                char is[28];
                snprintf( is, sizeof is, "%s_Highlight", NAME[k][i] );
                _r->ring[k][i] = part( RINGS, NAME[k][i] );
                _r->lit[k][i] = part( RINGS, is );
            }
        _r->inset = part( RINGS, "inset" );
        return _ok;
    }

    /* the guards of a mine or a pass, and the army that is there */
    bool Yard::posts( Head * const h )
    {
        const World & w = *_world;
        _two = w.lodging( _town );
        snprintf( _r->head, sizeof _r->head, "%s", w.say->title );
        snprintf( _r->words, sizeof _r->words, "%s", w.say->text );
        _r->text = box( h, "Text" );
        if ( !_two )
            _r->layer[0] = part( WHOLE[POST], "Single_Row_Background" );
        button( h, "OK_Button", B_OK, part( OK, "Released" ) );
        button( h, _two ? "Split_Button" : "Single_split_Button", B_HALF, part( _two ? HALF : HALF1, "Released" ), part( _two ? HALF : HALF1, "Pressed" ) );
        if ( _two ) {
            button( h, "Move_Down", B_TO_GATE, part( DOWN, "Released" ) );
            button( h, "Move_Up", B_TO_TOWN, part( UP, "Released" ) );
        }
        _r->rowAt[0] = box( h, "Garrison_Rings" );
        _r->rowAt[1] = _r->rowAt[0].moved( 0, to( 72 ) );
        static const char * const NAME[3][3] = { { "Left", "Middle", "Right" }, { "Top_Left", "Top", "Top_Right" }, { "Bottom_Left", "Bottom", "Bottom_Right" } };
        for ( int k = _two; k < ( _two ? 3 : 1 ); ++k )
            for ( int i = 0; i < 3; ++i ) {
                char is[28];
                snprintf( is, sizeof is, "%s_Highlight", NAME[k][i] );
                _r->ring[k][i] = part( RINGS, NAME[k][i] );
                _r->lit[k][i] = part( RINGS, is );
            }
        _r->inset = part( RINGS, "inset" );
        return _ok;
    }

    /* ---- what is in the list ---- */
    bool Yard::dwelling() const
    {
        return _kind == CREATE && _world->townOf( _panel->map().thing[_r->place[_side][_on]] ) < 0;
    }
    int Yard::daysTo( const int i )
    {
        int16_t & d = _r->days[_side][i];
        if ( !d ) {
            int n = 0;
            const uint32_t there = _r->place[_side][i], here = _world->town( _town ).thing;
            const World::Road is = _side ? _world->road( here, _world->townOf( _panel->map().thing[there] ), n ) : _world->road( there, _town, n );
            d = static_cast<int16_t>( is == World::OPEN ? n : is == World::HELD_UP ? HELD : NEVER );
        }
        return d;
    }
    void Yard::pictures( Line & l, const uint32_t thing )
    {
        const Map & m = _panel->map();
        const Thing & t = m.thing[thing];
        const int town = _world->townOf( t );
        char group[48];
        if ( town >= 0 ) {
            static const char * const WALLS[4] = { "village", "fort", "citadel", "castle" };
            const Town & is = _world->town( town );
            snprintf( group, sizeof group, "layers.town.%s.caravan", SCHOOL[is.type] );
            l.what = part( group, WALLS[t.boat & 3] );
            for ( int k = 0; k < 3; ++k )
                l.bar[k] = static_cast<uint8_t>( 1 + ( _world->progress( is ) >> 8 * k & 255 ) );
        }
        else {
            const Creature & c = _world->creature( _world->livesIn( World::SITE | static_cast<int>( m.placeOf( t ) - m.place ), 0 ) );
            snprintf( group, sizeof group, "layers.town.%s.caravan", SCHOOL[c.alignment % TOWNS] );
            l.what = part( group, c.word );
            memset( l.bar, 0, sizeof l.bar );
        }
        l.back = part( group, Panel::LAND[Panel::landOf( m, t )] );
        _ok = _panel->near( t, l.near, NEAR_W, NEAR_H ) && _ok;
    }
    void Yard::lines()
    {
        purge();
        const World & w = *_world;
        const Map & m = _panel->map();
        for ( int i = 0; i < _seen && _kind != MENU && _kind != ARRIVED && _ok; ++i ) {
            Line & l = _r->line[i];
            l.name[0] = l.state[0] = l.more[0] = 0;
            const int k = _first + i;
            if ( k >= _many )
                continue;
            if ( _kind == LORD ) {
                const int hero = _r->who[k];
                l.what = faceOf( { static_cast<uint16_t>( HERO | hero ), 1 }, 52 );
                snprintf( l.name, sizeof l.name, "%s", w.hero( hero ).name[0] ? w.hero( hero ).name : "a hero" );
                w.tellSkill( hero, skill::NOBILITY, _r->say );
                snprintf( l.state, sizeof l.state, "%s", _r->say.title );
                if ( const int at = w.hero( hero ).town - 1; at >= 0 && at < w.towns() )
                    snprintf( l.more, sizeof l.more, "%s", w.town( at ).name );
            }
            else if ( _kind == CELLS ) {
                const Captive & c = w.captive( _r->who[k] );
                l.what = faceOf( { static_cast<uint16_t>( HERO | c.hero ), 1 }, 52 );
                l.flag = part( PENNONS, COLOUR[c.owner % PLAYERS] );
                snprintf( l.name, sizeof l.name, "%s", w.nameless( c.hero ) );
            }
            else if ( _kind == VIEW ) {
                const Caravan & c = w.caravan( _r->who[k] );
                l.flag = part( FLAGS, COLOUR[c.owner % PLAYERS] );
                w.phrase( c.owner == w.me ? "caravan_view.location_self" : "caravan_view.location_other", l.more, sizeof l.more );
                char from[40];
                const Thing & t = m.thing[c.from];
                if ( const int town = w.townOf( t ); town >= 0 )
                    snprintf( from, sizeof from, "%s", w.town( town ).name );
                else
                    _world->nameOf( t, from, sizeof from );
                replaced( l.more, sizeof l.more, "%origin", from );
                replaced( l.more, sizeof l.more, "%destination", w.town( c.town ).name );
                const int days = c.day - w.day;
                if ( w.arrived( c ) || !days )
                    w.phrase( w.arrived( c ) ? "caravan_view.arrived_text" : "caravan_view.today_text", l.name, sizeof l.name );
                else {
                    snprintf( l.name, sizeof l.name, "%d", days );
                    w.phrase( days == 1 ? "caravan_view.day_subtext" : "caravan_view.days_subtext", l.state, sizeof l.state );
                }
            }
            else {
                const uint32_t thing = _r->place[_side][k];
                const Thing & t = m.thing[thing];
                pictures( l, thing );
                char name[48], n[8];
                if ( const int town = w.townOf( t ); town >= 0 )
                    snprintf( name, sizeof name, "%s", w.town( town ).name );
                else
                    _world->nameOf( t, name, sizeof name );
                const int days = daysTo( k );
                w.phrase( days > 0 ? "caravan.location_title" : "caravan.unreachable_location_title", l.name, sizeof l.name );
                replaced( l.name, sizeof l.name, "%name", name );
                snprintf( n, sizeof n, "%d", days );
                replaced( l.name, sizeof l.name, "%days", n );
            }
        }
        if ( _kind == CREATE ) {
            pictures( _r->line[LINES], w.town( _town ).thing );
            snprintf( _r->line[LINES].name, sizeof _r->line[LINES].name, "%s", w.town( _town ).name );
            choose( _on );
        }
        else if ( _kind == CELLS && _ok ) {
            const Captive & c = w.captive( _r->who[_on] );
            const char * const trade = skill::CLASS[std::min<int>( w.hero( c.hero ).trade, skill::CLASSES - 1 )];
            char n[8];
            _r->large = faceOf( { static_cast<uint16_t>( HERO | c.hero ), 1 }, 82 );
            _r->inset = part( FLAGS, COLOUR[c.owner % PLAYERS] );
            snprintf( _r->words, sizeof _r->words, "%s", w.nameless( c.hero ) );
            if ( !w.phrase( trade, _r->label[0], sizeof _r->label[0] ) )
                snprintf( _r->label[0], sizeof _r->label[0], "%s", trade );
            w.phrase( "class_level.dialog", _r->label[1], sizeof _r->label[1] );
            snprintf( n, sizeof n, "%d", w.deeds( c.hero ).level );
            replaced( _r->label[1], sizeof _r->label[1], "%level", n );
        }
        else
            dress();
    }
    /* another place of the list: what is said of it, and who is there */
    void Yard::choose( const int i )
    {
        World & w = *_world;
        _on = _was[_side] = i;
        _pick = -1;
        _half = false;
        const uint32_t thing = _r->place[_side][i];
        const Thing & t = _panel->map().thing[thing];
        const int town = w.townOf( t ), days = daysTo( i );
        w.lean( 1024 * 1024 ); /* the search for the roads has taken its room again: beside the largest map the words would not find theirs */
        char from[48], n[12], key[56];
        if ( town >= 0 )
            snprintf( from, sizeof from, "%s", w.town( town ).name );
        else
            w.nameOf( t, from, sizeof from );
        const char *const here = w.town( _town ).name, *const origin = _side ? here : from, *const there = _side ? from : here;
        const char * const how = days == 1 ? "1_day" : days > 0 ? "multiple_days" : days == HELD ? "blocked_by_enemy" : "permenantly_blocked"; /* so they are called */
        _r->large = nullptr;
        if ( town >= 0 ) {
            _origin = _side ? _town : town;
            _guest = w.guests( _origin );
            _two = !_guest && w.gated( _origin );
            snprintf( key, sizeof key, "caravan.%s%s_text", days > 0 ? "reachable_" : "", how );
            w.phrase( key, _r->words, sizeof _r->words );
        }
        else {
            _origin = -1;
            _guest = false;
            const int site = World::SITE | static_cast<int>( _panel->map().placeOf( t ) - _panel->map().place ), who = w.livesIn( site, 0 ), many = w.waiting( site, 0 );
            const Creature & c = w.creature( who );
            snprintf( key, sizeof key, "caravan.buy_%s_%s", !many ? "none" : many == 1 ? "one" : "multiple", how );
            w.phrase( key, _r->words, sizeof _r->words );
            char list[64];
            snprintf( list, sizeof list, "%d %s", many, c.name );
            replaced( _r->words, sizeof _r->words, "%creatures", list );
            snprintf( list, sizeof list, "the %s", c.one );
            replaced( _r->words, sizeof _r->words, "%the_creatures", list );
            while ( strstr( _r->words, "%creature_name" ) )
                replaced( _r->words, sizeof _r->words, "%creature_name", c.name );
            _r->large = faceOf( { static_cast<uint16_t>( who ), 1 }, 82 );
        }
        while ( strstr( _r->words, "%origin" ) )
            replaced( _r->words, sizeof _r->words, "%origin", origin );
        while ( strstr( _r->words, "%destination" ) )
            replaced( _r->words, sizeof _r->words, "%destination", there );
        snprintf( n, sizeof n, "%d", days );
        replaced( _r->words, sizeof _r->words, "%days", n );
        dress();
    }
    /* the faces, and which buttons there are */
    void Yard::dress()
    {
        for ( int row = 0; row < ROWS && _ok; ++row )
            for ( int i = 0; i < STACKS; ++i ) {
                const Stack s = has( row ) ? stack( row, i ) : Stack{ NONE, 0 };
                _r->face[row][i] = s.what == NONE ? nullptr : faceOf( s, 52 );
            }
        if ( _kind == POST )
            for ( Button & b : _r->button )
                if ( b.id == B_HALF )
                    b.up = _half ? b.off : part( _two ? HALF : HALF1, "Released" );
        if ( _kind != CREATE )
            return;
        const bool open = _origin >= 0 && _r->days[_side][_on] > 0, loaded = _world->loaded();
        const auto some = [&]( const int row ) { return has( row ) && std::any_of( _r->face[row], _r->face[row] + STACKS, []( const Part * const p ) { return p != nullptr; } ); };
        for ( Button & b : _r->button )
            switch ( b.id ) {
            case B_FROM:
                b.up = _r->layer[_side ? FROM_ON : FROM];
                b.dead = !_count[1];
                break;
            case B_TO:
                b.up = _r->layer[_side ? INTO : INTO_ON];
                b.dead = !_count[0];
                break;
            case B_LOAD:
                b.up = open ? _r->layer[_two ? LOAD1 : LOAD] : nullptr;
                b.off = open ? _r->layer[_two ? LOAD1_OFF : LOAD_OFF] : nullptr;
                b.at = _r->layer[_two ? LOAD1 : LOAD]->ref.box().moved( _dx, _dy );
                b.dead = !open || !some( _guest );
                break;
            case B_LOAD2:
                b.up = open && _two ? _r->layer[LOAD2] : nullptr;
                b.off = open && _two ? _r->layer[LOAD2_OFF] : nullptr;
                b.dead = !open || !_two || !some( 1 );
                break;
            case B_BACK:
                b.up = open ? _r->layer[BACK] : nullptr;
                b.off = open ? _r->layer[BACK_OFF] : nullptr;
                b.dead = !open || !loaded;
                break;
            case B_SEND:
                b.dead = !open || !loaded;
                break;
            case B_UP:
            case B_DOWN:
                b.dead = _many <= _seen;
                break;
            case B_HALF:
                b.up = _origin < 0 ? nullptr : _half ? b.off : part( HALF, "Released" );
                b.dead = _origin < 0;
                break;
            case B_BUY: {
                const int site = _origin >= 0 ? 0 : World::SITE | static_cast<int>( _panel->map().placeOf( _panel->map().thing[_r->place[_side][_on]] ) - _panel->map().place );
                b.up = _origin >= 0 ? nullptr : part( BUY, "Released" );
                b.dead = _origin >= 0 || _r->days[_side][_on] <= 0 || !_world->waiting( site, 0 );
                break;
            }
            default:
                break;
            }
    }

    /* ---- the rings ---- */
    bool Yard::has( const int row ) const
    {
        if ( row > 2 )
            return ( _kind == VIEW || _kind == ARRIVED ) && _first + row - 3 < _many;
        if ( _origin < 0 )
            return false;
        return !row ? !_guest : ( row == 1 ? _two || _guest : _kind == CREATE && _r->days[_side][_on] > 0 );
    }
    Stack Yard::stack( const int row, const int i ) const
    {
        return row < 3 ? _world->stackOf( _origin, row, i ) : _world->caravan( _r->who[_first + row - 3] ).stack[i];
    }
    Box Yard::seat( const int row, const int i ) const
    {
        Box at = _r->rowAt[row];
        if ( _kind == CREATE && row < 2 )
            at = _r->rowAt[0].moved( 0, _two ? row * to( LINE_BY ) : to( LINE_BY ) / 2 );
        const int x = at.x0 + to( 12 + i * RING_BY ), y = at.y0 + to( 10 );
        return { x, y, x + to( RING_BY ), y + to( LINE_BY - 3 ) };
    }
    void Yard::row( const Canvas & c, const int row ) const
    {
        const World & w = *_world;
        const Box all_ = c.box();
        const int layout = row < 2 && _two ? 1 + row : 0;
        const bool rough = _kind == VIEW && w.caravan( _r->who[_first + row - 3] ).owner != w.me;
        for ( int i = 0; i < STACKS; ++i ) {
            const Box b = seat( row, i );
            const int x = b.x0 - to( 12 + i * RING_BY ) + to( i * RING_BY ), y = b.y0 - to( 10 );
            if ( _r->face[row][i] )
                put( c, all_, *_r->face[row][i], x + to( 15 ), y + to( 15 ) );
            const int of = !i ? 0 : i < STACKS - 1 ? 1 : 2;
            if ( const Part * const ring = ( _pick == row * STACKS + i ? _r->lit : _r->ring )[layout][of] )
                put( c, all_, *ring, x, y );
        }
        for ( int i = 0; i < STACKS; ++i ) {
            const Stack s = stack( row, i );
            if ( s.what == NONE )
                continue;
            const Box b = seat( row, i );
            const int x = b.x0 - to( 12 + i * RING_BY ) + to( i * RING_BY ), y = b.y0 - to( 10 );
            char n[24];
            shorten( s.many, _tiny, NUMBER_W, n, sizeof n );
            if ( _kind == VIEW ) { /* under the ring */
                if ( s.what & HERO )
                    n[0] = 0;
                else if ( rough ) {
                    char key[24];
                    snprintf( key, sizeof key, "%s.creatures", Sheet::sizeOf( s.many ) );
                    w.phrase( key, n, sizeof n );
                }
                h4::words( c, _tiny, Box{ to( 9 ), to( 80 ), to( 70 ), to( 105 ) }.moved( x, y ), n, true, INK, PALE );
                continue;
            }
            if ( _r->inset )
                put( c, all_, *_r->inset, x, y );
            if ( s.what & HERO )
                heroBars( c, all_, x, y, w.barsOf( s.what & ~HERO ) );
            else
                _tiny.draw( c, x + ( to( 16 ) + to( 68 ) - _tiny.width( n ) ) / 2, y + ( to( 61 ) + to( 83 ) - _tiny.height() ) / 2, n, 0x0020, 0xCE59 );
        }
    }

    /* ---- the pointer and the keys ---- */
    void Yard::tells( const char * const text, const uint8_t then )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        snprintf( s.text, sizeof s.text, "%s", text );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = 300;
        _then = then;
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    void Yard::asks( const char * const key, const uint8_t then )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        _world->phrase( key, s.text, sizeof s.text );
        s.kind = Say::ASKS;
        s.x = SHOW_W / 2;
        s.y = 300;
        _then = then;
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    Yard::Did Yard::after( const int choice )
    {
        if ( choice < 0 )
            return STAYS;
        const Box b = _r->notice.box();
        const int then = _then;
        const bool asked = _r->say.kind == Say::ASKS;
        _r->notice.close();
        _then = 0;
        paint( b );
        if ( !then || ( asked && !choice ) )
            return STAYS;
        if ( asked && !_world->unload( _origin ) ) {
            char text[80];
            _world->phrase( "caravan.merge_failure", text, sizeof text );
            dress();
            all();
            tells( text );
            return STAYS;
        }
        return does( static_cast<uint8_t>( then ) );
    }
    void Yard::sends()
    {
        const uint32_t there = _r->place[_side][_on];
        const int days = daysTo( _on );
        if ( _side )
            _world->send( _world->town( _town ).thing, _world->townOf( _panel->map().thing[there] ), days );
        else
            _world->send( there, _town, days );
        _pick = -1;
        dress();
        all();
    }
    void Yard::scroll( const int to )
    {
        const int is = std::clamp( to, 0, std::max( 0, _many - _seen ) );
        if ( is == _first )
            return;
        _first = is;
        if ( _kind == CREATE ) { /* what is chosen stays as it is */
            const int pick = _pick;
            lines();
            _pick = pick;
        }
        else
            lines();
        all();
    }
    Yard::Did Yard::does( const uint8_t id )
    {
        World & w = *_world;
        char text[300];
        const auto turned = [&]( const Kind k ) {
            if ( !turns( k ) ) /* there is no memory, or no picture */
                return CLOSES;
            all();
            return STAYS;
        };
        if ( id >= B_LINE ) {
            const int i = _first + id - B_LINE;
            if ( i >= _many || ( _kind == CREATE && i == _on ) )
                return STAYS;
            _next = id;
            if ( w.loaded() ) {
                asks( "caravan.change_without_sending_text", id );
                return STAYS;
            }
            if ( _kind == CREATE )
                choose( i );
            _on = i;
            if ( _kind == CELLS )
                lines();
            all();
            return STAYS;
        }
        if ( id >= B_IN && id < B_LINE ) {
            const int row = id >= B_OUT, i = _first + id - ( row ? B_OUT : B_IN );
            if ( i >= _many )
                return STAYS;
            w.admits( _r->who[i], row );
            _pick = -1;
            return may( w, ARRIVED, _town, text, sizeof text ) ? turned( ARRIVED ) : back();
        }
        switch ( id ) {
        case B_OK:
            if ( _kind == LORD ) {
                const int hero = _r->who[_on];
                const bool is = w.appoints( _town, hero );
                w.phrase( is ? "lord_selection_suceeded.text" : "lord_selection_failed.text", text, sizeof text );
                replaced( text, sizeof text, "%hero_name", w.hero( hero ).name[0] ? w.hero( hero ).name : "a hero" );
                replaced( text, sizeof text, "%town_name", w.town( _town ).name );
                if ( const int lord = w.governor( _town ); lord >= 0 )
                    replaced( text, sizeof text, "%governer", w.hero( lord ).name[0] ? w.hero( lord ).name : "a hero" );
                tells( text, B_CANCEL );
                return STAYS;
            }
            if ( _kind == CREATE && w.loaded() )
                sends();
            return back();
        case B_CANCEL:
            if ( _kind == LORD )
                return CLOSES;
            if ( w.loaded() ) {
                asks( "caravan.cancel_without_sending_text", id );
                return STAYS;
            }
            return back();
        case B_CREATE:
        case B_VIEW:
        case B_ARRIVED: {
            const Kind to = id == B_CREATE ? CREATE : id == B_VIEW ? VIEW : ARRIVED;
            if ( may( w, to, _town, text, sizeof text ) )
                return turned( to );
            tells( text );
            return STAYS;
        }
        case B_FROM:
        case B_TO: {
            const uint8_t side = id == B_FROM; /* "from" this town: to others */
            if ( side == _side || !_count[side] )
                return STAYS;
            if ( w.loaded() ) {
                asks( "caravan.change_without_sending_text", id );
                return STAYS;
            }
            _side = side;
            _many = _count[side];
            _on = _was[side];
            _first = std::clamp( _on - _seen + 1, 0, std::max( 0, _many - _seen ) );
            lines();
            all();
            return STAYS;
        }
        case B_SEND:
            sends();
            return STAYS;
        case B_LOAD:
        case B_LOAD2:
            w.moveRow( _origin, id == B_LOAD2 || _guest, 2 );
            break;
        case B_BACK:
            if ( !_guest )
                w.moveRow( _origin, 2, 0 );
            if ( _two || _guest )
                w.moveRow( _origin, 2, 1 );
            break;
        case B_TO_GATE:
        case B_TO_TOWN:
            w.moveRow( _origin, id == B_TO_TOWN, id == B_TO_GATE );
            if ( _kind == ARRIVED )
                w.arrive( _origin );
            break;
        case B_HALF:
            _half = !_half;
            break;
        case B_UP:
        case B_DOWN:
            scroll( _first + ( id == B_DOWN ? 1 : -1 ) );
            return STAYS;
        case B_BUY:
            w.hires( _town );
            if ( _r->deal.open( *_pack, w, World::SITE | static_cast<int>( _panel->map().placeOf( _panel->map().thing[_r->place[0][_on]] ) - _panel->map().place ), Deal::HIRE, 0 ) )
                paint( _r->deal.box() );
            else {
                w.hires( -1 );
                tells( lastError );
            }
            return STAYS;
        default:
            return STAYS;
        }
        if ( id != B_HALF )
            _pick = -1;
        dress();
        all();
        return STAYS;
    }
    Yard::Did Yard::click( const int x, const int y, const bool half )
    {
        Box b;
        if ( _r->notice.is() ) {
            const int choice = _r->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            return after( choice );
        }
        if ( _r->deal.is() ) {
            const Deal::Kind k = _r->deal.kind();
            const Deal::Answer a = _r->deal.click( x, y, b );
            return dealt( k, a, b );
        }
        for ( const Button & i : _r->button )
            if ( i.id && i.up && !i.dead && in( i.at, x, y ) )
                return does( i.id );
        if ( in( _r->track, x, y ) )
            return drag( x, y );
        for ( int i = 0; i < _seen && ( _kind == LORD || _kind == CREATE || _kind == CELLS ); ++i )
            if ( const Line & l = _r->line[i]; _first + i < _many && in( _kind == LORD ? l.at : _kind == CELLS && in( l.map, x, y ) ? l.map : _kind == CELLS ? l.at : l.at.with( l.map ), x, y ) )
                return does( static_cast<uint8_t>( B_LINE + i ) );
        for ( int row = 0; row < 3; ++row )
            for ( int i = 0; i < STACKS; ++i ) {
                if ( !has( row ) || !in( seat( row, i ), x, y ) )
                    continue;
                const int is = row * STACKS + i, was = _pick;
                if ( was < 0 || was == is )
                    _pick = was < 0 && stack( row, i ).what != NONE ? is : -1;
                else {
                    const Stack from = stack( was / STACKS, was % STACKS );
                    if ( ( _half || half ) && from.many > 1 && !( from.what & HERO ) ) {
                        if ( _world->mayMove( _origin, was / STACKS, was % STACKS, row, i, 1 ) && _r->deal.open( *_pack, *_world, _origin, Deal::SPLIT, ( was / STACKS ) << 9 | ( was % STACKS ) << 6 | row << 3 | i ) )
                            paint( _r->deal.box() );
                        return STAYS;
                    }
                    _world->move( _origin, was / STACKS, was % STACKS, row, i );
                    _pick = -1;
                    if ( _kind == ARRIVED )
                        _world->arrive( _origin );
                }
                dress();
                all();
                return STAYS;
            }
        return STAYS;
    }
    Yard::Did Yard::dealt( const uint8_t kind, const uint8_t a, const Box & b )
    {
        if ( a == Deal::STAYS ) {
            if ( !b.empty() )
                paint( b );
            return STAYS;
        }
        _r->deal.close();
        _pick = -1;
        _half = false;
        if ( kind == Deal::HIRE ) {
            _world->hires( -1 );
            if ( const int days = daysTo( _on ); _world->loaded() && _world->send( _r->place[0][_on], _town, days ) ) {
                lines();
                all();
                char text[200], n[8];
                _world->phrase( days == 1 ? "caravan.dwelling_caravan_sent_1_day" : "caravan.dwelling_caravan_sent_multiple_days", text, sizeof text );
                replaced( text, sizeof text, "%destination", _world->town( _town ).name );
                snprintf( n, sizeof n, "%d", days );
                replaced( text, sizeof text, "%days", n );
                tells( text );
                return STAYS;
            }
        }
        dress();
        all();
        return STAYS;
    }
    Yard::Did Yard::ask()
    {
        if ( _r->notice.is() && _r->say.kind != Say::ASKS )
            return after( 0 );
        return STAYS;
    }
    Yard::Did Yard::key( const uint8_t k )
    {
        Box b;
        if ( _r->notice.is() && ( k == '\n' || k == 27 ) ) {
            const int choice = _r->notice.key( k == '\n', b );
            if ( !b.empty() )
                paint( b );
            return after( choice );
        }
        if ( _r->deal.is() && ( k == '\n' || k == 27 ) ) {
            const Deal::Kind is = _r->deal.kind();
            const Deal::Answer a = _r->deal.key( k == '\n', b );
            return dealt( is, a, b );
        }
        if ( _r->notice.is() || _r->deal.is() )
            return STAYS;
        const auto press = [&]( const uint8_t id ) {
            for ( const Button & i : _r->button )
                if ( i.id == id && i.up && !i.dead )
                    return does( id );
            return STAYS;
        };
        if ( k == '\n' || k == 27 )
            return does( k == '\n' || _kind == MENU || _kind == VIEW || _kind == ARRIVED || _kind == CELLS || _kind == POST ? B_OK : B_CANCEL );
        if ( k == 'c' || k == 'v' || k == 'm' )
            return press( k == 'c' ? B_CREATE : k == 'v' ? B_VIEW : B_ARRIVED );
        if ( k == 'b' || k == 'l' || k == 's' )
            return press( k == 'b' ? B_BUY : k == 'l' ? B_LOAD : B_SEND );
        if ( ( k == '<' || k == '>' ) && ( _kind == LORD || _kind == CREATE ) ) {
            const int i = _on + ( k == '<' ? -1 : 1 );
            if ( i < 0 || i >= _many )
                return STAYS;
            if ( i < _first || i >= _first + _seen )
                scroll( i < _first ? i : i - _seen + 1 );
            return does( static_cast<uint8_t>( B_LINE + i - _first ) );
        }
        return STAYS;
    }
    Yard::Did Yard::drag( const int x, const int y )
    {
        if ( _r->notice.is() )
            return STAYS;
        if ( _r->deal.is() ) {
            Box b;
            if ( _r->deal.drag( x, y, b ) )
                paint( b );
            return STAYS;
        }
        if ( const int way = _r->track.y1 - _r->track.y0 - 2 * to( 70 ); in( _r->track, x, y ) && way > 0 && _many > _seen )
            scroll( ( ( y - _r->track.y0 - to( 70 ) ) * ( _many - _seen ) + way / 2 ) / way );
        return STAYS;
    }
    Yard::Did Yard::wheel( const int by )
    {
        if ( !_r->notice.is() && !_r->deal.is() )
            scroll( _first + by );
        return STAYS;
    }

    /* ---- the picture ---- */
    void Yard::draw( const Canvas & c ) const
    {
        if ( under )
            under( c );
        else
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        const auto upon = [&]( const Part * const p, const int x = 0, const int y = 0 ) { /* where the window has it */
            if ( p )
                put( c, all_, *p, _dx + x, _dy + y );
        };
        const auto at = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, all_, *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        const auto picture = [&]( const Line & l ) {
            if ( l.back )
                put( c, l.at.cut( all_ ), *l.back, l.at.x0, l.at.y0 );
            if ( l.what )
                put( c, l.at.cut( all_ ), *l.what, l.at.x0, l.at.y0 );
            for ( int k = 0; k < 3; ++k )
                if ( l.bar[k] ) {
                    const Box bar = Box{ to( 3 ), to( 1 + 5 * k ), to( 3 ) + to( 134 ) * ( l.bar[k] - 1 ) / 100, to( 1 + 5 * k ) + 4 }.moved( l.at.x0, l.at.y0 );
                    const Part * const p = bars( k );
                    for ( int x = bar.x0; p && p->data && x < bar.x1; x += std::max( 1, p->ref.x1 - p->ref.x0 ) )
                        put( c, bar.cut( all_ ), *p, x - p->ref.x0, bar.y0 - p->ref.y0 );
                }
            const Box seen = Box{ l.map.x0, l.map.y0, std::min( l.map.x1, l.map.x0 + NEAR_W ), std::min( l.map.y1, l.map.y0 + NEAR_H ) }.cut( all_ );
            for ( int v = seen.y0; v < seen.y1; ++v )
                for ( int u = seen.x0; u < seen.x1; ++u )
                    *c.at( u, v ) = l.near[( v - l.map.y0 ) * NEAR_W + u - l.map.x0];
        };
        upon( _r->back );
        const bool far = dwelling(), open = _kind == CREATE && _r->days[_side][_on] > 0;
        if ( _kind == CREATE ) {
            if ( far )
                upon( _r->layer[BUY_BACK] );
            else {
                upon( _r->layer[TEXT_BACK] );
                upon( _r->layer[_two ? DOUBLE : SINGLE] );
                upon( _r->layer[TITLE1] );
                if ( open ) {
                    upon( _r->layer[NEW] );
                    upon( _r->layer[TITLE2] );
                }
            }
            picture( _r->line[LINES] );
            upon( _r->layer[TARGET] );
        }
        else if ( _kind == POST )
            upon( _r->layer[0] );
        else if ( _kind == VIEW )
            upon( _r->layer[4] );
        else if ( _kind == ARRIVED )
            for ( int i = 1; i < 4; ++i )
                upon( _r->layer[i] );
        for ( int i = 0; i < _seen && _first + i < _many; ++i ) {
            const Line & l = _r->line[i];
            const int x = _lineX[i], y = _lineY[i];
            if ( _kind == LORD ) {
                upon( _r->layer[NAME_BACK], x, y );
                const Box f = _r->faceAt.moved( x, y );
                at( l.what, f.moved( ( f.x1 - f.x0 - to( 52 ) ) / 2, ( f.y1 - f.y0 - to( 52 ) ) / 2 ) );
                if ( const Part * const ring = _r->seat[_first + i == _on] )
                    at( ring, f.moved( ( f.x1 - f.x0 - ( ring->ref.x1 - ring->ref.x0 ) ) / 2, ( f.y1 - f.y0 - ( ring->ref.y1 - ring->ref.y0 ) ) / 2 ) );
                h4::words( c, _font, _r->days_[0].moved( x, y ), l.name, true, INK, PALE );
                h4::words( c, _font, _r->days_[1].moved( x, y ), l.state, true, INK, PALE );
                h4::words( c, _font, _r->days_[2].moved( x, y ), l.more, true, INK, PALE );
            }
            else if ( _kind == CREATE ) {
                picture( l );
                upon( _r->layer[_first + i == _on ? FRAME_ON : FRAME], x, y );
                upon( _r->layer[NAME_BACK], x, y );
                const Box b = _r->days_[1].moved( x, y );
                h4::words( c, _font.width( l.name ) <= b.x1 - b.x0 ? _font : _small, b, l.name, true, INK, PALE );
            }
            else if ( _kind == VIEW ) {
                for ( int k = 0; k < 4; ++k )
                    upon( _r->layer[k], x, y );
                at( l.flag, l.at );
                h4::words( c, l.state[0] ? _huge : _tiny, _r->days_[0].moved( x, y ).with( l.state[0] ? _r->days_[0].moved( x, y ) : _r->days_[1].moved( x, y ) ), l.name, true, INK, PALE );
                h4::words( c, _tiny, _r->days_[1].moved( x, y ), l.state, true, INK, PALE );
                const Box b = _r->days_[2].moved( x, y );
                h4::words( c, _font.width( l.more ) <= b.x1 - b.x0 ? _font : _small, b, l.more, true, INK, PALE );
            }
            else if ( _kind == CELLS ) {
                if ( l.what )
                    put( c, all_, *l.what, x + to( 15 ), y + to( 15 ) );
                const int k = _first + i, of = !i ? 0 : i + 1 < _seen ? 1 : 2;
                if ( const Part * const ring = ( k == _on ? _r->lit : _r->ring )[0][of] )
                    put( c, all_, *ring, x, y );
                at( l.flag, l.map );
            }
            else if ( _kind == ARRIVED )
                upon( _r->layer[0], x, y );
        }
        if ( _kind == CELLS ) {
            for ( int i = _many; i < _seen; ++i ) /* the empty ones */
                if ( const Part * const ring = _r->ring[0][i + 1 < _seen ? 1 : 2] )
                    put( c, all_, *ring, _lineX[i], _lineY[i] );
            at( _r->large, _r->faceAt );
            at( _r->inset, _r->labelAt[3] );
            h4::words( c, _large, _r->days_[0], _r->words, true, INK, PALE );
            h4::words( c, _large, _r->days_[1], _r->label[0], true, INK, PALE );
            h4::words( c, _large, _r->days_[2], _r->label[1], true, INK, PALE );
        }
        for ( int i = 0; i < ROWS; ++i )
            if ( has( i ) )
                row( c, i );
        for ( const Button & b : _r->button )
            if ( b.id && ( b.id < B_IN || b.id >= B_LINE || _first + ( b.id - B_IN ) % 3 < _many ) )
                at( b.dead && b.off ? b.off : b.dead && b.id != B_SEND ? nullptr : b.up, b.at );
        if ( _r->thumb && _r->thumb->data && _many > _seen ) {
            const int high = _r->thumb->ref.y1 - _r->thumb->ref.y0, way = _r->track.y1 - _r->track.y0 - 2 * to( 54 ) - high;
            at( _r->thumb, Box{ _r->track.x0 + to( 9 ), _r->track.y0 + to( 54 ) + way * _first / ( _many - _seen ), 0, 0 } );
        }
        const int wide = _r->title.x1 - _r->title.x0; /* "View caravans going to the town of ..." is long in some languages */
        h4::words( c, _large.width( _r->head ) <= wide ? _large : _font.width( _r->head ) <= wide ? _font : _small.width( _r->head ) <= wide ? _small : _tiny, _r->title, _r->head, true, INK, PALE );
        if ( _kind != CELLS )
            block( c, _font, _small, far ? _r->days_[0] : _r->text, _r->words );
        if ( far && _r->large )
            at( _r->large, _r->faceAt );
        if ( _kind == MENU )
            for ( int i = 0; i < 3; ++i )
                block( c, _font, _small, _r->labelAt[i], _r->label[i] );
        if ( _kind == CREATE ) {
            for ( int i = far ? 2 : 0; i < 4; ++i )
                if ( i != 1 || open )
                    h4::words( c, _small, _r->labelAt[i], _r->label[i], true, INK, PALE );
            h4::words( c, _font, _r->days_[2], _r->line[LINES].name, true, INK, PALE );
        }
        if ( _r->deal.is() )
            _r->deal.draw( c );
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    const Part * Yard::bars( const int k ) const
    {
        const uint32_t id = hashed( BARS ) * 31 + hashed( KINDS[k] );
        for ( int i = 0; i < _fixed; ++i )
            if ( _r->id[i] == id )
                return &_r->part[i];
        return nullptr;
    }
    void Yard::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Yard::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    /* ---- for tests ---- */
    int Yard::spots() const
    {
        return BUTTONS + LINES_MOST + 3 * STACKS;
    }
    Box Yard::spot( const int i ) const
    {
        if ( i < BUTTONS )
            return _r->button[i].id && !_r->button[i].dead && _r->button[i].up ? _r->button[i].at : Box{};
        if ( i < BUTTONS + LINES_MOST )
            return _first + i - BUTTONS < std::min( _many, _first + _seen ) ? _r->line[i - BUTTONS].at : Box{};
        const int k = i - BUTTONS - LINES_MOST;
        return has( k / STACKS ) ? seat( k / STACKS, k % STACKS ) : Box{};
    }
    const char * Yard::wrong() const
    {
        if ( !_ok )
            return lastError ? lastError : "its pictures";
        if ( !_r->head[0] || strchr( _r->head, '%' ) )
            return "the title of a window";
        if ( strchr( _r->words, '%' ) || ( ( _kind == CREATE || _kind == MENU || _kind == LORD || _kind == ARRIVED ) && !_r->words[0] ) )
            return _r->words[0] ? _r->words : "no words in a window";
        for ( int i = 0; i < _seen && _first + i < _many && _kind != ARRIVED; ++i ) {
            const Line & l = _r->line[i];
            if ( !l.name[0] || strchr( l.name, '%' ) || strchr( l.more, '%' ) || strchr( l.state, '%' ) )
                return "the words of a line";
            if ( ( _kind == VIEW ? l.flag : l.what ) == nullptr || !( _kind == VIEW ? l.flag : l.what )->data || ( _kind == CREATE && ( !l.back || !l.back->data ) ) )
                return "the picture of a line";
        }
        for ( int row = 0; row < ROWS; ++row )
            for ( int i = 0; i < STACKS && has( row ); ++i )
                if ( stack( row, i ).what != NONE && ( !_r->face[row][i] || !_r->face[row][i]->data ) )
                    return "a face";
        for ( const Button & b : _r->button )
            if ( b.id && b.up && ( !b.up->data || b.at.x0 < 0 || b.at.y0 < 0 || b.at.x1 > SHOW_W || b.at.y1 > SHOW_H ) )
                return "a button";
        return nullptr;
    }
}
