/*
 * pico-heroes - see options.h. The windows are layers.dialog.options and layers.dialog.combat.options, 4/5 as large as all the others.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "options.h"
#include "sound.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    Habits habits;

    namespace
    {
        const char *const WHOLE[2] = { "layers.dialog.options", "layers.dialog.combat.options" }, *const BAR = "layers.control.horizontal_scroll", *const CHECK = "layers.button.checkbox", *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel",
                   *const BUTTON = "layers.button.large";
        enum Slider : uint8_t { SOUND, MUSIC, FIGHT, ARMY_, OTHERS };
        const char * const SLIDER[2][5][2] = { { { "sound_volume", "sound_text" }, { "music_volume", "Music_Text" }, { "combat_animation_speed", "Combat_Speed_text" }, { "army_animation_speed", "Army_Speed_Text" }, { "enemy_animation_speed", "Enemy_Speed_Text" } },
                                               { { "sound_volume", "sound_text" }, { "music_volume", "Music_text" }, { "combat_animation_speed", "Combat_Speed_text" }, { nullptr, nullptr }, { nullptr, nullptr } } };
        const char * const TICK[2][5][2] = { { { "Quick_Combat_Checkbox", "Quick_Combat_Text" }, { "Coordinates_Checkbox", "Coordinates_Text" }, { "Army_Reminder_Checkbox", "Army_Reminder_Text" }, { "Movement_Path_Checkbox", "Movement_Path_Text" }, { "Animation_Checkbox", "Animation_Text" } },
                                             { { "Show_Damage_Checkbox", "Show_Damage_Text" }, { "Show_Death_Checkbox", "Show_Death_Text" }, { "Show_Miscellaneous_Checkbox", "Show_Miscellaneous_Text" }, { "Show_Movement_Grid_Checkbox", "Show_Movement_Grid_Text" }, { "Show_Grid_Checkbox", "Show_Grid_Text" } } };
        enum : uint8_t { B_OK, B_CANCEL, B_NEW, B_LOAD, B_SAVE, B_QUIT };
        const char * const PLACE[6] = { "ok_button", "cancel_button", "New_Game_Button", "Load_Game_Button", "Save_Game_Button", "Quit_Game_Button" };
        enum : uint8_t { W_TITLE, W_RIGHT, W_SOUND, W_MUSIC, W_FIGHT, W_ARMY, W_OTHERS, W_OFF, W_TICK, W_NEW = W_TICK + 5, W_LOAD, W_SAVE, W_QUIT, W_SIZE };
        const char * const KEYS[2][18] = { { "options_title.misc", "options_right_options.misc", "sound.dialog", "music.dialog", "animation_speed.dialog", "your_armies.options", "other_armies.options", "speed_off.options", "options_quick_combat.misc", "options_show_coordinates.misc",
                                             "options_army_reminder.misc", "options_movement_path.misc", "options_adventure_animations.misc", nullptr, nullptr, nullptr, nullptr, "screen_resolution" },
                                           { "combat_options_title.misc", nullptr, "sound.dialog", "music.dialog", "animation_speed.dialog", nullptr, nullptr, "speed_off.options", "combat_options_show_damage_numbers.misc", "combat_options_show_death_numbers.misc",
                                             "combat_options_show_other_numbers.misc", "combat_options_show_movement_shading.misc", "combat_options_show_combat_grid.misc", "combat_options_new.misc", "combat_options_load.misc", "combat_options_save.misc", "combat_options_quit.misc", nullptr } };
    }

    bool Options::prepare( Pack & p )
    {
        const char * const names[] = { WHOLE[0], WHOLE[1], BAR, CHECK, OK, CANCEL, BUTTON };
        return groups( p, names, sizeof names / sizeof *names );
    }
    bool Options::open( Pack & p, const bool battle, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _battle = battle;
        _screen = screen;
        _canvas = canvas;
        _was = habits;
        _slides = -1;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the settings";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        bool ok = true;
        Head * h = nullptr;
        const auto from = [&]( const char * const group ) {
            bigFree( h );
            h = p.group( group, 4, 5 );
            ok = ok && h;
        };
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        const auto box = [&]( const char * const layer ) {
            Part a = {};
            read( a, layer );
            bigFree( a.data );
            return a.ref.box();
        };
        from( WHOLE[battle] );
        read( _r->back, "Background" );
        _x = static_cast<int16_t>( ( SHOW_W - _r->back.ref.x1 ) / 2 );
        _y = static_cast<int16_t>( ( SHOW_H - _r->back.ref.y1 ) / 2 );
        const auto place = [&]( const char * const layer ) {
            const Box b = layer ? box( layer ) : Box{};
            return b.empty() ? b : b.moved( _x, _y );
        };
        for ( int i = 0; i < SLIDERS; ++i ) {
            _r->slider[i] = place( SLIDER[battle][i][0] );
            _r->told[i] = place( SLIDER[battle][i][1] );
        }
        for ( int i = 0; i < CHECKS; ++i ) {
            _r->check_[i] = place( TICK[battle][i][0] );
            _r->says[i] = place( TICK[battle][i][1] );
        }
        for ( int i = 0; i < BUTTONS; ++i )
            _r->place[i] = i < B_NEW || battle ? place( PLACE[i] ) : Box{};
        _r->title = place( "Title" );
        if ( !battle ) {
            _r->size[0] = place( "resolution_text" );
            _r->size[1] = place( "Options" );
            _r->size[2] = place( "800_text" );
            _r->board = place( "1280_checkbox" ).with( place( "1280_text" ) );
        }
        from( BAR );
        read( _r->arrow[0], "Up_Released" );
        read( _r->arrow[1], "Down_Released" );
        read( _r->bar, "Background" );
        read( _r->thumb, "Thumb" );
        from( CHECK );
        read( _r->check[0], "Released" );
        read( _r->check[1], "Pressed" );
        from( OK );
        read( _r->ok, "Released" );
        from( CANCEL );
        read( _r->cancel, "Released" );
        from( BUTTON );
        read( _r->button[0], "Released" );
        read( _r->button[1], "Disabled" );
        _r->words = box( "released_text" ).moved( -_r->button[0].ref.x0, -_r->button[0].ref.y0 );
        if ( !battle ) { /* in the middle of its column */
            const Box one = _r->button[0].ref.box().moved( -_r->button[0].ref.x0, -_r->button[0].ref.y0 );
            _r->board = one.moved( ( _r->size[0].x0 + _r->size[0].x1 - one.x1 ) / 2, _r->board.y0 );
        }
        bigFree( h );
        for ( Table t( p.store(), "strings.text" ); t.row(); )
            for ( int i = 0; i < 18; ++i )
                if ( KEYS[battle][i] && t.cell( 0 ).is( KEYS[battle][i] ) )
                    copy( _r->word[i], sizeof *_r->word, t.cell( 1 ) );
        ok = ok && _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.14" );
        if ( !ok )
            close();
        return ok;
    }
    void Options::close()
    {
        if ( !_r )
            return;
        for ( Part * const a : { &_r->back, &_r->arrow[0], &_r->arrow[1], &_r->bar, &_r->thumb, &_r->check[0], &_r->check[1], &_r->ok, &_r->cancel, &_r->button[0], &_r->button[1] } )
            bigFree( a->data );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
    }

    uint8_t & Options::value( const int i )
    {
        return i == SOUND ? habits.sound : i == MUSIC ? habits.music : i == FIGHT ? habits.fight : i == ARMY_ ? habits.army : habits.others;
    }
    int Options::most( const int i ) const
    {
        return i < FIGHT ? 10 : i == OTHERS ? Habits::OFF : Habits::OFF - 1;
    }
    bool * Options::ticked( const int i )
    {
        return _battle ? i == 0 ? &habits.damage : i == 1 ? &habits.deaths : i == 2 ? &habits.words : i == 3 ? &habits.shade : &habits.grid : i == 0 ? &habits.quick : i == 1 ? &habits.places : i == 2 ? &habits.reminds : i == 3 ? &habits.path : &habits.moves;
    }
    /* between the two arrows */
    Box Options::thumbAt( const int i ) const
    {
        const Box & s = _r->slider[i];
        const auto wide = []( const Part & p ) { return p.ref.x1 - p.ref.x0; };
        const int from = s.x0 + wide( _r->arrow[0] ), way = s.x1 - wide( _r->arrow[1] ) - from - wide( _r->thumb );
        const int x = from + way * const_cast<Options *>( this )->value( i ) / most( i ), y = s.y0 + ( _r->thumb.ref.y0 - _r->arrow[0].ref.y0 );
        return { x, y, x + wide( _r->thumb ), y + _r->thumb.ref.y1 - _r->thumb.ref.y0 };
    }
    void Options::sets( const int i, const int to )
    {
        uint8_t & v = value( i );
        const int is = std::clamp( to, 0, most( i ) );
        if ( v == is )
            return;
        v = static_cast<uint8_t>( is );
        if ( i < FIGHT )
            soundLevel( habits.sound, habits.music );
        const Box & s = _r->slider[i];
        paint( _r->told[i].with( { s.x0, s.y0, s.x1, s.y0 + _r->arrow[0].ref.y1 - _r->arrow[0].ref.y0 } ) );
    }

    void Options::draw( const Canvas & c ) const
    {
        const Box all_ = c.box();
        Options * const me = const_cast<Options *>( this );
        if ( under )
            under( c );
        else
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        put( c, all_, _r->back, _x, _y );
        words( c, _large, _r->title, _r->word[W_TITLE], true, INK, GLINT );
        words( c, _font, _r->size[0], _r->word[W_SIZE], true, INK, GLINT );
        words( c, _font, _r->size[1], _r->word[W_RIGHT], true, INK, GLINT );
        words( c, _font, _r->size[2], _battle ? "" : "640 x 480", false, INK, GLINT );
        for ( int i = 0; i < SLIDERS; ++i ) {
            const Box & s = _r->slider[i];
            if ( s.empty() )
                continue;
            const auto at = [&]( const Part & p, const Box & clip, const int x ) { put( c, clip.cut( all_ ), p, x - p.ref.x0, s.y0 - _r->arrow[0].ref.y0 ); };
            const int left = _r->arrow[0].ref.x1 - _r->arrow[0].ref.x0, right = _r->arrow[1].ref.x1 - _r->arrow[1].ref.x0, tile = _r->bar.ref.x1 - _r->bar.ref.x0;
            const Box track{ s.x0 + left, s.y0, s.x1 - right, s.y0 + 60 };
            for ( int x = track.x0 - 1; tile > 1 && x < track.x1; x += tile - 1 )
                at( _r->bar, track, x );
            at( _r->arrow[0], all_, s.x0 );
            at( _r->arrow[1], all_, s.x1 - right );
            const Box t = thumbAt( i );
            put( c, all_, _r->thumb, t.x0 - _r->thumb.ref.x0, t.y0 - _r->thumb.ref.y0 );
            char text[100];
            const int v = me->value( i );
            if ( i == OTHERS && v == Habits::OFF )
                snprintf( text, sizeof text, "%s: %s", _r->word[W_SOUND + i], _r->word[W_OFF] );
            else
                snprintf( text, sizeof text, "%s: %d", _r->word[W_SOUND + i], i < FIGHT ? v : v + 1 );
            words( c, _font, _r->told[i], text, true, INK, GLINT );
        }
        for ( int i = 0; i < CHECKS; ++i ) {
            const Part & p = _r->check[*me->ticked( i )];
            put( c, all_, p, _r->check_[i].x0 - p.ref.x0, _r->check_[i].y0 - p.ref.y0 );
            words( c, _font, _r->says[i], _r->word[W_TICK + i], false, INK, GLINT );
        }
        for ( int i = 0; i < BUTTONS; ++i ) {
            const Box & b = _r->place[i];
            if ( b.empty() )
                continue;
            const Part & p = i == B_OK ? _r->ok : i == B_CANCEL ? _r->cancel : _r->button[i == B_SAVE];
            put( c, all_, p, b.x0 - p.ref.x0, b.y0 - p.ref.y0 );
            if ( i >= B_NEW )
                words( c, _font, _r->words.moved( b.x0, b.y0 ), _r->word[W_NEW + i - B_NEW], true, INK, GLINT );
        }
        if ( const Box & b = _r->board; !b.empty() ) {
            put( c, all_, _r->button[0], b.x0 - _r->button[0].ref.x0, b.y0 - _r->button[0].ref.y0 );
            words( c, _font, _r->words.moved( b.x0, b.y0 ), board(), true, INK, GLINT );
        }
    }
    const char * Options::board() const /* the game has no word for it */
    {
        return static_cast<uint8_t>( _r->word[W_TITLE][0] ) >= 0xC0 ? "\xCF\xEB\xE0\xF2\xE0" : "Board";
    }
    void Options::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Options::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    Options::Did Options::leaves( const bool keeps )
    {
        if ( !keeps )
            habits = _was;
        soundLevel( habits.sound, habits.music );
        return LEAVES;
    }
    void Options::drag( const int x, const int y )
    {
        (void)y;
        if ( _slides < 0 )
            return;
        const Box & s = _r->slider[_slides], t = thumbAt( _slides );
        const int from = s.x0 + _r->arrow[0].ref.x1 - _r->arrow[0].ref.x0, way = std::max( 1, s.x1 - ( _r->arrow[1].ref.x1 - _r->arrow[1].ref.x0 ) - from - ( t.x1 - t.x0 ) );
        sets( _slides, ( std::max( 0, x - from - ( t.x1 - t.x0 ) / 2 ) * most( _slides ) + way / 2 ) / way );
    }
    Options::Did Options::click( const int x, const int y )
    {
        _slides = -1;
        if ( in( _r->board, x, y ) ) {
            leaves( true );
            return BOARD;
        }
        for ( int i = 0; i < BUTTONS; ++i )
            if ( const Box & b = _r->place[i]; !b.empty() && i != B_SAVE ) {
                const Part & p = i == B_OK ? _r->ok : i == B_CANCEL ? _r->cancel : _r->button[0];
                if ( in( { b.x0, b.y0, b.x0 + p.ref.x1 - p.ref.x0, b.y0 + p.ref.y1 - p.ref.y0 }, x, y ) ) {
                    leaves( i != B_CANCEL );
                    return i == B_NEW ? BEGINS : i == B_LOAD ? LOADS : i == B_QUIT ? QUITS : LEAVES;
                }
            }
        for ( int i = 0; i < CHECKS; ++i )
            if ( const Box b = _r->check_[i].with( _r->says[i] ); in( b, x, y ) ) {
                bool & is = *ticked( i );
                is = !is;
                paint( b.with( { b.x0, b.y0, b.x0 + 40, b.y0 + 30 } ) );
                return STAYS;
            }
        for ( int i = 0; i < SLIDERS; ++i ) {
            const Box & s = _r->slider[i];
            if ( s.empty() || !in( { s.x0, s.y0, s.x1, s.y0 + _r->arrow[0].ref.y1 - _r->arrow[0].ref.y0 }, x, y ) )
                continue;
            if ( x < s.x0 + _r->arrow[0].ref.x1 - _r->arrow[0].ref.x0 )
                sets( i, value( i ) - 1 );
            else if ( x >= s.x1 - ( _r->arrow[1].ref.x1 - _r->arrow[1].ref.x0 ) )
                sets( i, value( i ) + 1 );
            else {
                _slides = static_cast<int8_t>( i );
                drag( x, y );
            }
        }
        return STAYS;
    }
    Options::Did Options::key( const uint8_t k )
    {
        return k == '\n' || k == 27 ? leaves( k == '\n' ) : STAYS;
    }
    const char * Options::wrong() const
    {
        for ( int i = 0; i < 18; ++i )
            if ( KEYS[_battle][i] && !_r->word[i][0] )
                return "a word is missing";
        for ( int i = 0; i < SLIDERS; ++i )
            if ( SLIDER[_battle][i][0] && ( _r->slider[i].empty() || _r->told[i].empty() ) )
                return "a slider has no place";
        for ( int i = 0; i < CHECKS; ++i )
            if ( _r->check_[i].empty() || _r->says[i].empty() )
                return "a box has no place";
        for ( const Part * const a : { &_r->back, &_r->arrow[0], &_r->arrow[1], &_r->bar, &_r->thumb, &_r->check[0], &_r->check[1], &_r->ok, &_r->cancel, &_r->button[0], &_r->button[1] } )
            if ( !a->data )
                return "a picture is missing";
        return nullptr;
    }
}
