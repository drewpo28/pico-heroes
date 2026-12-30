/*
 * pico-heroes - see h4.h: a window of the game's over the map. It is put together as the game does it, of its own parts: a frame, a sheet
 * of paper for the text, pictures with words under them, the buttons; all of it 4/5 as large, as the panels are.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "figure.h"
#include "sheet.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <new>

namespace h4
{
    namespace
    {
        const char *const BOX = "layers.dialog.generic", *const PAPER = "layers.text_background.large", *const SLIP = "layers.text_background.small" /* for a few rows */, *const TITLE = "layers.dialog.title", *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel",
                          *const CHEST = "layers.dialog.treasure_chest", *const RUNS = "layers.dialog.enemy_runs";
        /* by Say::Set */
        const char * const ICON[] = { "layers.icons.materials.64", "layers.icons.stats.82", "layers.icons.morale.82", "layers.icons.artifacts.item", "layers.icons.artifacts.armor", "layers.icons.artifacts.weapon", "layers.icons.creatures.52",
                                      "layers.icons.spells.life.52", "layers.icons.spells.order.52", "layers.icons.spells.death.52", "layers.icons.spells.chaos.52", "layers.icons.spells.nature.52",
                                      "layers.icons.skills.tactics.52", "layers.icons.skills.combat.52", "layers.icons.skills.scouting.52", "layers.icons.skills.nobility.52", "layers.icons.skills.life.52", "layers.icons.skills.order.52",
                                      "layers.icons.skills.death.52", "layers.icons.skills.chaos.52", "layers.icons.skills.nature.52", "layers.icons.artifacts.special",
                                      "layers.icons.hero.life.52", "layers.icons.hero.order.52", "layers.icons.hero.death.52", "layers.icons.hero.chaos.52", "layers.icons.hero.nature.52", "layers.icons.hero.might.52" };
        const char *const RINGS = "layers.icons.creature_rings", *const RIM = "layers.button.frame_52";
        const char * const MARK[] = { "Advanced", "Expert", "Master", "Grandmaster" };
        bool isFace( const int set )
        {
            return set == Say::CREATURE || set >= Say::FACE;
        }
        static_assert( sizeof ICON / sizeof *ICON == Say::SETS );
        /* a frame's parts: the corners come last, over the sides */
        enum { FILL, TOP, LEFT, RIGHT, BOTTOM, TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_RIGHT };
        const char * const PART[9] = { "background", "top", "left", "right", "bottom", "top_left", "top_right", "bottom_left", "bottom_right" };
        enum { C_BACK, C_GOLD, C_GOLD_ON, C_LEARN, C_LEARN_ON, C_GOLD_LABEL, C_LEARN_LABEL, C_TEXT };
        /* the same places: a background, three buttons in turn as they are and lit, where the text is */
        const char * const RUNS_PART[8] = { "background", "run_released", "run_highlighted", "fight_released", "fight_highlighted", "quick_combat_released", "quick_combat_highlighted", "text" };
        const char * const CHEST_PART[8] = { "background", "gold_released", "gold_highlighted", "experience_released", "experience_highlighted", "gold_label", "experience_label", "dialog_text" };

        constexpr int NUM = 4, DEN = 5, SPACE = 8, WIDE = 520, CAPTION = 128, LAP = 1;
        constexpr uint16_t BLACK = 0x0020, LIGHT = 0xCE59, WHITE = 0xFFFF;

        uint32_t hashed( const char * const s )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ) );
        }
        const Ref * find( const Head * const h, const uint32_t name )
        {
            for ( int i = 0; h && i < h->refs; ++i )
                if ( const Ref * const r = const_cast<Head *>( h )->ref() + i; r->name == name )
                    return r;
            return nullptr;
        }
        int wide( const Box & b )
        {
            return b.x1 - b.x0;
        }
        int high( const Box & b )
        {
            return b.y1 - b.y0;
        }
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }
        Box around( const int x, const int y, const int w, const int h )
        {
            return { x, y, x + w, y + h };
        }
    }

    bool Notice::prepare( Pack & p )
    {
        bool ok = true;
        const auto group = [&]( const char * const g ) {
            Head * const h = p.group( g, NUM, DEN );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        };
        for ( const char * const g : { BOX, PAPER, SLIP, TITLE, OK, CANCEL, CHEST, RUNS, RINGS, RIM } )
            group( g );
        for ( const char * const g : ICON )
            group( g );
        for ( const char * const g : SCHOOL ) {
            char name[48];
            snprintf( name, sizeof name, "layers.control.creature_model.%s", g );
            group( name );
        }
        return p.sync() && ok;
    }

    /* every fourth pixel of the parts that are in most windows, and some of what comes now and then */
    void Notice::count( Pack & p, uint16_t * const canvas )
    {
        const Canvas c{ canvas, 0, 0, 128, 64 };
        for ( const char * const g : { BOX, PAPER, TITLE, OK, CHEST, ICON[0] } ) {
            Head * const h = p.group( g, NUM, DEN );
            for ( int i = 0; h && i < h->refs; ++i ) {
                const Ref & r = h->ref()[i];
                uint8_t * const data = r.bytes ? static_cast<uint8_t *>( h3::roomAlloc( r.bytes + 4 ) ) : nullptr;
                if ( data && p.read( r.at, data, r.bytes ) ) {
                    memset( canvas, 0, c.w * c.h * sizeof *canvas );
                    skinDraw( c, c.box(), r, data, true, -r.x0, -r.y0 );
                    for ( int k = 0; k < c.w * c.h; k += 3 )
                        if ( const uint16_t v = canvas[k] )
                            h3::paletteCount( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3, 2 );
                }
                bigFree( data );
            }
            bigFree( h );
            h3::alive();
        }
    }

    int faceIn( Pack & p, const World & w, const int hero )
    {
        static struct
        {
            uint32_t face;
            uint8_t from, is;
        } known[64] H3_COLD; /* asked for each piece of a picture */
        const int own = w.schoolOf( hero ) % TOWNS;
        const uint32_t face = w.hero( hero ).face;
        auto & k = known[face % 64];
        if ( k.face == face && k.from == own + 1 )
            return k.is;
        for ( int i = 0; face && i < TOWNS; ++i ) {
            char name[48];
            snprintf( name, sizeof name, "%s", ICON[Say::FACE + ( own + i ) % TOWNS] );
            Head * const h = p.group( name, NUM, DEN );
            const bool has = h && find( h, face );
            bigFree( h );
            if ( has ) {
                k = { face, static_cast<uint8_t>( own + 1 ), static_cast<uint8_t>( ( own + i ) % TOWNS ) };
                return k.is;
            }
        }
        return own;
    }

    bool partRead( const Pack & p, Part & to, const Head * const h, const uint32_t name )
    {
        const Ref * const r = find( h, name );
        to = {};
        if ( !r )
            return true;
        to.ref = *r;
        if ( !r->bytes )
            return true;
        to.data = static_cast<uint8_t *>( h3::roomAlloc( r->bytes + 4 ) );
        if ( !to.data )
            lastError = "no memory for a picture of the game's panels";
        return to.data && const_cast<Pack &>( p ).read( r->at, to.data, r->bytes );
    }

    bool frameRead( Pack & p, Frame & f, const char * const group )
    {
        Head * const h = p.group( group, NUM, DEN );
        bool ok = h != nullptr;
        f = {};
        for ( int i = 0; i < 9 && ok; ++i ) {
            ok = partRead( p, f.part[i], h, hashed( PART[i] ) );
            if ( i != FILL )
                f.all = f.all.with( f.part[i].ref.box() );
        }
        const Ref *const fill = find( h, hashed( "background_rect" ) ), *const inside = find( h, hashed( "client_area" ) );
        f.fill = fill ? fill->box() : f.all;
        f.inside = inside ? inside->box() : f.all;
        bigFree( h );
        return ok;
    }

    void frameDrop( Frame & f )
    {
        for ( Part & a : f.part )
            bigFree( a.data );
        f = {};
    }

    bool Slider::read( Pack & p )
    {
        static const char * const NAME[4] = { "background", "up_released", "down_released", "thumb" };
        Head * const h = p.group( "layers.control.vertical_scroll", NUM, DEN );
        bool ok = h != nullptr;
        for ( int i = 0; i < 4 && ok; ++i )
            ok = part[i].data || partRead( p, part[i], h, hashed( NAME[i] ) );
        bigFree( h );
        return ok;
    }
    void Slider::drop()
    {
        for ( Part & a : part ) {
            bigFree( a.data );
            a = {};
        }
    }
    void Slider::draw( const Canvas & c, const Box & t, const int first, const int seen, const int many ) const
    {
        if ( many <= seen || t.cut( c.box() ).empty() )
            return;
        const auto at = [&]( const Part & p, const int y, const Box & clip ) {
            if ( p.data )
                skinDraw( c, clip.cut( c.box() ), p.ref, p.data, true, t.x0, y - p.ref.y0 );
        };
        const int top = std::min( high( part[1].ref.box() ), high( t ) / 2 ), low = std::min( high( part[2].ref.box() ), high( t ) / 2 );
        const Box between{ t.x0, t.y0 + top, t.x1, t.y1 - low };
        const int by = std::max( 1, high( part[0].ref.box() ) - 2 ), thumb = high( part[3].ref.box() );
        for ( int y = between.y0 - 1; y < between.y1; y += by )
            at( part[0], y, between );
        at( part[1], t.y0, t );
        at( part[2], between.y1, t );
        if ( high( between ) > thumb )
            at( part[3], between.y0 + ( high( between ) - thumb ) * first / ( many - seen ), between );
    }
    int Slider::hit( const Box & t, const int x, const int y, const int seen )
    {
        if ( !in( t, x, y ) )
            return 0;
        const int end = std::min( 40, high( t ) / 3 );
        return y < t.y0 + end ? -1 : y >= t.y1 - end ? 1 : y < ( t.y0 + t.y1 ) / 2 ? 1 - seen : seen - 1;
    }

    int Notice::wrap( const char * const s, const int most, char * const to, const int room ) const
    {
        return wrapped( *_font, s, most, to, room );
    }
    /* the text in rows of so many pixels, each a string; the longest words are cut */
    int wrapped( const Font & font, const char * s, const int most, char * const to, const int room )
    {
        int n = 0, at = 0;
        while ( *s ) {
            char row[128];
            size_t len = 0, fits = 0;
            for ( ;; ) {
                const char c = s[len];
                if ( !c || c == '\n' || c == ' ' || c == '\r' ) {
                    row[len] = 0;
                    if ( fits && font.width( row ) > most )
                        break;
                    fits = len;
                    if ( c != ' ' )
                        break;
                }
                if ( len + 1 >= sizeof row )
                    break;
                row[len] = c;
                ++len;
            }
            if ( !fits && s[0] != '\n' && s[0] != '\r' )
                fits = len;
            if ( at + static_cast<int>( fits ) + 1 > room )
                break;
            memcpy( to + at, s, fits );
            at += static_cast<int>( fits );
            to[at++] = 0;
            ++n;
            s += fits;
            if ( *s == '\r' )
                ++s;
            if ( *s )
                ++s;
        }
        return n;
    }
    int Notice::widest( const char * p, const int n ) const
    {
        int w = 0;
        for ( int i = 0; i < n; ++i, p += strlen( p ) + 1 )
            w = std::max( w, _font->width( p ) );
        return w;
    }

    bool Notice::open( Pack & p, const Font & f, const Say & s, const int x, const int y )
    {
        close();
        _pack = &p;
        _font = &f;
        _say = &s;
        _p = static_cast<Pictures *>( h3::roomAlloc( sizeof( Pictures ) ) );
        bool ok = _p != nullptr;
        if ( !ok )
            lastError = "no memory for a window";
        else
            memset( static_cast<void *>( _p ), 0, sizeof( Pictures ) );
        const auto group = [&]( const char * const name, const auto & loads ) {
            Head * const h = ok ? p.group( name, NUM, DEN ) : nullptr;
            ok = h && loads( h );
            bigFree( h );
        };
        const auto button = [&]( Part ( &to )[3] ) {
            return [&]( const Head * const h ) { return partRead( *_pack, to[0], h, hashed( "released" ) ) && partRead( *_pack, to[1], h, hashed( "highlighted" ) ) && partRead( *_pack, to[2], h, hashed( "disabled" ) ); };
        };
        group( OK, button( _p->ok ) );
        if ( s.kind == Say::CHEST )
            group( CHEST, [&]( const Head * const h ) {
                for ( int i = 0; i < 8; ++i )
                    if ( !partRead( *_pack, _p->chest[i], h, hashed( CHEST_PART[i] ) ) )
                        return false;
                return partRead( *_pack, _p->title, h, hashed( "title" ) );
            } );
        else if ( s.kind == Say::RUNS )
            group( RUNS, [&]( const Head * const h ) {
                for ( int i = 0; i < 8; ++i )
                    if ( !partRead( *_pack, _p->chest[i], h, hashed( RUNS_PART[i] ) ) )
                        return false;
                return true;
            } );
        else {
            ok = ok && frameRead( p, _p->box, BOX ) && ( ( !s.text[0] && !s.rows ) || frameRead( p, _p->paper, !s.rows && wrap( s.text, WIDE, _p->text, sizeof _p->text ) * f.height() < 48 ? SLIP : PAPER ) );
            if ( s.title[0] )
                group( TITLE, [&]( const Head * const h ) { return partRead( *_pack, _p->banner, h, hashed( "banner" ) ) && partRead( *_pack, _p->title, h, hashed( "text" ) ); } );
            if ( s.kind == Say::ASKS || s.kind == Say::CHOOSES )
                group( CANCEL, button( _p->cancel ) );
            for ( int set = 0; set < Say::SETS; ++set ) {
                bool any = false;
                for ( int i = 0; i < s.icons; ++i )
                    any = any || s.icon[i].set == set;
                if ( !any )
                    continue;
                group( ICON[set], [&]( const Head * const h ) {
                    for ( int i = 0; i < s.icons; ++i )
                        if ( const Ref * const r = s.icon[i].set == set ? find( h, s.icon[i].name ) : nullptr; r && r->bytes ) {
                            Part & to = _p->icon[i];
                            to.ref = *r;
                            to.data = static_cast<uint8_t *>( h3::roomAlloc( r->bytes + 4 ) );
                            if ( !to.data || !p.read( r->at, to.data, r->bytes ) )
                                return false;
                            if ( s.icon[i].well > 1 && !partRead( p, _p->mark[i], h, hashed( MARK[std::min<int>( s.icon[i].well, 5 ) - 2] ) ) )
                                return false;
                        }
                    return true;
                } );
            }
            bool rings = false, rims = false;
            for ( int i = 0; i < s.icons && ok; ++i ) {
                rings = rings || isFace( s.icon[i].set );
                rims = rims || s.icon[i].framed;
                for ( int k = 0; s.icon[i].set >= Say::FACE && !_p->icon[i].data && k < TOWNS && ok; ++k ) /* a map may give a hero the face of another school */
                    if ( Head * const h = p.group( ICON[Say::FACE + k], NUM, DEN ) ) {
                        ok = !find( h, s.icon[i].name ) || partRead( p, _p->icon[i], h, s.icon[i].name );
                        bigFree( h );
                    }
            }
            const auto around_ = [&]( const char * const name, Part & to, const char * const layer, const char * const inside, Box & in_ ) {
                group( name, [&]( const Head * const h ) {
                    const Ref * const r = find( h, hashed( inside ) );
                    if ( !r || !partRead( *_pack, to, h, hashed( layer ) ) )
                        return false;
                    in_ = r->box().moved( -to.ref.x0, -to.ref.y0 );
                    return true;
                } );
            };
            if ( rings )
                around_( RINGS, _p->ring, "drag_border", "portrait", _p->face );
            if ( rims )
                around_( RIM, _p->rim, "released", "icon", _p->frame );
        }
        if ( ok && s.lives ) {
            char name[48];
            snprintf( name, sizeof name, "layers.control.creature_model.%s", SCHOOL[s.of[0]] );
            Head * const h = p.group( name, NUM, DEN );
            ok = h && partRead( p, _p->ground, h, hashed( s.of[0] == 1 ? "Layer 1" : "background" ) );
            bigFree( h );
            if ( void * const live = bigAlloc( sizeof( Figures ) ) )
                _p->live = new ( live ) Figures{};
        }
        if ( !ok ) {
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
        place();
        if ( _page < _rows ) {
            if ( !_p->slider.read( p ) ) {
                const char * const why = lastError;
                close();
                lastError = why;
                return false;
            }
            place(); /* with the slider */
        }
        /* over what it is about, as far as the screen has room */
        const int w = wide( _box ), h = high( _box );
        const int left = std::clamp( s.x - x - w / 2, 0, std::max( 0, SHOW_W - w ) ), top = std::clamp( s.y - y - h, 0, std::max( 0, SHOW_H - h ) );
        for ( Box * const b : { &_box, &_text, &_paper, &_track, &_yes, &_no, &_list, &_show } )
            *b = b->moved( left, top );
        for ( Box & b : _icon )
            b = b.moved( left, top );
        for ( Box & b : _word )
            b = b.moved( left, top );
        if ( _p->live )
            _p->live->set( 0, s.row[0], _show, 1 );
        return true;
    }
    bool Notice::step( const uint32_t ms, Box & changed )
    {
        return _p && _p->live && _p->live->step( ms, changed );
    }

    void Notice::close()
    {
        if ( _p ) {
            const auto drop = []( Part & a ) { bigFree( a.data ); };
            for ( Frame * const f : { &_p->box, &_p->paper } )
                frameDrop( *f );
            if ( _p->live )
                _p->live->close();
            bigFree( _p->live );
            for ( Part * const a : { &_p->banner, &_p->title, &_p->ground } )
                drop( *a );
            _p->slider.drop();
            for ( Part & a : _p->ok )
                drop( a );
            for ( Part & a : _p->cancel )
                drop( a );
            for ( Part & a : _p->icon )
                drop( a );
            for ( Part & a : _p->mark )
                drop( a );
            drop( _p->ring );
            drop( _p->rim );
            for ( Part & a : _p->chest )
                drop( a );
            bigFree( _p );
        }
        *this = {};
    }

    Box Notice::whole( const int i, Box & in ) const
    {
        const Say::Icon & k = _say->icon[i];
        const Box b = _p->icon[i].ref.box();
        const bool rings = isFace( k.set );
        if ( !rings && !k.framed )
            return in = around( 0, 0, wide( b ), high( b ) );
        in = rings ? _p->face : _p->frame;
        return around( 0, 0, wide( ( rings ? _p->ring : _p->rim ).ref.box() ), high( ( rings ? _p->ring : _p->rim ).ref.box() ) );
    }

    /* where everything is, from 0, 0 on */
    void Notice::place()
    {
        const Say & s = *_say;
        const int line = _font->height();
        if ( s.kind == Say::CHEST ) {
            const auto at = [this]( const int i ) { return _p->chest[i].ref.box(); };
            _box = at( C_BACK );
            _text = at( C_TEXT );
            _word[ICONS] = _p->title.ref.box();
            snprintf( _p->words[ICONS], sizeof _p->words[ICONS], "%s", s.title );
            _rows = wrap( s.text, wide( _text ), _p->text, sizeof _p->text );
            for ( int i = 0; i < 2; ++i ) {
                _word[i] = at( C_GOLD_LABEL + i );
                _lines[i] = wrap( i ? s.right : s.left, wide( _word[i] ), _p->words[i], sizeof _p->words[i] );
            }
            Head * const h = _pack->group( CHEST, NUM, DEN );
            const Ref * const r = find( h, hashed( "ok_button" ) );
            _yes = around( r ? r->x0 : 250, r ? r->y0 : 312, wide( _p->ok[0].ref.box() ), high( _p->ok[0].ref.box() ) );
            bigFree( h );
            return;
        }
        if ( s.kind == Say::RUNS ) {
            _box = _p->chest[C_BACK].ref.box();
            _text = _p->chest[C_TEXT].ref.box();
            _rows = wrap( s.text, wide( _text ), _p->text, sizeof _p->text );
            Head * const h = _pack->group( RUNS, NUM, DEN );
            static const char * const LABEL[3] = { "run_text", "fight_text", "quick_combat_text" };
            for ( int i = 0; i < 3; ++i ) {
                const Ref * const r = find( h, hashed( LABEL[i] ) );
                _word[i] = r ? r->box() : Box{};
                snprintf( _p->words[i], sizeof _p->words[i], "%s", s.row[i] );
                _icon[i] = _p->chest[C_GOLD + 2 * i].ref.box().with( _p->chest[C_GOLD_ON + 2 * i].ref.box() );
            }
            bigFree( h );
            return;
        }
        const Frame & f = _p->box;
        const int left = f.inside.x0 - f.all.x0, right = f.all.x1 - f.inside.x1, top = f.inside.y0 - f.all.y0, bottom = f.all.y1 - f.inside.y1;
        const Frame & g = _p->paper;
        const int pl = g.inside.x0 - g.all.x0, pr = g.all.x1 - g.inside.x1, pt = g.inside.y0 - g.all.y0, pb = g.all.y1 - g.inside.y1;
        /* long texts leave less for the rest: they are as wide as they may be */
        _rows = wrap( s.text, WIDE, _p->text, sizeof _p->text );
        if ( !_page )
            _page = _rows;
        const bool slides = _p->slider.part[0].data != nullptr;
        const int textW = widest( _p->text, _rows ) + ( slides ? Slider::WIDE + SPACE : 0 ), textH = _page * line;
        int inner = 0;
        const Box banner = _p->banner.ref.box();
        if ( s.title[0] )
            inner = wide( banner );
        if ( _rows )
            inner = std::max( inner, textW + pl + pr );
        int listW = 0;
        for ( int i = 0; i < s.rows && s.kind == Say::CHOOSES; ++i )
            listW = std::max( listW, _font->width( s.row[i] ) + 16 );
        if ( listW )
            inner = std::max( inner, listW + pl + pr );
        /* the pictures in one line, or in two */
        int cell[ICONS] = {}, tall = 0, words = 0;
        for ( int i = 0; i < s.icons; ++i ) {
            Box in_;
            const Box b = whole( i, in_ );
            _lines[i] = wrap( s.icon[i].words, CAPTION, _p->words[i], sizeof _p->words[i] );
            cell[i] = std::max( wide( b ), widest( _p->words[i], _lines[i] ) );
            tall = std::max( tall, high( b ) );
            words = std::max( words, _lines[i] );
        }
        int lines = s.icons ? 1 : 0, first[4] = {}, size[4] = {};
        for ( int i = 0; i < s.icons; ++i ) {
            int & w = size[lines - 1];
            if ( w && w + SPACE + cell[i] > WIDE && lines < 3 ) {
                first[lines] = i;
                size[lines++] = cell[i];
            }
            else
                w += ( w ? SPACE : 0 ) + cell[i];
        }
        for ( int i = 0; i < lines; ++i )
            inner = std::max( inner, size[i] );
        first[lines] = s.icons;
        const bool two = _p->cancel[0].data != nullptr, one = !( s.kind == Say::CHOOSES );
        const int bw = wide( _p->ok[0].ref.box() ), bh = high( _p->ok[0].ref.box() );
        inner = std::max( inner, bw * 2 + SPACE );
        inner = std::min( inner, SHOW_W - left - right );
        int y = top;
        const int middle = left + inner / 2;
        if ( s.title[0] ) {
            _word[ICONS] = _p->title.ref.box().moved( middle - wide( banner ) / 2 - banner.x0, -banner.y0 );
            snprintf( _p->words[ICONS], sizeof _p->words[ICONS], "%s", s.title );
            y = std::max( y, high( banner ) );
        }
        if ( _rows ) {
            _paper = around( middle - ( textW + pl + pr ) / 2, y, textW + pl + pr, textH + pt + pb );
            _text = around( _paper.x0 + pl, y + pt, textW, textH );
            if ( slides ) {
                _track = around( _text.x1 - Slider::WIDE, _text.y0, Slider::WIDE, textH );
                _text.x1 = _track.x0 - SPACE;
            }
            y = _paper.y1 + SPACE;
        }
        if ( listW ) {
            _list = around( middle - listW / 2, y + pt, listW, s.rows * ( line + 2 ) );
            y = _list.y1 + pb + SPACE;
        }
        for ( int k = 0; k < lines; ++k ) {
            int x = middle - size[k] / 2;
            for ( int i = first[k]; i < first[k + 1]; ++i ) {
                Box in_;
                const Box b = whole( i, in_ );
                _icon[i] = around( x + ( cell[i] - wide( b ) ) / 2, y + tall - high( b ), wide( b ), high( b ) );
                _word[i] = around( x, y + tall + SPACE / 2, cell[i], _lines[i] * line );
                x += cell[i] + SPACE;
            }
            y += tall + SPACE / 2 + words * line + SPACE;
        }
        if ( s.lives ) {
            const Box b = _p->ground.ref.box();
            _show = around( middle - wide( b ) / 2, y, wide( b ), high( b ) );
            y = _show.y1 + SPACE;
        }
        if ( one )
            _yes = around( two ? middle - bw - SPACE / 2 : middle - bw / 2, y, bw, bh );
        if ( two )
            _no = around( one ? middle + SPACE / 2 : middle - bw / 2, y, bw, bh );
        _box = { 0, 0, left + inner + right, y + bh + bottom };
        if ( const int over = _box.y1 - SHOW_H; over > 0 && _page > 4 ) { /* page after page */
            _page = std::max( 4, _page - ( over + line - 1 ) / line );
            place();
        }
    }

    /* ---- drawing ---- */
    static void put( const Canvas & c, const Box & clip, const Part & p, const int x, const int y )
    {
        if ( p.data )
            skinDraw( c, clip, p.ref, p.data, true, x - p.ref.x0, y - p.ref.y0 );
    }
    void Notice::put( const Canvas & c, const Part & p, const int x, const int y ) const
    {
        h4::put( c, c.box(), p, x, y );
    }
    void frameDraw( const Canvas & c, const Frame & f, const Box & b )
    {
        if ( b.cut( c.box() ).empty() )
            return;
        const Part * const p = f.part;
        const Box fill{ b.x0 + f.fill.x0 - f.all.x0, b.y0 + f.fill.y0 - f.all.y0, b.x1 - ( f.all.x1 - f.fill.x1 ), b.y1 - ( f.all.y1 - f.fill.y1 ) };
        /* made smaller, a part is half there at its edges: each lies a little over the one before */
        const int w = std::max( 1, wide( p[FILL].ref.box() ) - 2 * LAP ), h = std::max( 1, high( p[FILL].ref.box() ) - 2 * LAP );
        for ( int y = fill.y0 - LAP; y < fill.y1; y += h )
            for ( int x = fill.x0 - LAP; x < fill.x1; x += w )
                put( c, fill.cut( c.box() ), p[FILL], x, y );
        const auto side = [&]( const Part & a, const bool across, const bool far ) {
            const Box r = a.ref.box();
            const int from = across ? b.x0 + r.x0 - f.all.x0 : b.y0 + r.y0 - f.all.y0, to = across ? b.x1 - ( f.all.x1 - r.x1 ) : b.y1 - ( f.all.y1 - r.y1 );
            const int by = ( across ? wide( r ) : high( r ) ) - 2 * LAP, at = across ? ( far ? b.y1 - ( f.all.y1 - r.y0 ) : b.y0 + r.y0 - f.all.y0 ) : far ? b.x1 - ( f.all.x1 - r.x0 ) : b.x0 + r.x0 - f.all.x0;
            const Box clip = ( across ? Box{ from, c.y, to, c.y + c.h } : Box{ c.x, from, c.x + c.w, to } ).cut( c.box() );
            for ( int k = from - LAP; k < to && by > 0; k += by )
                across ? put( c, clip, a, k, at ) : put( c, clip, a, at, k );
        };
        side( p[TOP], true, false );
        side( p[BOTTOM], true, true );
        side( p[LEFT], false, false );
        side( p[RIGHT], false, true );
        for ( int i = TOP_LEFT; i <= BOTTOM_RIGHT; ++i ) {
            const Box r = p[i].ref.box();
            put( c, c.box(), p[i], i == TOP_LEFT || i == BOTTOM_LEFT ? b.x0 + r.x0 - f.all.x0 : b.x1 - ( f.all.x1 - r.x0 ), i <= TOP_RIGHT ? b.y0 + r.y0 - f.all.y0 : b.y1 - ( f.all.y1 - r.y0 ) );
        }
    }
    /* in the middle of the box */
    void Notice::rows( const Canvas & c, const char * p, const int n, const Box & b ) const
    {
        const int line = _font->height();
        for ( int i = 0, y = b.y0 + std::max( 0, high( b ) - n * line ) / 2; i < n; ++i, y += line, p += strlen( p ) + 1 )
            if ( y < c.y + c.h && y + line > c.y )
                _font->draw( c, ( b.x0 + b.x1 - _font->width( p ) ) / 2, y, p, BLACK, LIGHT );
    }

    void Notice::draw( const Canvas & c ) const
    {
        if ( !_say || _box.cut( c.box() ).empty() )
            return;
        const Say & s = *_say;
        const auto button = [&]( const Part ( &p )[3], const Box & b, const bool lit, const bool off ) {
            if ( !b.empty() )
                put( c, p[off ? 2 : lit ? 1 : 0], b.x0, b.y0 );
        };
        if ( s.kind == Say::CHEST ) {
            const auto part = [&]( const int i ) { put( c, _p->chest[i], _box.x0 + _p->chest[i].ref.x0, _box.y0 + _p->chest[i].ref.y0 ); };
            part( C_BACK );
            part( _picked == 0 ? C_GOLD_ON : C_GOLD );
            part( _picked == 1 ? C_LEARN_ON : C_LEARN );
            rows( c, _p->text, _rows, _text );
            rows( c, _p->words[ICONS], 1, _word[ICONS] );
            for ( int i = 0; i < 2; ++i )
                rows( c, _p->words[i], _lines[i], _word[i] );
            return button( _p->ok, _yes, _over == 1, false );
        }
        if ( s.kind == Say::RUNS ) {
            const auto part = [&]( const int i ) { put( c, _p->chest[i], _box.x0 + _p->chest[i].ref.x0 - _p->chest[C_BACK].ref.x0, _box.y0 + _p->chest[i].ref.y0 - _p->chest[C_BACK].ref.y0 ); };
            part( C_BACK );
            rows( c, _p->text, _rows, _text );
            for ( int i = 0; i < 3; ++i ) {
                part( C_GOLD + 2 * i + ( _over == 3 + i ) );
                _font->draw( c, _word[i].x0, ( _word[i].y0 + _word[i].y1 - _font->height() ) / 2, _p->words[i], BLACK, LIGHT );
            }
            return;
        }
        frameDraw( c, _p->box, _box );
        if ( s.title[0] ) {
            put( c, _p->banner, ( _box.x0 + _box.x1 - wide( _p->banner.ref.box() ) ) / 2, _box.y0 );
            rows( c, _p->words[ICONS], 1, _word[ICONS] );
        }
        if ( _rows ) {
            frameDraw( c, _p->paper, _paper );
            const char * p = _p->text;
            for ( int i = 0; i < _from; ++i )
                p += strlen( p ) + 1;
            if ( _track.empty() )
                rows( c, p, _rows, _text );
            else {
                const int line = _font->height();
                for ( int i = _from, y = _text.y0; i < std::min( _rows, _from + _page ); ++i, y += line, p += strlen( p ) + 1 )
                    if ( y < c.y + c.h && y + line > c.y )
                        _font->draw( c, _text.x0, y, p, BLACK, LIGHT );
                _p->slider.draw( c, _track, _from, _page, _rows );
            }
        }
        if ( !_list.empty() ) {
            const Frame & g = _p->paper;
            frameDraw( c, g, { _list.x0 - ( g.inside.x0 - g.all.x0 ), _list.y0 - ( g.inside.y0 - g.all.y0 ), _list.x1 + g.all.x1 - g.inside.x1, _list.y1 + g.all.y1 - g.inside.y1 } );
            for ( int i = 0, line = _font->height() + 2; i < s.rows; ++i )
                _font->draw( c, ( _list.x0 + _list.x1 - _font->width( s.row[i] ) ) / 2, _list.y0 + i * line + 1, s.row[i], _over == 3 + i ? WHITE : BLACK, _over == 3 + i ? 0 : LIGHT );
        }
        for ( int i = 0; i < s.icons; ++i ) {
            Box in_;
            whole( i, in_ );
            put( c, _p->icon[i], _icon[i].x0 + in_.x0, _icon[i].y0 + in_.y0 );
            if ( _p->mark[i].data )
                put( c, _p->mark[i], _icon[i].x0 + in_.x0 + _p->mark[i].ref.x0 - _p->icon[i].ref.x0, _icon[i].y0 + in_.y0 + _p->mark[i].ref.y0 - _p->icon[i].ref.y0 );
            if ( isFace( s.icon[i].set ) )
                put( c, _p->ring, _icon[i].x0, _icon[i].y0 );
            else if ( s.icon[i].framed )
                put( c, _p->rim, _icon[i].x0, _icon[i].y0 );
            rows( c, _p->words[i], _lines[i], _word[i] );
        }
        if ( s.lives ) {
            put( c, _p->ground, _show.x0, _show.y0 );
            if ( _p->live )
                _p->live->draw( c, 0 );
        }
        button( _p->ok, _yes, _over == 1, s.poor );
        button( _p->cancel, _no, _over == 2, false );
    }

    Box Notice::solid() const
    {
        if ( !_say )
            return {};
        const int by = 24; /* the frame is not everywhere */
        return { _box.x0 + by, _box.y0 + by * 2, _box.x1 - by, _box.y1 - by };
    }

    /* ---- the pointer: 1 OK, 2 cancel, 3 and more a row; of the chest -1 the gold, -2 the experience ---- */
    int Notice::at( const int x, const int y ) const
    {
        if ( _say->kind == Say::RUNS ) {
            for ( int i = 0; i < 3; ++i )
                if ( in( _icon[i], x, y ) || in( _word[i], x, y ) )
                    return 3 + i;
            return 0;
        }
        if ( in( _yes, x, y ) && !_say->poor )
            return 1;
        if ( in( _no, x, y ) )
            return 2;
        if ( in( _list, x, y ) )
            return 3 + std::min( ( y - _list.y0 ) / ( _font->height() + 2 ), _say->rows - 1 );
        if ( _say->kind == Say::CHEST )
            for ( int i = 0; i < 2; ++i )
                if ( in( _p->chest[i ? C_LEARN : C_GOLD].ref.box().moved( _box.x0, _box.y0 ), x, y ) || in( _word[i], x, y ) )
                    return -1 - i;
        return 0;
    }
    bool Notice::point( const int x, const int y, Box & changed )
    {
        const int is = std::max( at( x, y ), 0 ), was = _over;
        if ( is == was )
            return false;
        _over = is;
        const auto of = [this]( const int k ) { return k == 1 ? _yes : k == 2 ? _no : k > 2 ? _say->kind == Say::RUNS ? _icon[k - 3] : _list : Box{}; };
        changed = of( was ).with( of( is ) );
        return true;
    }
    int Notice::click( const int x, const int y, Box & changed )
    {
        const int is = at( x, y );
        changed = {};
        if ( is < 0 ) {
            _picked = -1 - is;
            changed = _p->chest[C_GOLD].ref.box().with( _p->chest[C_LEARN].ref.box() ).with( _p->chest[C_GOLD_ON].ref.box() ).with( _p->chest[C_LEARN_ON].ref.box() ).moved( _box.x0, _box.y0 );
            return -1;
        }
        if ( const int by = is ? 0 : Slider::hit( _track, x, y, _page ) )
            scroll( by, changed );
        return is == 1 ? key( true, changed ) : is == 2 ? 0 : is > 2 ? is - 2 : -1;
    }
    bool Notice::scroll( const int by, Box & changed )
    {
        const int to = std::clamp( _from + by, 0, std::max( 0, _rows - _page ) );
        if ( !is() || to == _from )
            return false;
        _from = to;
        changed = _paper;
        return true;
    }
    int Notice::key( const bool yes, Box & changed )
    {
        changed = {};
        if ( !yes )
            return _say->kind == Say::CHEST || _say->kind == Say::RUNS ? -1 : 0; /* one of them has to be taken */
        if ( _say->kind == Say::CHEST )
            return _picked;
        return _say->poor || _say->kind == Say::CHOOSES || _say->kind == Say::RUNS ? -1 : 1;
    }
}
