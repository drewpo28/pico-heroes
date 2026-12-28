/*
 * pico-heroes - see arena.h: the game's window after a battle: who won, what it was like, and whom each side has lost.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "arena.h"
#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        const char *const WINDOW = "layers.dialog.combat_results", *const RINGS = "layers.icons.creature_rings", *const OK = "layers.button.ok";
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        constexpr int FOUR = 4; /* in the upper row, three in the lower */
        int to( const int v )
        {
            return v * 4 / 5;
        }
    }

    bool Arena::results()
    {
        if ( _r->fort.level && !_ends ) { /* the castle as it is left, for the picture there */
            const Canvas c{ _land, 0, 0, LAND_WIDE, SHOW_H };
            if ( lies() )
                show( c, c.box(), doorAt( _now ), PICTURE );
            for ( int i = 0; i < FIELD + _things; ++i )
                if ( const int is = _r->order[i] - FIELD; is >= 0 && !( _r->thing[is].part == Fort::GATE + 1 && lies() ) ) {
                    const Thing_ & t = _r->thing[is];
                    show( c, c.box().cut( { t.x0, 0, t.x1, SHOW_H } ), t.part == Fort::GATE + 1 ? doorAt( _now ) : Seen{ t.head, t.x, t.y, 0 }, PICTURE );
                }
        }
        const int won_ = won(), mine = _foe[0].mine ? 0 : 1;
        soundQuiet();
        musicTune( won_ == mine ? "combat.win" : "combat.lose" );
        /* its pictures are many: those of the battle go */
        _ring.close();
        for ( Model & m : _r->model ) /* small, but they stand between the free pieces */
            for ( auto & d : m.head )
                for ( Head *& h : d ) {
                    bigFree( h );
                    h = nullptr;
                }
        _ends = true;
        _button = -1;
        _pointer = 0;
        for ( Part & p : _r->part ) {
            bigFree( p.data );
            p = {};
        }
        memset( _r->id, 0, sizeof _r->id );
        const auto phrase = [&]( const char * const key, char * const s, const uint32_t room ) { _world->phrase( key, s, room ); };
        phrase( "combat_results_title.combat", _r->title, sizeof _r->title );
        phrase( "victorious.combat", _r->won, sizeof _r->won );
        phrase( "defeated.combat", _r->lost, sizeof _r->lost );
        phrase( "creatures_lost_victor.combat", _r->losses[0], sizeof _r->losses[0] );
        phrase( "creatures_lost_loser.combat", _r->losses[1], sizeof _r->losses[1] );
        char text[300];
        int heroes = 0, one = -1;
        for ( int i = 0; i < _battle.fighters(); ++i )
            if ( const Fighter & f = _battle.fighter( i ); f.side == mine && f.hero() && f.alive() ) {
                ++heroes;
                one = f.what & ~HERO;
            }
        const bool fled = _battle.fled() >= 0;
        const int32_t paid = _battle.paid();
        phrase( won_ < 0 ? "both_died.combat" : won_ == mine ? ( paid ? "enemy_surrenders.combat" : fled ? "enemy_retreats.combat" : "player_won_battle.combat" ) : !fled ? "player_loses_battle.combat" : paid ? "player_surrenders.combat" : heroes == 1 ? "one_hero_retreats.combat" : "player_retreats.combat", text,
                sizeof text );
        const int town = _world->refuge( _foe[mine].player );
        char * out = _r->say.text;
        const char * const end = out + sizeof _r->say.text - 40;
        for ( const char * p = text; *p && out < end; ) {
            if ( !strncasecmp( p, "%hero_names", 11 ) ) {
                int n = 0;
                for ( int i = 0; i < _battle.fighters(); ++i )
                    if ( const Fighter & f = _battle.fighter( i ); f.side == mine && f.hero() && f.alive() && out < end )
                        out += snprintf( out, end - out + 30, "%s%s", n++ ? ( n == heroes ? " and " : ", " ) : "", _world->hero( f.what & ~HERO ).name );
                p += 11;
            }
            else if ( !strncasecmp( p, "%hero_name", 10 ) ) {
                out += snprintf( out, 30, "%s", one >= 0 ? _world->hero( one ).name : "" );
                p += 10;
            }
            else if ( !strncasecmp( p, "%town_name", 10 ) ) {
                out += snprintf( out, 30, "%s", town >= 0 ? _world->town( town ).name : "" );
                p += 10;
            }
            else if ( !strncasecmp( p, "%amount", 7 ) ) {
                out += snprintf( out, 14, "%ld", static_cast<long>( paid ) );
                p += 7;
            }
            else
                *out++ = *p++;
        }
        *out = 0;
        /* of a castle the film shows what becomes of it, not of the player */
        const char *first = "win_battle_intro", *round = "win_battle_loop";
        if ( _r->fort.level ) {
            first = won_ == 0 ? "capture_town_intro" : "defend_town_intro";
            round = won_ == 0 ? "capture_town_loop" : "defend_town_loop";
        }
        else if ( won_ != mine ) {
            first = !fled ? "lose_battle_intro" : paid ? nullptr : "retreat_intro";
            round = !fled ? "lose_battle_loop" : paid ? "surrender_loop" : "retreat_loop";
        }
        const Part * const back = part( WINDOW, "Background" );
        _r->screenOfFilm = part( WINDOW, "Cut_Scene" )->ref.box();
        if ( _r->reel.open( first, round, _canvas ) ) {
            Film::count( first, 100 );
            Film::count( round, 100 );
        }
        return back->data != nullptr;
    }

    void Arena::window( const Canvas & c )
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        put( c, part( WINDOW, "Background" ), 0, 0 );
        const auto box = [this]( const char * const name ) { return part( WINDOW, name )->ref.box(); };
        constexpr uint16_t BLACK = 0x0020;
        /* the game shows a film there; without movies.h4r it is the field */
        const Box film = box( "Cut_Scene" );
        const bool runs = _r->reel.film.at() >= 0;
        if ( runs )
            _r->reel.film.draw( c, film.x0, film.y0 );
        for ( int y = runs ? film.y1 : std::max( film.y0, c.y ); y < std::min( film.y1, c.y + c.h ); ++y )
            for ( int x = std::max( film.x0, c.x ); x < std::min( film.x1, c.x + c.w ); ++x )
                *c.at( x, y ) = _land[( ( SHOW_H - film.y1 + film.y0 ) / 2 + y - film.y0 ) * LAND_WIDE + ( FIELD_W - film.x1 + film.x0 ) / 2 + x - film.x0];
        put( c, part( WINDOW, "Cut_Scene_Frame" ), 0, 0 );
        middle( c, _large, box( "Title" ), _r->title, BLACK );
        const Box in = box( "Combat_Results_Text" );
        const int n = wrapped( _font, _r->say.text, in.x1 - in.x0, _r->words, sizeof _r->words );
        const char * s = _r->words;
        for ( int i = 0; i < n; ++i, s += strlen( s ) + 1 ) {
            const int y = ( in.y0 + in.y1 - n * _font.height() ) / 2 + i * _font.height();
            middle( c, _font, { in.x0, y, in.x1, y + _font.height() }, s, BLACK );
        }
        const int winner = std::max( won(), 0 );
        char group[64];
        const auto face = [&]( const uint16_t what, const int size ) {
            if ( what & HERO ) {
                snprintf( group, sizeof group, "layers.icons.hero.%s.%d", SCHOOL[_world->schoolOf( what & ~HERO ) % TOWNS], size );
                return part( group, _world->hero( what & ~HERO ).face );
            }
            snprintf( group, sizeof group, "layers.icons.creatures.%d", size );
            return part( group, _world->creature( what ).word );
        };
        for ( int k = 0; k < 2; ++k ) {
            const int side = k ? 1 - winner : winner;
            /* who led it: the best hero, or the strongest creatures */
            const Fighter * leader = nullptr;
            const auto worth = []( const Fighter & f ) { return static_cast<int64_t>( f.hero() ) << 50 | static_cast<int64_t>( f.worth ) << 8; };
            for ( int i = 0; i < _battle.fighters(); ++i )
                if ( const Fighter & f = _battle.fighter( i ); f.side == side && ( !leader || worth( f ) > worth( *leader ) ) )
                    leader = &f;
            const Box p = box( k ? "Loser_Portrait" : "Winner_Portrait" );
            if ( leader )
                put( c, face( leader->what, 82 ), p.x0, p.y0 );
            put( c, part( WINDOW, k ? "Loser_Frame" : "Winner_Frame" ), 0, 0 );
            put( c, part( WINDOW, k ? "Defeated" : "Victor" ), 0, 0 );
            put( c, part( WINDOW, k ? "Defeated_Losses" : "Victor_Losses" ), 0, 0 );
            middle( c, _font, box( k ? "Defeated" : "Victor" ), k || won() < 0 ? _r->lost : _r->won, BLACK );
            middle( c, _font, box( k ? "Defeated_Losses" : "Victor_Losses" ), _r->losses[k], BLACK );
            const Box rings = box( k ? "Loser_Rings" : "Winner_Rings" );
            const auto gone = [&]( const int i ) {
                const Fighter & f = _battle.fighter( i );
                return f.side != side || f.slot >= STACKS /* called by a spell */ ? 0 : f.first - ( _battle.fled() == side && !_battle.paid() && !f.hero() ? 0 : std::min( f.many, f.first ) );
            };
            int slot = 0, all_ = 0;
            for ( int i = 0; i < _battle.fighters(); ++i )
                all_ += gone( i ) > 0;
            for ( int i = 0; i < _battle.fighters(); ++i ) {
                const Fighter & f = _battle.fighter( i );
                if ( gone( i ) <= 0 )
                    continue;
                const int row = slot / FOUR, column = slot % FOUR, last = row ? all_ - FOUR - 1 : std::min( all_, FOUR ) - 1;
                const int x = rings.x0 + ( rings.x1 - rings.x0 - to( 256 ) ) / 2 + to( column * 58 ), y = rings.y0 + to( row * 72 );
                static const char * const RING[3][3] = { { "Left", "Middle", "Right" }, { "Top_Left", "Top", "Top_Right" }, { "Bottom_Left", "Bottom", "Bottom_Right" } };
                put( c, face( f.what, 52 ), x + to( 15 ), y + to( 15 ) );
                /* a ring is cut where the next one begins; one that has none beside it is put together of two */
                const char * const * const kind = RING[all_ <= FOUR ? 0 : 1 + row];
                if ( !column )
                    put( c, part( RINGS, kind[0] ), x, y );
                else if ( column < last )
                    put( c, part( RINGS, kind[1] ), x, y );
                if ( column == last )
                    put( c, part( RINGS, kind[2] ), x, y );
                put( c, part( RINGS, "inset" ), x, y );
                char s_[16];
                snprintf( s_, sizeof s_, "%ld", static_cast<long>( gone( i ) ) );
                middle( c, _font, { x + to( 16 ), y + to( 61 ), x + to( 68 ), y + to( 83 ) }, s_ );
                ++slot;
            }
        }
        const Box ok = box( "ok_button" );
        put( c, part( OK, _button == 0 ? "highlighted" : "released" ), ok.x0, ok.y0 );
    }
}
