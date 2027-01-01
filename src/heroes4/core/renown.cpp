/*
 * pico-heroes - see renown.h. The game's own windows, 4/5 as large.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "renown.h"
#include "sheet.h"
#include "table.h"
#include "window.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace h4
{
    namespace
    {
        const char * const WINDOW[] = { "layers.dialog.scenario_information", "layers.dialog.thieves_guild", "layers.dialog.win", "layers.dialog.high_score" };
        const char *const LARGE = "layers.button.large", *const OK = "layers.button.ok", *const HARD = "layers.icons.difficulty_60", *const FLAGS = "layers.icons.flags.55", *const FACES = "layers.icons.creatures.52",
                          *const SCROLL = "layers.control.vertical_scroll";
        const char * const COLOUR[PLAYERS] = { "red", "blue", "green", "orange", "purple", "teal" };
        const char * const LEVEL[5] = { "easy", "normal", "hard", "expert", "impossible" };
        constexpr int BACK = 0, BUTTON_ = 1; /* the first parts of every window; a grey one follows where there is any */
        constexpr int to( const int v )
        {
            return v * 4 / 5;
        }
        /* the parts, in the order they are read */
        enum { S_BACK, S_BUTTON, S_HARD, S_MADE, S_FLAG, S_TEAM = S_FLAG + PLAYERS };
        enum { G_BACK, G_OK, G_BLACK, G_GOLD, G_INNER, G_BAR };
        enum { W_BACK, W_OK, W_SIGN, W_TOWN = W_SIGN + 7, W_HERO_FRAME, W_RANK_FRAME, W_HARD, W_MADE, W_RANK, W_HERO };
        enum { T_BACK, T_BUTTON, T_GREY, T_BAR, T_RING = T_BAR + 4, T_FACE };
        /* the boxes of the reckoning: a title and a text for each of Score::Part, then these */
        enum { A_TEXT = World::Score::PARTS, A_SCORE = 2 * World::Score::PARTS, A_RANK, A_NAME, A_HERO, A_RANK_ICON, A_HARD };
        /* and of the table */
        enum { T_RANK, T_DAYS, T_POINTS, T_NAME, T_MAP, T_FACE_AT, T_RING_AT };
        /* of the scenario */
        enum { S_TALE, S_TALE_HEAD, S_WINS, S_WINS_HEAD, S_LOSES, S_LOSES_HEAD, S_TEAMS, S_LEVEL, S_PLAYER, S_MAP_, S_HARD_AT, S_MADE_AT };

        bool allowed( const char c )
        {
            return c >= ' ' && c < 127;
        }
        void bluish( const Canvas & c, const Box & b )
        {
            const Box on = b.cut( c.box() );
            for ( int y = on.y0; y < on.y1; ++y )
                for ( int x = on.x0; x < on.x1; ++x )
                    *c.at( x, y ) = mix( *c.at( x, y ), 25, 5 );
        }
    }

    bool Renown::prepare( Pack & p )
    {
        const char * const names[] = { WINDOW[0], WINDOW[1], WINDOW[2], WINDOW[3], LARGE, OK, HARD, FLAGS, FACES, SCROLL };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const s : SCHOOL ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", s );
            const char * const one = name;
            ok = groups( p, &one, 1 ) && ok;
        }
        return ok;
    }

    /* ---- its parts ---- */
    int Renown::part( const char * const group, const uint32_t name )
    {
        if ( _parts == PARTS_ ) {
            lastError = "too many pictures in a window";
            _ok = false;
            return 0;
        }
        Head * const h = _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[_parts], h, name ) && _ok;
        bigFree( h );
        h3::alive();
        return _parts++;
    }
    int Renown::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    int Renown::face( const int hero )
    {
        char name[48];
        const uint32_t is = _world->hero( hero ).face;
        for ( int i = 0; i < TOWNS; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS] );
            Head * const h = _pack->group( name, 4, 5 );
            bool has = false;
            for ( int k = 0; h && k < h->refs; ++k )
                has = has || h->ref()[k].name == is;
            bigFree( h );
            if ( has )
                return part( name, is );
        }
        return -1;
    }
    /* from the game's table: in the main menu there is no world that knows them */
    bool Renown::ranks()
    {
        Table t( _pack->store(), "table.creatures" );
        _r->rank = t.rows > 2 ? static_cast<Rank *>( bigAlloc( t.rows * sizeof( Rank ) ) ) : nullptr;
        if ( !_r->rank ) {
            lastError = "no memory for a window";
            return false;
        }
        t.row();
        t.row();
        while ( t.row() )
            if ( t.number( 5 ) ) { /* else it is a heading */
                Rank & k = _r->rank[_r->ranks];
                k = {};
                copy( k.word, sizeof k.word, t.cell( 0 ) );
                copy( k.one, sizeof k.one, t.cell( 1 ) );
                if ( k.one[0] >= 'a' && k.one[0] <= 'z' )
                    k.one[0] = static_cast<char>( k.one[0] - 32 );
                k.worth = static_cast<uint16_t>( t.number( 25 ) );
                k.at = static_cast<uint16_t>( _r->ranks++ );
            }
        std::sort( _r->rank, _r->rank + _r->ranks, []( const Rank & a, const Rank & b ) { return a.worth != b.worth ? a.worth < b.worth : a.at < b.at; } );
        return _r->ranks > 0;
    }
    const Renown::Rank * Renown::rankOf( const int points, const int most ) const
    {
        return &_r->rank[std::clamp( ( ( _r->ranks - 1 ) * points + most / 2 ) / most, 0, _r->ranks - 1 )];
    }
    Box Renown::box( Head * const h, const char * const layer )
    {
        for ( int i = 0; h && i < h->refs; ++i )
            if ( h->ref()[i].name == hashed( layer ) )
                return h->ref()[i].box().moved( _dx, _dy );
        lastError = layer;
        _ok = false;
        return {};
    }
    void Renown::phrase( const char * const key, char * const to_, const size_t room )
    {
        _world->phrase( key, to_, static_cast<uint32_t>( room ) );
        for ( size_t n = strlen( to_ ); n && to_[n - 1] == ' '; )
            to_[--n] = 0;
    }

    /* ---- it opens ---- */
    bool Renown::open( Pack & p, const World & w, const Kind k, const About & about, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _about = about;
        _screen = screen;
        _canvas = canvas;
        _kind = k;
        _campaigns = about.campaigns;
        _asks = false;
        _parts = 0;
        _first = std::clamp( about.line - SEEN / 2, 0, Annals::LINES - SEEN );
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->notice ) Notice;
        _ok = _huge.open( p.store(), "font.prose_antique.22" ) && _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _tiny.open( p.store(), "font.prose_antique.10" );
        _dx = _dy = 0;
        if ( _ok ) {
            part( WINDOW[k], "Background" );
            const Ref & back = _r->part[BACK].ref;
            _dx = ( SHOW_W - back.x1 ) / 2;
            _dy = ( SHOW_H - back.y1 ) / 2;
            _ok = _ok && _r->part[BACK].data && ( k == SCENARIO ? scenario() : k == GUILD ? thieves() : ranks() && ( k == SCORE ? reckoning() : table() ) );
            bigFree( _r->rank );
            _r->rank = nullptr;
        }
        if ( _ok )
            return true;
        const char * const why = lastError ? lastError : "the pictures of a window are not there";
        close();
        lastError = why;
        return false;
    }
    void Renown::close()
    {
        if ( !_r )
            return;
        _r->notice.close();
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_huge, &_large, &_font, &_small, &_tiny } )
            f->close();
    }

    bool Renown::scenario()
    {
        Head * h = _pack->group( WINDOW[SCENARIO], 4, 5 );
        static const char * const BOX_[] = { "Map_Description", "Map_Description_Title", "Victory_Condition", "Victory_Title", "Loss_Condition", "Loss_Title", "Teams", "Difficulty", "Player_Difficulty_Text", "Map_Difficulty_Text", "player_Difficulty", "map_Difficulty" };
        for ( size_t i = 0; i < sizeof BOX_ / sizeof *BOX_; ++i )
            _r->at[i] = box( h, BOX_[i] );
        _r->title = box( h, "Map_Name" );
        const Box back = box( h, "Back" );
        for ( int i = 0; i < PLAYERS; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Flag_%d", i + 1 );
            _r->flag[i] = box( h, name );
        }
        bigFree( h );
        const int b = part( LARGE, "Released" );
        _r->press[0] = _r->part[b].ref.box().moved( back.x0, back.y0 );
        h = _pack->group( LARGE, 4, 5 );
        const int x = _dx, y = _dy;
        _dx = _dy = 0;
        _r->pressed = box( h, "released_text" );
        _dx = x, _dy = y;
        bigFree( h );
        const MapHead & m = *_about.map;
        part( HARD, LEVEL[std::min<int>( _world->setup.level, 4 )] );
        part( HARD, LEVEL[std::min<int>( m.level, 4 )] );
        /* the flags stand close together, whoever plays */
        for ( int i = 0; i < PLAYERS; ++i )
            _r->team[i] = -1;
        for ( int p = 0, n = 0; p < PLAYERS; ++p )
            if ( m.playing >> p & 1 )
                _r->team[n++] = static_cast<int8_t>( p );
        for ( int i = 0; i < PLAYERS; ++i )
            if ( _r->team[i] >= 0 )
                part( FLAGS, COLOUR[_r->team[i]] );
            else
                ++_parts;
        for ( int i = 0; i < PLAYERS; ++i ) {
            char name[12];
            snprintf( name, sizeof name, "team_%d", _r->team[i] >= 0 ? std::min<int>( m.team[_r->team[i]], PLAYERS - 1 ) + 1 : 1 );
            if ( _r->team[i] >= 0 )
                part( FLAGS, name );
            else
                ++_parts;
        }
        snprintf( _r->head, sizeof _r->head, "%s", m.name );
        static const char * const KEY_[] = { nullptr, "scene_info_description_title.misc", nullptr, "scene_info_victory_title.misc", nullptr, "scene_info_loss_title.misc", "scene_info_teams.misc", "scene_info_difficulty.misc", "scene_info_player_difficulty.misc", "scene_info_map_difficulty.misc" };
        for ( size_t i = 0; i < sizeof KEY_ / sizeof *KEY_; ++i )
            if ( KEY_[i] )
                phrase( KEY_[i], _r->word[i], sizeof _r->word[i] );
        phrase( "scene_info_back.misc", _r->button[0], sizeof _r->button[0] );
        if ( _about.told )
            snprintf( _r->tale, sizeof _r->tale, "%s", _about.told->about );
        for ( int k = 0; k < 2; ++k )
            if ( !_world->goal( k, _r->goal[k], sizeof _r->goal[k] ) ) {
                const char * const s = !_about.told ? "" : k ? _about.told->loses : _about.told->wins;
                snprintf( _r->goal[k], sizeof _r->goal[k], "%s", s );
                if ( !*s )
                    phrase( k ? "default_loss_condition" : "default_victory_condition", _r->goal[k], sizeof _r->goal[k] );
            }
        return _ok;
    }

    bool Renown::thieves()
    {
        Head * const h = _pack->group( WINDOW[GUILD], 4, 5 );
        _r->title = box( h, "Title" );
        _r->words = box( h, "Text" );
        static const char *const GRAPH[3] = { "Town_Graph", "Army_Graph", "Income_Graph" }, *const LABEL[3] = { "Town_Text", "Army_Text", "Income_Text" };
        for ( int i = 0; i < 3; ++i )
            _r->graph[i] = box( h, GRAPH[i] ), _r->label[i] = box( h, LABEL[i] );
        const Box ok = box( h, "ok_button" );
        bigFree( h );
        _r->press[0] = _r->part[part( OK, "Released" )].ref.box().moved( ok.x0, ok.y0 );
        for ( const char * const s : { "Black_Outline", "Gold_Border", "Inner_Outline" } )
            part( WINDOW[GUILD], s );
        for ( const char * const s : COLOUR ) {
            char name[16];
            snprintf( name, sizeof name, "%s_Bar", s );
            part( WINDOW[GUILD], name );
        }
        phrase( "thieves_guild_title.misc", _r->head, sizeof _r->head );
        phrase( "thieves_guild_intro.misc", _r->tale, sizeof _r->tale );
        phrase( "thieves_guild_towns.misc", _r->word[0], sizeof _r->word[0] );
        phrase( "thieves_guild_armies.misc", _r->word[1], sizeof _r->word[1] );
        phrase( "thieves_guild_income.misc", _r->word[2], sizeof _r->word[2] );
        _world->standing( _r->standing );
        return _ok;
    }

    bool Renown::reckoning()
    {
        static const char * const NAME_[S::PARTS] = { "player_difficulty", "map_difficulty", "time", "battles_won", "army_size", "wealth", "quests", "artifacts", "exploration", "hero", "town" };
        const World & w = *_world;
        w.score( _r->score );
        const S & s = _r->score;
        const Rank & rank = *rankOf( s.all, 1000 );
        Head * const h = _pack->group( WINDOW[SCORE], 4, 5 );
        char name[40];
        _r->title = box( h, "Title" );
        for ( int i = 0; i < S::PARTS; ++i ) {
            snprintf( name, sizeof name, "%s_title", NAME_[i] );
            _r->at[i] = box( h, name );
            snprintf( name, sizeof name, "%s_text", NAME_[i] );
            _r->at[A_TEXT + i] = box( h, name );
            snprintf( name, sizeof name, "%s_title.score", NAME_[i] );
            phrase( name, _r->word[i], sizeof _r->word[i] );
        }
        _r->at[A_SCORE] = box( h, "Score" );
        _r->at[A_RANK] = box( h, "Rank" );
        _r->at[A_NAME] = box( h, "Name" );
        _r->at[A_HERO] = box( h, "Hero_Portrait" );
        _r->at[A_RANK_ICON] = box( h, "Rank_Icon" );
        _r->flag[0] = box( h, "Player_Difficulty" );
        _r->flag[1] = box( h, "Map_Difficulty" );
        _r->edit = box( h, "Player" );
        const Box ok = box( h, "Close_Button" );
        bigFree( h );
        _r->press[0] = _r->part[part( OK, "Released" )].ref.box().moved( ok.x0, ok.y0 );
        for ( int i = S::TIME; i <= S::EXPLORED; ++i )
            part( WINDOW[SCORE], NAME_[i] );
        snprintf( name, sizeof name, "%s_Town", SCHOOL[s.town < 0 ? 0 : s.town % TOWNS] );
        part( WINDOW[SCORE], name );
        part( WINDOW[SCORE], "Hero_Frame" );
        part( WINDOW[SCORE], "Rank_Frame" );
        part( HARD, LEVEL[s.many[S::DIFFICULTY] % 5] );
        part( HARD, LEVEL[s.many[S::MAP] % 5] );
        part( FACES, rank.word );
        if ( s.hero >= 0 )
            face( s.hero );
        phrase( "title.score", _r->head, sizeof _r->head );
        char word[40];
        for ( const int i : { S::DIFFICULTY, S::MAP } ) {
            snprintf( name, sizeof name, "%s.score", LEVEL[s.many[i] % 5] );
            phrase( name, word, sizeof word );
            snprintf( _r->word[A_TEXT + i], sizeof *_r->word, "%s\n%d%%", word, static_cast<int>( s.points[i] ) );
        }
        static const char * const UNIT[S::PARTS] = { nullptr, nullptr, "week.score", "battle_won.score", "army_value.score", "gold_value.score", "quests_completed.score", "artifacts_collected.score", "explored.score", nullptr, "towns_owned.score" };
        for ( int i = S::TIME; i < S::PARTS; ++i ) {
            if ( i == S::HERO_ )
                snprintf( word, sizeof word, "%s", s.hero >= 0 ? w.nameless( s.hero ) : "" );
            else
                phrase( UNIT[i], word, sizeof word );
            char * const to_ = _r->word[A_TEXT + i];
            if ( i == S::HERO_ )
                snprintf( to_, sizeof *_r->word, "%s\n%d", word, static_cast<int>( s.points[i] ) );
            else if ( i == S::EXPLORED )
                snprintf( to_, sizeof *_r->word, "%d %s\n%d", static_cast<int>( s.many[i] ), word, static_cast<int>( s.points[i] ) );
            else
                snprintf( to_, sizeof *_r->word, "%s %d\n%d", word, static_cast<int>( s.many[i] ), static_cast<int>( s.points[i] ) );
        }
        phrase( "total.score", word, sizeof word );
        snprintf( _r->word[A_SCORE], sizeof *_r->word, "%s: %d", word, static_cast<int>( s.all ) );
        phrase( "rank.score", word, sizeof word );
        snprintf( _r->word[A_RANK], sizeof *_r->word, "%s: %s", word, rank.one );
        phrase( "name.score", word, sizeof word );
        snprintf( _r->word[A_NAME], sizeof *_r->word, "%s:", word );
        _r->edit.x0 = static_cast<decltype( _r->edit.x0 )>( _r->at[A_NAME].x0 + _large.width( _r->word[A_NAME] ) + 6 );
        if ( w.cheated )
            phrase( "cheater.misc", _r->name, sizeof _r->name );
        else /* as the person was called before the game, else as the last one was */
            snprintf( _r->name, sizeof _r->name, "%s", w.eye < PLAYERS && w.setup.name[w.eye][0] ? w.setup.name[w.eye] : _about.best->last );
        return _ok;
    }

    bool Renown::table()
    {
        if ( named() >= 0 )
            snprintf( _r->name, sizeof _r->name, "%s", _about.best->last );
        Head * h = _pack->group( WINDOW[TABLE], 4, 5 );
        _r->title = box( h, "Title_Text" );
        static const char * const BOX_[] = { "Rank_Text", "Days_Text", "Score_Text", "Player_Text", "Map_Text", "Creature_Portrait", "Creature_Ring" };
        for ( size_t i = 0; i < sizeof BOX_ / sizeof *BOX_; ++i )
            _r->at[i] = box( h, BOX_[i] );
        for ( int i = 0; i < SEEN; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "Position_%d", i + 1 );
            _r->row[i] = box( h, name );
        }
        static const char *const PRESS[4] = { "OK_Button", "Reset_Button", "Standard_Button", "Campaign_Button" }, *const KEY_[4] = { "next.high_score", "reset.high_score", "standard.high_score", "campaign.high_score" };
        const Ref & b = _r->part[part( LARGE, "Released" )].ref;
        for ( int i = 0; i < 4; ++i ) {
            const Box to_ = box( h, PRESS[i] );
            _r->press[i] = Box{ 0, 0, b.x1 - b.x0, b.y1 - b.y0 }.moved( to_.x0, to_.y0 );
            phrase( KEY_[i], _r->button[i], sizeof _r->button[i] );
        }
        _r->track = box( h, "Scrollbar" );
        bigFree( h );
        h = _pack->group( LARGE, 4, 5 );
        _r->pressed = box( h, "released_text" );
        bigFree( h );
        part( LARGE, "Disabled" );
        for ( const char * const s : { "Background", "Up_Released", "Down_Released", "Thumb" } )
            part( SCROLL, s );
        _r->track.x1 = _r->track.x0 + _r->part[T_BAR].ref.x1 - _r->part[T_BAR].ref.x0;
        part( WINDOW[TABLE], "Creature_Ring" );
        for ( int k = 0; k < 2; ++k )
            for ( const Annals::Line & l : _about.best->line[k] )
                part( FACES, rankOf( l.score, k ? 5000 : 1000 )->word );
        phrase( "title.high_score", _r->head, sizeof _r->head );
        phrase( "days.high_score", _r->word[0], sizeof _r->word[0] );
        phrase( "score.high_score", _r->word[1], sizeof _r->word[1] );
        return _ok;
    }

    /* ---- the picture ---- */
    void Renown::draws( const Canvas & c, const int i, const int x, const int y ) const
    {
        put( c, c.box(), _r->part[i], x, y );
    }
    void Renown::fitted( const Canvas & c, const Box & b, const char * const s, const bool middle ) const
    {
        const Font * f = &_tiny;
        for ( const Font * const k : { &_huge, &_large, &_font, &_small } )
            if ( k->height() <= b.y1 - b.y0 + 3 && k->width( s ) <= b.x1 - b.x0 ) {
                f = k;
                break;
            }
        h4::words( c, *f, b, s, middle, INK, GLINT );
    }
    void Renown::button( const Canvas & c, const int i, const bool can ) const
    {
        const Box & b = _r->press[i];
        draws( c, can ? BUTTON_ : BUTTON_ + 1, b.x0, b.y0 );
        fitted( c, _r->pressed.moved( b.x0, b.y0 ), _r->button[i], true );
    }
    void Renown::draw( const Canvas & c ) const
    {
        if ( under )
            under( c );
        else
            memset( c.px, 0, c.w * c.h * sizeof *c.px );
        draws( c, BACK, _dx, _dy );
        fitted( c, _r->title, _r->head, true );
        if ( _kind == SCENARIO )
            drawScenario( c );
        else if ( _kind == GUILD )
            drawThieves( c );
        else if ( _kind == SCORE )
            drawScore( c );
        else
            drawTable( c );
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    void Renown::drawScenario( const Canvas & c ) const
    {
        for ( const int i : { S_TALE_HEAD, S_WINS_HEAD, S_LOSES_HEAD, S_TEAMS, S_LEVEL, S_PLAYER, S_MAP_ } )
            fitted( c, _r->at[i], _r->word[i], true );
        block( c, _font, _small, _r->at[S_WINS], _r->goal[0] );
        block( c, _font, _small, _r->at[S_LOSES], _r->goal[1] );
        /* what does not fit is told by the right button */
        const Box & b = _r->at[S_TALE];
        if ( reaches( c, b ) ) {
            static char rows[1700] H3_COLD;
            const Font * f = nullptr;
            int n = 0;
            for ( const Font * const k : { &_font, &_small, &_tiny } ) {
                f = k;
                n = wrapped( *f, _r->tale, b.x1 - b.x0, rows, sizeof rows );
                if ( n * f->height() <= b.y1 - b.y0 )
                    break;
            }
            int y = b.y0;
            for ( const char * r = rows; n-- && y + f->height() <= b.y1 + 2; r += strlen( r ) + 1, y += f->height() )
                f->draw( c, ( b.x0 + b.x1 - f->width( r ) ) / 2, y, r, INK, GLINT );
        }
        draws( c, S_HARD, _r->at[S_HARD_AT].x0, _r->at[S_HARD_AT].y0 );
        draws( c, S_MADE, _r->at[S_MADE_AT].x0, _r->at[S_MADE_AT].y0 );
        for ( int i = 0; i < PLAYERS; ++i )
            if ( _r->team[i] >= 0 ) {
                draws( c, S_FLAG + i, _r->flag[i].x0, _r->flag[i].y0 );
                draws( c, S_TEAM + i, _r->flag[i].x0, _r->flag[i].y0 );
            }
        button( c, 0, true );
    }
    void Renown::drawThieves( const Canvas & c ) const
    {
        block( c, _font, _small, _r->words, _r->tale );
        draws( c, G_OK, _r->press[0].x0, _r->press[0].y0 );
        const World::Standing & s = _r->standing;
        int many = 0;
        for ( const auto & o : s.of )
            many += o.plays;
        const Ref & red = _r->part[G_BAR].ref;
        const int by = _r->part[G_BAR + 2].ref.x0 - red.x0, wide = red.x1 - red.x0, high = red.y1 - red.y0;
        for ( int g = 0; g < 3; ++g ) {
            const Box & b = _r->graph[g];
            fitted( c, _r->label[g], _r->word[g], true );
            int x = b.x0 + ( b.x1 - b.x0 ) / 2 - ( by * ( many - 1 ) + wide ) / 2;
            const int32_t most = std::max<int32_t>( 1, g == 0 ? s.towns : g == 1 ? s.army : s.income );
            for ( int p = 0; p < PLAYERS; ++p ) {
                const auto & o = s.of[p];
                if ( !o.plays )
                    continue;
                const int is = std::clamp( static_cast<int>( int64_t{ g == 0 ? o.towns : g == 1 ? o.army : o.income } * high / most ), 1, high );
                static constexpr int MORE[4] = { 6, 5, 2, 0 }; /* so much of what is around it is seen above */
                for ( int k = 0; k < 4; ++k ) {
                    const int i = k < 3 ? G_BLACK + k : G_BAR + p;
                    const Ref & a = _r->part[i].ref;
                    const int dx = k < 3 ? x - red.x0 : x - a.x0;
                    const Box clip = Box{ a.x0 + dx, _dy + a.y1 - is - MORE[k], a.x1 + dx, _dy + a.y1 }.cut( c.box() );
                    if ( !clip.empty() )
                        put( c, clip, _r->part[i], dx, _dy );
                }
                x += by;
            }
        }
    }
    void Renown::drawScore( const Canvas & c ) const
    {
        for ( int i = W_SIGN; i <= W_TOWN; ++i )
            draws( c, i, _dx, _dy );
        const auto at = [&]( const int i, const Box & b ) {
            if ( i < _parts && _r->part[i].data )
                draws( c, i, b.x0, b.y0 );
        };
        at( W_HERO, _r->at[A_HERO] );
        at( W_RANK, _r->at[A_RANK_ICON] );
        draws( c, W_HERO_FRAME, _dx, _dy );
        draws( c, W_RANK_FRAME, _dx, _dy );
        at( W_HARD, _r->flag[0] );
        at( W_MADE, _r->flag[1] );
        for ( int i = 0; i < S::PARTS; ++i ) {
            fitted( c, _r->at[i], _r->word[i], true );
            block( c, _font, _small, _r->at[A_TEXT + i], _r->word[A_TEXT + i] );
        }
        for ( const int i : { A_SCORE, A_RANK, A_NAME } )
            h4::words( c, _large, _r->at[i], _r->word[i], false, INK, GLINT );
        const Box & e = _r->edit;
        h4::words( c, _large, e, _r->name, false, INK, GLINT );
        if ( !_world->cheated ) {
            const int x = std::min( e.x0 + _large.width( _r->name ) + 1, e.x1 - 1 );
            const Box caret = Box{ x, e.y0, x + 2, e.y1 }.cut( c.box() );
            for ( int y = caret.y0; y < caret.y1; ++y )
                for ( int k = caret.x0; k < caret.x1; ++k )
                    *c.at( k, y ) = INK;
        }
        draws( c, W_OK, _r->press[0].x0, _r->press[0].y0 );
    }
    Box Renown::thumb() const
    {
        const Ref & up = _r->part[T_BAR + 1].ref, &down = _r->part[T_BAR + 2].ref, &a = _r->part[T_BAR + 3].ref;
        const Box & t = _r->track;
        const int from = t.y0 + up.y1 - up.y0, way = t.y1 - ( down.y1 - down.y0 ) - from - ( a.y1 - a.y0 ), x = ( t.x0 + t.x1 - ( a.x1 - a.x0 ) ) / 2, y = from + way * _first / ( Annals::LINES - SEEN );
        return { x, y, x + a.x1 - a.x0, y + a.y1 - a.y0 };
    }
    void Renown::drawTable( const Canvas & c ) const
    {
        for ( int i = 0; i < SEEN; ++i ) {
            if ( !reaches( c, _r->row[i] ) )
                continue;
            const int n = _first + i, x = _r->row[i].x0 - _r->row[0].x0, y = _r->row[i].y0 - _r->row[0].y0;
            const Annals::Line & l = _about.best->line[_campaigns][n];
            const Part & face_ = _r->part[T_FACE + _campaigns * Annals::LINES + n];
            const Box f = _r->at[T_FACE_AT].moved( x, y );
            if ( face_.data )
                put( c, c.box(), face_, f.x0, f.y0 );
            draws( c, T_RING, _dx + x, _dy + y );
            if ( _campaigns == _about.campaigns && n == _about.line )
                bluish( c, _r->row[i] );
            char s[100];
            snprintf( s, sizeof s, "%d", n + 1 );
            fitted( c, _r->at[T_RANK].moved( x, y ), s, true );
            snprintf( s, sizeof s, "%s: %d", _r->word[0], l.days );
            fitted( c, _r->at[T_DAYS].moved( x, y ), s, true );
            snprintf( s, sizeof s, "%s: %d", _r->word[1], static_cast<int>( l.score ) );
            fitted( c, _r->at[T_POINTS].moved( x, y ), s, true );
            if ( _campaigns && n == named() ) { /* it is typed there */
                snprintf( s, sizeof s, "%s_", _r->name );
                fitted( c, _r->at[T_NAME].moved( x, y ), s, true );
            }
            else
                fitted( c, _r->at[T_NAME].moved( x, y ), l.name, true );
            fitted( c, _r->at[T_MAP].moved( x, y ), l.map, true );
        }
        for ( int i = 0; i < 4; ++i )
            button( c, i, i < 2 || _campaigns != ( i == 3 ) );
        const Box & t = _r->track;
        const Ref & back = _r->part[T_BAR].ref, &up = _r->part[T_BAR + 1].ref, &down = _r->part[T_BAR + 2].ref, &a = _r->part[T_BAR + 3].ref;
        const Box in_ = t.cut( c.box() );
        const int tile = back.y1 - back.y0;
        for ( int y = t.y0 - 1; tile > 1 && y < t.y1 && !in_.empty(); y += tile - 1 )
            put( c, in_, _r->part[T_BAR], t.x0 - back.x0, y - back.y0 );
        const auto middle = [&]( const Ref & r ) { return ( t.x0 + t.x1 - ( r.x1 - r.x0 ) ) / 2 - r.x0; };
        draws( c, T_BAR + 1, middle( up ), t.y0 - up.y0 );
        draws( c, T_BAR + 2, middle( down ), t.y1 - down.y1 );
        const Box at = thumb();
        draws( c, T_BAR + 3, at.x0 - a.x0, at.y0 - a.y0 );
    }
    void Renown::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Renown::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    /* ---- what one does ---- */
    void Renown::scroll( const int to_ )
    {
        const int now = std::clamp( to_, 0, Annals::LINES - SEEN );
        if ( _kind != TABLE || now == _first )
            return;
        _first = now;
        for ( const Box & b : _r->row )
            paint( b );
        paint( _r->track );
    }
    void Renown::type( const char * const s )
    {
        snprintf( _r->name, sizeof _r->name, "%s", s );
        if ( const int i = named() - _first; _kind == TABLE ) {
            if ( _campaigns && i >= 0 && i < SEEN )
                paint( _r->row[i] );
            return;
        }
        for ( size_t n = strlen( _r->name ); n && _large.width( _r->name ) > _r->edit.x1 - _r->edit.x0 - 4; )
            _r->name[--n] = 0;
        paint( { _r->edit.x0 - 2, _r->edit.y0 - 4, _r->edit.x1 + 4, _r->edit.y1 + 8 } );
    }
    Renown::Did Renown::answered( const int choice )
    {
        if ( choice < 0 )
            return STAYS;
        const Box b = _r->notice.box();
        _r->notice.close();
        const bool resets = _asks && choice;
        _asks = false;
        if ( !resets ) {
            paint( b );
            return STAYS;
        }
        /* the pictures are others now: it opens anew */
        _about.best->first( *_world );
        const bool was = _campaigns;
        About about = _about;
        about.line = -1;
        if ( !open( *_pack, *_world, TABLE, about, _screen, _canvas ) )
            return CLOSES;
        _campaigns = was;
        all();
        return KEEPS;
    }
    Renown::Did Renown::click( const int x, const int y )
    {
        if ( _r->notice.is() ) {
            Box b = {};
            const int done = _r->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            return answered( done );
        }
        if ( in( _r->press[0], x, y ) )
            return CLOSES;
        if ( _kind != TABLE )
            return STAYS;
        if ( in( _r->press[1], x, y ) ) {
            memset( static_cast<void *>( &_r->say ), 0, sizeof _r->say );
            _r->say.kind = Say::ASKS;
            _r->say.x = SHOW_W / 2;
            _r->say.y = SHOW_H / 2;
            _world->phrase( "confirm_reset.high_score", _r->say.text, sizeof _r->say.text );
            _asks = _r->notice.open( *_pack, _font, _r->say, 0, 0 );
            if ( _asks )
                paint( _r->notice.box() );
        }
        for ( int i = 2; i < 4; ++i )
            if ( in( _r->press[i], x, y ) && _campaigns != ( i == 3 ) ) {
                _campaigns = i == 3;
                _first = 0;
                all();
            }
        const Box & t = _r->track;
        if ( in( t, x, y ) ) {
            const Ref & up = _r->part[T_BAR + 1].ref, &down = _r->part[T_BAR + 2].ref;
            if ( y < t.y0 + up.y1 - up.y0 )
                scroll( _first - 1 );
            else if ( y >= t.y1 - ( down.y1 - down.y0 ) )
                scroll( _first + 1 );
            else
                drag( x, y );
        }
        return STAYS;
    }
    void Renown::ask( const int x, const int y )
    {
        if ( _r->notice.is() || _kind != SCENARIO || !in( _r->at[S_TALE], x, y ) || !_r->tale[0] )
            return;
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = SHOW_H / 2;
        snprintf( s.title, sizeof s.title, "%.40s", _r->word[S_TALE_HEAD] );
        snprintf( s.text, sizeof s.text, "%s", _r->tale );
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    Renown::Did Renown::key( const uint8_t k )
    {
        if ( _r->notice.is() ) {
            Box b = {};
            const int done = k == '\n' || k == 27 ? _r->notice.key( k == '\n', b ) : -1;
            if ( !b.empty() )
                paint( b );
            return answered( done );
        }
        if ( k == '\n' || k == 27 )
            return CLOSES;
        if ( k == 1 || k == 2 )
            scroll( _first + ( k == 1 ? -1 : 1 ) );
        else if ( ( _kind == SCORE && !_world->cheated ) || named() >= 0 ) {
            char s[Annals::NAME + 1];
            const size_t n = strlen( _r->name );
            memcpy( s, _r->name, n + 1 );
            if ( k == 8 && n )
                s[n - 1] = 0;
            else if ( allowed( static_cast<char>( k ) ) && n + 1 < Annals::NAME )
                s[n] = static_cast<char>( k ), s[n + 1] = 0;
            else
                return STAYS;
            type( s );
        }
        return STAYS;
    }
    void Renown::drag( const int x, const int y )
    {
        const Box & t = _r->track;
        if ( _kind != TABLE || _r->notice.is() || !in( t, x, y ) )
            return;
        const Ref & up = _r->part[T_BAR + 1].ref, &down = _r->part[T_BAR + 2].ref, &a = _r->part[T_BAR + 3].ref;
        const int from = t.y0 + up.y1 - up.y0 + ( a.y1 - a.y0 ) / 2, way = t.y1 - ( down.y1 - down.y0 ) - ( a.y1 - a.y0 + 1 ) / 2 - from;
        if ( way > 0 && y >= t.y0 + up.y1 - up.y0 && y < t.y1 - ( down.y1 - down.y0 ) )
            scroll( ( std::clamp( y - from, 0, way ) * ( Annals::LINES - SEEN ) + way / 2 ) / way );
    }
    void Renown::wheel( const int by )
    {
        if ( !_r->notice.is() )
            scroll( _first + by );
    }

    const char * Renown::wrong() const
    {
        if ( !_r->head[0] && _kind != SCENARIO )
            return "a word is missing";
        for ( int i = 0; i < ( _kind == TABLE ? 4 : 1 ); ++i )
            if ( _r->press[i].empty() || _r->press[i].x1 > SHOW_W || _r->press[i].y1 > SHOW_H )
                return "a button has no place";
        if ( _kind == SCENARIO && ( !_r->goal[0][0] || !_r->goal[1][0] ) )
            return "the goal is missing";
        if ( _kind == SCORE )
            for ( int i = 0; i < 2 * S::PARTS + 3; ++i )
                if ( !_r->word[i][0] || _r->at[i].empty() )
                    return "a word of the score is missing";
        if ( _kind == TABLE )
            for ( const auto & k : _about.best->line )
                for ( int i = 1; i < Annals::LINES; ++i )
                    if ( k[i].score > k[i - 1].score || ( !k[i].name[0] && i != named() ) || !k[i].map[0] )
                        return "the table is not in order";
        return nullptr;
    }
    Box Renown::spot( const int i ) const
    {
        return i < 4 ? _r->press[i] : i == 4 ? _r->track : _kind == SCENARIO ? _r->at[S_TALE] : Box{};
    }
}
