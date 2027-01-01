/*
 * pico-heroes - see skills.h: the window of a new level (the game's layers.dialog.choose_skill, 4/5 as large as all the others).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const WINDOW = "layers.dialog.choose_skill", *const BUTTON = "layers.button.skill_frame", *const OK = "layers.button.ok";
        const char * const SIDE[] = { "Background", "Top", "Left", "Right", "Bottom" };
        const char * const ICONS[FAMILIES] = { "tactics", "combat", "scouting", "nobility", "life", "order", "death", "chaos", "nature" };
        const char * const WELL[] = { "Advanced", "Expert", "Master", "Grandmaster" };
        constexpr int WIDE = 592, HIGH = 456, LEFT = ( SHOW_W - WIDE ) / 2, TOP = ( SHOW_H - HIGH ) / 2; /* 740 x 570 */
        void groupOf( const int k, const int size, char ( &to )[48] )
        {
            snprintf( to, sizeof to, "layers.icons.skills.%s.%d", ICONS[familyOf( k )], size );
        }
    }

    bool Choice::prepare( Pack & p )
    {
        const char * const names[] = { WINDOW, BUTTON };
        bool ok = groups( p, names, 2 );
        for ( int k = 0; k < FAMILIES; ++k )
            for ( const int size : { 52, 82 } ) {
                char name[48];
                groupOf( k, size, name );
                const char * const one = name;
                ok = groups( p, &one, 1 ) && ok;
            }
        return ok;
    }

    bool Choice::open( Pack & p, World & w, const int hero, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _hero = hero;
        _on = _many = 0;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the skills";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        const Hero & is = w.hero( hero );
        Head * h = p.group( WINDOW, 4, 5 );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        const auto box = [&]( const char * const layer ) {
            Part a = {};
            read( a, layer );
            bigFree( a.data );
            return a.ref.box().moved( LEFT, TOP );
        };
        for ( int i = 0; i < 5; ++i )
            read( _r->back[i], SIDE[i] );
        read( _r->rim, "Portrait_Frame" );
        read( _r->frame, "Current_Skills_Frame" );
        read( _r->harm, "Damage_Icon" );
        read( _r->health, "Hit_Point_Icon" );
        read( _r->mark, "Skill_Location_Highlight" );
        read( _r->scroll, "Text_Scroll" );
        const Box face = box( "hero_portrait" ), ok_ = box( "ok_button" );
        _r->name = box( "hero_name" );
        _r->head = box( "dialog_text" );
        _r->level = box( "New_Level_Text" );
        _r->harmText = box( "Damage_Text" );
        _r->healthText = box( "Hit_Point_Text" );
        for ( int i = 0; i < COLUMNS; ++i ) {
            char layer[16];
            snprintf( layer, sizeof layer, "Skill_%d", i + 1 );
            _r->column[i] = box( layer );
        }
        for ( int i = 0; i < MOST; ++i ) {
            char layer[16];
            snprintf( layer, sizeof layer, "Row_%d", i + 1 );
            _r->row[i] = i ? box( layer ) : _r->column[0];
        }
        _many = w.choices( hero, _offer );
        const Box first = box( "frame_1_of_3" );
        _r->wordsBy = box( "skill_text" ).moved( -first.x0, -first.y0 );
        _r->scrollBy = box( "Text_Scroll" ).moved( -first.x0, -first.y0 );
        for ( int i = 0; i < _many; ++i ) {
            char layer[32];
            snprintf( layer, sizeof layer, "frame_%d_of_%d", i + 1, _many );
            _r->offer[i] = box( layer );
        }
        bigFree( h );

        /* where a part of another file goes */
        const auto to = []( Part & a, const Box & b ) {
            a.ref.x1 = static_cast<int16_t>( a.ref.x1 - a.ref.x0 + b.x0 );
            a.ref.y1 = static_cast<int16_t>( a.ref.y1 - a.ref.y0 + b.y0 );
            a.ref.x0 = static_cast<int16_t>( b.x0 );
            a.ref.y0 = static_cast<int16_t>( b.y0 );
        };
        h = p.group( OK, 4, 5 );
        ok = ok && h;
        read( _r->ok, "released" );
        bigFree( h );
        to( _r->ok, ok_ );
        h = p.group( BUTTON, 4, 5 );
        ok = ok && h;
        read( _r->button[0], "Released" );
        read( _r->button[1], "Pressed" );
        const Box in_ = box( "icon" ).moved( -LEFT - _r->button[0].ref.x0, -TOP - _r->button[0].ref.y0 );
        bigFree( h );
        static const char * const TOWN_[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        char name[48];
        for ( int i = 0; i < TOWNS && ok && !_r->face.data; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.82", TOWN_[( w.schoolOf( hero ) + i ) % TOWNS] );
            h = p.group( name, 4, 5 );
            ok = h && partRead( p, _r->face, h, is.face );
            bigFree( h );
        }
        to( _r->face, face );
        for ( int i = 0; i < _many; ++i ) {
            const int k = _offer[i];
            groupOf( k, 82, name );
            h = p.group( name, 4, 5 );
            ok = ok && h;
            read( _r->big[i][0], WORD[k] );
            if ( is.skill[k] )
                read( _r->big[i][1], WELL[is.skill[k] - 1] );
            bigFree( h );
            for ( Part & a : _r->big[i] )
                to( a, a.ref.box().moved( _r->offer[i].x0 + in_.x0, _r->offer[i].y0 + in_.y0 ) );
        }
        /* only what may be seen: what it knows, and what it may know then */
        for ( int f = 0; f < FAMILIES; ++f ) {
            bool some = false;
            for ( int k = 0; k < SKILLS; ++k )
                some = some || ( familyOf( k ) == f && ( is.skill[k] || std::find( _offer, _offer + _many, k ) != _offer + _many ) );
            if ( !some )
                continue;
            groupOf( f, 52, name );
            h = p.group( name, 4, 5 );
            ok = ok && h;
            for ( int k = 0; k < SKILLS; ++k )
                if ( familyOf( k ) == f && ( is.skill[k] || std::find( _offer, _offer + _many, k ) != _offer + _many ) )
                    read( _r->small[k], WORD[k] );
            for ( int i = 0; i < MOST - 1; ++i )
                read( _r->well[f][i], WELL[i] );
            bigFree( h );
            h3::alive();
        }
        {
            Table t( p.store(), "table.skills" );
            while ( t.row() )
                for ( int i = 0; i < _many; ++i ) {
                    snprintf( name, sizeof name, "%s_%s", WORD[_offer[i]], MASTERY[is.skill[_offer[i]] + 1] );
                    if ( t.cell( 0 ).is( name ) )
                        copy( _r->skill[i], sizeof _r->skill[i], t.cell( 1 ) );
                }
        }
        snprintf( _r->called, sizeof _r->called, "%s", is.name );
        w.phrase( "skill_choice_choose_skill.misc", _r->title, sizeof _r->title );
        ok = ok && _large.open( p.store(), "font.prose_antique.24" ) && _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" ) && _tiny.open( p.store(), "font.prose_antique.12" );
        if ( ok )
            compose();
        else
            close();
        return ok;
    }
    void Choice::close()
    {
        if ( !_r )
            return;
        _tells.close();
        const auto drop = []( auto & list ) {
            for ( Part & a : list )
                bigFree( a.data );
        };
        drop( _r->back );
        drop( _r->button );
        drop( _r->small );
        for ( auto & a : _r->big )
            drop( a );
        for ( auto & a : _r->well )
            drop( a );
        for ( Part * const a : { &_r->rim, &_r->face, &_r->frame, &_r->harm, &_r->health, &_r->mark, &_r->scroll, &_r->ok } )
            bigFree( a->data );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
        _small.close();
        _tiny.close();
    }

    /* what it is with the one that is chosen now */
    void Choice::compose()
    {
        const Hero & h = _world->hero( _hero );
        uint8_t has[SKILLS];
        memcpy( has, h.skill, sizeof has );
        if ( _many )
            ++has[_offer[_on]];
        char key[24], word[32];
        snprintf( key, sizeof key, "%s", CLASS[std::min( tradeOf( has, h.trade ), CLASSES - 1 )] );
        if ( !_world->phrase( key, word, sizeof word ) )
            snprintf( word, sizeof word, "%s", key );
        _world->phrase( "skill_choice_new_class.misc", _r->text, sizeof _r->text );
        replaced( _r->text, sizeof _r->text, "%hero_name", h.name );
        replaced( _r->text, sizeof _r->text, "%hero_class", word );
        snprintf( word, sizeof word, "%d", _world->deeds( _hero ).level + 1 );
        replaced( _r->text, sizeof _r->text, "%level", word );
    }

    /* a row for each family, as they come */
    template <typename D> void Choice::rows( const D & does ) const
    {
        const Hero & h = _world->hero( _hero );
        int8_t row[FAMILIES];
        uint8_t used[MOST] = {};
        std::fill( row, row + FAMILIES, static_cast<int8_t>( -1 ) );
        int n = 0;
        for ( int k = 0; k < SKILLS; ++k ) {
            const int is = h.skill[k] + ( _many && _offer[_on] == k );
            if ( !is )
                continue;
            int8_t & r = row[familyOf( k )];
            if ( r < 0 && n < MOST )
                r = static_cast<int8_t>( n++ );
            if ( r < 0 || used[r] >= COLUMNS )
                continue;
            const Box b = _r->column[used[r]++];
            does( k, is, b.moved( 0, _r->row[r].y0 - b.y0 ) );
        }
    }

    void Choice::draw( const Canvas & c ) const
    {
        if ( under )
            under( c );
        else
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        for ( const Part & a : _r->back )
            put( c, all_, a, LEFT, TOP );
        put( c, all_, _r->face );
        put( c, all_, _r->rim, LEFT, TOP );
        words( c, _font, _r->name, _r->called, true, INK, GLINT );
        words( c, _large, _r->head, _r->title, true, INK, GLINT );
        if ( reaches( c, _r->level ) ) {
            char row[320];
            const int n = std::min( wrapped( _small, _r->text, _r->level.x1 - _r->level.x0, row, sizeof row ), 2 ), high = _small.height();
            const char * s = row;
            for ( int i = 0; i < n; ++i, s += strlen( s ) + 1 )
                words( c, _small, { _r->level.x0, _r->level.y0 + i * high, _r->level.x1, _r->level.y0 + ( i + 1 ) * high }, s, true, INK, GLINT );
        }
        put( c, all_, _r->harm, LEFT, TOP );
        put( c, all_, _r->health, LEFT, TOP );
        const int over = _world->deeds( _hero ).level; /* over the first */
        char s[24];
        snprintf( s, sizeof s, "%d-%d", 16 + 16 * over / 10, 24 + 24 * over / 10 );
        words( c, _small, _r->harmText, s, true, INK, GLINT );
        snprintf( s, sizeof s, "%d", 100 + 10 * over + _world->deeds( _hero ).body );
        words( c, _small, _r->healthText, s, true, INK, GLINT );
        rows( [&]( const int k, const int is, const Box & b ) {
            if ( !reaches( c, b ) ) /* the pictures are a little higher than their places */
                return;
            put( c, all_, _r->small[k], b.x0, b.y0 );
            if ( is > 1 )
                put( c, all_, _r->well[familyOf( k )][is - 2], b.x0, b.y0 );
        } );
        put( c, all_, _r->frame, LEFT, TOP );
        if ( _many )
            rows( [&]( const int k, int, const Box & b ) {
                if ( k == _offer[_on] )
                    put( c, all_, _r->mark, LEFT + b.x0 - _r->column[0].x0, TOP + b.y0 - _r->column[0].y0 );
            } );
        for ( int i = 0; i < _many; ++i ) {
            const Box & b = _r->offer[i];
            const Part & a = _r->button[i == _on];
            put( c, all_, a, b.x0 - _r->button[0].ref.x0, b.y0 - _r->button[0].ref.y0 );
            put( c, all_, _r->big[i][0] );
            put( c, all_, _r->big[i][1] );
            put( c, all_, _r->scroll, _r->scrollBy.x0 + b.x0 - _r->scroll.ref.x0, _r->scrollBy.y0 + b.y0 - _r->scroll.ref.y0 );
            const Box on = _r->wordsBy.moved( b.x0, b.y0 );
            if ( !reaches( c, on ) )
                continue;
            const Font & f = _small.width( _r->skill[i] ) <= on.x1 - on.x0 ? _small : _tiny;
            char row[96];
            const int n = std::min( wrapped( f, _r->skill[i], on.x1 - on.x0, row, sizeof row ), 2 ), high = f.height(), y = ( on.y0 + on.y1 - n * high ) / 2;
            const char * t = row;
            for ( int j = 0; j < n; ++j, t += strlen( t ) + 1 )
                words( c, f, { on.x0, y + j * high, on.x1, y + ( j + 1 ) * high }, t, true, INK, GLINT );
        }
        put( c, all_, _r->ok );
        if ( _tells.is() )
            _tells.draw( c );
    }
    void Choice::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Choice::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    void Choice::pick( const int i )
    {
        if ( i < 0 || i >= _many || i == _on )
            return;
        const int was = _on;
        _on = i;
        compose();
        paint( _r->offer[was].with( _r->offer[was].moved( 2, 2 ) ) );
        paint( _r->offer[i].with( _r->offer[i].moved( 2, 2 ) ) );
        paint( _r->level );
        paint( _r->frame.ref.box().moved( LEFT, TOP ) );
    }
    void Choice::shut()
    {
        const Box b = _tells.box();
        _tells.close();
        paint( b );
    }
    void Choice::point( const int x, const int y )
    {
        Box changed;
        if ( _tells.is() && _tells.point( x, y, changed ) )
            paint( changed );
    }
    bool Choice::click( const int x, const int y )
    {
        if ( _tells.is() ) {
            shut();
            return false;
        }
        for ( int i = 0; i < _many; ++i )
            if ( in( _r->offer[i], x, y ) || in( _r->scrollBy.moved( _r->offer[i].x0, _r->offer[i].y0 ), x, y ) )
                pick( i );
        return in( _r->ok.ref.box(), x, y );
    }
    bool Choice::key( const uint8_t k )
    {
        if ( _tells.is() ) {
            shut();
            return false;
        }
        if ( k >= '1' && k <= '3' )
            pick( k - '1' );
        else if ( ( k == '<' || k == '>' ) && _many )
            pick( std::clamp( _on + ( k == '<' ? -1 : 1 ), 0, _many - 1 ) );
        return k == '\n';
    }
    void Choice::ask( const int x, const int y )
    {
        if ( _tells.is() )
            return shut();
        int k = -1, well = 0;
        for ( int i = 0; i < _many; ++i )
            if ( in( _r->offer[i], x, y ) )
                k = _offer[i], well = _world->hero( _hero ).skill[k] + 1;
        rows( [&]( const int k_, const int is, const Box & b ) {
            if ( in( b, x, y ) )
                k = k_, well = is;
        } );
        if ( k < 0 )
            return;
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = SHOW_H / 2;
        char name[40];
        snprintf( name, sizeof name, "%s_%s", WORD[k], MASTERY[well] );
        Table t( _pack->store(), "table.skills" );
        while ( t.row() )
            if ( t.cell( 0 ).is( name ) ) {
                copy( s.title, sizeof s.title, t.cell( 1 ) );
                copy( s.text, sizeof s.text, t.cell( 2 ) );
            }
        if ( _tells.open( *_pack, _small, s, 0, 0 ) )
            paint( _tells.box() );
    }

    const char * Choice::wrong() const
    {
        for ( const Box & b : { _r->name, _r->head, _r->level, _r->harmText, _r->healthText, _r->wordsBy, _r->column[COLUMNS - 1], _r->row[MOST - 1], _r->ok.ref.box(), _r->face.ref.box() } )
            if ( b.empty() )
                return "a part of the window has no place";
        if ( !_r->title[0] || !_r->text[0] || strchr( _r->text, '%' ) || strchr( _r->text, '_' ) )
            return "a word is missing";
        if ( !_r->face.data || !_r->ok.data || !_r->button[0].data || !_r->button[1].data )
            return "a picture is missing";
        char row[320];
        if ( wrapped( _small, _r->text, _r->level.x1 - _r->level.x0, row, sizeof row ) > 2 )
            return "the text of the level is too long";
        for ( int i = 0; i < _many; ++i ) {
            const Hero & h = _world->hero( _hero );
            if ( !_r->skill[i][0] || !_r->big[i][0].data || ( h.skill[_offer[i]] && !_r->big[i][1].data ) || _r->offer[i].empty() )
                return "an offer is not all there";
            if ( wrapped( _tiny, _r->skill[i], _r->wordsBy.x1 - _r->wordsBy.x0, row, sizeof row ) > 2 )
                return "the name of a skill is too long";
        }
        const char * bad = nullptr;
        int n = 0, all = 0;
        rows( [&]( const int k, const int is, const Box & ) {
            ++n;
            if ( !_r->small[k].data || ( is > 1 && !_r->well[familyOf( k )][is - 2].data ) )
                bad = "a small picture is missing";
        } );
        for ( int k = 0; k < SKILLS; ++k )
            all += _world->hero( _hero ).skill[k] || ( _many && k == _offer[_on] );
        return bad ? bad : n != all ? "a skill has no place" : nullptr;
    }
}
