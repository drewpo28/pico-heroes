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
        const char *const RINGS = "layers.icons.creature_rings", *const RIM = "layers.button.frame_52", *const SEATS = "layers.control.creature_select" /* rings of those one of whom is chosen */, *const ABOVE = "layers.icons.morale.34", *const BUY = "layers.button.buy", *const SMALL = "layers.icons.materials.32" /* in a lamp's window */;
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
        /* by Say::Layout: the game's window, and its parts that are pictures */
        const char * const LAID[Say::LAYOUTS] = { nullptr, "layers.dialog.sanctuary", "layers.dialog.necromancy", "layers.dialog.necromancy", "layers.dialog.surrender", "layers.dialog.teleporter", "layers.dialog.magic_lamp", "layers.dialog.skeleton_transformer", "layers.dialog.booty", "layers.dialog.pick_hero", "layers.dialog.coliseum", "layers.dialog.mana_vortex", "layers.dialog.tree_of_knowledge" };
        constexpr int LAID_PARTS = 5;
        /* the first is the window itself; without one it is only a place there, and the frame of all windows is drawn */
        const char * const LAID_PART[Say::LAYOUTS][LAID_PARTS] = { {}, { "background", "enter_released", "enter_highlighted", "enter_disabled" }, { nullptr, "resurrection_skill_background", "resurrection_text_background" }, { nullptr, "necromancy_skill_background", "necromancy_text_background", "necromancy_creature_background" }, { nullptr, "background" }, { "background", "title_scroll", "text_scroll", "mini_map_frame", "name_background" }, { nullptr, "background" }, { "background", "transform_button_released", "transform_button_highlighted", "transform_button_disabled" }, { "background", "ignore" /* five frames for what was won */ }, { "background" }, { "background" }, { "background", "single_ring_background" }, { "background", "icon_1_frame" } };
        /* the names of the places there: the window, the text and the title, the two buttons, what is given and the words under it, those one of whom has it */
        const char * const LAID_BOX[Say::LAYOUTS] = { nullptr, "background", "resurrection", "necromancy", "window_size", "background", "window_size", "background", "background", "background", "background", "background", "background" };
        const char * const LAID_TEXT[Say::LAYOUTS] = { nullptr, "text", "resurrection_text", "necromancy_text", "text", "text", "text", "text", "text", "text", "text", "text", "text_dialog" };
        const char * const LAID_TITLE[Say::LAYOUTS] = { nullptr, "title", nullptr, nullptr, "title", "title", "title", "title", "title", "title", "title", "title", "text_title" };
        const char * const LAID_YES[Say::LAYOUTS] = { nullptr, nullptr, "ok_button_resurrection", "ok_button_necromancy", "purchase_button", "ok_button", "ok_button", "transform_button_released", "ok_button", "ok_button", "ok_button", "ok_button", "purchase_icon" };
        const char * const LAID_NO[Say::LAYOUTS] = { nullptr, "close_button", nullptr, nullptr, "close_button", "cancel_button", nullptr, "close_button", nullptr, "cancel_button", "cancel_button", "cancel_button", "close_button" };
        const char * const LAID_GIFT[Say::LAYOUTS] = { nullptr, nullptr, "resurrection_skill_frame", "necromancy_skill_frame", "icon_frame", nullptr, nullptr, nullptr, nullptr, "icon_frame", "icon", "icon", "icon_2" };
        const char * const LAID_WORDS[Say::LAYOUTS] = { nullptr, nullptr, "resurrection_skill_text", "necromancy_skill_text", "cost", nullptr, nullptr, nullptr, nullptr, "icon_text", "icon_text", "icon_text", "text_icon_2" };
        const char * const LAID_RINGS[Say::LAYOUTS] = { nullptr, nullptr, "resurrection_creatures", nullptr, "hero_rings", nullptr, nullptr, "garrison_rings", nullptr, "hero_rings", "hero_rings", "hero_rings_single", "hero_portraits" };
        bool tidings( const int layout )
        {
            return layout == Say::REVIVED || layout == Say::RAISED || layout == Say::SURRENDER; /* and the like: a picture with its words, then who it is about */
        }
        constexpr int SEEN = 3; /* places of a teleporter at a time */
        const char * const CHEST_PART[8] = { "background", "gold_released", "gold_highlighted", "experience_released", "experience_highlighted", "gold_label", "experience_label", "dialog_text" };

        constexpr int NUM = 4, DEN = 5, SPACE = 8, WIDE = 520, CAPTION = 128, LAP = 1;
        /* the original's messages are narrow when they are short: about 180 points of text up to three rows, about 300 up to five, wider for long ones (seen in a film of it) */
        template <typename Rows> int tier( const Rows & rows )
        {
            return rows( 180 ) <= 3 ? 180 : rows( 300 ) <= 5 ? 300 : WIDE;
        }
        constexpr uint16_t BLACK = 0x0020, LIGHT = 0xCE59, WHITE = 0xFFFF, CHOSEN = 0xA800 /* the place that is chosen: white is not seen on its plate */;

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
        group( SEATS );
        group( ABOVE );
        group( BUY );
        group( SMALL );
        for ( int set = Say::SKILL; set < Say::SPECIAL; ++set ) {
            char large[64];
            snprintf( large, sizeof large, "%s", ICON[set] );
            memcpy( large + strlen( large ) - 2, "82", 2 );
            group( large );
        }
        group( "layers.icons.creatures.82" );
        for ( int i = 1; i < Say::LAYOUTS; ++i )
            group( LAID[i] );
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
        const bool must = figured; /* closing forgets all */
        close();
        figured = must;
        _pack = &p;
        _font = &f;
        _say = &s;
        _from = _picked = _over = 0;
        _track = {};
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
        group( s.layout == Say::TREE || s.layout == Say::SURRENDER ? BUY : OK, button( _p->ok ) );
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
            ok = ok && ( s.layout ? laidRead() : frameRead( p, _p->box, BOX ) && ( ( !s.text[0] && !s.rows ) || frameRead( p, _p->paper, !s.rows && wrap( s.text, tier( [&]( const int w ) { return wrap( s.text, w, _p->text, sizeof _p->text ); } ), _p->text, sizeof _p->text ) * f.height() < 48 ? SLIP : PAPER ) ) );
            if ( s.title[0] && !s.layout )
                group( TITLE, [&]( const Head * const h ) { return partRead( *_pack, _p->banner, h, hashed( "banner" ) ) && partRead( *_pack, _p->title, h, hashed( "text" ) ); } );
            if ( s.kind == Say::ASKS || s.kind == Say::CHOOSES )
                group( CANCEL, button( _p->cancel ) );
            for ( int set = 0; set < Say::SETS; ++set ) {
                bool any = false;
                for ( int i = 0; i < s.icons; ++i )
                    any = any || s.icon[i].set == set;
                if ( !any )
                    continue;
                char large[64]; /* a skill there, and who was raised, are the larger pictures */
                snprintf( large, sizeof large, "%s", ICON[set] );
                if ( tidings( s.layout ) && ( ( set >= Say::SKILL && set < Say::SPECIAL ) || ( set == Say::CREATURE && s.layout == Say::RAISED ) ) )
                    memcpy( large + strlen( large ) - 2, "82", 2 );
                group( s.layout == Say::LAMP && set == Say::MATERIAL ? SMALL : large, [&]( const Head * const h ) {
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
            if ( rings && ( !s.layout || s.layout == Say::BOOTY ) ) /* the others have rings of their own */
                around_( RINGS, _p->ring, "drag_border", "portrait", _p->face );
            if ( rims )
                around_( RIM, _p->rim, "released", "icon", _p->frame );
            if ( s.above && !s.layout )
                group( ABOVE, [&]( const Head * const h ) { return partRead( *_pack, _p->above, h, s.above ); } );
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
        const int left = std::clamp( s.x - x - w / 2, 0, std::max( 0, SHOW_W - w ) ) - _box.x0, top = std::clamp( s.y - y - h, 0, std::max( 0, SHOW_H - h ) ) - _box.y0; /* a window of the game's own may be a part of its layer */
        for ( Box * const b : { &_box, &_text, &_paper, &_track, &_yes, &_no, &_list, &_show } )
            *b = b->moved( left, top );
        for ( Box & b : _icon )
            b = b.moved( left, top );
        for ( Box & b : _word )
            b = b.moved( left, top );
        if ( _p->live && !_p->live->set( 0, s.row[0], _show, 1 ) && figured ) { /* with more memory it has its figure */
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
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
            drop( _p->lit );
            drop( _p->above );
            bigFree( _chart );
            _chart = nullptr;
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
        if ( s.layout )
            return laidPlace();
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
        _rows = wrap( s.text, tier( [&]( const int w ) { return wrap( s.text, w, _p->text, sizeof _p->text ); } ), _p->text, sizeof _p->text );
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
        _tall = tall;
        const int over = _p->above.data ? high( _p->above.ref.box() ) + line + SPACE / 2 : 0; /* a small picture and a word over each */
        for ( int k = 0; k < lines; ++k ) {
            int x = middle - size[k] / 2;
            y += over;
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

    static void put( const Canvas & c, const Box & clip, const Part & p, int x, int y );
    /* ---- windows of the game's own: its layers say where everything is. Buttons, rings and words are only places there ---- */
    bool Notice::laidRead()
    {
        Head * const h = _pack->group( LAID[_say->layout], NUM, DEN );
        bool ok = h != nullptr;
        for ( int i = 0; i < LAID_PARTS && ok; ++i )
            if ( const char * const name = LAID_PART[_say->layout][i] )
                ok = partRead( *_pack, _p->chest[i], h, hashed( name ) );
        bigFree( h );
        if ( ok && !LAID_PART[_say->layout][0] )
            ok = frameRead( *_pack, _p->box, BOX );
        if ( ok && ( _say->layout >= Say::PICKS || _say->layout == Say::REVIVED || _say->layout == Say::SURRENDER || _say->layout == Say::TRANSFORM ) ) {
            Head * const r = _pack->group( SEATS, NUM, DEN );
            const Ref *const one = find( r, hashed( "hero_1_of_1" ) ), *const face = find( r, hashed( "hero_icon" ) );
            ok = one && face && partRead( *_pack, _p->ring, r, hashed( "ring_released" ) ) && partRead( *_pack, _p->lit, r, hashed( "ring_pressed" ) );
            if ( ok ) { /* where the face and the ring are, from the corner of a seat */
                _p->face = face->box().moved( -one->x0, -one->y0 );
                _p->frame = _p->ring.ref.box().moved( -one->x0, -one->y0 );
            }
            bigFree( r );
        }
        return ok;
    }
    void Notice::laidPlace()
    {
        const Say & s = *_say;
        Head * const h = _pack->group( LAID[s.layout], NUM, DEN );
        const auto at = [&]( const char * const name ) {
            const Ref * const r = name ? find( h, hashed( name ) ) : nullptr;
            return r ? r->box() : Box{};
        };
        const auto button = []( const Box & b, const Part & p ) { return around( b.x0, b.y0, wide( p.ref.box() ), high( p.ref.box() ) ); };
        const auto words = [&]( const int i, const char * const of, const char * const name ) {
            _word[i] = at( name );
            _lines[i] = wrap( of, std::max( 1, wide( _word[i] ) ), _p->words[i], sizeof _p->words[i] );
        };
        _box = at( LAID_BOX[s.layout] );
        _ox = _box.x0, _oy = _box.y0;
        _text = at( LAID_TEXT[s.layout] );
        _page = _rows = _told = wrap( s.text, std::max( 1, wide( _text ) ), _p->text, sizeof _p->text );
        _word[ICONS] = at( LAID_TITLE[s.layout] );
        snprintf( _p->words[ICONS], sizeof _p->words[ICONS], "%s", s.title );
        if ( s.layout == Say::REFUGE ) {
            _icon[0] = at( "enter_released" );
            words( 0, s.row[0], "enter_text" );
            if ( s.kind == Say::TELLS )
                _yes = button( at( "close_button" ), _p->ok[0] );
            else
                _no = button( at( "close_button" ), _p->cancel[0] );
        }
        else if ( tidings( s.layout ) ) {
            _yes = button( at( LAID_YES[s.layout] ), _p->ok[0] );
            if ( LAID_NO[s.layout] )
                _no = button( at( LAID_NO[s.layout] ), _p->cancel[0] );
            const auto middle = [&]( const int i, const char * const name ) {
                const Box in_ = at( name ), is = _p->icon[i].ref.box();
                _icon[i] = around( ( in_.x0 + in_.x1 - wide( is ) ) / 2, ( in_.y0 + in_.y1 - high( is ) ) / 2, wide( is ), high( is ) );
            };
            middle( 0, LAID_GIFT[s.layout] );
            words( 0, s.icon[0].words, LAID_WORDS[s.layout] );
            if ( s.layout == Say::RAISED && s.icons > 1 ) {
                middle( 1, "necromancy_creature" );
                words( 1, s.icon[1].words, "necromancy_creature_text" );
            }
            else { /* all who live again, in the game's seats, and how many under each */
                const Box rings = at( LAID_RINGS[s.layout] );
                Head * const r = _pack->group( SEATS, NUM, DEN );
                const int n = s.icons - 1;
                for ( int i = 0; i < n; ++i ) {
                    char name[24];
                    snprintf( name, sizeof name, "hero_%d_of_%d", i + 1, n );
                    const Ref * const seat = find( r, hashed( name ) );
                    _icon[1 + i] = ( seat ? seat->box() : Box{} ).moved( ( rings.x0 + rings.x1 - ( r ? r->x1 - r->x0 : 0 ) ) / 2, ( rings.y0 + rings.y1 - ( r ? r->y1 - r->y0 : 0 ) ) / 2 );
                    _word[1 + i] = around( _icon[1 + i].x0, _icon[1 + i].y1 - 8, wide( _icon[1 + i] ), _font->height() );
                    _lines[1 + i] = s.layout == Say::REVIVED ? wrap( s.icon[1 + i].words, 200, _p->words[1 + i], sizeof _p->words[1 + i] ) : 0;
                }
                bigFree( r );
            }
        }
        else if ( s.layout == Say::TELEPORT ) {
            _yes = button( at( LAID_YES[s.layout] ), _p->ok[0] );
            _no = button( at( LAID_NO[s.layout] ), _p->cancel[0] );
            for ( int k = 0; k < SEEN; ++k ) {
                char name[16];
                snprintf( name, sizeof name, "mini_map_%d", k + 1 );
                _icon[k] = at( name );
                snprintf( name, sizeof name, "name_%d", k + 1 );
                _word[k] = at( name );
            }
            /* the frame of a map and the plate of a name are there once: where they are from the first map and the first name */
            _p->face = at( "mini_map_frame" ).moved( -_icon[0].x0, -_icon[0].y0 );
            _p->frame = at( "name_background" ).moved( -_word[0].x0, -_word[0].y0 );
            _rows = s.rows;
            _page = std::min<int>( SEEN, s.rows );
            _from = std::clamp( _from, 0, _rows - _page );
            if ( _rows > _page ) {
                const Box bar = at( "slide_bar" );
                _track = around( ( bar.x0 + bar.x1 - Slider::WIDE ) / 2, bar.y0, Slider::WIDE, high( bar ) );
            }
            charted();
        }
        else if ( s.layout == Say::BOOTY ) { /* what was won, in the layer's five places; under them the army's seven, which the background has: 7 and 4 from the corner of their part, 332 wide (measured) */
            _yes = button( at( LAID_YES[s.layout] ), _p->ok[0] );
            const int n = std::clamp<int>( s.of[Say::ALLOTTED], 0, 5 );
            const Box seats = at( "creature_rings" ), ring = _p->ring.ref.box();
            for ( int i = 0; i < s.icons; ++i ) {
                char name[12];
                snprintf( name, sizeof name, "icon_%d", i + 1 );
                const int cell = 332 / STACKS, seat = std::clamp<int>( s.of[Say::SEAT + std::max( i - n, 0 )], 0, STACKS - 1 );
                _icon[i] = i < n ? at( name ) : around( seats.x0 + 7 + seat * 332 / STACKS + ( cell - wide( ring ) ) / 2, seats.y0 + 4 + ( cell - high( ring ) ) / 2, wide( ring ), high( ring ) );
                _lines[i] = 0; /* of an artifact: 1 + the hero who has it now */
            }
        }
        else if ( s.layout == Say::TRANSFORM ) { /* the two rows of a town, seven places each: who may be changed stands where he stands there; the button of all is its words */
            const Box yes = at( LAID_YES[s.layout] ), no = at( LAID_NO[s.layout] ), cross = _p->cancel[0].ref.box(), rings = at( LAID_RINGS[s.layout] ), all = at( "max_button" );
            _yes = around( yes.x0, yes.y0, wide( yes ), high( yes ) );
            _no = around( std::min( ( no.x0 + no.x1 - wide( cross ) ) / 2, _box.x1 - wide( cross ) - 14 ), ( no.y0 + no.y1 - high( cross ) ) / 2, wide( cross ), high( cross ) );
            const int cell = wide( rings ) / STACKS, tall = high( rings ) / 2;
            for ( int i = 0; i < s.icons; ++i ) {
                const Box is = _p->icon[i].ref.box();
                _icon[i] = around( rings.x0 + s.of[i] % STACKS * cell + ( cell - wide( is ) ) / 2, rings.y0 + s.of[i] / STACKS * tall + ( tall - high( is ) ) / 2, wide( is ), high( is ) );
                _word[i] = around( _icon[i].x0, _icon[i].y1 - _font->height() + 2, wide( is ), _font->height() );
                _lines[i] = wrap( s.icon[i].words, 200, _p->words[i], sizeof _p->words[i] ) ? 1 : 0;
            }
            snprintf( _p->words[ICONS + 1], sizeof _p->words[ICONS + 1], "%s", s.row[0] );
            const int wide_ = _font->width( _p->words[ICONS + 1] );
            _word[ICONS + 1] = around( ( all.x0 + all.x1 - wide_ ) / 2, ( all.y0 + all.y1 - _font->height() ) / 2, wide_, _font->height() );
        }
        else if ( s.layout == Say::LAMP ) { /* a wish: every material has its place and how much under it; an artifact between the layer's two places, its name as wide as the plate */
            static const char * const OF[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
            _yes = button( at( LAID_YES[s.layout] ), _p->ok[0] );
            _text = { _text.x0, _word[ICONS].y1 + 2, _text.x1, at( "crystal_icon" ).y0 - 2 }; /* the words are long for their place at our size: all the room between the title and the pictures */
            for ( int i = 0; i < s.icons; ++i ) {
                const bool thing = s.of[i] >= MATERIALS;
                char name[24];
                snprintf( name, sizeof name, "%s_icon", thing ? "artifact_1" : OF[s.of[i]] );
                Box in_ = at( name );
                if ( thing )
                    in_ = in_.with( at( "artifact_2_icon" ) );
                const Box is = _p->icon[i].ref.box();
                _icon[i] = around( ( in_.x0 + in_.x1 - wide( is ) ) / 2, ( in_.y0 + in_.y1 - high( is ) ) / 2, wide( is ), high( is ) );
                memcpy( name + strlen( name ) - 4, "text", 4 );
                words( i, thing ? "" : s.icon[i].words, name );
                if ( thing ) {
                    const Box plate = _p->chest[1].ref.box();
                    _word[i] = { plate.x0 + 8, _word[i].y0, plate.x1 - 8, _word[i].y1 };
                    _lines[i] = wrap( s.icon[i].words, std::max( 1, wide( _word[i] ) ), _p->words[i], sizeof _p->words[i] ) ? 1 : 0;
                }
            }
        }
        else {
            _yes = button( at( LAID_YES[s.layout] ), _p->ok[0] );
            _no = button( at( LAID_NO[s.layout] ), _p->cancel[0] );
            const Box frame = at( LAID_GIFT[s.layout] ), gift = _p->icon[0].ref.box();
            _icon[0] = around( ( frame.x0 + frame.x1 - wide( gift ) ) / 2, ( frame.y0 + frame.y1 - high( gift ) ) / 2, wide( gift ), high( gift ) );
            words( 0, s.icon[0].words, LAID_WORDS[s.layout] );
            /* who may have it: in the place of the rings, as the game's control seats so many */
            const Box rings = at( LAID_RINGS[s.layout] );
            Head * const r = _pack->group( SEATS, NUM, DEN );
            const int n = s.icons - 1 - ( s.layout == Say::TREE );
            if ( s.layout == Say::TREE ) { /* what it costs */
                const Box in_ = at( "icon_1" ), cost = _p->icon[n + 1].ref.box();
                _icon[n + 1] = around( ( in_.x0 + in_.x1 - wide( cost ) ) / 2, ( in_.y0 + in_.y1 - high( cost ) ) / 2, wide( cost ), high( cost ) );
                words( n + 1, s.icon[n + 1].words, "text_icon_1" );
            }
            for ( int i = 0; i < n; ++i ) {
                char name[24];
                snprintf( name, sizeof name, "hero_%d_of_%d", i + 1, n );
                const Ref * const seat = find( r, hashed( name ) );
                _icon[1 + i] = ( seat ? seat->box() : Box{} ).moved( ( rings.x0 + rings.x1 - ( r ? r->x1 - r->x0 : 0 ) ) / 2, ( rings.y0 + rings.y1 - ( r ? r->y1 - r->y0 : 0 ) ) / 2 );
                _word[1 + i] = {};
                _lines[1 + i] = 0;
                if ( s.layout == Say::VORTEX ) { /* there the army's seven places are painted, and a hero is where he is in the army; and the words: what this one gains */
                    const Box row = _p->chest[1].ref.box();
                    const int side = seat ? wide( seat->box() ) : 0;
                    _icon[1 + i] = around( rings.x0 + std::clamp<int>( s.of[Say::SEAT + i], 0, STACKS - 1 ) * ( wide( row ) - side - 10 ) / ( STACKS - 1 ), rings.y0, side, side );
                    words( 1 + i, s.icon[1 + i].words, "icon_text" );
                }
            }
            bigFree( r );
        }
        bigFree( h );
    }
    void Notice::laidDraw( const Canvas & c ) const
    {
        const Say & s = *_say;
        const auto part = [&]( const int i ) { put( c, _p->chest[i], _box.x0 + _p->chest[i].ref.x0 - _ox, _box.y0 + _p->chest[i].ref.y0 - _oy ); };
        if ( _p->chest[0].data )
            put( c, _p->chest[0], _box.x0, _box.y0 );
        else
            frameDraw( c, _p->box, _box );
        if ( s.layout == Say::TELEPORT )
            part( 1 ), part( 2 );
        if ( tidings( s.layout ) )
            part( 1 ), part( 2 ), part( 3 );
        if ( s.layout == Say::SURRENDER )
            rows( c, _p->words[ICONS], 1, _word[ICONS] );
        rows( c, _p->words[ICONS], 1, _word[ICONS] );
        rows( c, _p->text, _told, _text );
        if ( s.layout == Say::REFUGE )
            put( c, _p->chest[s.kind == Say::TELLS ? 3 : _over == 3 ? 2 : 1], _icon[0].x0, _icon[0].y0 );
        else if ( tidings( s.layout ) ) {
            put( c, _p->icon[0], _icon[0].x0, _icon[0].y0 );
            if ( _p->mark[0].data )
                put( c, _p->mark[0], _icon[0].x0 + _p->mark[0].ref.x0 - _p->icon[0].ref.x0, _icon[0].y0 + _p->mark[0].ref.y0 - _p->icon[0].ref.y0 );
            for ( int i = 1; i < s.icons; ++i ) {
                if ( s.layout == Say::RAISED )
                    put( c, _p->icon[i], _icon[i].x0, _icon[i].y0 );
                else {
                    put( c, _p->icon[i], _icon[i].x0 + _p->face.x0, _icon[i].y0 + _p->face.y0 );
                    put( c, _p->ring, _icon[i].x0 + _p->frame.x0, _icon[i].y0 + _p->frame.y0 );
                }
                rows( c, _p->words[i], _lines[i], _word[i] );
            }
        }
        else if ( s.layout == Say::TELEPORT ) {
            for ( int k = 0; k < _page && _from + k < s.rows; ++k ) {
                const Box map = _icon[k], seen = map.cut( c.box() );
                put( c, _p->chest[3], map.x0 + _p->face.x0, map.y0 + _p->face.y0 );
                for ( int v = seen.y0; _chart && v < seen.y1; ++v )
                    for ( int u = seen.x0; u < seen.x1; ++u )
                        *c.at( u, v ) = _chart[( k * high( map ) + v - map.y0 ) * wide( map ) + u - map.x0];
                put( c, _p->chest[4], _word[k].x0 + _p->frame.x0, _word[k].y0 + _p->frame.y0 );
                const char * const name = s.row[_from + k];
                const bool lit = _from + k == _picked;
                _font->draw( c, ( _word[k].x0 + _word[k].x1 - _font->width( name ) ) / 2, ( _word[k].y0 + _word[k].y1 - _font->height() ) / 2, name, lit ? CHOSEN : BLACK, LIGHT );
            }
            if ( !_track.empty() )
                _p->slider.draw( c, _track, _from, _page, _rows );
        }
        else if ( s.layout == Say::BOOTY ) {
            const int n = std::clamp<int>( s.of[Say::ALLOTTED], 0, 5 );
            const Box strip = _p->chest[1].ref.box();
            for ( int i = 0; i < n; ++i ) {
                if ( _lines[i] ) /* it is given away */
                    continue;
                /* its frame out of the five: 51 wide and 9 apart, its hole 8 and 9 from its corner */
                const Box frame = around( _icon[i].x0 - 8, _icon[i].y0 - 9, 51, high( strip ) ), is = _p->icon[i].ref.box();
                h4::put( c, frame.cut( c.box() ), _p->chest[1], frame.x0 - i * ( wide( strip ) - 51 ) / 4, frame.y0 );
                put( c, _p->icon[i], ( _icon[i].x0 + _icon[i].x1 - wide( is ) ) / 2, ( _icon[i].y0 + _icon[i].y1 - high( is ) ) / 2 );
                for ( int k = 0; _picked == i + 1 && k < 2 * ( wide( _icon[i] ) + high( _icon[i] ) ); ++k ) { /* the one that is held: a line around it */
                    const int w = wide( _icon[i] ), t = high( _icon[i] ), x = _icon[i].x0 + ( k < w ? k : k < w + t ? w - 1 : k < 2 * w + t ? k - w - t : 0 ), y = _icon[i].y0 + ( k < w ? 0 : k < w + t ? k - w : k < 2 * w + t ? t - 1 : k - 2 * w - t );
                    if ( in( c.box(), x, y ) )
                        *c.at( x, y ) = CHOSEN;
                }
            }
            for ( int i = n; i < s.icons; ++i ) {
                put( c, _p->icon[i], _icon[i].x0 + _p->face.x0, _icon[i].y0 + _p->face.y0 );
                put( c, _p->ring, _icon[i].x0, _icon[i].y0 );
            }
        }
        else if ( s.layout == Say::TRANSFORM ) {
            for ( int i = 0; i < s.icons; ++i ) {
                put( c, _p->icon[i], _icon[i].x0, _icon[i].y0 );
                put( c, _picked >> i & 1 ? _p->lit : _p->ring, _icon[i].x0 + _p->frame.x0 - _p->face.x0, _icon[i].y0 + _p->frame.y0 - _p->face.y0 );
                rows( c, _p->words[i], _lines[i], _word[i] );
            }
            _font->draw( c, _word[ICONS + 1].x0, _word[ICONS + 1].y0, _p->words[ICONS + 1], _over == 3 ? CHOSEN : BLACK, LIGHT );
        }
        else if ( s.layout == Say::LAMP ) {
            part( 1 );
            for ( int i = 0; i < s.icons; ++i ) {
                put( c, _p->icon[i], _icon[i].x0, _icon[i].y0 );
                if ( _lines[i] )
                    _font->draw( c, ( _word[i].x0 + _word[i].x1 - _font->width( _p->words[i] ) ) / 2, ( _word[i].y0 + _word[i].y1 - _font->height() ) / 2, _p->words[i], i == _picked ? CHOSEN : BLACK, LIGHT );
            }
        }
        else {
            if ( s.layout == Say::VORTEX )
                put( c, _p->chest[1], _box.x0 + _p->chest[1].ref.x0, _box.y0 + _p->chest[1].ref.y0 );
            put( c, _p->icon[0], _icon[0].x0, _icon[0].y0 );
            const int last = s.icons - ( s.layout == Say::TREE );
            if ( s.layout == Say::TREE ) {
                put( c, _p->chest[1], _box.x0 + _p->chest[1].ref.x0, _box.y0 + _p->chest[1].ref.y0 );
                put( c, _p->icon[last], _icon[last].x0, _icon[last].y0 );
                rows( c, _p->words[last], _lines[last], _word[last] );
            }
            for ( int i = 1; i < last; ++i ) {
                put( c, _p->icon[i], _icon[i].x0 + _p->face.x0, _icon[i].y0 + _p->face.y0 );
                put( c, i - 1 == _picked && last > 2 ? _p->lit : _p->ring, _icon[i].x0 + _p->frame.x0, _icon[i].y0 + _p->frame.y0 );
            }
        }
        const int says = s.layout == Say::VORTEX && _picked + 1 < s.icons ? _picked + 1 : 0;
        if ( s.layout != Say::TELEPORT && s.layout != Say::LAMP && s.layout != Say::TRANSFORM )
            rows( c, _p->words[says], _lines[says], _word[says] );
        if ( s.layout == Say::TRANSFORM )
            put( c, _p->chest[!_picked ? 3 : _over == 1 ? 2 : 1], _yes.x0, _yes.y0 );
        else if ( !_yes.empty() )
            put( c, _p->ok[s.poor ? 2 : _over == 1 ? 1 : 0], _yes.x0, _yes.y0 );
        if ( !_no.empty() )
            put( c, _p->cancel[_over == 2 ? 1 : 0], _no.x0, _no.y0 );
    }
    /* 3: the door of the sanctuary; -1 and less: one of those who may be chosen */
    int Notice::laidAt( const int x, const int y ) const
    {
        if ( _say->layout == Say::REFUGE )
            return _say->kind != Say::TELLS && ( in( _icon[0], x, y ) || in( _word[0], x, y ) ) ? 3 : 0;
        if ( tidings( _say->layout ) )
            return 0;
        if ( _say->layout == Say::BOOTY ) {
            for ( int i = 0; i < _say->icons; ++i )
                if ( in( _icon[i], x, y ) && !( i < _say->of[Say::ALLOTTED] && _lines[i] ) )
                    return -1 - i;
            return 0;
        }
        if ( _say->layout == Say::TELEPORT ) {
            for ( int k = 0; k < _page && _from + k < _say->rows; ++k )
                if ( in( _icon[k], x, y ) || in( _word[k], x, y ) )
                    return -1 - _from - k;
            return 0;
        }
        if ( _say->layout == Say::LAMP || _say->layout == Say::TRANSFORM ) {
            for ( int i = 0; i < _say->icons; ++i )
                if ( in( _icon[i], x, y ) || in( _word[i], x, y ) )
                    return -1 - i;
            return _say->layout == Say::TRANSFORM && in( _word[ICONS + 1], x, y ) ? 3 : 0;
        }
        for ( int i = 1; i < _say->icons - ( _say->layout == Say::TREE ); ++i )
            if ( in( _icon[i], x, y ) )
                return -i;
        return 0;
    }

    Panel * Notice::_charts = nullptr;
    void Notice::charts( Panel * const p )
    {
        _charts = p;
    }
    void Notice::charted()
    {
        const Say & s = *_say;
        const int w = wide( _icon[0] ), h = high( _icon[0] );
        if ( !_charts || s.layout != Say::TELEPORT || w <= 0 || h <= 0 )
            return;
        if ( !_chart )
            _chart = static_cast<uint16_t *>( bigAlloc( static_cast<uint32_t>( SEEN * w * h ) * sizeof *_chart ) );
        if ( !_chart )
            return;
        memset( _chart, 0, static_cast<size_t>( SEEN * w * h ) * sizeof *_chart );
        const Map & m = _charts->map();
        for ( int k = 0; k < _page && _from + k < s.rows; ++k )
            if ( const int place = s.of[_from + k]; place >= 0 && place < static_cast<int>( m.places ) )
                _charts->near( m.thing[m.place[place].thing], _chart + k * w * h, w, h );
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
        if ( s.layout )
            return laidDraw( c );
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
            if ( _p->above.data ) {
                const Box b = _p->above.ref.box();
                const int line = _font->height(), top = _word[i].y0 - SPACE / 2 - _tall - SPACE / 2 - line - high( b ), x = ( _word[i].x0 + _word[i].x1 ) / 2;
                put( c, _p->above, x - wide( b ) / 2, top );
                _font->draw( c, x - _font->width( s.gained ) / 2, top + high( b ), s.gained, BLACK, LIGHT );
            }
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
        if ( _say->layout )
            return laidAt( x, y );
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
        const auto of = [this]( const int k ) { return k == 1 ? _yes : k == 2 ? _no : k > 2 ? _say->layout == Say::TRANSFORM ? _word[ICONS + 1] : _say->kind == Say::RUNS || _say->layout ? _icon[k - 3] : _list : Box{}; };
        changed = of( was ).with( of( is ) );
        return true;
    }
    int Notice::click( const int x, const int y, Box & changed )
    {
        const int is = at( x, y );
        changed = {};
        if ( _say->layout == Say::BOOTY && is < 0 ) { /* an artifact is taken up, or put down again; a hero has the one that is held */
            const int k = -1 - is, n = _say->of[Say::ALLOTTED];
            if ( k < n )
                _picked = _picked == k + 1 ? 0 : k + 1;
            else if ( _picked ) {
                _lines[_picked - 1] = k - n + 1;
                _picked = 0;
            }
            changed = _box;
            return -1;
        }
        if ( _say->layout == Say::TRANSFORM && ( is < 0 || is == 3 ) ) { /* several of them */
            _picked = is < 0 ? _picked ^ 1 << ( -1 - is ) : ( 1 << _say->icons ) - 1;
            changed = _box;
            return -1;
        }
        if ( is < 0 ) {
            _picked = -1 - is;
            if ( _say->layout ) {
                changed = _box;
                return -1;
            }
            changed = _p->chest[C_GOLD].ref.box().with( _p->chest[C_LEARN].ref.box() ).with( _p->chest[C_GOLD_ON].ref.box() ).with( _p->chest[C_LEARN_ON].ref.box() ).moved( _box.x0, _box.y0 );
            return -1;
        }
        if ( const int by = is ? 0 : Slider::hit( _track, x, y, _page ) )
            scroll( by, changed );
        return is == 1 ? key( true, changed ) : is == 2 ? 0 : is > 2 ? is - 2 : -1;
    }
    int Notice::spoil( const int x, const int y, bool & hero ) const
    {
        const int is = this->is() && _say->layout == Say::BOOTY ? at( x, y ) : 0;
        hero = is < 0 && -1 - is >= _say->of[Say::ALLOTTED];
        return is < 0 ? _say->of[-1 - is] : -1;
    }
    bool Notice::lets( const int x, const int y, Box & changed )
    {
        changed = {};
        if ( !is() || _say->layout != Say::BOOTY || !_picked || at( x, y ) >= -_say->of[Say::ALLOTTED] )
            return false;
        click( x, y, changed );
        return true;
    }
    bool Notice::scroll( const int by, Box & changed )
    {
        const int to = std::clamp( _from + by, 0, std::max( 0, _rows - _page ) );
        if ( !is() || to == _from )
            return false;
        _from = to;
        changed = _paper;
        if ( _say->layout == Say::TELEPORT ) {
            charted();
            changed = _box;
        }
        return true;
    }
    int Notice::key( const bool yes, Box & changed )
    {
        changed = {};
        if ( _say->layout == Say::BOOTY ) { /* Esc too: who has what */
            int given = 0;
            for ( int i = 0; i < 5; ++i )
                given |= ( _lines[i] & 7 ) << ( 3 * i );
            return 1 + given;
        }
        if ( !yes )
            return _say->kind == Say::CHEST || _say->kind == Say::RUNS || _say->layout == Say::LAMP ? -1 : 0; /* one of them has to be taken */
        if ( _say->kind == Say::CHEST )
            return _picked;
        if ( _say->layout == Say::TRANSFORM )
            return _picked ? _picked + 1 : -1;
        if ( _say->layout >= Say::TELEPORT )
            return _say->poor ? -1 : _picked + 1;
        return _say->poor || _say->kind == Say::CHOOSES || _say->kind == Say::RUNS ? -1 : 1;
    }
}
