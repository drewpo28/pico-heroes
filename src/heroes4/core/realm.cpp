/*
 * pico-heroes - see realm.h. The game's own windows, 4/5 as large. The kingdom's three lists have a picture of layers each, which lie in the middle
 * of the common one ("Views"); one row of a list is drawn like the first, only further down.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "realm.h"
#include "sheet.h"
#include "window.h"

#include <cstdio>
#include <new>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const LOG_ = "layers.dialog.quest_log", *const WHOLE = "layers.dialog.kingdom_overview.layout", *const RINGS = "layers.icons.creature_rings", *const FACES = "layers.icons.creatures.52", *const MOODS = "layers.icons.morale.34",
                          *const SCROLL = "layers.control.vertical_scroll", *const OK = "layers.button.ok", *const SMALL = "layers.town.small_list";
        const char * const LIST[] = { LOG_, "layers.dialog.kingdom_overview.town_list", "layers.dialog.kingdom_overview.hero_list", "layers.dialog.kingdom_overview.army_list" };
        const char * const PURSE_[MATERIALS] = { "Gold", "Wood", "Ore", "Crystal", "Sulfur", "Mercury", "Gems" };
        const char * const TAB[3] = { "Town_List", "Hero_List", "Army_List" }; /* as Kind has them */
        constexpr int RING_BY = 58, HIRED = 6;
        constexpr uint32_t TWICE = 500;
        constexpr uint16_t PALE = GLINT;
        constexpr int to( const int v )
        {
            return v * 4 / 5;
        }
        /* the layers of a row, as draw() asks for them */
        enum { TEXT_BACK, LOG_FRAME };
        enum { GOLD_, GOLD_BACK, GARRISON_BACK, HIRE_BACK, RING_BACK, TOWN_FRAME };
        enum { FACE_UP, FACE_ON, NAME_BACK, SKILL_BACK, SKILL_FRAME, SIDE_BACK, SIDE_FRAME, SIGNS /* six */ };
        enum { MOVES_, STRONG, LEADER, MAP_FRAME, RINGS_BACK, LEADER_ON };
        const char * const SIGN[] = { "Melee", "Hit_Points", "Spell_Points", "Experience", "Speed", "Move" };
        enum { DAMAGE_, HEALTH_, POINTS_, LEARNT, SPEED_, STEPS, LUCK_, MORALE_ };
        const char * const NUMBER[] = { "Damage_text", "Health_Text", "Spell_Points_Text", "Experience_Text", "Speed_Text", "Movement_Text", "Luck_Text", "Morale_Text" };
        /* and its boxes */
        enum { FACE_AT, MAP_AT, RINGS_AT, HIRE_AT, WORDS_AT, WORDS2_AT, WORDS3_AT, SKILL_AT /* PRIMARY */, SIGN_AT = SKILL_AT + 5 };

        /* 1234567 as 1,234,567, 1,234.5k, 1,234k or 1.2M: as much as there is room for */
        void shorten( const int32_t n, const Font & f, const int wide, char * const to_, const size_t room, const char * const after = "" )
        {
            static const char * const BY[] = { "", "k", "M" };
            int32_t v = n < 0 ? -n : n;
            for ( int i = 0; i < 3; ++i ) {
                for ( int part = i ? 1 : 0; part >= 0; --part ) { /* with a tenth, then without it */
                    const int32_t whole = i ? v / 10 : v;
                    char s[20];
                    if ( whole >= 1000000 )
                        snprintf( s, sizeof s, "%d,%03d,%03d", static_cast<int>( whole / 1000000 ), static_cast<int>( whole / 1000 % 1000 ), static_cast<int>( whole % 1000 ) );
                    else if ( whole >= 1000 )
                        snprintf( s, sizeof s, "%d,%03d", static_cast<int>( whole / 1000 ), static_cast<int>( whole % 1000 ) );
                    else
                        snprintf( s, sizeof s, "%d", static_cast<int>( whole ) );
                    if ( part )
                        snprintf( to_, room, "%s%s.%d%s%s", n < 0 ? "-" : "", s, static_cast<int>( v % 10 ), BY[i], after );
                    else
                        snprintf( to_, room, "%s%s%s%s", n < 0 ? "-" : "", s, BY[i], after );
                    if ( f.width( to_ ) <= wide )
                        return;
                }
                v = i ? v / 1000 : v / 100; /* tenths of the next */
            }
        }
    }

    bool Realm::prepare( Pack & p )
    {
        const char * const names[] = { LOG_, WHOLE, LIST[1], LIST[2], LIST[3], RINGS, FACES, MOODS, SCROLL, OK, SMALL };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const s : SCHOOL )
            for ( const char * const f : { "layers.town.%s.adventure", "layers.icons.hero.%s.52" } ) {
                char name[48];
                snprintf( name, sizeof name, f, s );
                const char * const one = name;
                ok = groups( p, &one, 1 ) && ok;
            }
        for ( const char * const f : FAMILY ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.skills.%s.52", f );
            const char * const one = name;
            ok = groups( p, &one, 1 ) && ok;
        }
        return ok;
    }

    /* ---- its parts ---- */
    const Part * Realm::part( const char * const group, const uint32_t name )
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
    const Part * Realm::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    const Part * Realm::faceOf( const Stack & s )
    {
        if ( s.what == NONE )
            return nullptr;
        if ( !( s.what & HERO ) )
            return part( FACES, _world->creature( s.what ).word );
        char name[48];
        const int hero = s.what & ~HERO;
        const uint32_t face = _world->hero( hero ).face;
        for ( int i = 0; i < TOWNS && _ok; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS] );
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
    Box Realm::box( Head * const h, const char * const layer )
    {
        for ( int i = 0; h && i < h->refs; ++i )
            if ( h->ref()[i].name == hashed( layer ) )
                return h->ref()[i].box().moved( _dx, _dy );
        lastError = layer;
        _ok = false;
        return {};
    }

    /* ---- it opens ---- */
    bool Realm::open( Pack & p, World & w, Panel & panel, const Kind k, uint8_t * const screen, uint16_t * const canvas, const int hero )
    {
        close();
        _pack = &p;
        _world = &w;
        _panel = &panel;
        _screen = screen;
        _canvas = canvas;
        _to = { -1, -1, 0, false };
        _which = _last = -1;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->notice ) Notice;
        _ok = _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _tiny.open( p.store(), "font.prose_antique.10" );
        _kind = k;
        _ok = _ok && lay() && turns( k );
        for ( int i = 0; i < _many && _ok && hero >= 0 && _kind == HEROES_; ++i )
            if ( static_cast<int>( _r->row[i].of ) == hero ) {
                _on = i;
                _first = std::clamp( i - _seen / 2, 0, std::max( 0, _many - _seen ) );
                lines();
                break;
            }
        if ( _ok )
            return true;
        const char * const why = lastError ? lastError : "the pictures of a window are not there";
        close();
        lastError = why;
        return false;
    }
    void Realm::close()
    {
        if ( !_r )
            return;
        _r->notice.close();
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_large, &_font, &_small, &_tiny } )
            f->close();
    }
    bool Realm::lay()
    {
        static const char * const BAR[4] = { "Background", "Up_Released", "Down_Released", "Thumb" };
        static const char * const RING[3] = { "Left", "Middle", "Right" };
        for ( int i = 0; i < 4; ++i )
            _r->bar[i] = part( SCROLL, BAR[i] );
        for ( int i = 0; i < 3; ++i )
            _r->ring[i] = part( RINGS, RING[i] );
        _r->inset = part( RINGS, "inset" );
        _r->okay = part( OK, "Released" );
        const char * const group = _kind == LOG ? LOG_ : WHOLE;
        _r->back = part( group, "Background" );
        if ( !_ok || !_r->back->data )
            return false;
        _dx = ( SHOW_W - _r->back->ref.x1 ) / 2;
        _dy = ( SHOW_H - _r->back->ref.y1 ) / 2;
        Head * const h = _pack->group( group, 4, 5 );
        _r->title_ = box( h, "Title" );
        const Box shut = box( h, "Close_Button" );
        _r->ok = Box{ 0, 0, _r->okay->ref.x1 - _r->okay->ref.x0, _r->okay->ref.y1 - _r->okay->ref.y0 }.moved( shut.x0, shut.y0 );
        _r->track = box( h, "Scrollbar" );
        const Box arrow = _r->bar[0]->ref.box();
        _r->track.x1 = _r->track.x0 + arrow.x1 - arrow.x0;
        _world->phrase( _kind == LOG ? "quest_log_title.misc" : "kingdom_overview_title.misc", _r->head, sizeof _r->head );
        if ( _kind == LOG )
            _r->title = part( LOG_, "title_scroll" );
        else {
            char name[32], day[16];
            _world->income( _r->from );
            _world->phrase( "day.text", day, sizeof day );
            for ( int i = 0; i < MATERIALS; ++i ) {
                _r->purse[i] = part( WHOLE, PURSE_[i] );
                _r->money[i] = _r->purse[i] ? _r->purse[i]->ref.box() : Box{};
                snprintf( name, sizeof name, "%s_Owned", PURSE_[i] );
                _r->owned[i] = box( h, name );
                snprintf( name, sizeof name, "%s_Earned", PURSE_[i] );
                _r->earned[i] = box( h, name );
                int32_t all_ = 0;
                for ( const auto & from : _r->from )
                    all_ += from[i];
                snprintf( name, sizeof name, "/%s", day );
                shorten( _world->funds[_world->me][i], _tiny, _r->owned[i].x1 - _r->owned[i].x0, _r->owned_[i], sizeof _r->owned_[i] );
                shorten( all_, _tiny, _r->earned[i].x1 - _r->earned[i].x0, _r->earned_[i], sizeof _r->earned_[i], name );
            }
            for ( int i = 0; i < 3; ++i ) {
                snprintf( name, sizeof name, "%s_Released", TAB[i] );
                _r->kind[i][0] = part( WHOLE, name );
                _r->tab[i] = _r->kind[i][0] ? _r->kind[i][0]->ref.box() : Box{};
                snprintf( name, sizeof name, "%s_Pressed", TAB[i] );
                _r->kind[i][1] = part( WHOLE, name );
            }
            /* the lists' pictures begin where the views do */
            const Box views = box( h, "Views" );
            _dx = views.x0;
            _dy = views.y0;
        }
        bigFree( h );
        while ( _common < PARTS && _r->id[_common] )
            ++_common;
        return _ok;
    }

    /* it is that list now */
    bool Realm::turns( const Kind k )
    {
        for ( int i = _common; i < PARTS; ++i ) {
            bigFree( _r->part[i].data );
            _r->part[i] = {};
            _r->id[i] = 0;
        }
        _kind = k;
        _first = _on = 0;
        _last = -1;
        _seen = k == LOG || k == LAND ? 3 : ROWS;
        memset( _r->layer, 0, sizeof _r->layer );
        memset( _r->button, 0, sizeof _r->button );
        const char * const group = LIST[k];
        const auto layers = [&]( const std::initializer_list<const char *> & names ) {
            int n = 0;
            for ( const char * const s : names )
                _r->layer[n++] = part( group, s );
        };
        Head * const h = _pack->group( group, 4, 5 );
        static const char * const ROW[] = { "Quest", "Town", "Hero", "Army" };
        for ( int i = 0; i < _seen; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "%s_%d", ROW[k], i + 1 );
            _r->lineAt[i] = box( h, name );
        }
        _r->mark = nullptr;
        if ( k == LOG ) {
            layers( { "Text_Background", "Frame" } );
            _r->at[MAP_AT] = _r->at[FACE_AT] = box( h, "Mini_Map" );
            _r->text = box( h, "Quest_Text" );
            _r->mark = part( group, "marker" );
        }
        else if ( k == LAND ) {
            layers( { "Gold", "Gold_Scroll", "Garrison_Scroll", "Hire_Scroll", "Ring_Background" } );
            _r->layer[TOWN_FRAME] = part( SMALL, "Frame" );
            const Box at = box( h, "Town_list" );
            Head * const s = _pack->group( SMALL, 4, 5 );
            _r->at[FACE_AT] = box( s, "town" ).moved( at.x0 - _dx, at.y0 - _dy );
            _r->at[MAP_AT] = box( s, "map" ).moved( at.x0 - _dx, at.y0 - _dy );
            _r->at[SKILL_AT] = at;
            bigFree( s );
            _r->at[RINGS_AT] = box( h, "Garrison_Rings" );
            _r->at[HIRE_AT] = box( h, "Hire_Rings" );
            _r->at[WORDS_AT] = box( h, "Gold_Text" );
            _r->at[WORDS2_AT] = box( h, "Garrison_Text" );
            _r->at[WORDS3_AT] = box( h, "Hire_Text" );
            _world->phrase( "kingdom_overview_garrison.misc", _r->words[0], sizeof _r->words[0] );
            _world->phrase( "kingdom_overview_hire.misc", _r->words[1], sizeof _r->words[1] );
        }
        else if ( k == HEROES_ ) {
            layers( { "Portrait_Released", "Portrait_Pressed", "Name_Scroll", "primary_skills_background", "Mini_Skill_Frame", "Background", "Skill_Frame" } );
            for ( int i = 0; i < 6; ++i )
                _r->layer[SIGNS + i] = part( group, SIGN[i] );
            _r->at[FACE_AT] = box( h, "Hero_Portrait" );
            _r->at[WORDS_AT] = box( h, "Hero_Text" );
            char name[16];
            for ( int i = 0; i < PRIMARY; ++i ) {
                snprintf( name, sizeof name, "Primary_%d", i + 1 );
                _r->at[SKILL_AT + i] = box( h, name );
            }
            for ( int i = 0; i < NUMBERS; ++i )
                _r->number[i] = box( h, NUMBER[i] );
            _r->at[SIGN_AT] = box( h, "Luck" );
            _r->at[SIGN_AT + 1] = box( h, "Morale" );
            for ( int i = 0; i < PRIMARY; ++i )
                for ( int j = 0; j < COLUMNS; ++j ) {
                    snprintf( name, sizeof name, "skill_%d", j + 1 );
                    _r->skill[i][j] = box( h, name );
                    if ( i ) {
                        snprintf( name, sizeof name, "skill_row_%d", i + 1 );
                        _r->skill[i][j] = _r->skill[i][j].moved( 0, box( h, name ).y0 - _r->skill[0][0].y0 );
                    }
                }
            static const char * const PRESS[2] = { "Bio_Released", "SpellBook_Released" };
            for ( int i = 0; i < 2; ++i ) {
                _r->button[i] = part( group, PRESS[i] );
                _r->press[i] = _r->button[i] ? _r->button[i]->ref.box().moved( _dx, _dy ) : Box{};
            }
        }
        else {
            layers( { "Move_Bar", "Mana_Bar", "Army_Leader", "Frame", "Ring_Background", "Army_Frame_Highlight" } );
            _r->at[FACE_AT] = box( h, "portrait" );
            _r->at[MAP_AT] = box( h, "map" );
            _r->at[RINGS_AT] = box( h, "Garrison_Rings" );
            _r->mark = part( group, "marker" );
        }
        bigFree( h );
        _fixed = _common;
        while ( _fixed < PARTS && _r->id[_fixed] )
            ++_fixed;
        gather();
        lines();
        return _ok;
    }

    /* ---- what is in it ---- */
    void Realm::gather()
    {
        const World & w = *_world;
        const Map & m = _panel->map();
        const auto spot = []( const Thing & t ) { return Spot{ static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false }; };
        _many = 0;
        memset( static_cast<void *>( _r->row ), 0, sizeof _r->row );
        if ( _kind == LOG ) {
            World::Errand list[60];
            _many = w.errands( list, sizeof list / sizeof *list );
            for ( int i = 0; i < _many; ++i )
                _r->row[i] = { list[i].thing, spot( m.thing[list[i].thing] ), list[i].quest, nullptr, NONE };
        }
        else if ( _kind == LAND ) {
            for ( int i = 0; i < w.towns() && _many < LISTED; ++i )
                if ( const Thing & t = w.where( w.town( i ) ); t.owner == w.me )
                    _r->row[_many++] = { static_cast<uint32_t>( i ), spot( t ), nullptr, &w.town( i ).stack, NONE };
        }
        else if ( _kind == HEROES_ ) {
            World::Enlisted * const list = static_cast<World::Enlisted *>( bigAlloc( LISTED * sizeof( World::Enlisted ) ) );
            if ( !list ) {
                lastError = "no memory for a window";
                _ok = false;
                return;
            }
            _many = w.roll( list, LISTED );
            for ( int i = 0; i < _many; ++i )
                _r->row[i] = { list[i].hero, list[i].at, nullptr, list[i].with, list[i].army };
            bigFree( list );
        }
        else
            for ( int i = 0; i < w.armies() && _many < LISTED; ++i )
                if ( const Army & a = w.army( i ); a.there && a.owner == w.me && !a.empty() )
                    _r->row[_many++] = { static_cast<uint32_t>( i ), a.at, nullptr, &a.stack, static_cast<uint16_t>( i ) };
    }
    /* all of the map, and where that is */
    void Realm::little( Line & l, const Spot & at )
    {
        const Map & m = _panel->map();
        const int w = std::min<int>( l.map.x1 - l.map.x0, NEAR_W ), h = std::min<int>( l.map.y1 - l.map.y0, NEAR_H );
        l.map.x1 = l.map.x0 + w;
        l.map.y1 = l.map.y0 + h;
        _ok = _panel->whole( at.level, l.near, w, h ) && _ok;
        if ( !_r->mark || !_r->mark->data )
            return;
        const int wide = _r->mark->ref.x1 - _r->mark->ref.x0, high = _r->mark->ref.y1 - _r->mark->ref.y0;
        const int x = std::clamp( m.x( at.row, at.column ) * w / ( m.size * 32 ) - wide / 2, 0, w - wide ), y = std::clamp( ( m.y( at.row, at.column ) + 16 ) * h / ( m.size * 16 ) - high / 2, 0, h - high );
        l.mark = Box{ 0, 0, wide, high }.moved( l.map.x0 + x, l.map.y0 + y );
    }
    void Realm::rings( Line & l, const int row_, const Stack ( &s )[STACKS] )
    {
        for ( int i = 0; i < STACKS; ++i )
            l.ring[row_][i] = faceOf( s[i] );
    }
    void Realm::lines()
    {
        World & w = *_world;
        const Map & m = _panel->map();
        for ( int i = _fixed; i < PARTS; ++i ) {
            bigFree( _r->part[i].data );
            _r->part[i] = {};
            _r->id[i] = 0;
        }
        memset( static_cast<void *>( _r->line ), 0, sizeof _r->line );
        char name[48];
        for ( int i = 0; i < _seen && _first + i < _many && _ok; ++i ) {
            Line & l = _r->line[i];
            const Row & r = _r->row[_first + i];
            l.map = mapAt( i );
            if ( _kind == LOG ) {
                w.tellErrand( { r.of, r.quest }, l.text, sizeof l.text );
                little( l, r.at );
            }
            else if ( _kind == LAND ) {
                const Town & t = w.town( static_cast<int>( r.of ) );
                const Thing & at = w.where( t );
                static const char * const WALLS[4] = { nullptr, "fort", "citadel", "castle" };
                snprintf( name, sizeof name, "layers.town.%s.adventure", SCHOOL[t.type % TOWNS] );
                l.face[0] = part( name, Panel::LAND[Panel::landOf( m, at )] );
                l.face[1] = at.boat & 3 ? part( name, WALLS[at.boat & 3] ) : nullptr;
                l.face[2] = part( name, "villagehall" );
                l.map.x1 = std::min( l.map.x1, l.map.x0 + NEAR_W );
                l.map.y1 = std::min( l.map.y1, l.map.y0 + NEAR_H );
                _ok = _panel->near( at, l.near, l.map.x1 - l.map.x0, l.map.y1 - l.map.y0 ) && _ok;
                snprintf( l.text, sizeof l.text, "%d", w.payOf( t ) );
                rings( l, 0, *r.with );
                for ( int d = 0, n = 0; d < DWELLINGS && n < HIRED; ++d )
                    if ( const int c = w.livesIn( static_cast<int>( r.of ), d ); c >= 0 ) {
                        l.ready[n] = static_cast<uint16_t>( w.waiting( static_cast<int>( r.of ), d ) );
                        l.ring[1][n++] = faceOf( { static_cast<uint16_t>( c ), 1 } );
                    }
            }
            else if ( _kind == HEROES_ ) {
                const int hero = static_cast<int>( r.of );
                l.face[0] = faceOf( { static_cast<uint16_t>( HERO | hero ), 1 } );
                snprintf( l.text, sizeof l.text, "%s", w.nameless( hero ) );
                for ( int f = 0, n = 0; f < FAMILIES && n < PRIMARY; ++f )
                    if ( const int well = w.hero( hero ).skill[f] ) {
                        snprintf( name, sizeof name, "layers.icons.skills.%s.52", FAMILY[f] );
                        l.skill[n][0] = part( name, WORD[f] );
                        l.skill[n++][1] = well > 1 ? part( name, WELL[well - 2] ) : nullptr;
                    }
            }
            else {
                const Army & a = w.army( static_cast<int>( r.of ) );
                l.face[0] = faceOf( a.stack[std::max( 0, w.leaderOf( a ) )] );
                rings( l, 0, *r.with );
                little( l, r.at );
                l.bar[0] = static_cast<uint8_t>( std::clamp<int32_t>( a.left / 15, 0, 100 ) );
                uint32_t strong = 0;
                for ( const Stack & k : a.stack )
                    if ( k.what != NONE )
                        strong += k.what & HERO ? w.deeds( k.what & ~HERO ).experience : k.many * w.creature( k.what ).experience;
                int doubled = 0; /* quarters of the logarithm: from 100 to 18000 there are 30, as in the panel */
                for ( uint32_t v = 100; v < strong && doubled < 30; ++doubled )
                    v += v * 19 / 100 + 1;
                l.bar[1] = static_cast<uint8_t>( doubled * 10 / 3 );
            }
        }
        if ( _kind == HEROES_ && _many )
            hero_();
    }
    /* what the right side shows */
    void Realm::hero_()
    {
        const World & w = *_world;
        const Row & r = _r->row[_on];
        const int hero = static_cast<int>( r.of );
        const Hero & is = w.hero( hero );
        memset( _r->skills, 0, sizeof _r->skills );
        char name[48];
        for ( int f = 0, at = 0; f < FAMILIES && at < PRIMARY; ++f ) {
            if ( !is.skill[f] )
                continue;
            snprintf( name, sizeof name, "layers.icons.skills.%s.52", FAMILY[f] );
            for ( int k = 0, i = 0; k < SKILLS && i < COLUMNS; ++k )
                if ( const int well = familyOf( k ) == f ? is.skill[k] : 0 ) {
                    _r->skills[at][i][0] = part( name, WORD[k] );
                    _r->skills[at][i++][1] = well > 1 ? part( name, WELL[well - 2] ) : nullptr;
                }
            ++at;
        }
        Battle::Sum sum[STACKS] = {};
        const bool walks = r.army != NONE;
        if ( Battle * const b = static_cast<Battle *>( bigAlloc( sizeof( Battle ) ) ) ) {
            new ( b ) Battle;
            Battle::Side side = {};
            memcpy( side.stack, *r.with, sizeof side.stack );
            side.luck = walks ? w.march( r.army ).luck : 0;
            side.morale = walks ? w.march( r.army ).morale : 0;
            _ok = b->review( w, side, walks && w.army( r.army ).boat != 255, sum ) && _ok;
            b->~Battle();
            bigFree( b );
        }
        int slot = 0;
        while ( slot < STACKS - 1 && ( *r.with )[slot].what != ( HERO | hero ) )
            ++slot;
        const Battle::Sum & k = sum[slot];
        const auto tell = [&]( const int i, const char * const f, const auto... v ) { snprintf( _r->number_[i], sizeof _r->number_[i], f, v... ); };
        tell( DAMAGE_, "%d-%d", static_cast<int>( k.least ), static_cast<int>( k.most ) );
        k.hurt ? tell( HEALTH_, "%d/%d", static_cast<int>( k.health - k.hurt ), static_cast<int>( k.health ) ) : tell( HEALTH_, "%d", static_cast<int>( k.health ) );
        tell( POINTS_, "%d", k.points );
        shorten( static_cast<int32_t>( w.deeds( hero ).experience ), _tiny, _r->number[LEARNT].x1 - _r->number[LEARNT].x0, _r->number_[LEARNT], sizeof _r->number_[LEARNT] );
        tell( SPEED_, "%d", k.speed );
        walks ? tell( STEPS, "%d", static_cast<int>( w.army( r.army ).left / 100 ) ) : tell( STEPS, "%s", "-" );
        tell( LUCK_, "%d", k.luck );
        tell( MORALE_, "%d", k.morale );
        for ( int i = 0; i < 2; ++i ) {
            snprintf( name, sizeof name, "%d %s", i ? k.morale : k.luck, i ? "morale" : "luck" );
            _r->sign[i] = part( MOODS, name );
        }
    }

    /* ---- the pointer and the keys ---- */
    Box Realm::faceAt( const int i ) const
    {
        return _r->at[FACE_AT].moved( _r->lineAt[i].x0 - _r->lineAt[0].x0, _r->lineAt[i].y0 - _r->lineAt[0].y0 );
    }
    Box Realm::mapAt( const int i ) const
    {
        return _r->at[MAP_AT].moved( _r->lineAt[i].x0 - _r->lineAt[0].x0, _r->lineAt[i].y0 - _r->lineAt[0].y0 );
    }
    Box Realm::ringsAt( const int i, const int row_ ) const
    {
        return _r->at[row_ ? HIRE_AT : RINGS_AT].moved( _r->lineAt[i].x0 - _r->lineAt[0].x0, _r->lineAt[i].y0 - _r->lineAt[0].y0 );
    }
    int Realm::rowAt( const int x, const int y ) const
    {
        for ( int i = 0; i < _seen && _first + i < _many; ++i )
            if ( in( faceAt( i ), x, y ) || ( _kind != HEROES_ && in( mapAt( i ), x, y ) ) )
                return i;
        return -1;
    }
    void Realm::scroll( const int to_ )
    {
        const int is = std::clamp( to_, 0, std::max( 0, _many - _seen ) );
        if ( is == _first )
            return;
        _first = is;
        lines();
        all();
    }
    void Realm::tells( const char * const title, const char * const text, const int y )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        snprintf( s.title, sizeof s.title, "%s", title );
        snprintf( s.text, sizeof s.text, "%s", text );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = static_cast<int16_t>( y );
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    Realm::Did Realm::click( const int x, const int y, const uint32_t ms )
    {
        if ( _r->notice.is() ) {
            Box b;
            const int done = _r->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            if ( done >= 0 ) {
                b = _r->notice.box();
                _r->notice.close();
                paint( b );
            }
            return STAYS;
        }
        if ( in( _r->ok, x, y ) )
            return CLOSES;
        for ( int i = 0; i < 3 && _kind != LOG; ++i )
            if ( in( _r->tab[i], x, y ) ) {
                if ( _kind != LAND + i ) {
                    turns( static_cast<Kind>( LAND + i ) );
                    all();
                }
                return STAYS;
            }
        const Box & t = _r->track;
        if ( _many > _seen && in( t, x, y ) ) {
            if ( y < t.y0 + to( 50 ) )
                scroll( _first - 1 );
            else if ( y >= t.y1 - to( 56 ) )
                scroll( _first + 1 );
            else
                drag( x, y );
            return STAYS;
        }
        if ( _kind == HEROES_ && _many ) {
            const int hero = static_cast<int>( _r->row[_on].of );
            if ( in( _r->press[0], x, y ) ) {
                ask( faceAt( 0 ).x0, -1 );
                return STAYS;
            }
            if ( in( _r->press[1], x, y ) && _world->reads( hero ) ) {
                _which = hero;
                return READS;
            }
        }
        const int i = rowAt( x, y );
        if ( i < 0 )
            return STAYS;
        const int k = _first + i;
        const Row & r = _r->row[k];
        const bool twice = _last == k && ms - _clicked < TWICE;
        _last = k;
        _clicked = ms;
        _to = r.at;
        if ( _kind == LOG )
            return CLOSES; /* the place is looked at */
        if ( twice && _kind == LAND ) {
            _which = static_cast<int>( r.of );
            return ENTERS;
        }
        if ( twice && r.army != NONE ) {
            _which = r.army;
            return LEADS;
        }
        if ( k != _on ) {
            _on = k;
            if ( _kind == HEROES_ )
                hero_();
            all();
        }
        return STAYS;
    }
    void Realm::ask( const int x, const int y )
    {
        if ( _r->notice.is() )
            return;
        World & w = *_world;
        char text[600] = "", title[48] = "", n[24];
        for ( int i = 0; i < MATERIALS && _kind != LOG; ++i )
            if ( in( _r->money[i].with( _r->earned[i] ).with( _r->owned[i] ), x, y ) ) {
                static const char * const WORDS_[4] = { "%town_income", "%mine_income", "%creature_income", "%garrison_income" };
                w.phrase( "player_income.text", text, sizeof text );
                snprintf( title, sizeof title, "%s", w.nameOf( static_cast<Material>( i ) ) );
                if ( title[0] >= 'a' && title[0] <= 'z' )
                    title[0] = static_cast<char>( title[0] - 32 );
                replaced( text, sizeof text, "%material", title );
                for ( int k = 0; k < 4; ++k ) {
                    snprintf( n, sizeof n, "%d\n", static_cast<int>( _r->from[k][i] ) );
                    replaced( text, sizeof text, WORDS_[k], n );
                }
                return tells( title, text, 240 );
            }
        const int i = y < 0 ? _on - _first : rowAt( x, y );
        if ( _kind == HEROES_ && ( i >= 0 || y < 0 ) && _many ) {
            const int hero = static_cast<int>( _r->row[_first + i].of );
            if ( w.lifeOf( hero, text, sizeof text ) )
                tells( w.nameless( hero ), text, 240 );
            return;
        }
        if ( i >= 0 && _kind == LAND ) {
            const Town & t = w.town( static_cast<int>( _r->row[_first + i].of ) );
            char gold[40];
            w.phrase( "kingdom_overview_gold.misc", gold, sizeof gold );
            snprintf( text, sizeof text, "%s: %d", gold, w.payOf( t ) );
            return tells( t.name, text, 240 );
        }
        /* who is in a ring */
        for ( int k = 0; k < _seen && _first + k < _many && ( _kind == LAND || _kind == ARMIES ); ++k )
            for ( int row_ = 0; row_ < ( _kind == LAND ? 2 : 1 ); ++row_ ) {
                const Box b = ringsAt( k, row_ );
                const int by = row_ ? 60 : RING_BY, from = b.x0 + to( row_ ? 35 : 12 ), slot = x < from ? -1 : ( x - from ) / to( by );
                if ( slot < 0 || slot >= ( row_ ? HIRED : STACKS ) || y < b.y0 + to( 10 ) || y >= b.y0 + to( 72 ) )
                    continue;
                Stack s = { NONE, 0 };
                const Row & r = _r->row[_first + k];
                if ( !row_ )
                    s = ( *r.with )[slot];
                else
                    for ( int d = 0, at = 0; d < DWELLINGS; ++d )
                        if ( const int c = w.livesIn( static_cast<int>( r.of ), d ); c >= 0 && at++ == slot )
                            s = { static_cast<uint16_t>( c ), static_cast<uint16_t>( w.town( static_cast<int>( r.of ) ).pool[d] / 700 ) };
                if ( s.what == NONE )
                    return;
                if ( s.what & HERO ) {
                    if ( w.lifeOf( s.what & ~HERO, text, sizeof text ) )
                        tells( w.nameless( s.what & ~HERO ), text, 240 );
                    return;
                }
                snprintf( text, sizeof text, "%d %s", s.many, s.many == 1 ? w.creature( s.what ).one : w.creature( s.what ).name );
                return tells( "", text, 240 );
            }
    }
    Realm::Did Realm::key( const uint8_t k )
    {
        if ( _r->notice.is() ) {
            Box b;
            if ( k != '\n' && k != 27 )
                return STAYS;
            const int done = _r->notice.key( k == '\n', b );
            if ( !b.empty() )
                paint( b );
            if ( done >= 0 ) {
                b = _r->notice.box();
                _r->notice.close();
                paint( b );
            }
            return STAYS;
        }
        if ( k == '\n' || k == 27 )
            return CLOSES;
        if ( const Kind to_ = k == 't' ? LAND : k == 'h' ? HEROES_ : k == 'a' ? ARMIES : LOG; to_ != LOG && _kind != LOG && to_ != _kind ) {
            turns( to_ );
            all();
        }
        if ( k == '<' || k == '>' ) {
            const int by = k == '<' ? -1 : 1;
            if ( _kind == LOG || _kind == LAND || !_many )
                scroll( _first + by );
            else if ( const int i = _on + by; i >= 0 && i < _many ) {
                _on = i;
                _to = _r->row[i].at;
                if ( i < _first || i >= _first + _seen ) {
                    scroll( i < _first ? i : i - _seen + 1 );
                    return STAYS;
                }
                if ( _kind == HEROES_ )
                    hero_();
                all();
            }
        }
        return STAYS;
    }
    void Realm::drag( const int x, const int y )
    {
        const Box & t = _r->track;
        const int from = t.y0 + to( 64 ), way = t.y1 - to( 56 ) - to( 14 ) - from;
        if ( !_r->notice.is() && _many > _seen && way > 0 && x >= t.x0 && x < t.x1 && y >= t.y0 + to( 50 ) && y < t.y1 - to( 56 ) )
            scroll( ( std::clamp( y - from, 0, way ) * ( _many - _seen ) + way / 2 ) / way );
    }
    void Realm::wheel( const int by )
    {
        if ( !_r->notice.is() )
            scroll( _first + by );
    }

    /* ---- the picture ---- */
    void Realm::row( const Canvas & c, const int i ) const
    {
        const World & w = *_world;
        const Box all_ = c.box();
        const Line & l = _r->line[i];
        const Row & r = _r->row[_first + i];
        const int x = _r->lineAt[i].x0 - _r->lineAt[0].x0, y = _r->lineAt[i].y0 - _r->lineAt[0].y0;
        if ( !reaches( c, _r->lineAt[i].with( faceAt( i ) ) ) )
            return;
        const auto upon = [&]( const int k ) {
            if ( _r->layer[k] )
                put( c, all_, *_r->layer[k], _dx + x, _dy + y );
        };
        const auto at = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, b.cut( all_ ), *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        const auto map = [&]() {
            const Box seen = l.map.cut( all_ );
            for ( int v = seen.y0; v < seen.y1; ++v )
                for ( int u = seen.x0; u < seen.x1; ++u )
                    *c.at( u, v ) = l.near[( v - l.map.y0 ) * ( l.map.x1 - l.map.x0 ) + u - l.map.x0];
            at( _r->mark, l.mark );
        };
        const auto many = [&]( const int u, const int v, const int is ) {
            char n[8];
            snprintf( n, sizeof n, "%u", static_cast<unsigned>( is & 0xFFFF ) );
            if ( _r->inset )
                put( c, all_, *_r->inset, u, v );
            _tiny.draw( c, u + ( to( 16 ) + to( 68 ) - _tiny.width( n ) ) / 2, v + ( to( 61 ) + to( 83 ) - _tiny.height() ) / 2, n, 0xFFFF, INK );
        };
        const auto rings_ = [&]() {
            const Box b = ringsAt( i, 0 );
            for ( int k = 0; k < STACKS; ++k ) {
                const int u = b.x0 + to( k * RING_BY );
                if ( l.ring[0][k] )
                    put( c, all_, *l.ring[0][k], u + to( 15 ), b.y0 + to( 15 ) );
                if ( const Part * const ring = _r->ring[!k ? 0 : k < STACKS - 1 ? 1 : 2] )
                    put( c, all_, *ring, u, b.y0 );
            }
            for ( int k = 0; k < STACKS; ++k ) {
                const Stack s = ( *r.with )[k];
                if ( s.what == NONE )
                    continue;
                many( b.x0 + to( k * RING_BY ), b.y0, s.what & HERO ? w.deeds( s.what & ~HERO ).level : s.many );
            }
        };
        const auto words_ = [&]( const int k, const char * const s ) {
            const Box b = _r->at[k].moved( x, y );
            h4::words( c, _font.width( s ) <= b.x1 - b.x0 ? _font : _small.width( s ) <= b.x1 - b.x0 ? _small : _tiny, b, s, true, INK, PALE );
        };
        if ( _kind == LOG ) {
            upon( TEXT_BACK );
            block( c, _font, _small, _r->text.moved( x, y ), l.text );
            map();
            upon( LOG_FRAME );
        }
        else if ( _kind == LAND ) {
            const Box b = faceAt( i );
            for ( const Part * const p : l.face )
                if ( p && p->data )
                    put( c, b.cut( all_ ), *p, b.x0 - 1, b.y0 );
            map();
            if ( _r->layer[TOWN_FRAME] )
                put( c, all_, *_r->layer[TOWN_FRAME], _r->at[SKILL_AT].x0 + x, _r->at[SKILL_AT].y0 + y );
            upon( GOLD_ );
            upon( GOLD_BACK );
            words_( WORDS_AT, l.text );
            upon( GARRISON_BACK );
            upon( HIRE_BACK );
            block( c, _font, _small, _r->at[WORDS2_AT].moved( x, y ), _r->words[0] );
            block( c, _font, _small, _r->at[WORDS3_AT].moved( x, y ), _r->words[1] );
            upon( RING_BACK );
            rings_();
            const Box h = ringsAt( i, 1 );
            for ( int k = 0, u = to( 35 ); k < HIRED; ++k ) {
                const Part * const ring = _r->ring[!k ? 0 : k < HIRED - 1 ? 1 : 2];
                if ( !ring )
                    break;
                const int left = h.x0 + u - ring->ref.x0, top = h.y0 - ring->ref.y0;
                if ( l.ring[1][k] )
                    put( c, all_, *l.ring[1][k], left + to( 15 ), top + to( 15 ) );
                put( c, all_, *ring, left, top );
                u += ring->ref.x1 - ring->ref.x0;
            }
            for ( int k = 0; k < HIRED && l.ring[1][k]; ++k )
                many( h.x0 + to( 35 ) + to( k * RING_BY ), h.y0, l.ready[k] );
        }
        else if ( _kind == HEROES_ ) {
            at( l.face[0], faceAt( i ) );
            upon( _first + i == _on ? FACE_ON : FACE_UP );
            upon( NAME_BACK );
            upon( SKILL_BACK );
            words_( WORDS_AT, l.text );
            for ( int k = 0; k < PRIMARY; ++k )
                for ( const Part * const p : l.skill[k] )
                    if ( p )
                        put( c, all_, *p, _r->at[SKILL_AT + k].x0 + x, _r->at[SKILL_AT + k].y0 + y );
            upon( SKILL_FRAME );
        }
        else {
            for ( int k = 0; k < 2; ++k )
                if ( const Part * const p = _r->layer[k ? STRONG : MOVES_]; p && p->data ) {
                    Box b = p->ref.box().moved( _dx + x, _dy + y );
                    b.y0 = b.y1 - ( b.y1 - b.y0 ) * l.bar[k] / 100;
                    put( c, b.cut( all_ ), *p, _dx + x, _dy + y );
                }
            upon( _first + i == _on ? LEADER_ON : LEADER );
            at( l.face[0], faceAt( i ) );
            upon( MAP_FRAME );
            map();
            upon( RINGS_BACK );
            rings_();
        }
    }
    void Realm::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        if ( _kind == LOG ) {
            put( c, all_, *_r->back, _dx, _dy );
            if ( _r->title )
                put( c, all_, *_r->title, _dx, _dy );
        }
        else {
            put( c, all_, *_r->back );
            for ( int i = 0; i < MATERIALS; ++i ) {
                if ( _r->purse[i] )
                    put( c, all_, *_r->purse[i] );
                h4::words( c, _tiny, _r->earned[i], _r->earned_[i], true, INK, PALE );
                h4::words( c, _tiny, _r->owned[i], _r->owned_[i], true, INK, PALE );
            }
            for ( int i = 0; i < 3; ++i )
                if ( const Part * const p = _r->kind[i][_kind == LAND + i] )
                    put( c, all_, *p );
        }
        h4::words( c, _large, _r->title_, _r->head, true, INK, PALE );
        if ( _r->okay )
            put( c, all_, *_r->okay, _r->ok.x0 - _r->okay->ref.x0, _r->ok.y0 - _r->okay->ref.y0 );
        for ( int i = 0; i < _seen && _first + i < _many; ++i )
            row( c, i );
        if ( _kind == HEROES_ && _many ) {
            const auto upon = [&]( const int k ) {
                if ( _r->layer[k] )
                    put( c, all_, *_r->layer[k], _dx, _dy );
            };
            upon( SIDE_BACK );
            for ( int i = 0; i < PRIMARY; ++i )
                for ( int k = 0; k < COLUMNS; ++k )
                    for ( const Part * const p : _r->skills[i][k] )
                        if ( p )
                            put( c, all_, *p, _r->skill[i][k].x0, _r->skill[i][k].y0 );
            upon( SIDE_FRAME );
            for ( int i = 0; i < 6; ++i )
                upon( SIGNS + i );
            for ( int i = 0; i < 2; ++i )
                if ( _r->sign[i] )
                    put( c, all_, *_r->sign[i], _r->at[SIGN_AT + i].x0, _r->at[SIGN_AT + i].y0 );
            for ( int i = 0; i < NUMBERS; ++i ) {
                const Box & b = _r->number[i];
                h4::words( c, _small.width( _r->number_[i] ) <= b.x1 - b.x0 ? _small : _tiny, b, _r->number_[i], true, INK, PALE );
            }
            for ( int i = 0; i < 2; ++i )
                if ( _r->button[i] && ( !i || _world->reads( static_cast<int>( _r->row[_on].of ) ) ) )
                    put( c, all_, *_r->button[i], _dx, _dy );
        }
        if ( _many > _seen && _r->bar[0] && _r->bar[0]->data ) {
            const Box & t = _r->track;
            const auto at = [&]( const Part * const p, const int y, const Box & clip ) {
                if ( p && p->data )
                    put( c, clip.cut( all_ ), *p, t.x0, y - p->ref.y0 );
            };
            const Box between{ t.x0, t.y0 + to( 50 ), t.x1, t.y1 - to( 56 ) };
            for ( int y = between.y0; y < between.y1; y += std::max( 1, _r->bar[0]->ref.y1 - _r->bar[0]->ref.y0 ) )
                at( _r->bar[0], y, between );
            at( _r->bar[1], t.y0, t );
            at( _r->bar[2], between.y1, { t.x0, between.y1, t.x1, SHOW_H } );
            if ( const Part * const p = _r->bar[3]; p && p->data )
                at( p, between.y0 + ( between.y1 - between.y0 - ( p->ref.y1 - p->ref.y0 ) ) * _first / ( _many - _seen ), between );
        }
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    void Realm::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Realm::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    /* ---- for tests ---- */
    int Realm::spots() const
    {
        return 4 + 2 + MATERIALS + 2 * ROWS + 1;
    }
    Box Realm::spot( int i ) const
    {
        if ( i < 4 )
            return !i ? _r->ok : _kind == LOG ? Box{} : _r->tab[i - 1];
        if ( ( i -= 4 ) < 2 )
            return _kind == HEROES_ && _many ? _r->press[i] : Box{};
        if ( ( i -= 2 ) < MATERIALS )
            return _kind == LOG ? Box{} : _r->money[i];
        if ( ( i -= MATERIALS ) < ROWS )
            return i < _seen && _first + i < _many ? faceAt( i ) : Box{};
        if ( ( i -= ROWS ) < ROWS )
            return i < _seen && _first + i < _many && ( _kind == LAND || _kind == ARMIES ) ? ringsAt( i, 0 ) : Box{};
        return _many > _seen ? _r->track : Box{};
    }
    const char * Realm::wrong() const
    {
        if ( !_ok )
            return lastError ? lastError : "its pictures";
        if ( !_r->head[0] || strchr( _r->head, '%' ) || strchr( _r->say.text, '%' ) )
            return "the words of a window";
        for ( int i = 0; i < _seen && _first + i < _many; ++i ) {
            const Line & l = _r->line[i];
            if ( _kind != ARMIES && !l.text[0] )
                return "the words of a row";
            if ( _kind != LOG && ( !l.face[0] || !l.face[0]->data ) )
                return "the picture of a row";
            for ( int k = 0; k < STACKS && ( _kind == LAND || _kind == ARMIES ); ++k )
                if ( ( ( *_r->row[_first + i].with )[k].what != NONE ) != ( l.ring[0][k] && l.ring[0][k]->data ) )
                    return "a face";
        }
        for ( const Part * const p : _r->layer )
            if ( p && !p->data )
                return "a layer";
        for ( const Part * const p : _r->sign )
            if ( _kind == HEROES_ && _many && ( !p || !p->data ) )
                return "luck or morale";
        return nullptr;
    }
}
