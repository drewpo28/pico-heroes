/*
 * pico-heroes - see hint.h: what the game's table of help tells about the buttons of the menus and of the windows that have no map below
 * them. Those with a right button of their own only have the yellow hints.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "atlas.h"
#include "begin.h"
#include "files.h"
#include "front.h"
#include "hint.h"
#include "lesson.h"
#include "options.h"
#include "realm.h"
#include "renown.h"
#include "smith.h"
#include "table.h"
#include "trail.h"
#include "yard.h"

namespace h4
{
    namespace
    {
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }
        template <class T, class I> const char * nth( const T & names, const I i )
        {
            return i >= 0 && static_cast<size_t>( i ) < sizeof names / sizeof *names ? names[i] : nullptr;
        }
        const char * const SHARED = "shared", *const DISPLAY = "material_display";
        const char * const HARD[] = { "difficulty_easy", "difficulty_normal", "difficulty_hard", "difficulty_expert", "difficulty_impossible" };
        const char * const WARE[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
    }

    bool tell( const Store & store, const Tip & tip, const bool held, char * const to, const uint32_t room )
    {
        to[0] = 0;
        if ( held && tip.yellow )
            return false;
        if ( tip.skill >= 0 && tip.well ) {
            char key[40];
            snprintf( key, sizeof key, "%s_%s", skill::WORD[tip.skill], skill::MASTERY[tip.well] );
            for ( Table t( store, "table.skills" ); t.row(); )
                if ( t.cell( 0 ).is( key ) )
                    copy( to, room, t.cell( held ? 2 : 1 ) );
            return to[0];
        }
        if ( !tip.item ) {
            snprintf( to, room, "%s", tip.name ? tip.name : "" );
            return to[0];
        }
        for ( Table t( store, "table.interface" ); t.row(); )
            if ( t.cell( 0 ).is( tip.window ) && t.cell( 1 ).is( tip.item ) )
                copy( to, room, t.cell( held ? 3 : 2 ) );
        if ( char * const at = tip.name ? strstr( to, "%town" ) : nullptr ) {
            const size_t have = strlen( to ), wide = strlen( tip.name );
            if ( have + wide >= room ) {
                to[0] = 0;
                return false;
            }
            memmove( at + wide, at + 5, strlen( at + 5 ) + 1 );
            memcpy( at, tip.name, wide );
        }
        if ( strchr( to, '%' ) ) /* what it is about is not known here */
            to[0] = 0;
        return to[0];
    }

    Tip Scroll::tip( const int x, const int y ) const
    {
        static const char * const NAME[ITEMS] = { "new_game", "new_game", "load_game", "save_game", "restart_game", "options", "main_menu", "quit", "scenario_information", "kingdom_overview", "quests", "marketplace", "thieves_guild", "trade", "view_world", "view_puzzle", nullptr, nullptr,
                                                  "replay_turn", "single_scenario", nullptr, nullptr, "campaign", nullptr, "options", "high_score", nullptr, "credits" };
        const Item i = at( x, y );
        return { i < INFORMATION ? "system_menu" : i < SCENARIOS ? "game_menu" : i < GAME_SETTINGS ? "new_game" : "main_menu", nth( NAME, i ) };
    }
    Tip Front::tip( const int x, const int y ) const
    {
        static const char * const NAME[ITEMS] = { "new_game", "load_game", "multiplayer", "options", "quit" };
        if ( _ask.is() || _credits )
            return {};
        return _menu.is() ? _menu.tip( x, y ) : Tip{ "main_menu", nth( NAME, at( x, y ) ) };
    }
    Tip Options::tip( const int x, const int y ) const
    {
        /* in the order of the sliders, the boxes and the buttons */
        static const char * const SLIDES[] = { "effects_volume", "music_volume", "combat_speed", "army_speed", "enemy_speed" };
        static const char * const TICKS[] = { "quick_combat", "coordinates", "show_army_reminder", "show_movement_path", "animation" };
        static const char * const GRIDS[] = { nullptr, nullptr, nullptr, "show_movement_grid", "show_grid" };
        static const char * const PRESS[] = { "ok", "cancel", "new", "load", "save", "quit" };
        for ( int i = 0; i < BUTTONS; ++i )
            if ( in( _r->place[i], x, y ) )
                return { i < 2 ? "options_menu" : "combat_options", nth( PRESS, i ) };
        for ( int i = 0; i < CHECKS; ++i )
            if ( in( _r->check_[i].with( _r->says[i] ), x, y ) )
                return _battle ? Tip{ "combat_options", nth( GRIDS, i ) } : Tip{ "options_menu", nth( TICKS, i ) };
        for ( int i = 0; i < SLIDERS; ++i )
            if ( in( _r->slider[i], x, y ) || in( _r->told[i], x, y ) )
                return { "options_menu", nth( SLIDES, i ) };
        return {};
    }
    Tip Atlas::tip( const int x, const int y ) const
    {
        static const char * const NAME[BUTTONS] = { nullptr, "ok", "magnify_1", "magnify_2", "magnify_4", "surface" };
        const int i = at( x, y );
        return { "view_world", i == B_LEVEL && !level() ? "underground" : nth( NAME, i ) };
    }
    Tip Renown::tip( const int x, const int y ) const
    {
        static const char * const NAME[] = { "exit", "reset", "standard", "campaign" };
        if ( _r->notice.is() )
            return {};
        for ( int i = 0; i < ( _kind == TABLE ? 4 : 1 ); ++i )
            if ( in( _r->press[i], x, y ) )
                return _kind == TABLE ? Tip{ "high_score", NAME[i] } : _kind == GUILD ? Tip{ "thieves_guild", "ok" } : _kind == SCENARIO ? Tip{ "scenario_information", "close" } : Tip{ SHARED, "ok" };
        if ( _kind == GUILD ) {
            static const char * const GRAPHS[] = { "towns", "armies", "income" };
            for ( int i = 0; i < 3; ++i )
                if ( in( _r->graph[i].with( _r->label[i] ), x, y ) )
                    return { "thieves_guild", GRAPHS[i] };
        }
        else if ( _kind == SCENARIO ) { /* in the order of its boxes */
            if ( in( _r->at[8].with( _r->at[10] ), x, y ) )
                return { SHARED, nth( HARD, _world->setup.level ) };
            if ( in( _r->at[9].with( _r->at[11] ), x, y ) )
                return { "campaign_screen", "map_difficulty" };
            for ( int i = 0; i < PLAYERS; ++i )
                if ( _r->team[i] >= 0 && in( _r->flag[i], x, y ) )
                    return { "scenario_information", "team_id" };
        }
        else if ( _kind == SCORE ) {
            constexpr int N = World::Score::PARTS;
            static const char * const PART[N] = { "player_difficulty", "map_difficulty", "time", "battles_won", "army_size", "wealth", "quests", "artifacts", "exploration", "hero_level", "castles" };
            for ( int i = 0; i < N; ++i )
                if ( in( _r->at[i].with( _r->at[N + i] ), x, y ) || ( i < 2 && in( _r->flag[i], x, y ) ) )
                    return { "win_game", PART[i] };
        }
        return {};
    }
    Tip Realm::tip( const int x, const int y ) const
    {
        static const char * const NAME[] = { "town_list", "hero_list", "army_list" };
        if ( _r->notice.is() )
            return {};
        if ( in( _r->ok, x, y ) )
            return _kind == LOG ? Tip{ "quest_log", "ok" } : Tip{ "kingdom_overview", "close" };
        for ( int i = 0; i < 3 && _kind != LOG; ++i )
            if ( in( _r->tab[i], x, y ) )
                return { "kingdom_overview", NAME[i] };
        for ( int i = 0; i < MATERIALS && _kind != LOG; ++i )
            if ( in( _r->money[i].with( _r->earned[i] ).with( _r->owned[i] ), x, y ) )
                return { DISPLAY, WARE[i], nullptr, true };
        for ( int i = 0; i < _seen && _first + i < _many && ( _kind == LAND || _kind == ARMIES ); ++i )
            if ( in( mapAt( i ), x, y ) )
                return { "kingdom_overview", "mini_mini_map", nullptr, _kind == LAND };
        if ( _kind == HEROES_ && _many ) {
            static const char * const NUMBER_[] = { "damage", "hit_points", "spell_points", "experience", "speed", "movement", "luck", "morale" };
            for ( int i = 0; i < NUMBERS; ++i )
                if ( Box b = _r->number[i]; b.x0 -= 26, in( b, x, y ) )
                    return { "kingdom_overview", nth( NUMBER_, i ) };
            for ( int i = 0; i < PRIMARY; ++i )
                for ( int j = 0; j < COLUMNS; ++j )
                    if ( _r->well[i][j] && in( _r->skill[i][j], x, y ) )
                        return { nullptr, nullptr, nullptr, false, _r->skillOf[i][j], _r->well[i][j] };
            static const char * const PRESS[2] = { "biography", "spellbook" };
            for ( int i = 0; i < 2; ++i )
                if ( in( _r->press[i], x, y ) )
                    return { i ? "army_screen" : "tavern", PRESS[i] };
        }
        return {};
    }
    Tip Smith::tip( const int x, const int y ) const
    {
        if ( _r->notice.is() )
            return _r->notice.tip( x, y );
        if ( in( _r->okayAt, x, y ) || in( _r->buyAt, x, y ) )
            return { SHARED, in( _r->okayAt, x, y ) ? "ok" : "buy" };
        static char name[48] H3_COLD;
        for ( int i = 0; i < _shown; ++i ) {
            const Ware & w = _r->ware[i];
            if ( in( w.less, x, y ) || in( w.more, x, y ) )
                return { "blacksmith", in( w.more, x, y ) ? "item_up" : "item_down" };
            if ( in( w.at, x, y ) ) {
                _world->nameOf( w.relic, false, name, sizeof name );
                return { nullptr, nullptr, name, true };
            }
        }
        return {};
    }
    Tip Trail::tip( const int x, const int y ) const
    {
        static const char * const WINDOW = "campaign", * const NAME[TABS] = { "campaign_info_tab", "scenario_info_tab", "scenario_details_tab" };
        if ( _r->notice.is() || _kind == RESULTS )
            return {};
        if ( _kind == CHOICE )
            return in( _r->press[0], x, y ) ? Tip{ WINDOW, "back" } : Tip{};
        if ( _rows && in( _r->pause, x, y ) )
            return { WINDOW, "pause_button" };
        if ( _rows && in( _r->replay, x, y ) )
            return { WINDOW, "replay_button" };
        if ( _kind != PROLOGUE )
            return {};
        static const char * const TALE[TABS] = { "campaign_description", "map_description", "game_statistics" };
        if ( in( _r->title, x, y ) || in( _r->words, x, y ) )
            return { "campaign_screen", in( _r->title, x, y ) ? "scenario_name" : nth( TALE, _tab ), nullptr, !in( _r->title, x, y ) };
        if ( in( _r->guard.with( _r->guardText ), x, y ) )
            return { SHARED, _about.how.roams ? "guards_pressed" : "guards_released" };
        for ( int i = 0; i < TABS; ++i )
            if ( in( _r->tab[i], x, y ) )
                return { WINDOW, NAME[i] };
        return { WINDOW, in( _r->press[0], x, y )                                       ? "begin"
                         : in( _r->press[1], x, y )                                     ? "back"
                         : in( _r->left, x, y )                                         ? "player_difficulty_left"
                         : in( _r->right, x, y )                                        ? "player_difficulty_right"
                         : in( _r->hardAt, x, y ) || in( _r->hardText, x, y )           ? "player_difficulty"
                         : in( _r->sizeAt, x, y )                                       ? "map_size"
                                                                                        : nullptr };
    }
    Tip Begin::tip( const int x, const int y ) const
    {
        static const char * const NAME[COLUMNS] = { "map_name", "size", "difficulty", "players", "human players", "allied", "map_type" };
        static const char * const LEVEL_[] = { "easy", "normal", "hard", "expert", "impossible" };
        static const char * const WINDOW = "file_open";
        if ( _ask.is() )
            return {};
        const int b = at( x, y );
        if ( b >= B_COLUMN && b < B_COLUMN + COLUMNS )
            return { WINDOW, NAME[b - B_COLUMN] };
        if ( b == B_SECOND )
            return { WINDOW, "cancel" };
        if ( !_options )
            return b == B_THIRD ? Tip{ "main_menu", "load_game" } : in( _r->about, x, y ) ? Tip{ WINDOW, "scenario_description" } : Tip{};
        if ( b == B_FIRST )
            return { WINDOW, "begin" };
        if ( in( _r->square.ref.box().with( _r->hardAt ), x, y ) )
            return { WINDOW, nth( LEVEL_, _how.level ), nullptr, true };
        if ( b == B_GUARDS || in( _r->moves, x, y ) )
            return { SHARED, _how.roams ? "guards_pressed" : "guards_released", nullptr, true };
        if ( in( _r->tale, x, y ) || in( _r->wins, x, y ) )
            return in( _r->tale, x, y ) ? Tip{ WINDOW, "scenario_description" } : Tip{ "campaign_screen", "win_conditions" };
        for ( int i = 0; i < PLAYERS && b == NONE_; ++i ) {
            const int dy = _r->row[i].y0 - _r->row[0].y0;
            if ( seat( i ) >= 0 && ( in( _r->flagAt.moved( 0, dy ), x, y ) || in( _r->teamAt.moved( 0, dy ), x, y ) ) )
                return { WINDOW, in( _r->flagAt.moved( 0, dy ), x, y ) ? "player_color_banner" : "team_id" };
        }
        return { WINDOW, b >= B_NAME && b < B_LINE ? "player_name" : b >= B_KIND && b < B_MAN ? "alignment" : b == B_LEFT || b == B_RIGHT ? "player_difficulty" : nullptr };
    }
    Tip Yard::tip( const int x, const int y ) const
    {
        static const char * const CREATE_ = "caravan_create", * const MENU_ = "caravan_initial";
        if ( _r->notice.is() )
            return _r->notice.tip( x, y );
        if ( _r->deal.is() )
            return {};
        for ( const Button & i : _r->button ) {
            if ( !i.id || !i.up || !in( i.at, x, y ) )
                continue;
            const char * const name = _world->town( _town ).name;
            switch ( i.id ) {
            case B_OK:
                return _kind == LORD ? Tip{ "choose_lord", "ok" } : _kind == CREATE ? Tip{ CREATE_, "OK" } : _kind == VIEW ? Tip{ "caravan_view", "close" } : Tip{ SHARED, "ok" };
            case B_CANCEL:
                return _kind == LORD ? Tip{ "choose_lord", "cancel" } : _kind == CREATE ? Tip{ CREATE_, "Cancel" } : Tip{ SHARED, "cancel" };
            case B_CREATE:
                return { MENU_, "Create" };
            case B_VIEW:
                return { MENU_, "View" };
            case B_ARRIVED:
                return { MENU_, "Arrived" };
            case B_FROM:
                return { CREATE_, "From_Town", name };
            case B_TO:
                return { CREATE_, "To_Town", name };
            case B_SEND:
                return { CREATE_, "Transport" };
            case B_BACK:
                return { CREATE_, "Move_Caravan" };
            case B_LOAD:
                return { CREATE_, "Move_Garrison_To_Caravan" };
            case B_LOAD2:
                return { CREATE_, "Move_Visiting_To_Caravan" };
            case B_HALF:
                return { CREATE_, "Split" };
            case B_BUY:
                return { CREATE_, "Buy", name };
            default:
                return {};
            }
        }
        if ( _kind == LORD ) {
            static const char * const OF[3] = { "name", "skill_level", "current_town" };
            for ( int i = 0; i < 3; ++i )
                if ( in( _r->days_[i], x, y ) )
                    return { "choose_lord", OF[i] };
        }
        if ( _kind == VIEW && in( _r->days_[2], x, y ) )
            return { "caravan_view", "location" };
        return {};
    }

    /* ---- the small windows ---- */
    Tip Notice::tip( const int x, const int y ) const
    {
        const int is = at( x, y );
        if ( ( is == 1 || is == 2 ) && _say->kind != Say::RUNS )
            return { SHARED, is == 1 ? "ok" : "cancel" };
        for ( int i = 0; i < _say->icons && _say->kind != Say::RUNS; ++i )
            for ( const char * const m : WARE )
                if ( _say->icon[i].set == Say::MATERIAL && in( _icon[i], x, y ) && _say->icon[i].name == Store::hash( m, static_cast<uint32_t>( strlen( m ) ) ) )
                    return { DISPLAY, m };
        for ( int i = 1; i < _say->icons && _say->layout == Say::SURRENDER; ++i ) /* the heroes who leave: their names are nowhere else */
            if ( in( _icon[i], x, y ) && _say->icon[i].words[0] )
                return { nullptr, nullptr, _say->icon[i].words };
        if ( _say->layout == Say::PICKS || _say->layout == Say::ARENA || _say->layout == Say::VORTEX || _say->layout == Say::TREE ) /* one of whom is chosen: the rows are their names; a tree's last icon is its price */
            for ( int i = 0, first = _say->icons - _say->rows - ( _say->layout == Say::TREE ); i < _say->rows && first >= 0; ++i )
                if ( in( _icon[first + i], x, y ) && _say->row[i][0] )
                    return { nullptr, nullptr, _say->row[i] };
        return {};
    }
    Tip Files::tip( const int x, const int y ) const
    {
        if ( _ask.is() )
            return _ask.tip( x, y );
        return in( _r->yes, x, y ) ? _saving ? Tip{ "save_game", "save" } : Tip{ "load_game", "load" } : in( _r->no, x, y ) ? Tip{ SHARED, "cancel" } : Tip{};
    }
    Tip Choice::tip( const int x, const int y ) const
    {
        if ( _tells.is() )
            return {};
        if ( in( _r->ok.ref.box(), x, y ) )
            return { SHARED, "ok" };
        if ( in( _r->harm.ref.box().with( _r->harmText ), x, y ) || in( _r->health.ref.box().with( _r->healthText ), x, y ) )
            return { SHARED, in( _r->harm.ref.box().with( _r->harmText ), x, y ) ? "damage" : "hit_points" };
        for ( int i = 0; i < _many; ++i )
            if ( in( _r->offer[i], x, y ) )
                return { nullptr, nullptr, nullptr, true, _offer[i], _world->hero( _hero ).skill[_offer[i]] + 1 };
        return {};
    }
    Tip Lesson::tip( const int x, const int y ) const
    {
        if ( _tells.is() )
            return {};
        for ( int i = 4; i < 7; ++i )
            if ( in( button( i ), x, y ) )
                return { SHARED, i == 4 ? _joins ? "accept" : "learn" : i == 5 ? "ok" : "cancel" };
        for ( int i = 0; i < 4; ++i )
            if ( !_joins && _r->label[i][0] && in( button( i ), x, y ) )
                return { nullptr, nullptr, _r->label[i], true };
        return {};
    }
}
