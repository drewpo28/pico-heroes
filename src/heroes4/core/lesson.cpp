/*
 * pico-heroes - see lesson.h: the game's windows of its universities, schools, guilds, huts and altars, and of Charm and Diplomacy, 4/5 as large
 * as all the others.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "lesson.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    constexpr int SPILLS = 5; /* a name of three rows ("Nature magic of the first circle" in Russian) is as much higher than its place; the paper there is, too */
    using namespace skill;
    namespace
    {
        struct Look
        {
            const char *window, *title, *text, *gold, *icon, *name, *pay, *ok, *cancel, *seats;
        };
        /* by Class::Form */
        const Look LOOK[] = { { "layers.dialog.magic_university", "text_title", "text_dialog", "text_gold", "icon_%d", "text_icon_%d", "purchase_button", "close_button", nullptr, nullptr },
                              { "layers.dialog.school_of_magic", "text_title", "text_dialog", "text_gold", "icon_%d", "text_icon_%d", "purchase_icon", "close_button", nullptr, "hero_portraits" },
                              { "layers.dialog.war_institute", "text_title", "text_dialog", "text_gold", nullptr, nullptr, "purchase_icon", "close_button", nullptr, "hero_portraits" },
                              { "layers.dialog.beastmaster", "Title", "text_dialog", nullptr, "skill_icon", "skill_text", "learn_button", "close_button", nullptr, "hero_portraits" },
                              { "layers.dialog.altars", "Title", "Text", nullptr, "Icon", "Icon_Text", nullptr, "OK_Button", "Cancel_button", "Hero_Rings" } };
        const char *const ONE = "layers.dialog.charm_or_diplomacy", *const BOTH = "layers.dialog.charm_and_diplomacy";
        const char *const FRAME = "layers.button.skill_frame", *const LEARN = "layers.button.learn", *const BUY = "layers.button.buy", *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel", *const CLOSE = "layers.button.close",
                          *const RINGS = "layers.icons.creature_rings", *const SEATS_ = "layers.control.creature_select", *const FACES = "layers.icons.creatures.52", *const GOLDEN = "layers.icons.materials.64";
        const char * const SIDE[] = { "Background", "Top", "Left", "Right", "Bottom" };
        const char * const ICONS[FAMILIES] = { "tactics", "combat", "scouting", "nobility", "life", "order", "death", "chaos", "nature" };
        const char * const WELL[] = { "Advanced", "Expert", "Master", "Grandmaster" };
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        /* what a university says, by what there is to say */
        enum { LEGAL, KNOWN, TAUGHT, BRAIN, UNFIT, NO_GOLD, INSTEAD, EMPTY };
        const char * const KEY[] = { "university_legal_skill", "university_skill_known", "university_learned_here", "university_brain_full", "university_not_qualified", "university_no_money", "university_alternate_skill", "university_no_heroes" };
        constexpr int BY = 58; /* from ring to ring */
        constexpr uint16_t PAPER = 0xDE12;
        int to( const int v )
        {
            return v * 4 / 5;
        }
        Box sized( const Part * const p, const int x, const int y ) /* where a button lies whose corner is there */
        {
            return p && p->data ? p->ref.box().moved( x, y ) : Box{};
        }
    }

    bool Lesson::prepare( Pack & p )
    {
        const char * const names[] = { LOOK[0].window, LOOK[1].window, LOOK[2].window, LOOK[3].window, LOOK[4].window, ONE, BOTH, FRAME, LEARN, BUY, CANCEL, CLOSE, OK, RINGS, SEATS_, FACES, GOLDEN };
        return groups( p, names, sizeof names / sizeof *names );
    }

    /* ---- its parts ---- */
    const Part * Lesson::part( const char * const group, const uint32_t name )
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
    const Part * Lesson::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    Box Lesson::box( const char * const layer )
    {
        Part a = {};
        _ok = partRead( *_pack, a, _head, hashed( layer ) ) && _ok;
        bigFree( a.data );
        return a.ref.box().moved( _left, _top );
    }
    const Part * Lesson::faceOf( const int hero )
    {
        char name[48];
        const Part * is = nullptr;
        for ( int i = 0; i < TOWNS && ( !is || !is->data ) && _ok; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS] );
            if ( Head * const h = _pack->group( name, 4, 5 ) ) {
                bool has = false;
                for ( int k = 0; k < h->refs; ++k )
                    has = has || h->ref()[k].name == _world->hero( hero ).face;
                bigFree( h );
                is = has ? part( name, _world->hero( hero ).face ) : is;
            }
        }
        return is;
    }
    void Lesson::icon( const int i, const int k, const int well )
    {
        char name[48];
        snprintf( name, sizeof name, "layers.icons.skills.%s.82", ICONS[familyOf( k )] );
        const int x = _r->icon[i].x0 + to( 18 ), y = _r->icon[i].y0 + to( 17 );
        _r->big[i][0] = { part( name, WORD[k] ), static_cast<int16_t>( x ), static_cast<int16_t>( y ) };
        _r->big[i][1] = { well > 1 ? part( name, WELL[well - 2] ) : nullptr, static_cast<int16_t>( x ), static_cast<int16_t>( y ) };
    }
    void Lesson::label( const int i, const int k, const int well )
    {
        char name[40];
        snprintf( name, sizeof name, "%s_%s", WORD[k], MASTERY[well] );
        _r->label[i][0] = 0;
        Table t( _pack->store(), "table.skills" );
        while ( t.row() )
            if ( t.cell( 0 ).is( name ) )
                copy( _r->label[i], sizeof _r->label[i], t.cell( 1 ) );
    }

    /* ---- it opens ---- */
    bool Lesson::begin( Pack & p, World & w, uint8_t * const screen, uint16_t * const canvas, const char * const window )
    {
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _on = _who = _seats = _backs = 0;
        _among = 0;
        _ends = false;
        _ok = true;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        _head = _r ? p.group( window, 4, 5 ) : nullptr;
        if ( !_head ) {
            if ( !_r )
                lastError = "no memory for the lessons";
            bigFree( _r );
            _r = nullptr;
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _left = _top = 0;
        Box all{ 0, 0, 0, 0 };
        for ( const char * const s : SIDE ) {
            const Part * const a = part( window, s );
            if ( a && a->data ) {
                all = { 0, 0, std::max<int>( all.x1, a->ref.x1 ), std::max<int>( all.y1, a->ref.y1 ) };
                _r->back[_backs++] = { a, 0, 0 };
            }
        }
        _left = ( SHOW_W - all.x1 ) / 2;
        _top = ( SHOW_H - all.y1 ) / 2;
        for ( int i = 0; i < _backs; ++i )
            _r->back[i].x = static_cast<int16_t>( _left ), _r->back[i].y = static_cast<int16_t>( _top );
        _r->sheet = { _left + 6, _top + 6, _left + all.x1 - 6, _top + all.y1 - 6 };
        _r->okay = part( OK, "released" );
        return true;
    }
    bool Lesson::finish()
    {
        bigFree( _head );
        _head = nullptr;
        _ok = _ok && _large.open( _pack->store(), "font.prose_antique.24" ) && _font.open( _pack->store(), "font.prose_antique.18" ) && _small.open( _pack->store(), "font.prose_antique.14" ) && _tiny.open( _pack->store(), "font.prose_antique.12" );
        if ( _ok )
            compose();
        if ( _ok )
            return true;
        const char * const why = lastError;
        close();
        lastError = why;
        return false;
    }
    void Lesson::row( const Box & at, const int first, const int n )
    {
        Head * const h = _pack->group( SEATS_, 4, 5 );
        const Part * const ring[3] = { part( SEATS_, "Ring_Released" ), part( SEATS_, "Ring_Pressed" ), part( SEATS_, "Ring_Disabled" ) };
        const auto find = [&]( const char * const layer ) {
            Part a = {};
            _ok = h && partRead( *_pack, a, h, hashed( layer ) ) && _ok;
            bigFree( a.data );
            return a.ref.box();
        };
        const Box model = find( "hero_1_of_1" ), face = find( "hero_icon" );
        for ( int i = 0; i < n && _ok; ++i ) {
            char name[24];
            snprintf( name, sizeof name, "hero_%d_of_%d", i + 1, n );
            const Box b = find( name );
            Room::Seat & s = _r->seat[first + i];
            s.x = static_cast<int16_t>( at.x0 + b.x0 - model.x0 );
            s.y = static_cast<int16_t>( at.y0 + b.y0 - model.y0 );
            s.at = b.moved( at.x0, at.y0 );
            std::copy( ring, ring + 3, s.ring );
        }
        for ( int i = 0; i < n && _ok; ++i ) /* where the face goes, once for all */
            _r->seat[first + i].at = _r->seat[first + i].at.with( face.moved( _r->seat[first + i].x, _r->seat[first + i].y ) );
        _r->count = find( "inset_text" );
        bigFree( h );
        _seats = first + n;
    }

    bool Lesson::open( Pack & p, World & w, const int town, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _joins = false;
        Class c;
        if ( !w.lessons( town, c ) ) {
            lastError = "nothing is taught there";
            return false;
        }
        const Look & l = LOOK[c.form];
        if ( !begin( p, w, screen, canvas, l.window ) )
            return false;
        _r->of = c;
        _r->title = box( l.title );
        _r->text = box( l.text );
        if ( l.gold )
            _r->gold = box( l.gold );
        for ( int i = 0; i < c.skills && l.icon; ++i ) {
            char name[24];
            snprintf( name, sizeof name, l.icon, i + 1 );
            _r->icon[i] = box( name );
            snprintf( name, sizeof name, l.name, i + 1 );
            _r->name[i] = box( name );
        }
        for ( int i = 0; i < 2 && l.icon; ++i )
            _r->frame[i] = part( FRAME, i ? "Pressed" : "Released" );
        if ( l.pay ) {
            for ( int i = 0; i < 2; ++i )
                _r->payed[i] = part( LEARN, i ? "Released" : "Disabled" );
            const Box b = box( l.pay );
            _r->pay = sized( _r->payed[1], b.x0, b.y0 );
        }
        Box b = box( l.ok );
        _r->ok = sized( _r->okay, b.x0, b.y0 );
        if ( l.cancel ) {
            _r->no = part( CANCEL, "released" );
            b = box( l.cancel );
            _r->cancel = sized( _r->no, b.x0, b.y0 );
        }
        if ( c.form == Class::GUILD ) {
            const Part * const gold = part( GOLDEN, "gold" );
            b = box( "gold_icon" );
            if ( gold )
                _r->back[_backs++] = { gold, static_cast<int16_t>( ( b.x0 + b.x1 - ( gold->ref.x1 - gold->ref.x0 ) ) / 2 - gold->ref.x0 ), static_cast<int16_t>( b.y0 - gold->ref.y0 ) };
        }
        /* who is there */
        if ( l.seats )
            row( box( l.seats ), 0, std::min<int>( c.pupils, STACKS ) );
        else {
            const int inside = c.inside && c.inside < c.pupils ? c.inside : c.pupils;
            const bool two = inside < c.pupils;
            const Part * const under = part( l.window, two ? "Double_Ring_Background" : "Single_Ring_Background" );
            _r->back[_backs++] = { under, static_cast<int16_t>( _left ), static_cast<int16_t>( _top ) };
            const Box from = box( two ? "hero_ring_portraits" : "Single_Ring_Background" );
            static const char * const NAME[3][3] = { { "Left", "Middle", "Right" }, { "Top_Left", "Top", "Top_Right" }, { "Bottom_Left", "Bottom", "Bottom_Right" } };
            /* the seats that are free come behind: they are there to be seen */
            for ( int i = 0; i < ( two ? 2 : 1 ) * STACKS; ++i ) {
                const int line = i / STACKS, at = i % STACKS, who = line ? inside + at : at;
                Room::Seat & s = _r->seat[i];
                s.x = static_cast<int16_t>( from.x0 + to( at * BY ) );
                s.y = static_cast<int16_t>( from.y0 + to( line * 62 ) );
                s.at = Box{ to( 15 ), to( 15 ), to( 67 ), to( 67 ) }.moved( s.x, s.y );
                const char * const name = NAME[two ? 1 + line : 0][!at ? 0 : at < STACKS - 1 ? 1 : 2];
                char lit[32];
                snprintf( lit, sizeof lit, "%s_Highlight", name );
                s.ring[0] = part( RINGS, name );
                s.ring[1] = part( RINGS, lit );
                s.ring[2] = s.ring[0];
                if ( who < ( line ? c.pupils : inside ) )
                    s.face = faceOf( c.pupil[who] );
            }
            _seats = ( two ? 2 : 1 ) * STACKS;
        }
        for ( int i = 0; i < _seats && l.seats && _ok; ++i )
            _r->seat[i].face = faceOf( c.pupil[i] );
        /* the words */
        if ( town >= 0 )
            w.titleOf( w.town( town ).type, w.town( town ).type ? UNIVERSITY : SEMINARY, _r->head, sizeof _r->head );
        else
            w.told( c, "name", _r->head, sizeof _r->head );
        if ( c.form == Class::UNIVERSITY )
            for ( int i = 0; i < WORDS_; ++i )
                w.told( c, KEY[i], _r->key[i], sizeof _r->key[i], World::UNNAMED ); /* compose() names the skill, with its level */
        else
            w.told( c, "initial", _r->words, sizeof _r->words );
        if ( c.form != Class::UNIVERSITY )
            for ( int i = 0; i < c.skills && l.icon; ++i ) {
                icon( i, c.skill[i], 1 );
                label( i, c.skill[i], 1 );
                if ( c.form == Class::ALTAR ) /* its name alone */
                    w.nameOfSkill( c.skill[i], _r->label[i], sizeof _r->label[i] );
            }
        _on = 0;
        if ( c.form == Class::SCHOOL ) { /* the first of its skills that somebody may learn: with the other the price is 0 and the button grey, as if nothing could be had */
            const auto nobody = [this] {
                for ( int i = 0; i < _seats; ++i )
                    if ( may( i ) )
                        return false;
                return true;
            };
            while ( _on + 1 < c.skills && nobody() )
                ++_on;
            if ( nobody() )
                _on = 0;
        }
        for ( int i = _seats; i--; )
            if ( may( i ) )
                _who = i, _among |= 1u << i;
        return finish();
    }

    bool Lesson::open( Pack & p, World & w, const Sway & s, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _joins = true;
        const bool both = s.any( 0 ) && s.any( 1 );
        const char * const window = both ? BOTH : ONE;
        if ( !begin( p, w, screen, canvas, window ) )
            return false;
        _r->sway = s;
        _r->text = box( "text" );
        if ( !both ) {
            _r->title = box( "Title" );
            w.phrase( s.any( 1 ) ? "diplomacy_title.charmdialog" : "charm_title.charmdialog", _r->head, sizeof _r->head );
        }
        w.phrase( both ? "charm_and_diplomacy.charmdialog" : s.any( 1 ) ? "diplomacy.charmdialog" : "charm.charmdialog", _r->words, sizeof _r->words );
        char gold[40];
        snprintf( gold, sizeof gold, "%ld %s", static_cast<long>( s.cost ), w.nameOf( GOLD ) );
        replaced( _r->words, sizeof _r->words, "%material", gold );
        _r->inset = part( SEATS_, "inset" );
        int n = 0;
        for ( int how = 0; how < 2; ++how ) {
            if ( !s.any( how ) )
                continue;
            const Box at = box( how ? "Diplomacy" : "Charm" );
            const int well = std::max<int>( w.hero( s.hero[how] ).skill[how ? DIPLOMACY : CHARM], 1 );
            _r->icon[how] = at.moved( -to( 18 ), -to( 17 ) ); /* there is no frame around it */
            icon( how, how ? DIPLOMACY : CHARM, well );
            const int many = static_cast<int>( std::count_if( s.who[how], s.who[how] + STACKS, []( const Stack & k ) { return k.what != NONE; } ) ), first = n;
            row( box( how ? "diplomacy_creatures" : "Charm_Creatures" ), first, many );
            for ( const Stack & k : s.who[how] )
                if ( k.what != NONE ) {
                    _r->seat[n].face = part( FACES, w.creature( k.what ).word );
                    snprintf( _r->number[n], sizeof _r->number[n], "%d", k.many );
                    ++n;
                }
        }
        if ( s.any( 1 ) ) {
            _r->back[_backs++] = { part( window, "Gold_Background" ), static_cast<int16_t>( _left ), static_cast<int16_t>( _top ) };
            _r->back[_backs++] = { part( window, "Gold" ), static_cast<int16_t>( _left ), static_cast<int16_t>( _top ) };
            _r->gold = box( "gold_text" );
            for ( int i = 0; i < 2; ++i )
                _r->payed[i] = part( BUY, i ? "Released" : "disabled" );
            const Box b = box( "buy_button" );
            _r->pay = sized( _r->payed[1], b.x0, b.y0 );
        }
        if ( s.any( 0 ) ) {
            const Box b = box( "ok_button" );
            _r->ok = sized( _r->okay, b.x0, b.y0 );
        }
        _r->no = part( CLOSE, "released" );
        const Box b = box( "close_button" );
        _r->cancel = sized( _r->no, b.x0, b.y0 );
        return finish();
    }
    void Lesson::close()
    {
        if ( !_r )
            return;
        _tells.close();
        bigFree( _head );
        _head = nullptr;
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
        _small.close();
        _tiny.close();
    }

    /* ---- who and what is chosen ---- */
    int Lesson::picked() const
    {
        return _r->of.form == Class::UNIVERSITY || _r->of.form == Class::ALTAR ? 1 : __builtin_popcount( _among );
    }
    namespace
    {
        /* the hero of a seat, -1: it is free */
        int heroAt( const Class & c, const int seat )
        {
            const bool two = c.form == Class::UNIVERSITY && c.inside && c.inside < c.pupils;
            const int first = two ? c.inside : c.pupils, i = seat < STACKS ? seat : first + seat - STACKS;
            return ( seat < STACKS ? i < first : i < c.pupils ) ? c.pupil[i] : -1;
        }
    }
    bool Lesson::may( const int i ) const
    {
        const int hero = _joins ? -1 : heroAt( _r->of, i );
        return hero >= 0 && ( _r->of.form == Class::UNIVERSITY || _world->lesson( _r->of, hero, _on ).fit == Lesson_::YES );
    }
    bool Lesson::chosen( const int i ) const
    {
        return !_joins && may( i ) && ( _r->of.form == Class::UNIVERSITY || _r->of.form == Class::ALTAR ? i == _who : _among >> i & 1 );
    }
    int32_t Lesson::price() const
    {
        if ( _joins )
            return _r->sway.cost;
        if ( _r->of.form != Class::UNIVERSITY )
            return _r->of.price * picked();
        const int hero = heroAt( _r->of, _who );
        return hero >= 0 && _world->lesson( _r->of, hero, _on ).fit == Lesson_::YES ? _r->of.price : 0;
    }
    bool Lesson::pays() const
    {
        const int32_t cost = price(), has = _world->funds[_world->me][GOLD];
        return cost <= has && ( _joins || _r->of.form == Class::ALTAR ? true : _r->of.form == Class::HUT ? picked() > 0 : cost > 0 );
    }
    void Lesson::words( char * const s, const uint32_t room, const int hero ) const
    {
        const Hero & h = _world->hero( hero );
        const bool man = h.man == 1;
        const char * const name = h.name[0] ? h.name : "a hero";
        const char * const by[][2] = { { "%Hero_name", name }, { "%hero_name", name } };
        for ( const auto & b : by )
            replaced( s, room, b[0], b[1] );
        _world->speaks( s, room, man );
    }
    /* what a university says of the hero and the course */
    void Lesson::compose()
    {
        if ( _joins || _r->of.form != Class::UNIVERSITY )
            return;
        const int hero = heroAt( _r->of, _who );
        for ( int i = 0; i < _r->of.skills; ++i ) {
            const Lesson_ l = hero < 0 ? Lesson_{ Lesson_::YES, _r->of.skill[i], 1, 0, 0, false } : _world->lesson( _r->of, hero, i );
            icon( i, l.skill, l.to );
            label( i, l.skill, l.to );
        }
        int is = EMPTY;
        char wanted[56] = "", needed[56] = "";
        if ( hero >= 0 ) {
            const Lesson_ l = _world->lesson( _r->of, hero, _on );
            is = l.fit == Lesson_::KNOWS ? KNOWN : l.fit == Lesson_::LEARNT ? TAUGHT : _world->funds[_world->me][GOLD] < _r->of.price ? NO_GOLD : l.fit == Lesson_::FULL ? BRAIN : l.fit == Lesson_::UNREADY ? UNFIT : l.other ? INSTEAD : LEGAL;
            char now[56];
            snprintf( now, sizeof now, "%s", _r->label[_on] );
            if ( is == INSTEAD || is == NO_GOLD )
                label( _on, _r->of.skill[_on], 1 );
            snprintf( wanted, sizeof wanted, "%s", _r->label[_on] );
            if ( is == UNFIT )
                label( _on, l.needs, l.well );
            snprintf( needed, sizeof needed, "%s", _r->label[_on] );
            snprintf( _r->label[_on], sizeof _r->label[_on], "%s", now );
        }
        snprintf( _r->words, sizeof _r->words, "%s", _r->key[is] );
        replaced( _r->words, sizeof _r->words, "%skill_name", _r->label[_on] );
        replaced( _r->words, sizeof _r->words, "%advanced_skill_name", wanted );
        replaced( _r->words, sizeof _r->words, "%required_skill_name", needed );
        if ( hero >= 0 )
            words( _r->words, sizeof _r->words, hero );
    }

    /* ---- the picture ---- */
    Box Lesson::seat( const int i ) const
    {
        return _r->seat[i].at;
    }
    Box Lesson::button( const int i ) const
    {
        if ( i >= 4 )
            return i == 4 ? _r->pay : i == 5 ? _r->ok : _r->cancel;
        const Part * const f = _r->frame[0];
        return _joins || !f || !_r->big[i][0].part ? Box{} : f->ref.box().moved( _r->icon[i].x0, _r->icon[i].y0 );
    }
    void Lesson::draw( const Canvas & c ) const
    {
        if ( under )
            under( c );
        else
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box(), sheet = _r->sheet.cut( all_ );
        for ( int y = sheet.y0; y < sheet.y1; ++y ) /* it would be black where its parts meet */
            std::fill( c.px + ( y - c.y ) * c.w + sheet.x0 - c.x, c.px + ( y - c.y ) * c.w + std::max( sheet.x1, sheet.x0 ) - c.x, PAPER );
        const auto shows = [&]( const Room::Shown & s ) {
            if ( s.part )
                put( c, all_, *s.part, s.x, s.y );
        };
        for ( int i = 0; i < _backs; ++i )
            shows( _r->back[i] );
        h4::words( c, _font, _r->title, _r->head, true, INK, GLINT );
        const auto many = [&]( const Box & b, const char * const s, const Font * const * const fonts, const int n, const bool middle ) {
            if ( !reaches( c, b ) || !s[0] )
                return;
            char row_[1300];
            int k = 0, rows = 0;
            for ( ; k < n; ++k ) /* the largest that has room */
                if ( rows = wrapped( *fonts[k], s, b.x1 - b.x0, row_, sizeof row_ ); rows * fonts[k]->height() <= b.y1 - b.y0 || k == n - 1 )
                    break;
            const Font & f = *fonts[k];
            int step = f.height(); /* too many rows even so ("Магия Природы I круга" under a course): closer, and not over the frame above */
            if ( rows > 1 && rows * step > b.y1 - b.y0 )
                step = std::max( step * 3 / 4, ( b.y1 - b.y0 - step ) / ( rows - 1 ) );
            int y = middle ? ( b.y0 + b.y1 - ( rows - 1 ) * step - f.height() ) / 2 : b.y0;
            for ( const char * r = row_; rows--; r += strlen( r ) + 1, y += step )
                h4::words( c, f, { b.x0, y, b.x1, y + f.height() }, r, true, INK, GLINT );
        };
        const Font * const text[] = { &_font, &_small, &_tiny };
        const Font * names = &_small; /* the same for all of them */
        for ( int i = 0; i < 4; ++i )
            if ( char row_[128]; _r->label[i][0] && !_r->name[i].empty() && wrapped( _small, _r->label[i], _r->name[i].x1 - _r->name[i].x0, row_, sizeof row_ ) * _small.height() > _r->name[i].y1 - _r->name[i].y0 )
                names = &_tiny;
        many( _r->text, _r->words, text, 3, true );
        for ( int i = 0; i < 4; ++i ) {
            if ( _r->frame[0] && _r->big[i][0].part )
                put( c, all_, *_r->frame[i == _on && !_joins && _r->of.skills > 1], _r->icon[i].x0, _r->icon[i].y0 );
            shows( _r->big[i][0] );
            shows( _r->big[i][1] );
            many( _r->name[i], _r->label[i], &names, 1, true );
        }
        if ( !_r->gold.empty() ) {
            char s[16];
            snprintf( s, sizeof s, "%ld", static_cast<long>( price() ) );
            h4::words( c, _small, _r->gold, s, true, INK, GLINT );
        }
        const bool plain = _joins || _r->of.form != Class::UNIVERSITY;
        const int fx = plain ? to( 121 ) : to( 15 ), fy = plain ? to( 41 ) : to( 15 );
        for ( int i = 0; i < _seats; ++i ) {
            const Room::Seat & s = _r->seat[i];
            if ( s.face )
                put( c, all_, *s.face, s.x + fx - s.face->ref.x0, s.y + fy - s.face->ref.y0 );
            const Part * const ring = s.ring[_joins ? 0 : chosen( i ) ? 1 : may( i ) || !s.face ? 0 : 2];
            if ( ring )
                put( c, all_, *ring, s.x, s.y );
        }
        for ( int i = 0; i < _seats && _r->inset; ++i ) {
            const Room::Seat & s = _r->seat[i];
            put( c, all_, *_r->inset, s.x, s.y );
            h4::words( c, _tiny, _r->count.moved( s.x, s.y ), _r->number[i], true, INK, GLINT );
        }
        const auto lies = [&]( const Part * const p, const Box & b ) {
            if ( p && !b.empty() )
                put( c, all_, *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        lies( _r->payed[!_r->pay.empty() && pays()], _r->pay );
        lies( _r->okay, _r->ok );
        lies( _r->no, _r->cancel );
        if ( _tells.is() )
            _tells.draw( c );
    }
    void Lesson::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Lesson::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    /* all that a choice changes, and not the frame around it */
    void Lesson::parts()
    {
        paint( _r->text );
        Box b{};
        const auto adds = [&b]( const Box & a ) { b = a.empty() ? b : b.empty() ? a : b.with( a ); };
        for ( int i = 0; i < 4; ++i ) {
            adds( button( i ).empty() ? Box{} : button( i ).with( button( i ).moved( 2, 2 ) ) );
            adds( { _r->name[i].x0, _r->name[i].y0 - SPILLS, _r->name[i].x1, _r->name[i].y1 + SPILLS } );
        }
        adds( _r->gold );
        adds( _r->pay );
        paint( b );
        b = {};
        for ( int i = 0; i < _seats; ++i )
            adds( { _r->seat[i].at.x0 - 14, _r->seat[i].at.y0 - 14, _r->seat[i].at.x1 + 14, _r->seat[i].at.y1 + 14 } );
        paint( b );
    }

    /* ---- what is done ---- */
    bool Lesson::shut()
    {
        const Box b = _tells.box();
        _tells.close();
        if ( !_ends )
            paint( b );
        return _ends;
    }
    void Lesson::tell( const char * const text )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = SHOW_H / 2;
        snprintf( s.text, sizeof s.text, "%s", text );
    }
    void Lesson::pick( const int i )
    {
        if ( _joins || i < 0 || i >= _r->of.skills || i == _on || button( i ).empty() )
            return;
        _on = i;
        if ( _r->of.form == Class::SCHOOL )
            for ( int k = 0; k < _seats; ++k )
                _among = may( k ) ? _among | 1u << k : _among & ~( 1u << k );
        compose();
        parts();
    }
    void Lesson::seatPick( const int i )
    {
        if ( _joins || i < 0 || i >= _seats || !may( i ) )
            return;
        if ( _r->of.form == Class::UNIVERSITY || _r->of.form == Class::ALTAR ) {
            if ( i == _who )
                return;
            _who = i;
        }
        else
            _among ^= 1u << i;
        compose();
        parts();
    }
    void Lesson::learn()
    {
        if ( _joins || !pays() || !_seats )
            return;
        const Class c = _r->of;
        const bool one = c.form == Class::UNIVERSITY || c.form == Class::ALTAR;
        /* the words before the altar is gone */
        tell( "" );
        Say & s = _r->say;
        if ( c.form == Class::UNIVERSITY )
            _world->phrase( "learned_skill_university.dialog", s.text, sizeof s.text );
        else
            _world->told( c, c.form == Class::HUT ? "accept" : c.form == Class::ALTAR ? "learned_skill" : "paid", s.text, sizeof s.text, c.form == Class::SCHOOL ? c.skill[_on] : -1 );
        int n = 0;
        for ( int i = 0; i < _seats; ++i ) {
            const int hero = chosen( i ) ? heroAt( c, i ) : -1;
            const int k = hero < 0 ? -1 : _world->teach( c, hero, _on );
            if ( k < 0 )
                continue;
            const Hero & h = _world->hero( hero );
            char was[56], name[56];
            snprintf( was, sizeof was, "%s", _r->label[0] );
            label( 0, k, h.skill[k] );
            snprintf( name, sizeof name, "%s", _r->label[0] );
            snprintf( _r->label[0], sizeof _r->label[0], "%s", was );
            if ( !n )
                replaced( s.text, sizeof s.text, "%skill_name", name );
            Say::Icon & to_ = s.icon[s.icons++];
            to_.well = h.skill[k];
            to_.framed = false;
            to_.set = static_cast<Say::Set>( Say::SKILL + familyOf( k ) );
            to_.name = hashed( WORD[k] );
            snprintf( to_.words, sizeof to_.words, "%.20s: %.32s", h.name[0] ? h.name : "a hero", name );
            if ( !n++ )
                words( s.text, sizeof s.text, hero );
            if ( one )
                break;
        }
        if ( !n )
            return;
        _ends = c.form == Class::GUILD || c.form == Class::HUT || c.form == Class::ALTAR;
        for ( int i = 0; i < _seats; ++i )
            if ( !may( i ) )
                _among &= ~( 1u << i );
        compose();
        parts();
        if ( _tells.open( *_pack, _small, s, 0, 0 ) )
            paint( _tells.box() );
    }

    void Lesson::point( const int x, const int y )
    {
        Box changed;
        if ( _tells.is() && _tells.point( x, y, changed ) )
            paint( changed );
    }
    Lesson::Did Lesson::click( const int x, const int y )
    {
        if ( _tells.is() )
            return shut() ? CLOSES : STAYS;
        if ( in( _r->cancel, x, y ) )
            return CLOSES;
        if ( in( _r->ok, x, y ) )
            return key( '\n' );
        if ( in( _r->pay, x, y ) )
            return key( 'b' );
        for ( int i = 0; i < 4; ++i )
            if ( in( button( i ), x, y ) )
                pick( i );
        int best = -1, far = 1 << 30; /* the boxes lie over one another a little */
        for ( int i = 0; i < _seats; ++i )
            if ( const Box & b = _r->seat[i].at; in( b, x, y ) ) {
                const int dx = x * 2 - b.x0 - b.x1, dy = y * 2 - b.y0 - b.y1;
                if ( dx * dx + dy * dy < far )
                    far = dx * dx + dy * dy, best = i;
            }
        seatPick( best );
        return STAYS;
    }
    Lesson::Did Lesson::key( const uint8_t k )
    {
        if ( _tells.is() )
            return shut() ? CLOSES : STAYS;
        if ( k == 27 )
            return CLOSES;
        if ( _joins )
            return k == 'b' && !_r->pay.empty() && pays() ? BRIBES : k == '\n' && !_r->ok.empty() ? CHARMS : STAYS;
        if ( k == '\n' && _r->of.form != Class::ALTAR )
            return CLOSES;
        if ( k == 'b' || k == '\n' ) {
            learn();
            return _ends && !_tells.is() ? CLOSES : STAYS; /* there was no memory to tell it */
        }
        if ( k >= '1' && k <= '4' )
            pick( k - '1' );
        else if ( k == '<' || k == '>' )
            for ( int i = _who + ( k == '<' ? -1 : 1 ); i >= 0 && i < _seats; i += k == '<' ? -1 : 1 )
                if ( may( i ) ) {
                    if ( _r->of.form == Class::UNIVERSITY || _r->of.form == Class::ALTAR )
                        seatPick( i );
                    break;
                }
        return STAYS;
    }
    void Lesson::ask( const int x, const int y )
    {
        if ( _tells.is() ) {
            if ( !_ends )
                shut();
            return;
        }
        tell( "" );
        Say & s = _r->say;
        for ( int i = 0; i < 4; ++i ) {
            const Box b = _joins && _r->big[i][0].part ? _r->big[i][0].part->ref.box().moved( _r->big[i][0].x, _r->big[i][0].y ) : button( i );
            if ( !in( b, x, y ) )
                continue;
            int k = _joins ? i ? int( DIPLOMACY ) : int( CHARM ) : _r->of.skill[i], well = 1;
            if ( _joins )
                well = _world->hero( _r->sway.hero[i] ).skill[k];
            else if ( const int hero = heroAt( _r->of, _who ); _r->of.form == Class::UNIVERSITY && hero >= 0 ) {
                const Lesson_ l = _world->lesson( _r->of, hero, i );
                k = l.skill, well = l.to;
            }
            char name[40];
            snprintf( name, sizeof name, "%s_%s", WORD[k], MASTERY[well] );
            Table t( _pack->store(), "table.skills" );
            while ( t.row() )
                if ( t.cell( 0 ).is( name ) ) {
                    copy( s.title, sizeof s.title, t.cell( 1 ) );
                    copy( s.text, sizeof s.text, t.cell( 2 ) );
                }
        }
        for ( int i = 0; i < _seats && !s.text[0]; ++i ) {
            if ( !in( _r->seat[i].at, x, y ) )
                continue;
            if ( _joins ) {
                for ( int how = 0, n = 0; how < 2; ++how )
                    for ( const Stack & k : _r->sway.who[how] )
                        if ( k.what != NONE && n++ == i )
                            snprintf( s.text, sizeof s.text, "%d %s", k.many, _world->creature( k.what ).name );
                break;
            }
            const int hero = heroAt( _r->of, i );
            if ( hero < 0 )
                break;
            const Lesson_::Fit fit = _world->lesson( _r->of, hero, _on ).fit;
            if ( _r->of.form != Class::UNIVERSITY && fit != Lesson_::YES ) {
                if ( _r->of.form == Class::HUT )
                    _world->phrase( fit == Lesson_::KNOWS ? "already_known.beastmaster" : "brain_full.beastmaster", s.text, sizeof s.text );
                else
                    _world->told( _r->of, _r->of.form == Class::ALTAR ? "help.denied" : _r->of.form == Class::SCHOOL && fit == Lesson_::LEARNT ? "help_visited" : _r->of.form == Class::SCHOOL && fit == Lesson_::KNOWS ? "help.already_knows" : "help.rejected", s.text, sizeof s.text, _r->of.form == Class::SCHOOL ? _r->of.skill[_on] : -1 );
                replaced( s.text, sizeof s.text, "%skill_name", _r->label[_on] );
                words( s.text, sizeof s.text, hero );
            }
            if ( !s.text[0] )
                snprintf( s.text, sizeof s.text, "%s", _world->hero( hero ).name );
        }
        if ( s.text[0] && _tells.open( *_pack, _small, s, 0, 0 ) )
            paint( _tells.box() );
    }

    const char * Lesson::wrong() const
    {
        if ( !_r->words[0] || strchr( _r->words, '%' ) || strchr( _r->words, '_' ) || ( !_r->title.empty() && !_r->head[0] ) )
            return "a word is missing";
        if ( _r->text.empty() || ( _r->ok.empty() && _r->pay.empty() ) )
            return "a part of the window has no place";
        bool left = false; /* a word that nobody replaced; "by 10%" is none */
        for ( const char * p = _r->say.text; _tells.is() && ( p = strchr( p, '%' ) ); ++p )
            left = left || ( p[1] >= 'A' && p[1] <= 'z' );
        if ( _tells.is() && ( left || ( !_r->say.text[0] && !_r->say.icons ) ) )
            return "what is told has no words";
        char row_[1300];
        if ( wrapped( _tiny, _r->words, _r->text.x1 - _r->text.x0, row_, sizeof row_ ) * _tiny.height() > _r->text.y1 - _r->text.y0 )
            return "the text is too long";
        for ( int i = 0; i < 4; ++i ) {
            if ( _r->big[i][0].part && !_r->big[i][0].part->data )
                return "the picture of a skill is missing";
            if ( !_r->name[i].empty() && ( !_r->label[i][0] || wrapped( _tiny, _r->label[i], _r->name[i].x1 - _r->name[i].x0, row_, sizeof row_ ) * _tiny.height() > _r->name[i].y1 - _r->name[i].y0 + 2 * SPILLS ) )
return "the name of a skill has no place";
        }
        for ( int i = 0; i < _seats; ++i ) {
            const Room::Seat & s = _r->seat[i];
            for ( const Part * const r : s.ring )
                if ( !r || !r->data )
                    return "a ring is missing";
            if ( ( _joins || heroAt( _r->of, i ) >= 0 ) && ( !s.face || !s.face->data ) )
                return "a face is missing";
            if ( s.at.x0 < 0 || s.at.y0 < 0 || s.at.x1 > SHOW_W || s.at.y1 > SHOW_H )
                return "a ring is outside";
        }
        return nullptr;
    }
}
