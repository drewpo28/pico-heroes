/*
 * pico-heroes - see muster.h. The game's own window of 800 x 600, 4/5 as large. The two rows are those of World::PAIR, so that groups go from one to the
 * other as they do in a town.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "muster.h"
#include "hint.h"
#include "sheet.h"
#include "table.h"
#include "window.h"

#include <cstdio>
#include <new>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const WHOLE = "layers.dialog.army.layout", *const RINGS = "layers.icons.creature_rings", *const FACES = "layers.icons.creatures.52", *const LARGE = "layers.icons.creatures.82", *const MOODS = "layers.icons.morale.34",
                          *const GIFTS = "layers.icons.skills.creature.52", *const OK = "layers.button.ok", *const HALF = "layers.button.split_single", *const OUT = "layers.button.dismiss", *const HALVES = "layers.button.split", *const ALL_UP = "layers.button.move_up", *const ALL_DOWN = "layers.button.move_down", *const VIALS = "layers.button.hide_potion", *const SCROLL = "layers.control.vertical_scroll",
                          *const HOOPS = "layers.control.army_rings", *const DOLL = "layers.dialog.army.%s_%s_%s", *const MODEL = "layers.control.creature_model.%s";
        const char * const THINGS[4] = { "layers.icons.artifacts.item", "layers.icons.artifacts.armor", "layers.icons.artifacts.weapon", "layers.icons.artifacts.special" };
        const char * const NUMBER[] = { "Damage_Text", "Melee_Attack_Text", "Melee_Defense_Text", "Hit_Points_Text", "Morale_Text", "Speed_Text", "Move_Text", "Ranged_Attack_Text", "Ranged_Defense_Text", "Shots_Text", "Spell_Points_Text", "Luck_Text", "Experience_Text" };
        enum { DAMAGE_, STRIKES, STANDS_, HEALTH_, MORALE_, SPEED_, MOVES, SHOTS_HIT, SHOTS_STAND, SHOTS, POINTS_, LUCK_, LEARNT };
        const char * const STILL[] = { "Background", "Double_Ring_Background", "Damage", "Melee_Attack", "Melee_Defense", "Hit Points", "Speed", "Move", "Ranged_Attack", "Ranged_Defense", "Shots", "Spell_Points", "Experience", "Portrait_Border" }, *const ALONE = "Single_Ring_Background";
        /* as Worn has them */
        const char * const SLOT[WORN] = { "Bow", "Feet", "Head", "Left Ring", "Right Ring", "Misc_1", "Misc_2", "Misc_3", "Misc_4", "Neck", "Left Hand", "shoulders", "torso", "Right Hand" };
        constexpr int RING_X = 153, RING_Y = 449, RING_BY = 58, LINE_BY = 65, ALONE_BY = 31 /* one row stands between the two */, HOOP_BY = 78;
        constexpr uint16_t PALE = GLINT, WHITE = 0xFFFF;
        constexpr int to( const int v )
        {
            return v * 4 / 5;
        }
        Box to( const Box & b )
        {
            return { to( b.x0 ), to( b.y0 ), to( b.x1 ), to( b.y1 ) };
        }
    }

    bool Muster::prepare( Pack & p )
    {
        const char * const names[] = { WHOLE, RINGS, FACES, LARGE, MOODS, GIFTS, OK, HALF, HALVES, ALL_UP, ALL_DOWN, VIALS, OUT, SCROLL, HOOPS, THINGS[0], THINGS[1], THINGS[2], THINGS[3] };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const s : SCHOOL )
            for ( const char * const m : { "magic", "might" } )
                for ( const char * const w : { "female", "male" } ) {
                    if ( s == SCHOOL[TOWNS - 1] && m[1] == 'a' )
                        continue;
                    char name[56];
                    snprintf( name, sizeof name, DOLL, s, m, w );
                    const char * const one = name;
                    ok = groups( p, &one, 1 ) && ok;
                }
        return ok;
    }

    /* ---- its parts ---- */
    const Part * Muster::part( const char * const group, const uint32_t name, const int num )
    {
        const uint32_t id = hashed( group ) * 31 + name + static_cast<uint32_t>( num );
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
        Head * const h = num ? _pack->group( group, num, GROUND_DEN ) : _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[i], h, name ) && _ok;
        bigFree( h );
        _r->id[i] = id;
        h3::alive();
        return &_r->part[i];
    }
    const Part * Muster::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    const Part * Muster::faceOf( const int hero, const int size )
    {
        char name[48];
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

    /* ---- it opens ---- */
    bool Muster::open( Pack & p, World & w, const int army, const int other, const int slot, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _ok = true;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->deal ) Deal;
        new ( &_r->figures ) Figures{};
        new ( &_r->notice ) Notice;
        _ok = _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" ) && _tiny.open( p.store(), "font.prose_antique.12" ) && _fine.open( p.store(), "font.prose_antique.10" );
        for ( const char * const & s : STILL )
            _r->still[&s - STILL] = part( WHOLE, s );
        static const char * const NAME[] = { "Left", "Middle", "Right" };
        for ( int row = 0; row < 2; ++row )
            for ( int i = 0; i < 3; ++i ) {
                char is[28];
                snprintf( is, sizeof is, "%s%s", row ? "Bottom" : NAME[i], !row || i == 1 ? "" : i ? "_Right" : "_Left" );
                _r->ring[row][i] = part( RINGS, is );
                snprintf( is + strlen( is ), sizeof is - strlen( is ), "_Highlight" );
                _r->lit[row][i] = part( RINGS, is );
            }
        _r->alone = part( WHOLE, ALONE );
        _r->hoop[0] = part( HOOPS, "Army_Frame" );
        _r->hoop[1] = part( HOOPS, "Army_Frame_Highlight" );
        static const char * const FORM[FORMS] = { "loose", "tight", "square" };
        for ( int i = 0; i < FORMS; ++i ) {
            char is[20];
            snprintf( is, sizeof is, "%s_Released", FORM[i] );
            _r->shown[B_LOOSE + i] = part( WHOLE, is );
            snprintf( is, sizeof is, "%s_Pressed", FORM[i] );
            _r->pressed[i] = part( WHOLE, is );
        }
        _r->shown[B_OK] = part( OK, "Released" );
        _r->shown[B_BOOK] = part( WHOLE, "SpellBook_Released" );
        _r->shown[B_TO_DOWN] = part( ALL_DOWN, "Released" );
        _r->shown[B_TO_UP] = part( ALL_UP, "Released" );
        _r->shown[B_VIALS] = part( VIALS, "Show_Potions_Released" );
        _r->vials = part( VIALS, "Hide_Potions_Released" );
        _r->halves[0] = part( HALVES, "Released" );
        _r->halves[1] = part( HALVES, "Pressed" );
        _r->ground[0] = part( WHOLE, "Creature_Background" );
        _r->ground[1] = part( WHOLE, "Hero_Background" );
        _r->inset = part( RINGS, "inset" );
        _r->shown[B_HALF] = part( HALF, "Released" );
        _r->pressed[FORMS] = part( HALF, "Pressed" );
        _r->shown[B_DISMISS] = part( OUT, "Released" );
        _r->shown[B_UP] = part( WHOLE, "Army_Up_Released" );
        _r->shown[B_DOWN] = part( WHOLE, "Army_Down_Released" );
        _r->shown[B_LESS] = part( SCROLL, "Up_Released" );
        _r->shown[B_MORE] = part( SCROLL, "Down_Released" );
        Head * const h = _ok ? p.group( WHOLE, 4, 5 ) : nullptr;
        const auto find = [&]( const char * const layer ) {
            const Ref * r = nullptr;
            for ( int i = 0; h && !r && i < h->refs; ++i )
                r = h->ref()[i].name == hashed( layer ) ? h->ref() + i : nullptr;
            _ok = _ok && r;
            return r ? r->box() : Box{};
        };
        const auto stands = [&]( const Button b, const Box & at ) {
            const Ref & r = _r->shown[b]->ref;
            _r->button[b] = Box{ 0, 0, r.x1 - r.x0, r.y1 - r.y0 }.moved( at.x0, at.y0 );
        };
        if ( _ok ) {
            for ( const Button b : { B_BOOK, B_LOOSE, B_TIGHT, B_SQUARE, B_UP, B_DOWN } )
                stands( b, _r->shown[b]->ref.box() );
            stands( B_OK, find( "ok_button" ) );
            stands( B_HALF, find( "Single_Split_Button" ) );
            stands( B_DISMISS, find( "dismiss" ) );
            stands( B_TO_DOWN, find( "Move_Army_Down" ) );
            stands( B_TO_UP, find( "Move_Army_Up" ) );
            stands( B_VIALS, find( "Hide_Potions_Button" ) );
            _r->both = Box{ 0, 0, _r->halves[0]->ref.x1 - _r->halves[0]->ref.x0, _r->halves[0]->ref.y1 - _r->halves[0]->ref.y0 }.moved( find( "split_button" ).x0, find( "split_button" ).y0 );
            stands( B_LESS, to( Box{ 568, 168, 600, 220 } ) );
            stands( B_MORE, to( Box{ 568, 372, 600, 430 } ) );
            for ( int i = 0; i < NUMBERS; ++i )
                _r->number[i] = find( NUMBER[i] );
            _r->name = find( "name_text" );
            _r->level = find( "class_text" );
            _r->text = find( "creature_text" );
            _r->creature = find( "creature_box" );
            _r->face_ = find( "creature_portrait" );
            _r->doll = find( "hero_inventory" );
            _r->icon[0] = find( "Morale" );
            _r->icon[1] = find( "Luck" );
            _r->list = find( "Army_list" );
            char is[24];
            for ( int i = 0; i < IN_ROW; ++i ) {
                snprintf( is, sizeof is, "skill_%d", i + 1 );
                _r->gift[i] = find( is );
                for ( int k = 0; k < SKILLED; ++k ) {
                    snprintf( is, sizeof is, "skill_row_%d", k + 1 );
                    _r->skill[k][i] = k ? Box{ _r->gift[i].x0, find( is ).y0, _r->gift[i].x1, find( is ).y0 + to( 52 ) } : _r->gift[i];
                }
            }
            for ( int i = 0; i < SACKS; ++i ) {
                snprintf( is, sizeof is, "backpack %d slot", i + 1 );
                _r->sack[i] = find( is );
            }
        }
        bigFree( h );
        while ( _kept < PARTS && _r->id[_kept] )
            ++_kept;
        if ( _ok ) {
            w.couple( army, other );
            for ( int i = STACKS; i--; )
                _on = w.stackOf( World::PAIR, 0, i ).what != NONE ? i : _on;
            if ( slot >= 0 && slot < STACKS && w.stackOf( World::PAIR, 0, slot ).what != NONE )
                _on = slot;
            else
                for ( int i = STACKS; i--; ) /* a hero first */
                    if ( const Stack s = w.stackOf( World::PAIR, 0, i ); s.what != NONE && s.what & HERO )
                        _on = i;
            compose();
        }
        if ( _ok )
            return true;
        const char * const why = lastError;
        close();
        lastError = why;
        return false;
    }
    void Muster::close()
    {
        if ( !_r )
            return;
        _r->deal.close();
        _r->notice.close();
        _r->figures.close();
        if ( _world->paired( 0 ) >= 0 )
            _world->uncouple();
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
        _small.close();
        _tiny.close();
        _fine.close();
        _on = _hand = -1;
        _from = _first = _many = _kept = 0;
        _half = _drags = _asks = false;
    }

    /* ---- what is seen of the one who is chosen ---- */
    void Muster::compose()
    {
        World & w = *_world;
        int used = _kept;
        while ( used < PARTS && _r->id[used] )
            ++used;
        if ( used > PARTS - 95 ) /* the pictures of what was looked at before give way */
            for ( int i = _kept; i < PARTS; ++i ) {
                bigFree( _r->part[i].data );
                _r->part[i] = {};
                _r->id[i] = 0;
            }
        if ( chosen().what == NONE )
            for ( int i = _on = 2 * STACKS; i--; )
                _on = w.stackOf( World::PAIR, i / STACKS, i % STACKS ).what != NONE ? i : _on;
        const Stack s = chosen();
        const int row = _on / STACKS, army = w.paired( row );
        const bool hero = s.what & HERO;
        const int who = s.what & ~HERO;
        for ( int r = 0; r < 2; ++r )
            for ( int i = 0; i < STACKS; ++i ) {
                const Stack k = w.stackOf( World::PAIR, r, i );
                _r->face[r][i] = k.what == NONE ? nullptr : k.what & HERO ? faceOf( k.what & ~HERO, 52 ) : part( FACES, w.creature( k.what ).word );
            }
        _r->large = hero ? faceOf( who, 82 ) : part( LARGE, w.creature( who ).word );
        _r->back = part( WHOLE, hero ? "Skill_Frame" : "Abilities_Frame" );
        for ( auto & a : _r->skills )
            for ( auto & b : a )
                b[0] = b[1] = nullptr;
        for ( const Part *& p : _r->gifts )
            p = nullptr;
        for ( const Part *& p : _r->wear )
            p = nullptr;
        for ( const Part *& p : _r->thing )
            p = nullptr;
        for ( auto & n : _r->number_ )
            n[0] = 0;
        std::fill_n( _r->has, SACKS, NONE );
        std::fill_n( _r->wears, int( WORN ), NONE );
        _r->body = _r->mark = nullptr;
        _r->can[0] = 0;
        char name[56];
        if ( hero ) {
            const Hero & h = w.hero( who );
            char key[24], word[32], level[8];
            snprintf( _r->name_, sizeof _r->name_, "%s", h.name );
            snprintf( key, sizeof key, "%s", CLASS[std::min<int>( h.trade, CLASSES - 1 )] );
            if ( !w.phrase( key, word, sizeof word ) )
                snprintf( word, sizeof word, "%s", key );
            w.phrase( "class_level.dialog", _r->level_, sizeof _r->level_ );
            snprintf( level, sizeof level, "%d", w.deeds( who ).level );
            replaced( _r->level_, sizeof _r->level_, "%level", level );
            const size_t n = strlen( _r->level_ );
            snprintf( _r->level_ + n, sizeof _r->level_ - n, " %s", word );
            int at = 0;
            for ( int f = 0; f < FAMILIES && at < SKILLED; ++f ) {
                if ( !h.skill[f] )
                    continue;
                snprintf( name, sizeof name, "layers.icons.skills.%s.52", FAMILY[f] );
                for ( int k = 0, i = 0; k < SKILLS && i < IN_ROW; ++k )
                    if ( familyOf( k ) == f ) {
                        if ( const int well = h.skill[k] ) {
                            _r->skills[at][i][0] = part( name, WORD[k] );
                            _r->skills[at][i][1] = well > 1 ? part( name, WELL[well - 2] ) : nullptr;
                            _r->skillOf[at][i] = static_cast<uint8_t>( k );
                        }
                        ++i;
                    }
                ++at;
            }
            snprintf( name, sizeof name, DOLL, SCHOOL[w.schoolOf( who ) % TOWNS], w.casts( who ) && w.schoolOf( who ) < TOWNS - 1 ? "magic" : "might", h.man ? "male" : "female" );
            _r->body = part( name, "Background" );
            _r->mark = part( name, "Artifact_highlight" );
            for ( int i = 0; i < WORN; ++i ) {
                const Part * const p = part( name, SLOT[i] );
                _r->worn[i] = p ? p->ref.box().moved( _r->doll.x0, _r->doll.y0 ) : Box{};
                _r->headAt = i == ON_HEAD && p ? p->ref.box() : _r->headAt;
            }
        }
        else {
            const Creature & c = w.creature( who );
            char many[16];
            shorten( s.many, _small, 60, many, sizeof many );
            snprintf( _r->name_, sizeof _r->name_, "%s %s", many, s.many == 1 ? c.one : c.name );
            _r->level_[0] = 0;
            snprintf( name, sizeof name, MODEL, SCHOOL[c.alignment % TOWNS] );
            _r->body = part( name, hashed( c.alignment == 1 ? "Layer 1" : "background" ) /* so the order's file has it */, groundNum( _r->creature ) );
            w.called( name, sizeof name, s.what );
            _r->figures.set( 0, name, _r->creature );
            for ( int i = giftsOf( c, _r->giftOf, IN_ROW ); i--; )
                _r->gifts[i] = part( GIFTS, _r->giftOf[i] );
            Table list( _pack->store(), "table.creatures" );
            while ( list.row() )
                if ( list.cell( 0 ).is( c.word ) && list.number( 5 ) )
                    copy( _r->can, sizeof _r->can, list.longer );
        }
        for ( char * t : { _r->level_, _r->name_ } )
            for ( char * c = t; *c; ++c ) /* each word begins with a large letter */
                if ( *c >= 'a' && *c <= 'z' && ( c == t || c[-1] == ' ' ) )
                    *c = static_cast<char>( *c - 32 );
        /* what is worn, and what the army carries */
        const auto looks = [&]( const Gift & g ) {
            Say::Set set;
            uint32_t layer;
            w.looks( g.relic, set, layer );
            if ( set >= Say::SPELL && set < Say::SKILL ) {
                snprintf( name, sizeof name, "layers.icons.spells.%s.52", SCHOOL[set - Say::SPELL] );
                return part( name, layer );
            }
            return part( THINGS[set == Say::SPECIAL ? 3 : set - Say::ITEM], layer );
        };
        _many = 0;
        for ( uint32_t k = 0; k < ( _last ? 2 : 1 ) * w.relics(); ++k ) { /* the potions may stand last */
            const uint32_t i = k % w.relics();
            const Gift & g = w.gift( i );
            if ( _last && w.bottled( g.relic ) != ( k >= w.relics() ) )
                continue;
            if ( g.at != SACK && hero && g.of == ( OF_HERO | who ) ) {
                _r->wears[g.at] = static_cast<uint16_t>( i );
                _r->wear[g.at] = looks( g );
            }
            else if ( g.at == SACK && w.carries( static_cast<uint16_t>( army ), w.army( army ).stack, g ) ) {
                if ( _many >= _from && _many < _from + SACKS ) {
                    _r->has[_many - _from] = static_cast<uint16_t>( i );
                    _r->thing[_many - _from] = looks( g );
                }
                ++_many;
            }
        }
        if ( _from && _from >= _many ) {
            _from = std::max( 0, ( _many - 1 ) / 2 * 2 - SACKS + 2 );
            return compose();
        }
        /* the numbers */
        if ( Battle * const b = static_cast<Battle *>( bigAlloc( sizeof( Battle ) ) ) ) {
            new ( b ) Battle;
            Battle::Side side = {};
            memcpy( side.stack, w.army( army ).stack, sizeof side.stack );
            side.luck = w.march( army ).luck;
            side.morale = w.march( army ).morale;
            _ok = b->review( w, side, w.army( army ).boat != 255, _r->sum ) && _ok;
            b->~Battle();
            bigFree( b );
        }
        const Battle::Sum & k = _r->sum[_on % STACKS];
        const auto tell = [&]( const int i, const char * const f, const auto... v ) { snprintf( _r->number_[i], sizeof _r->number_[i], f, v... ); };
        tell( DAMAGE_, "%d-%d", static_cast<int>( k.least ), static_cast<int>( k.most ) );
        tell( STRIKES, "%d", k.attack[0] );
        tell( STANDS_, "%d", k.defence[0] );
        tell( SHOTS_STAND, "%d", k.defence[1] );
        k.hurt ? tell( HEALTH_, "%d\n(%d)", static_cast<int>( k.health - k.hurt ), static_cast<int>( k.health ) ) : tell( HEALTH_, "%d", static_cast<int>( k.health ) );
        if ( k.shots >= 0 ) {
            tell( SHOTS_HIT, "%d", k.attack[1] );
            k.shots ? tell( SHOTS, "%d", k.shots ) : tell( SHOTS, "%s", "Inf" );
        }
        else
            for ( const int i : { SHOTS_HIT, SHOTS } )
                w.phrase( "not_applicable.dialog", _r->number_[i], sizeof _r->number_[i] );
        tell( SPEED_, "%d", k.speed );
        tell( MOVES, "%d\n(%d)", static_cast<int>( w.army( army ).left / 100 ), w.mostOf( w.army( army ), w.army( army ).boat != 255 ) / 100 );
        hero ? tell( POINTS_, "%d\n(%d)", k.points, w.mostPoints( who ) ) : tell( POINTS_, "%d", k.points );
        tell( LUCK_, k.luck > 0 ? "+%d" : "%d", k.luck );
        tell( MORALE_, k.morale > 0 ? "+%d" : "%d", k.morale );
        if ( hero )
            shorten( static_cast<int32_t>( w.deeds( who ).experience ), _small, _r->number[LEARNT].x1 - _r->number[LEARNT].x0, _r->number_[LEARNT], sizeof _r->number_[LEARNT] );
        for ( int i = 0; i < 2; ++i ) {
            snprintf( name, sizeof name, "%d %s", i ? k.luck : k.morale, i ? "luck" : "morale" );
            _r->sign[i] = part( MOODS, name );
        }
        /* the armies of the list: who leads them */
        int n = 0;
        std::fill_n( _r->army, LISTED, NONE );
        for ( int i = 0; i < w.armies(); ++i ) {
            const Army & a = w.army( i );
            if ( !a.there || a.owner != w.me || a.empty() )
                continue;
            if ( n >= _first && n < _first + LISTED ) {
                const Stack l = a.stack[std::max( 0, w.leaderOf( a ) )];
                _r->army[n - _first] = static_cast<uint16_t>( i );
                _r->head[n - _first] = l.what == NONE ? nullptr : l.what & HERO ? faceOf( l.what & ~HERO, 52 ) : part( FACES, w.creature( l.what ).word );
            }
            ++n;
        }
        _armies = n;
    }
    void Muster::renew()
    {
        _hand = -1;
        compose();
        all();
    }

    /* ---- what is done ---- */
    Box Muster::seat( const int row, const int i ) const
    {
        const int x = RING_X + 12 + i * RING_BY, y = RING_Y + 10 + row * LINE_BY + ( _world->paired( 1 ) < 0 ? ALONE_BY : 0 );
        return to( Box{ x, y, x + RING_BY, y + LINE_BY - 3 } );
    }
    int Muster::seatAt( const int x, const int y ) const
    {
        for ( int i = 0; i < 2 * STACKS; ++i )
            if ( in( seat( i / STACKS, i % STACKS ), x, y ) && ( i < STACKS || _world->paired( 1 ) >= 0 ) )
                return i;
        return -1;
    }
    bool Muster::teaches( const int creature ) const
    {
        uint8_t can[26] = {};
        return Battle::taught( *_world, creature, can );
    }
    bool Muster::has( const int b ) const
    {
        const Stack s = chosen();
        switch ( b ) {
        case B_BOOK:
            return s.what != NONE && ( s.what & HERO || teaches( s.what ) );
        case B_HALF:
        case B_TO_UP:
        case B_TO_DOWN:
            return b == B_HALF || _world->paired( 1 ) >= 0;
        case B_DISMISS:
            return _on < STACKS && s.what != NONE && !( s.what & HERO );
        case B_LESS:
            return _from > 0;
        case B_MORE:
            return _from + SACKS < _many;
        case B_UP:
            return _first > 0;
        case B_DOWN:
            return _first + LISTED < _armies;
        default:
            return true;
        }
    }
    int Muster::button( const int x, const int y ) const
    {
        for ( int b = 1; b < BUTTONS; ++b )
            if ( has( b ) && in( b == B_HALF && _world->paired( 1 ) >= 0 ? _r->both : _r->button[b], x, y ) )
                return b;
        return B_NO;
    }
    void Muster::open( const Say::Kind kind )
    {
        Say & s = _r->say;
        s.kind = kind;
        s.x = SHOW_W / 2;
        s.y = 300;
        if ( _r->notice.open( *_pack, _small, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    void Muster::tells( const int gift )
    {
        memset( static_cast<void *>( &_r->say ), 0, sizeof( Say ) );
        _world->describe( _world->gift( static_cast<uint32_t>( gift ) ).relic, _r->say );
        _asks = false;
        open( Say::TELLS );
    }
    void Muster::goes( const int from, const int to_, const bool half )
    {
        const Stack s = _world->stackOf( World::PAIR, from / STACKS, from % STACKS );
        if ( const Stack l = _world->lags( from / STACKS, from % STACKS, to_ / STACKS, to_ % STACKS ); l.what != NONE ) {
            memset( static_cast<void *>( &_r->say ), 0, sizeof( Say ) );
            char name[64];
            if ( l.what & HERO )
                snprintf( name, sizeof name, "%s", _world->hero( l.what & ~HERO ).name );
            else
                snprintf( name, sizeof name, "The %s", l.many == 1 ? _world->creature( l.what ).one : _world->creature( l.what ).name );
            _world->phrase( l.many == 1 ? "needs_movement.does.dialog" : "needs_movement.do.dialog", _r->say.text, sizeof _r->say.text );
            replaced( _r->say.text, sizeof _r->say.text, l.many == 1 ? "%The_creature" : "%The_creatures", name );
            _asks = false;
            return open( Say::TELLS );
        }
        if ( half && s.many > 1 && !( s.what & HERO ) ) {
            _half = false;
            paint( _world->paired( 1 ) >= 0 ? _r->both : _r->button[B_HALF] );
            if ( _world->mayMove( World::PAIR, from / STACKS, from % STACKS, to_ / STACKS, to_ % STACKS, 1 ) && _r->deal.open( *_pack, *_world, World::PAIR, Deal::SPLIT, ( from / STACKS ) << 9 | ( from % STACKS ) << 6 | ( to_ / STACKS ) << 3 | to_ % STACKS ) )
                paint( _r->deal.box() );
            return;
        }
        if ( _world->move( World::PAIR, from / STACKS, from % STACKS, to_ / STACKS, to_ % STACKS ) )
            _on = to_;
        renew();
    }
    void Muster::takes( const int gift )
    {
        _hand = gift;
        paint( { to( 264 ), to( 140 ), SHOW_W, to( 470 ) } );
    }
    /* where it fits: on a free place, or for what is there */
    void Muster::puts( const uint32_t gift, const int hero )
    {
        World & w = *_world;
        uint8_t first, last;
        const uint16_t of = static_cast<uint16_t>( OF_HERO | hero );
        const int relic = w.gift( gift ).relic;
        if ( !w.places( relic, first, last ) )
            return void( w.puts( gift, of, SACK ) );
        for ( int at = first; at <= last; ++at )
            if ( w.puts( gift, of, static_cast<uint8_t>( at ) ) )
                return;
        const auto off = [&]( const int at ) {
            if ( const Gift * const g = w.wornAt( hero, at ) )
                w.puts( static_cast<uint32_t>( g - &w.gift( 0 ) ), of, SACK );
        };
        off( first );
        if ( w.twoHanded( relic ) )
            off( ON_LEFT );
        if ( first == ON_LEFT )
            if ( const Gift * const g = w.wornAt( hero, ON_RIGHT ); g && w.twoHanded( g->relic ) )
                off( ON_RIGHT );
        if ( !w.puts( gift, of, first ) )
            w.puts( gift, of, SACK );
    }
    /* what is in the hand goes there; false: nothing is there */
    bool Muster::drops( const int x, const int y )
    {
        World & w = *_world;
        const uint32_t gift = static_cast<uint32_t>( _hand );
        const int who = whom(), at = seatAt( x, y ), army = w.paired( _on / STACKS );
        if ( at >= 0 ) {
            const Stack s = w.stackOf( World::PAIR, at / STACKS, at % STACKS );
            if ( s.what == NONE )
                return false;
            if ( s.what & HERO && !w.deeds( s.what & ~HERO ).dead )
                puts( gift, s.what & ~HERO );
            else
                w.puts( gift, static_cast<uint16_t>( w.paired( at / STACKS ) ), SACK );
            return true;
        }
        for ( int i = 0; who >= 0 && i < WORN; ++i )
            if ( in( _r->worn[i], x, y ) ) {
                if ( _r->wears[i] == _hand ) /* once more on it: off */
                    w.puts( gift, static_cast<uint16_t>( OF_HERO | who ), SACK );
                else if ( !w.deeds( who ).dead && ( _r->wears[i] != NONE || !w.puts( gift, static_cast<uint16_t>( OF_HERO | who ), static_cast<uint8_t>( i ) ) ) )
                    puts( gift, who );
                return true;
            }
        for ( int i = 0; i < SACKS; ++i )
            if ( in( _r->sack[i], x, y ) ) {
                if ( _r->has[i] == _hand && who >= 0 && !w.deeds( who ).dead ) /* once more on it: the hero puts it on */
                    puts( gift, who );
                else if ( _r->has[i] != _hand )
                    w.puts( gift, who >= 0 ? static_cast<uint16_t>( OF_HERO | who ) : static_cast<uint16_t>( army ), SACK );
                return true;
            }
        if ( who >= 0 && in( _r->doll, x, y ) ) {
            if ( !w.deeds( who ).dead )
                puts( gift, who );
            return true;
        }
        return false;
    }

    Muster::Did Muster::after( const int choice )
    {
        if ( choice < 0 )
            return STAYS;
        const Box b = _r->notice.box();
        const bool asked = _asks;
        _r->notice.close();
        _asks = false;
        if ( asked && choice ) {
            _world->dismiss( _on % STACKS );
            _on = -1;
            renew();
        }
        else
            paint( b );
        return STAYS;
    }
    void Muster::after( const Deal::Answer a, const Box & b )
    {
        if ( a == Deal::STAYS ) {
            if ( !b.empty() )
                paint( b );
            return;
        }
        _r->deal.close();
        renew();
    }

    Muster::Did Muster::click( const int x, const int y, const bool half )
    {
        Box b;
        _drags = false;
        if ( _r->notice.is() ) {
            const int choice = _r->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            return after( choice );
        }
        if ( _r->deal.is() ) {
            const Deal::Answer a = _r->deal.click( x, y, b );
            after( a, b );
            return STAYS;
        }
        if ( _hand >= 0 ) {
            drops( x, y );
            renew();
            return STAYS;
        }
        World & w = *_world;
        const int army = w.paired( _on / STACKS );
        switch ( const int is = button( x, y ) ) {
        case B_OK:
            return CLOSES;
        case B_BOOK:
            return whom() < 0 || _world->reads( whom() ) ? READS : STAYS;
        case B_VIALS:
            _last = !_last;
            _from = 0;
            renew();
            return STAYS;
        case B_LOOSE:
        case B_TIGHT:
        case B_SQUARE:
            w.forms( army, is - B_LOOSE );
            all();
            return STAYS;
        case B_HALF:
            _half = !_half;
            paint( _world->paired( 1 ) >= 0 ? _r->both : _r->button[B_HALF] );
            return STAYS;
        case B_TO_UP:
        case B_TO_DOWN:
            w.moveAll( World::PAIR, is == B_TO_DOWN );
            renew();
            return STAYS;
        case B_DISMISS:
            memset( static_cast<void *>( &_r->say ), 0, sizeof( Say ) );
            w.phrase( "dismiss_creature.misc", _r->say.text, sizeof _r->say.text );
            snprintf( _r->say.title, sizeof _r->say.title, "%s", _r->name_ );
            _asks = true;
            open( Say::ASKS );
            return STAYS;
        case B_LESS:
        case B_MORE:
            wheel( is == B_MORE ? 1 : -1 );
            return STAYS;
        case B_UP:
        case B_DOWN:
            _first += is == B_DOWN ? 1 : -1;
            renew();
            return STAYS;
        default:
            break;
        }
        for ( int i = 0; i < LISTED; ++i )
            if ( _r->army[i] != NONE && in( hoop( i ), x, y ) ) {
                const int now = _r->army[i];
                if ( now != w.paired( 0 ) && now != w.paired( 1 ) ) {
                    w.uncouple();
                    w.couple( now );
                    _on = -1;
                    renew();
                }
                return STAYS;
            }
        _x = x;
        _y = y;
        if ( const int is = seatAt( x, y ); is >= 0 ) {
            const Stack s = w.stackOf( World::PAIR, is / STACKS, is % STACKS );
            const bool same = is != _on && s.what == chosen().what && !( s.what & HERO );
            if ( s.what == NONE || same || ( ( _half || half ) && is != _on ) )
                goes( _on, is, _half || half );
            else {
                _on = is;
                _from = 0;
                renew();
                _drags = true;
            }
            return STAYS;
        }
        for ( int i = 0; i < WORN + SACKS; ++i )
            if ( const uint16_t g = i < WORN ? _r->wears[i] : _r->has[i - WORN]; g != NONE && in( i < WORN ? _r->worn[i] : _r->sack[i - WORN], x, y ) ) {
                takes( g );
                _drags = true;
                break;
            }
        return STAYS;
    }
    void Muster::hold( const bool held, const int x, const int y )
    {
        Box b;
        if ( _r->deal.is() ) {
            if ( held && _r->deal.drag( x, y, b ) )
                paint( b );
            return;
        }
        if ( !_drags || held )
            return;
        _drags = false;
        if ( std::abs( x - _x ) + std::abs( y - _y ) < 8 ) /* it was a click */
            return;
        if ( _hand >= 0 ) {
            drops( x, y );
            renew();
        }
        else if ( const int is = seatAt( x, y ); is >= 0 && is != _on )
            goes( _on, is, _half );
    }
    void Muster::ask( const int x, const int y )
    {
        if ( _r->notice.is() )
            return void( after( 0 ) );
        if ( _r->deal.is() )
            return after( Deal::SHUT, {} );
        if ( _hand >= 0 )
            return renew();
        for ( int i = 0; i < WORN + SACKS; ++i )
            if ( const uint16_t g = i < WORN ? _r->wears[i] : _r->has[i - WORN]; g != NONE && in( i < WORN ? _r->worn[i] : _r->sack[i - WORN], x, y ) )
                return tells( g );
        for ( int k = 0; k < SKILLED; ++k )
            for ( int i = 0; i < IN_ROW; ++i )
                if ( _r->skills[k][i][0] && in( _r->skill[k][i], x, y ) ) {
                    memset( static_cast<void *>( &_r->say ), 0, sizeof( Say ) );
                    _world->tellSkill( whom(), _r->skillOf[k][i], _r->say );
                    _asks = false;
                    return open( Say::TELLS );
                }
    }
    void Muster::wheel( const int by )
    {
        const int now = std::clamp( _from + 2 * by, 0, std::max( 0, ( _many + 1 ) / 2 * 2 - SACKS ) );
        if ( now == _from || _r->notice.is() || _r->deal.is() )
            return;
        _from = now;
        renew();
    }
    Muster::Did Muster::key( const uint8_t k )
    {
        Box b;
        if ( _r->notice.is() ) {
            if ( k != '\n' && k != 27 )
                return STAYS;
            const int choice = _r->notice.key( k == '\n', b );
            if ( !b.empty() )
                paint( b );
            return after( choice );
        }
        if ( _r->deal.is() ) {
            if ( k != '\n' && k != 27 )
                return STAYS;
            const Deal::Answer a = _r->deal.key( k == '\n', b );
            after( a, b );
            return STAYS;
        }
        if ( k == 27 && _hand >= 0 ) {
            renew();
            return STAYS;
        }
        if ( k == '\n' || k == 27 )
            return CLOSES;
        for ( int i = _on + ( k == '<' ? -1 : 1 ); ( k == '<' || k == '>' ) && i >= 0 && i < 2 * STACKS; i += k == '<' ? -1 : 1 )
            if ( _world->stackOf( World::PAIR, i / STACKS, i % STACKS ).what != NONE ) {
                _on = i;
                _from = 0;
                renew();
                break;
            }
        return STAYS;
    }

    /* ---- the picture ---- */
    Box Muster::hoop( const int i ) const
    {
        return Box{ 0, 0, to( 89 ), to( 81 ) }.moved( _r->list.x0 - to( 4 ), _r->list.y0 + to( i * HOOP_BY ) );
    }
    void Muster::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        const World & w = *_world;
        const auto at = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, all_, *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        const auto own = [&]( const Part * const p ) {
            if ( p )
                put( c, all_, *p );
        };
        const auto middle = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, b.cut( all_ ), *p, ( b.x0 + b.x1 - p->ref.x0 - p->ref.x1 ) / 2, ( b.y0 + b.y1 - p->ref.y0 - p->ref.y1 ) / 2 );
        };
        const Stack s = chosen();
        const bool hero = s.what != NONE && s.what & HERO;
        for ( int i = 0; i < static_cast<int>( sizeof STILL / sizeof *STILL ); ++i ) {
            if ( i == static_cast<int>( sizeof STILL / sizeof *STILL ) - 1 ) /* under its frame */
                middle( _r->large, _r->face_ );
            own( i == 1 && w.paired( 1 ) < 0 ? _r->alone : _r->still[i] );
        }
        own( _r->ground[hero] );
        for ( const Part * const p : { _r->still[13], _r->still[1] } ) /* the ground lies over the edges of these */
            own( p == _r->still[1] && w.paired( 1 ) < 0 ? _r->alone : p );
        own( _r->back );
        if ( hero ) {
            if ( _r->body )
                put( c, all_, *_r->body, _r->doll.x0, _r->doll.y0 );
            for ( int i = 0; i < WORN; ++i )
                middle( _r->wear[i], _r->worn[i] );
            for ( int k = 0; k < SKILLED; ++k )
                for ( int i = 0; i < IN_ROW; ++i )
                    for ( const Part * const p : _r->skills[k][i] )
                        if ( p )
                            put( c, all_, *p, _r->skill[k][i].x0, _r->skill[k][i].y0 );
        }
        else {
            middle( _r->body, _r->creature );
            if ( _r->figures.is( 0 ) )
                _r->figures.draw( c, 0 );
            else
                middle( _r->large, _r->creature );
            for ( int i = 0; i < IN_ROW; ++i )
                if ( _r->gifts[i] )
                    put( c, all_, *_r->gifts[i], _r->gift[i].x0, _r->gift[i].y0 );
        }
        for ( int i = 0; i < SACKS; ++i )
            middle( _r->thing[i], _r->sack[i] );
        if ( _hand >= 0 && _r->mark ) /* what is in the hand; the picture stands about the head */
            for ( int i = 0; i < WORN + SACKS; ++i )
                if ( ( i < WORN ? _r->wears[i] : _r->has[i - WORN] ) == _hand ) {
                    const Box & b = i < WORN ? _r->worn[i] : _r->sack[i - WORN];
                    put( c, all_, *_r->mark, b.x0 - _r->headAt.x0, b.y0 - _r->headAt.y0 );
                }
        /* the two rows */
        const int down = w.paired( 1 ) < 0 ? ALONE_BY : 0;
        for ( int k = 0; k < 2 * STACKS; ++k ) {
            const int row = k / STACKS, i = k % STACKS;
            if ( row && w.paired( 1 ) < 0 )
                break;
            const int x = to( RING_X + i * RING_BY ), y = to( RING_Y + row * LINE_BY + down );
            if ( _r->face[row][i] )
                put( c, all_, *_r->face[row][i], x + to( 15 ), y + to( 15 ) );
            const Part * const ring = k == _on ? _r->lit[row][!i ? 0 : i < STACKS - 1 ? 1 : 2] : _r->ring[row][!i ? 0 : i < STACKS - 1 ? 1 : 2];
            put( c, all_, *ring, x, y );
        }
        for ( int k = 0; k < 2 * STACKS; ++k ) /* the numbers over all rings */
            if ( const Stack is = w.stackOf( World::PAIR, k / STACKS, k % STACKS ); is.what != NONE ) {
                char n[8];
                shorten( is.many, _tiny, NUMBER_W, n, sizeof n );
                const int x = to( RING_X + k % STACKS * RING_BY ), y = to( RING_Y + k / STACKS * LINE_BY + down );
                if ( _r->inset )
                    put( c, all_, *_r->inset, x, y );
                if ( is.what & HERO )
                    heroBars( c, all_, x, y, w.barsOf( is.what & ~HERO ) );
                else
                    _tiny.draw( c, x + ( to( 16 ) + to( 68 ) - _tiny.width( n ) ) / 2, y + ( to( 61 ) + to( 83 ) - _tiny.height() ) / 2, n, 0x0020, 0xCE59 );
            }
        for ( int b = 1; b < BUTTONS; ++b )
            if ( has( b ) )
                at( b == B_HALF && w.paired( 1 ) >= 0 ? _r->halves[_half] : b == B_VIALS && _last ? _r->vials : b >= B_LOOSE && b <= B_SQUARE && w.paired( _on / STACKS ) >= 0 && w.march( w.paired( _on / STACKS ) ).form == b - B_LOOSE ? _r->pressed[b - B_LOOSE] : b == B_HALF && _half ? _r->pressed[FORMS] : _r->shown[b], b == B_HALF && w.paired( 1 ) >= 0 ? _r->both : _r->button[b] );
        for ( int i = 0; i < LISTED; ++i )
            if ( _r->army[i] != NONE ) {
                const Box b = hoop( i );
                if ( _r->head[i] )
                    put( c, all_, *_r->head[i], b.x0 + to( 19 ), b.y0 + to( 11 ) );
                if ( const Part * const p = _r->hoop[_r->army[i] == w.paired( 0 ) || _r->army[i] == w.paired( 1 )] )
                    put( c, all_, *p, b.x0, b.y0 );
            }
        h4::words( c, _font.width( _r->name_ ) <= _r->name.x1 - _r->name.x0 ? _font : _small, _r->name, _r->name_, false, INK, PALE );
        h4::words( c, _small.width( _r->level_ ) <= _r->level.x1 - _r->level.x0 ? _small : _tiny, _r->level, _r->level_, false, INK, PALE );
        for ( int i = 0; i < NUMBERS; ++i ) {
            const Box & b = _r->number[i];
            if ( const char * const next = strchr( _r->number_[i], '\n' ) ) { /* what is left, and of how much */
                char first[16];
                snprintf( first, sizeof first, "%.*s", static_cast<int>( next - _r->number_[i] ), _r->number_[i] );
                const int half = ( b.y0 + b.y1 ) / 2, high = _fine.height() - 1;
                h4::words( c, _fine, { b.x0, half - high, b.x1, half }, first, true, INK, PALE );
                h4::words( c, _fine, { b.x0, half, b.x1, half + high }, next + 1, true, INK, PALE );
            }
            else
                h4::words( c, i == LEARNT || i == LUCK_ || i == MORALE_ ? _small : _tiny, b, _r->number_[i], true, INK, PALE );
        }
        for ( int i = 0; i < 2; ++i )
            if ( _r->sign[i] )
                put( c, all_, *_r->sign[i], _r->icon[i].x0, _r->icon[i].y0 );
        if ( !hero )
            h4::block( c, _small, _tiny, _r->text, _r->can );
        if ( _r->deal.is() )
            _r->deal.draw( c );
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    void Muster::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Muster::step( const uint32_t ms )
    {
        Box b;
        if ( _r->deal.is() ? _r->deal.step( ms, b ) : !_r->notice.is() && whom() < 0 && _r->figures.step( ms, b ) )
            paint( b );
    }
    void Muster::all()
    {
        if ( h3::paletteCounting() && whom() >= 0 ) /* the ground of the creatures who may be looked at next */
            for ( int i = 0; i < 2 * STACKS; ++i )
                if ( const Stack s = _world->stackOf( World::PAIR, i / STACKS, i % STACKS ); s.what != NONE && !( s.what & HERO ) ) {
                    const int town = _world->creature( s.what ).alignment % TOWNS;
                    char name[56];
                    snprintf( name, sizeof name, MODEL, SCHOOL[town] );
                    if ( const Part * const p = part( name, hashed( town == 1 ? "Layer 1" : "background" ), groundNum( _r->creature ) ) )
                        pieces( { 0, 0, p->ref.x1 - p->ref.x0, p->ref.y1 - p->ref.y0 }, _screen, _canvas, [p]( const Canvas & c ) {
                            memset( c.px, 0, c.w * c.h * sizeof *c.px );
                            put( c, c.box(), *p, -p->ref.x0, -p->ref.y0 );
                        } );
                    break;
                }
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    const char * Muster::wrong() const
    {
        if ( !_ok )
            return lastError ? lastError : "its pictures";
        if ( strchr( _r->name_, '%' ) || !_r->name_[0] || strchr( _r->level_, '%' ) || ( whom() >= 0 && !_r->level_[0] ) )
            return "words of a window";
        for ( int i = 0; i < 2 * STACKS; ++i )
            if ( _world->stackOf( World::PAIR, i / STACKS, i % STACKS ).what != NONE && ( !_r->face[i / STACKS][i % STACKS] || !_r->face[i / STACKS][i % STACKS]->data ) )
                return "a face is missing";
        for ( int i = 0; i < SACKS; ++i )
            if ( _r->has[i] != NONE && ( !_r->thing[i] || !_r->thing[i]->data ) ) {
                static char what[80] H3_COLD;
                char name[50];
                _world->nameOf( _world->gift( _r->has[i] ).relic, false, name, sizeof name );
                snprintf( what, sizeof what, "no picture of %d %s", _world->gift( _r->has[i] ).relic, name );
                return what;
            }
        for ( int i = 0; i < WORN; ++i )
            if ( _r->wears[i] != NONE && _world->common( _world->gift( _r->wears[i] ).relic ) && ( !_r->wear[i] || !_r->wear[i]->data ) )
                return "the picture of a worn artifact is missing";
        if ( !_r->body || !_r->body->data || !_r->large || !_r->large->data || !_r->sign[0]->data || !_r->sign[1]->data )
            return "a picture is missing";
        return nullptr;
    }
    void Muster::hint( const int x, const int y, const bool held, char * const text, const uint32_t room ) const
    {
        text[0] = 0;
        if ( _r && _r->notice.is() )
            return static_cast<void>( h4::tell( _pack->store(), _r->notice.tip( x, y ), held, text, room ) );
        if ( _r && _r->deal.is() )
            return _r->deal.hint( x, y, held, text, room );
        if ( !_r || _hand >= 0 )
            return;
        const auto tell = [&]( const char * const item, const char * const of = "shared" ) { _world->advice( of, item, held, text, room ); };
        static const char * const BUTTON_[BUTTONS] = { nullptr, "ok", "spellbook", "spread", "tight", "square", "split", "dismiss", "move_army_up", "move_army_down", "click_army_up", "click_army_down", "backpack_scroll", "backpack_scroll", nullptr };
        if ( const int b = button( x, y ); b == B_VIALS )
            return tell( _last ? "undo_hide_potions" : "hide_potions", "army_screen" );
        else if ( b )
            return tell( BUTTON_[b], b == B_OK ? "shared" : "army_screen" );
        static const char * const NUMBER_[NUMBERS] = { "damage", "melee_attack", "melee_defense", "hit_points", "morale", "speed", "movement", "ranged_attack", "ranged_defense", "shots", "spell_points", "luck", "experience" };
        for ( int i = 0; i < NUMBERS; ++i )
            if ( Box b = _r->number[i]; b.x0 -= i == MORALE_ || i == LUCK_ ? 26 : 22, in( b, x, y ) )
                return tell( NUMBER_[i], i == STRIKES || i == STANDS_ || i == SHOTS_HIT || i == SHOTS_STAND ? "army_screen" : "shared" );
        if ( const int i = seatAt( x, y ); i >= 0 )
        {
            const Stack & s = _world->stackOf( World::PAIR, i / STACKS, i % STACKS );
            if ( held && s.what != NONE && !( s.what & HERO ) )
                return _world->tellCreature( s.what, true, text, room );
            return _world->tellStack( s, text, room );
        }
        for ( int i = 0; i < IN_ROW; ++i )
            if ( _r->gifts[i] && in( _r->gift[i], x, y ) )
                return _world->tellGift( _r->giftOf[i], held, text, room );
        if ( whom() < 0 )
            return;
        for ( int k = 0; k < SKILLED; ++k )
            for ( int i = 0; i < IN_ROW; ++i )
                if ( _r->skills[k][i][0] && in( _r->skill[k][i], x, y ) ) {
                    Say * const s = static_cast<Say *>( bigAlloc( sizeof( Say ) ) );
                    if ( !s )
                        return;
                    memset( static_cast<void *>( s ), 0, sizeof *s );
                    _world->tellSkill( whom(), _r->skillOf[k][i], *s );
                    snprintf( text, room, "%s", held ? s->text : s->title );
                    return bigFree( s );
                }
        static const char * const WORN_[WORN] = { "bow", "feet", "head", "ring", "ring", "miscellaneous", "miscellaneous", "miscellaneous", "miscellaneous", "neck", "left_hand", "shoulders", "torso", "right_hand" };
        for ( int i = 0; i < WORN + SACKS; ++i )
            if ( in( i < WORN ? _r->worn[i] : _r->sack[i - WORN], x, y ) ) {
                if ( const uint16_t g = i < WORN ? _r->wears[i] : _r->has[i - WORN]; g == NONE )
                    tell( i < WORN ? WORN_[i] : "backpack", "army_screen" );
                else if ( !held )
                    _world->nameOf( _world->gift( g ).relic, false, text, room );
                return;
            }
    }
}
