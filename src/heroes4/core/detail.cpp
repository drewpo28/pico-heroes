/*
 * pico-heroes - see detail.h: the game's window about one who fights, 4/5 as large: what it is worth now, with everything that lies on it.
 * It stands over the field, and nobody moves meanwhile.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "detail.h"
#include "sheet.h"
#include "skills.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const WINDOW = "layers.dialog.combat.creature", *const FACES = "layers.icons.creatures.82", *const MOODS = "layers.icons.morale.34", *const GIFTS = "layers.icons.skills.creature.52", *const OK = "layers.button.ok",
                          *const SCROLL = "layers.control.vertical_scroll";
        /* the picture beside each value, the box of the value, and the words about it */
        const struct
        {
            const char *layer, *text, *window, *item;
        } VALUE[] = { { "Damage", "Damage_Value", "shared", "damage" },
                      { "Melee_Attack", "Melee_Attack_Value", "army_screen", "melee_attack" },
                      { "Melee_Defense", "Melee_Defense_Value", "army_screen", "melee_defense" },
                      { "Hit_Points", "Hit_Points_Value", "shared", "hit_points" },
                      { "Hits_Left", "Wounds_Value", "shared", "hits_left" },
                      { nullptr, "morale_text", "shared", "morale" },
                      { nullptr, "luck_text", "shared", "luck" },
                      { "Shots", "Shots_Value", "shared", "shots" },
                      { "Ranged_Attack", "Ranged_Attack_Value", "army_screen", "ranged_attack" },
                      { "Ranged_Defense", "Ranged_Defense_Value", "army_screen", "ranged_defense" },
                      { "Spell_Points", "Spell_Points_Value", "shared", "spell_points" },
                      { "Movement", "Movement_Value", "shared", "movement" },
                      { "Speed", "Speed_Value", "shared", "speed" } };
        /* what some creatures do to others without a spell: the picture of who can do it */
        const struct
        {
            Ill ill;
            const char * layer;
        } DONE[] = { { AGED, "Aging" }, { POISONED, "Poison" }, { FROZEN, "Freeze" }, { STUNNED, "Stunning" }, { BLIND, "Blinding" }, { BOUND, "Binding" }, { SCARED, "Terror" }, { CHARMED, "Hypnotize" }, { CURSED, "Curse" }, { WEAK, "Weakness" } };
        const char * doneBy( const uint8_t ill )
        {
            for ( const auto & d : DONE )
                if ( d.ill == ill )
                    return d.layer;
            return nullptr;
        }
    }

    bool Detail::prepare( Pack & p )
    {
        const char * const names[] = { WINDOW, FACES, MOODS, GIFTS, OK, SCROLL };
        return groups( p, names, sizeof names / sizeof *names );
    }
    void Detail::count( Pack & p, uint16_t * const canvas )
    {
        Head * const h = p.group( WINDOW, 4, 5 );
        const Canvas c{ canvas, 0, 0, 128, 64 };
        for ( const char * const layer : { "Bless_Icon", "Curse_Icon", "Damage", "Shots", "Portrait_Ring" } ) {
            Part a = {};
            if ( h && partRead( p, a, h, hashed( layer ) ) && a.data ) {
                memset( canvas, 0, c.w * c.h * sizeof *canvas );
                put( c, c.box(), a, -a.ref.x0, -a.ref.y0 );
                for ( int k = 0; k < c.w * c.h; k += 3 )
                    if ( const uint16_t v = canvas[k] )
                        h3::paletteCount( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3, 2 );
            }
            bigFree( a.data );
        }
        bigFree( h );
    }

    const Part * Detail::part( const char * const group, const uint32_t name )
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
    const Part * Detail::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    int Detail::spellOf( const uint8_t ill ) const
    {
        for ( int i = 0; i < _world->spells(); ++i )
            if ( const Spell & s = _world->spell( i ); s.does == PUTS && s.ill == ill )
                return i;
        return -1;
    }

    bool Detail::open( Pack & p, const World & w, const Battle & b, const int whom, const int wide )
    {
        close();
        _pack = &p;
        _world = &w;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        lastError = nullptr;
        _r->who = b.fighter( whom );
        const Fighter & f = _r->who;
        const bool hero = f.hero();
        const int who = f.what & ~HERO;
        _ok = _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _tiny.open( p.store(), "font.prose_antique.10" );
        Head * const h = p.group( WINDOW, 4, 5 );
        _ok = _ok && h && partRead( p, _r->back, h, hashed( "Background" ) ) && _r->back.data;
        const Box all = _ok ? _r->back.ref.box() : Box{};
        const int dx = ( wide - all.x0 - all.x1 ) / 2, dy = ( SHOW_H - all.y0 - all.y1 ) / 2;
        const auto box = [&]( const char * const layer ) {
            const uint32_t name = hashed( layer );
            for ( int i = 0; h && i < h->refs; ++i )
                if ( h->ref()[i].name == name )
                    return h->ref()[i].box().moved( dx, dy );
            if ( _ok )
                lastError = "a window's layer is missing";
            _ok = false;
            return Box{};
        };
        _r->all = all.moved( dx, dy );
        _r->name = box( "Name" );
        _r->level = box( hero ? "Level" : "Alignment" );
        _r->side = box( "Class" );
        _r->face = box( "portrait" );
        _r->sign[0] = box( "morale" );
        _r->sign[1] = box( "luck" );
        _r->icon[0] = box( "Bless_Icon" );
        _r->icon[1] = box( "Curse_Icon" );
        _r->bar[0] = box( "blessing_scrollbar" );
        _r->bar[1] = box( "curse_Scrollbar" );
        char name[64];
        for ( int i = 0; i < VALUES; ++i )
            _r->value[i] = box( VALUE[i].text );
        for ( int i = 0; i < CAN; ++i ) {
            snprintf( name, sizeof name, "Skill_%d", i + 1 );
            _r->can[i] = box( name );
        }
        for ( int i = 0; i < 2 * SEEN; ++i ) {
            snprintf( name, sizeof name, i < SEEN ? "blessing_spell_%d" : "curse_spell_%d", i % SEEN + 1 );
            _r->slot[i / SEEN][i % SEEN] = box( name );
        }
        const Box ok = box( "ok_button" );
        bigFree( h );
        _r->okay = part( OK, "released" );
        if ( _ok && _r->okay )
            _r->ok = _r->okay->ref.box().moved( ok.x0 - _r->okay->ref.x0, ok.y0 - _r->okay->ref.y0 );

        /* the pictures of the window itself, one over the other */
        const auto tens = []( const int v, char * const s ) { snprintf( s, sizeof _r->value_[0], "%d", v ); };
        int n = 0;
        _r->layer[n++] = part( WINDOW, "Value_Background" );
        for ( const auto & v : VALUE )
            if ( v.layer )
                _r->layer[n++] = part( WINDOW, v.layer );
        for ( const char * const l : { "Abilities_Frame", "Bless_Icon", "Curse_Icon" } )
            _r->layer[n++] = part( WINDOW, l );
        _r->ring = part( WINDOW, "Portrait_Ring" );
        const Battle::Sum s = b.sum( f );
        /* it may be glad or sad this time */
        const int roll = f.roll < s.morale ? 1 : f.roll < -s.morale ? -1 : 0;
        if ( roll )
            _r->layer[n++] = part( WINDOW, roll > 0 ? "Good_Morale" : "Bad_Morale" );

        /* who it is */
        if ( hero ) {
            const Hero & is = w.hero( who );
            snprintf( name, sizeof name, "layers.icons.hero.%s.82", SCHOOL[faceIn( p, w, who )] );
            _r->portrait = part( name, is.face );
            snprintf( _r->name_, sizeof _r->name_, "%s", w.nameless( who ) );
            const char * const trade = CLASS[std::min<int>( is.trade, CLASSES - 1 )];
            if ( !w.phrase( trade, _r->side_, sizeof _r->side_ ) )
                snprintf( _r->side_, sizeof _r->side_, "%s", trade );
            char level[8];
            snprintf( level, sizeof level, "%d", w.deeds( who ).level );
            w.phrase( "class_level.dialog", _r->level_, sizeof _r->level_ );
            replaced( _r->level_, sizeof _r->level_, "%level", level );
        }
        else {
            const Creature & c = w.creature( who );
            _r->portrait = part( FACES, c.word );
            snprintf( _r->name_, sizeof _r->name_, "%d %s", static_cast<int>( f.many ), f.many == 1 && c.one[0] ? c.one : c.name );
            w.side( c.alignment, _r->level_, sizeof _r->level_ );
        }
        for ( char * const t : { _r->name_, _r->side_ } )
            for ( char * c = t; *c; ++c ) /* each word begins with a large letter */
                if ( *c >= 'a' && *c <= 'z' && ( c == t || c[-1] == ' ' ) )
                    *c = static_cast<char>( *c - 32 );

        /* its skills, or what it can do */
        n = 0;
        for ( int k = 0; k < SKILLS && hero && n < CAN; ++k )
            if ( const int well = w.hero( who ).skill[k] ) {
                bool leads = true; /* of a family the first one stands for all */
                for ( int j = 0; j < k; ++j )
                    leads = leads && !( familyOf( j ) == familyOf( k ) && w.hero( who ).skill[j] );
                if ( !leads )
                    continue;
                snprintf( name, sizeof name, "layers.icons.skills.%s.52", FAMILY[familyOf( k )] );
                _r->skillOf[n] = static_cast<uint8_t>( k );
                _r->well[n] = static_cast<uint8_t>( well );
                _r->skill[n][0] = part( name, WORD[k] );
                _r->skill[n++][1] = well > 1 ? part( name, WELL[well - 2] ) : nullptr;
            }
        if ( !hero )
            for ( int i = giftsOf( w.creature( who ), _r->gift, CAN ); i--; )
                _r->skill[i][0] = part( GIFTS, _r->gift[i] );

        /* what it is worth */
        char none[16], ever[16];
        w.phrase( "not_applicable.dialog", none, sizeof none );
        w.phrase( "infinity_abbreviation.misc", ever, sizeof ever );
        snprintf( _r->value_[DAMAGE], sizeof *_r->value_, s.least == s.most ? "%d" : "%d-%d", static_cast<int>( s.least ), static_cast<int>( s.most ) );
        tens( s.attack[0], _r->value_[STRIKES] );
        tens( s.defence[0], _r->value_[STANDS] );
        tens( s.defence[1], _r->value_[SHOTS_STAND] );
        tens( static_cast<int>( s.health ), _r->value_[HEALTH] );
        tens( static_cast<int>( s.health - s.hurt ), _r->value_[WOUNDS] );
        tens( s.speed, _r->value_[SPEED] );
        tens( b.stride( f ) / 100, _r->value_[MOVES] );
        s.points || f.casts() ? tens( s.points, _r->value_[POINTS] ) : static_cast<void>( snprintf( _r->value_[POINTS], sizeof *_r->value_, "%s", none ) );
        if ( s.shots < 0 )
            for ( const int i : { SHOTS, SHOTS_HIT } )
                snprintf( _r->value_[i], sizeof *_r->value_, "%s", none );
        else {
            tens( s.attack[1], _r->value_[SHOTS_HIT] );
            f.is( ENDLESS ) ? static_cast<void>( snprintf( _r->value_[SHOTS], sizeof *_r->value_, "%s", ever ) ) : tens( s.shots, _r->value_[SHOTS] );
        }
        for ( int i = 0; i < 2; ++i ) {
            const int v = i ? s.luck : s.morale;
            snprintf( _r->value_[i ? LUCK : MORALE], sizeof *_r->value_, v > 0 ? "+%d" : "%d", v );
            snprintf( name, sizeof name, "%d %s", v, i ? "luck" : "morale" );
            _r->mood[i] = part( MOODS, name );
        }

        /* what lies on it */
        for ( int i = 0; i < ILLS; ++i )
            if ( const int k = f.ill[i] ? Battle::kindOf( static_cast<Ill>( i ) ) : 0; k && ( spellOf( static_cast<uint8_t>( i ) ) >= 0 || doneBy( static_cast<uint8_t>( i ) ) ) )
                _r->ill[k < 0][_r->many[k < 0]++] = static_cast<uint8_t>( i );
        if ( _r->many[0] > SEEN || _r->many[1] > SEEN ) {
            _r->up = part( SCROLL, "up_released" );
            _r->down = part( SCROLL, "down_released" );
        }
        for ( int k = 0; k < 2; ++k )
            spells( k );
        if ( _ok )
            return true;
        const char * const why = lastError ? lastError : "a window's pictures cannot be read";
        close();
        lastError = why;
        return false;
    }
    void Detail::close()
    {
        if ( !_r )
            return;
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r->back.data );
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_font, &_small, &_tiny } )
            f->close();
    }
    Box Detail::box() const
    {
        return _r ? _r->all : Box{};
    }
    /* the pictures of those that are seen */
    void Detail::spells( const int k )
    {
        for ( int i = 0; i < SEEN; ++i ) {
            _r->spell[k][i] = nullptr;
            if ( _r->first[k] + i >= _r->many[k] )
                continue;
            const uint8_t ill = _r->ill[k][_r->first[k] + i];
            if ( const int is = spellOf( ill ); is >= 0 ) {
                char name[48];
                const Spell & s = _world->spell( is );
                snprintf( name, sizeof name, "layers.icons.spells.%s.52", SCHOOL[s.school % TOWNS] );
                _r->spell[k][i] = part( name, s.icon );
            }
            else
                _r->spell[k][i] = part( GIFTS, doneBy( ill ) );
        }
    }
    void Detail::scroll( const int k, const int by, Box & changed )
    {
        const int to = std::clamp( _r->first[k] + 2 * by, 0, ( std::max( _r->many[k] - SEEN, 0 ) + 1 ) / 2 * 2 );
        if ( to == _r->first[k] )
            return;
        _r->first[k] = to;
        spells( k );
        for ( const Box & b : _r->slot[k] )
            changed = changed.with( { b.x0 - 8, b.y0 - 8, b.x1 + 8, b.y1 + 8 } );
    }
    void Detail::wheel( const int by, Box & changed )
    {
        changed = {};
        for ( int k = 0; k < 2; ++k )
            scroll( k, by > 0 ? 1 : -1, changed );
    }
    bool Detail::click( const int x, const int y, Box & changed )
    {
        changed = {};
        if ( in( _r->ok, x, y ) || !in( _r->all, x, y ) )
            return true;
        for ( int k = 0; k < 2; ++k )
            if ( _r->many[k] > SEEN && in( _r->bar[k], x, y ) )
                scroll( k, y < ( _r->bar[k].y0 + _r->bar[k].y1 ) / 2 ? -1 : 1, changed );
        return false;
    }

    void Detail::hint( const int x, const int y, const bool held, char * const text, const uint32_t room ) const
    {
        text[0] = 0;
        if ( in( _r->ok, x, y ) )
            return static_cast<void>( _world->advice( "shared", "ok", held, text, room ) );
        for ( int i = 0; i < VALUES; ++i )
            if ( Box b = _r->value[i]; b.y0 -= 50 /* its picture above it */, in( b, x, y ) )
                return static_cast<void>( _world->advice( VALUE[i].window, VALUE[i].item, held, text, room ) );
        for ( int i = 0; i < CAN; ++i )
            if ( in( _r->can[i], x, y ) ) {
                if ( _r->gift[i] )
                    _world->tellGift( _r->gift[i], held, text, room );
                else if ( _r->well[i] )
                    _world->tellMastery( _r->skillOf[i], _r->well[i], held, text, room );
                return;
            }
        for ( int k = 0; k < 2; ++k ) {
            if ( in( _r->icon[k], x, y ) )
                return static_cast<void>( _world->advice( "combat_creature", k ? "cursed_spells" : "blessed_spells", held, text, room ) );
            for ( int i = 0; i < SEEN && _r->first[k] + i < _r->many[k]; ++i )
                if ( in( _r->slot[k][i], x, y ) ) {
                    const uint8_t ill = _r->ill[k][_r->first[k] + i];
                    const int is = spellOf( ill );
                    if ( is < 0 )
                        return _world->tellGift( hashed( doneBy( ill ) ), held, text, room );
                    if ( !held )
                        return static_cast<void>( snprintf( text, room, "%s", _world->spell( is ).name ) );
                    for ( Table t( _pack->store(), "table.spells" ); t.row(); )
                        if ( t.cell( 0 ).n && Store::hash( t.cell( 0 ).s, t.cell( 0 ).n ) == _world->spell( is ).icon && t.cell( 36 ).n )
                            copy( text, room, t.cell( 36 ) );
                    return _world->spelled( text, room, is, _r->who.power[ill], nullptr, true );
                }
        }
        if ( const uint16_t what = _r->who.what; !( what & HERO ) && in( _r->name.with( _r->face ), x, y ) )
            _world->tellCreature( what, held, text, room );
    }

    void Detail::draw( const Canvas & c ) const
    {
        if ( !_r || _r->all.cut( c.box() ).empty() )
            return;
        const Box all = c.box();
        const int dx = _r->all.x0 - _r->back.ref.x0, dy = _r->all.y0 - _r->back.ref.y0;
        const auto at = [&]( const Part * const p, const Box & b ) { /* in the middle of it */
            if ( p )
                put( c, all, *p, ( b.x0 + b.x1 - p->ref.x0 - p->ref.x1 ) / 2, ( b.y0 + b.y1 - p->ref.y0 - p->ref.y1 ) / 2 );
        };
        put( c, all, _r->back, dx, dy );
        const Part * const under = _r->layer[0];
        for ( const Box & v : _r->value ) /* the same scroll under each value; its place is that of the shots */
            put( c, all, *under, dx + v.x0 - _r->value[SHOTS].x0, dy + v.y0 - _r->value[SHOTS].y0 );
        for ( const Part * const * p = _r->layer + 1; *p; ++p )
            put( c, all, **p, dx, dy );
        if ( const Part * const p = _r->portrait )
            put( c, all, *p, _r->face.x0 - p->ref.x0, _r->face.y0 - p->ref.y0 );
        put( c, all, *_r->ring, dx, dy );
        for ( int i = 0; i < CAN; ++i )
            for ( const Part * const p : _r->skill[i] )
                if ( p )
                    put( c, all, *p, _r->can[i].x0, _r->can[i].y0 );
        for ( int i = 0; i < 2; ++i )
            at( _r->mood[i], _r->sign[i] );
        for ( int k = 0; k < 2; ++k ) {
            for ( int i = 0; i < SEEN; ++i )
                at( _r->spell[k][i], _r->slot[k][i] );
            if ( _r->many[k] <= SEEN )
                continue;
            const Box & b = _r->bar[k];
            if ( _r->up && _r->down ) {
                put( c, all, *_r->up, b.x0 - _r->up->ref.x0, b.y0 - _r->up->ref.y0 );
                put( c, all, *_r->down, b.x0 - _r->down->ref.x0, b.y1 - _r->down->ref.y1 );
            }
        }
        put( c, all, *_r->okay, _r->ok.x0 - _r->okay->ref.x0, _r->ok.y0 - _r->okay->ref.y0 );
        const auto says = [&]( const Box & b, const char * const s, const bool large = false ) {
            const int wide = b.x1 - b.x0;
            words( c, large && _font.width( s ) <= wide ? _font : _small.width( s ) <= wide ? _small : _tiny, b, s, true, INK, GLINT );
        };
        says( _r->name, _r->name_, true );
        says( _r->level, _r->level_, true );
        says( _r->side, _r->side_, true );
        for ( int i = 0; i < VALUES; ++i )
            says( _r->value[i], _r->value_[i] );
    }

    const char * Detail::wrong() const
    {
        if ( !_r->name_[0] || strchr( _r->name_, '%' ) || ( _r->who.hero() && !_r->level_[0] ) || strchr( _r->level_, '%' ) || ( _r->who.hero() && !_r->side_[0] ) )
            return "words of a fighter's window";
        for ( const auto & v : _r->value_ )
            if ( !v[0] )
                return "a value of a fighter";
        if ( !_r->portrait || !_r->portrait->data )
            return "the picture of a fighter";
        for ( const auto & k : _r->spell )
            for ( const Part * const p : k )
                if ( p && !p->data )
                    return "the picture of a spell on a fighter";
        for ( const auto & k : _r->skill )
            for ( const Part * const p : k )
                if ( p && !p->data )
                    return "the picture of what a fighter can do";
        for ( const Part * const p : _r->mood )
            if ( !p || !p->data )
                return "the picture of a fighter's luck or morale";
        if ( _r->all.x0 < 0 || _r->all.y0 < 0 || _r->all.y1 > SHOW_H )
            return "a fighter's window does not fit";
        return nullptr;
    }
}
