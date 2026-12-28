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
        const char * const SHARED = "shared";
    }

    bool tell( const Store & store, const Tip & tip, const bool held, char * const to, const uint32_t room )
    {
        to[0] = 0;
        if ( !tip.item )
            return false;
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
        static const char * const NAME[ITEMS] = { "load_game", "save_game", "restart_game", "options", "main_menu", "scenario_information", "kingdom_overview", "quests", "marketplace", "thieves_guild", "trade", "view_world", "view_puzzle", nullptr, "replay_turn",
                                                  nullptr, "single_scenario", "campaign", nullptr, nullptr, nullptr, "options", "high_score", nullptr, "credits" };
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
                return _kind == TABLE ? Tip{ "high_score", NAME[i] } : _kind == GUILD ? Tip{ "thieves_guild", "ok" } : _kind == SCENARIO ? Tip{ "scenario_information", "close" } : Tip{};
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
        return {};
    }
    Tip Smith::tip( const int x, const int y ) const
    {
        return _r->notice.is() ? Tip{} : in( _r->okayAt, x, y ) ? Tip{ SHARED, "ok" } : in( _r->buyAt, x, y ) ? Tip{ "marketplace", "purchase" } : Tip{};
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
        static const char * const HARD[] = { "easy", "normal", "hard", "expert", "impossible" };
        static const char * const WINDOW = "file_open";
        if ( _ask.is() )
            return {};
        const int b = at( x, y );
        if ( b >= B_COLUMN && b < B_COLUMN + COLUMNS )
            return { WINDOW, NAME[b - B_COLUMN] };
        if ( !_options )
            return {};
        if ( in( _r->square.ref.box().with( _r->hardAt ), x, y ) )
            return { WINDOW, nth( HARD, _how.level ) };
        return { WINDOW, b >= B_KIND && b < B_MAN ? "alignment" : b == B_LEFT || b == B_RIGHT ? "player_difficulty" : nullptr };
    }
    Tip Yard::tip( const int x, const int y ) const
    {
        static const char * const CREATE_ = "caravan_create", * const MENU_ = "caravan_initial";
        if ( _r->notice.is() || _r->deal.is() )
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
        return {};
    }
}
