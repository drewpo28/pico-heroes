/*
 * pico-heroes - see begin.h. The windows are layers.dialog.new_game and new_game_options, 4/5 as large as all the others. Where the game's list has the
 * button for its columns stands the one for saved games: there is no main menu here. Not there: another colour for a player, a limit for a turn.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "begin.h"
#include "table.h"
#include "window.h"

#include <cstdio>
#include <strings.h>

namespace h4
{
    namespace
    {
        const char *const LIST = "layers.dialog.new_game", *const OPTIONS = "layers.dialog.new_game_options", *const BUTTON = "layers.button.large", *const BAR = "layers.control.vertical_scroll", *const ARROWS = "layers.control.button_scroll",
                   *const CHECK = "layers.button.checkbox", *const LEVELS = "layers.icons.difficulty", *const HARD = "layers.icons.difficulty_60", *const TYPES = "layers.icons.map_type", *const FLAGS = "layers.icons.flags.38";
        const char * const LEVEL_[5] = { "easy", "Normal", "Hard", "expert", "impossible" };
        const char * const PAINTS[PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
        const char * const KINDS[TOWNS + 1] = { "Life", "Order", "Death", "Chaos", "Nature", "Might", "Random" };
        const char * const SIZE_[4] = { "S", "M", "L", "XL" };
        const char * const HELP[5] = { "new_map_difficulty_help_easy.misc", "new_map_difficulty_help_normal.misc", "new_map_difficulty_help_hard.misc", "new_map_difficulty_help_expert.misc", "new_map_difficulty_help_impossible.misc" };
        constexpr uint16_t WHITE = 0xFFFF, BLUE = 25;

        void blue( const Canvas & c, const Box & b )
        {
            const Box on = b.cut( c.box() );
            for ( int y = on.y0; y < on.y1; ++y ) {
                uint16_t * p = c.at( on.x0, y );
                for ( int x = on.x0; x < on.x1; ++x, ++p )
                    *p = mix( *p, BLUE, 8 );
            }
        }
        void middle( const Canvas & c, const Part & p, const Box & b, const bool tight = false ) /* it stands in the middle of the box */
        {
            const Box is = p.ref.box();
            put( c, tight ? b.cut( c.box() ) : c.box(), p, ( b.x0 + b.x1 - is.x0 - is.x1 ) / 2, ( b.y0 + b.y1 - is.y0 - is.y1 ) / 2 );
        }
        void corner( Part & a, const int x, const int y )
        {
            a.ref.x1 = static_cast<int16_t>( a.ref.x1 - a.ref.x0 + x );
            a.ref.y1 = static_cast<int16_t>( a.ref.y1 - a.ref.y0 + y );
            a.ref.x0 = static_cast<int16_t>( x );
            a.ref.y0 = static_cast<int16_t>( y );
        }
        /* rows from the top, with the first of the fonts they have room with */
        void rows( const Canvas & c, const Font * const * const fonts, const int n, const Box & b, const char * const s )
        {
            if ( !reaches( c, b ) )
                return;
            static char text[2700] H3_COLD;
            int all = 0;
            const Font * f = nullptr;
            for ( int i = 0; i < n; ++i ) {
                f = fonts[i];
                all = wrapped( *f, s, b.x1 - b.x0, text, sizeof text );
                if ( all * f->height() <= b.y1 - b.y0 )
                    break;
            }
            int y = b.y0;
            for ( const char * r = text; all-- && y + f->height() <= b.y1; r += strlen( r ) + 1, y += f->height() )
                f->draw( c, b.x0, y, r, INK, GLINT );
        }
        int sizeOf( const int cells )
        {
            return cells <= 100 ? 0 : cells <= 150 ? 1 : cells <= 200 ? 2 : 3;
        }
        int bits( uint32_t v )
        {
            int n = 0;
            for ( ; v; v &= v - 1 )
                ++n;
            return n;
        }
    }

    bool Begin::prepare( Pack & p )
    {
        const char * const names[] = { LIST, OPTIONS, BUTTON, BAR, ARROWS, CHECK, LEVELS, HARD, TYPES, FLAGS };
        return groups( p, names, sizeof names / sizeof *names );
    }

    bool Begin::open( Pack & p, const World & w, const char * const folder, const List list_, const char * const file, const Setup & how, void ( *const done )( uint32_t, uint32_t ), uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _list = list_;
        _done = done;
        _screen = screen;
        _canvas = canvas;
        _how = how;
        _options = _dragging = _back = false;
        _by = TITLE;
        _clicked = 0;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the list of the maps";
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
        char layer[40];
        from( LIST );
        read( _r->back, "Background" );
        read( _r->grid, "Choose_File_Grid" );
        read( _r->story, "Description_Box" );
        read( _r->rule, "Vertical_Line" );
        static const char * const HEAD[COLUMNS][2] = { { "", "" }, { "Size_Released", "Size_Pressed" }, { "Difficulty_Released", "Difficulty_Pressed" }, { "Players_Released", "Players_Pressed" }, { "Humans_Released", "Humans_Pressed" }, { "Allies_Released", "Allies_Pressed" },
                                                       { "Map_Type_released", "Map_Type_Pressed" } };
        for ( int i = 1; i < COLUMNS; ++i )
            for ( int k = 0; k < 2; ++k )
                read( _r->head_[i][k], HEAD[i][k] );
        for ( int i = 0; i < LINES; ++i ) {
            snprintf( layer, sizeof layer, "Map_%d", i + 1 );
            _r->line[i] = box( layer );
            _r->line[i].x1 = box( "line_width" ).x1;
        }
        _r->head_[TITLE][0].ref = {};
        _r->name = box( "Map_Title" );
        _r->about = box( "Description" );
        const Box bar = box( "Scrollbar" );
        static const char * const PLACE[3] = { "Begin_Button", "Back_Button", "Details_Button" };
        for ( int i = 0; i < 3; ++i )
            _r->place[0][i] = box( PLACE[i] );

        from( OPTIONS );
        read( _r->field, "background" );
        read( _r->name_, "Player_Background" );
        read( _r->guards[0], "Creature_Guard_Released" );
        read( _r->guards[1], "Creature_Guard_Pressed" );
        read( _r->left, "Left_Released" );
        read( _r->right, "Right_Released" );
        read( _r->square, "Player_Difficulty_Box" );
        for ( int i = 0; i < PLAYERS; ++i ) {
            snprintf( layer, sizeof layer, "Player_%d", i + 1 );
            _r->row[i] = box( layer );
        }
        static const char * const TITLES[4] = { "Color_Title", "Alignment_Title", "Name_Title", "Team_Title" };
        for ( int i = 0; i < 4; ++i )
            _r->title[i] = box( TITLES[i] );
        _r->flagAt = box( "Player_Flag" );
        _r->kindAt = box( "Alignment_Arrows" );
        _r->teamAt = box( "Team_Flag" );
        _r->manAt = box( "human_checkbox" );
        _r->wins = box( "victory_loss_Condition" );
        _r->tale = box( "Map_Description" );
        _r->mark = box( "Player_Difficulty" );
        _r->hardAt = box( "Difficulty_Text" );
        _r->moves = box( "creature_guard_text" );
        for ( int i = 0; i < 2; ++i )
            _r->place[1][i] = box( PLACE[i] );

        from( BUTTON );
        read( _r->button, "Released" );
        const Box one = _r->button.ref.box();
        _r->words = box( "released_text" ).moved( -one.x0, -one.y0 );
        for ( auto & page : _r->place )
            for ( Box & b : page )
                if ( !b.empty() )
                    b = one.moved( b.x0 - one.x0, b.y0 - one.y0 );
        from( BAR );
        static const char * const PIECE[] = { "Background", "Up_Released", "Down_Released", "Thumb" };
        for ( int i = 0; i < 4; ++i )
            read( _r->bar[i], PIECE[i] );
        const int thumbX = _r->bar[3].ref.x0 - _r->bar[1].ref.x0;
        corner( _r->bar[1], bar.x0, bar.y0 );
        corner( _r->bar[2], bar.x0, bar.y1 - ( _r->bar[2].ref.y1 - _r->bar[2].ref.y0 ) );
        _r->track = { bar.x0, _r->bar[1].ref.y1, _r->bar[1].ref.x1, _r->bar[2].ref.y0 };
        corner( _r->bar[0], bar.x0, _r->track.y0 );
        corner( _r->bar[3], bar.x0 + thumbX, _r->track.y0 );
        from( ARROWS );
        read( _r->arrows[0], "UP_Released" );
        read( _r->arrows[1], "Down_Released" );
        from( CHECK );
        read( _r->check[0], "Released" );
        read( _r->check[1], "Pressed" );
        from( LEVELS );
        for ( int i = 0; i < 5; ++i )
            read( _r->level[i], LEVEL_[i] );
        from( HARD );
        for ( int i = 0; i < 5; ++i )
            read( _r->hard[i], LEVEL_[i] );
        from( TYPES );
        static const char * const TYPE_[6] = { "original", "expansion", "expansion_2", "original_multiplayer", "expansion_multiplayer", "expansion_2_multiplayer" };
        for ( int i = 0; i < 6; ++i )
            read( _r->type[i], TYPE_[i] );
        from( FLAGS );
        for ( int i = 0; i < PLAYERS; ++i ) {
            read( _r->flag[i], PAINTS[i] );
            snprintf( layer, sizeof layer, "team_%d", i + 1 );
            read( _r->team[i], layer );
        }
        for ( int i = 0; i <= TOWNS; ++i )
            read( _r->kind[i], KINDS[i] );
        bigFree( h );

        static const char * const KEYS[WORDS] = { "map_name", "load.dialog", "cancel", "new_map_next.misc", "back.shared", "begin", "name.new_game", "color.new_game", "alignment.new_game", "human.new_game", "new_map_team.misc", "player.new_game", "computer.new_game",
                                                  "new_map_win_condition.misc", "new_map_loss_condition.misc", "default_victory_condition", "default_loss_condition", "new_map_guards_pressed.misc", "new_map_guards_released.misc", "new_map_difficulty_balloon_help_easy.misc",
                                                  "new_map_difficulty_balloon_help_normal.misc", "new_map_difficulty_balloon_help_hard.misc", "new_map_difficulty_balloon_help_expert.misc", "new_map_difficulty_balloon_help_impossible.misc" };
        for ( Table t( p.store(), "strings.text" ); t.row(); )
            for ( int i = 0; i < WORDS; ++i )
                if ( t.cell( 0 ).is( KEYS[i] ) )
                    copy( _r->word[i], sizeof *_r->word, t.cell( 1 ) );
        ok = ok && _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.16" ) && _small.open( p.store(), "font.prose_antique.14" ) && _tiny.open( p.store(), "font.prose_antique.10" );
        if ( !ok ) {
            close();
            return false;
        }
        /* to the folder of what is proposed */
        snprintf( _r->folder, sizeof _r->folder, "%s", folder );
        _root = static_cast<int>( strlen( _r->folder ) );
        const char * const last = file ? strrchr( file, '/' ) : nullptr;
        if ( last && !strncmp( file, folder, _root ) && last - file < static_cast<int>( sizeof _r->folder ) )
            snprintf( _r->folder, sizeof _r->folder, "%.*s", static_cast<int>( last - file ), file );
        list();
        for ( int i = 0; i < _many && last; ++i )
            if ( !_r->card[i].folder && !strcasecmp( _r->card[i].file, last + 1 ) )
                _chosen = i;
        _first = std::clamp( _chosen - LINES / 2, 0, std::max( 0, _many - LINES ) );
        const int is = _chosen;
        _chosen = -1;
        choose( is );
        return true;
    }
    void Begin::close()
    {
        if ( !_r )
            return;
        _ask.close();
        for ( Part * const a : { &_r->back, &_r->grid, &_r->rule, &_r->story, &_r->button, &_r->field, &_r->name_, &_r->left, &_r->right, &_r->square } )
            bigFree( a->data );
        for ( auto & a : _r->head_ )
            for ( Part & k : a )
                bigFree( k.data );
        const auto drop = []( Part * const a, const int n ) {
            for ( int i = 0; i < n; ++i )
                bigFree( a[i].data );
        };
        drop( _r->bar, 4 );
        drop( _r->level, 5 );
        drop( _r->hard, 5 );
        drop( _r->type, 6 );
        drop( _r->guards, 2 );
        drop( _r->arrows, 2 );
        drop( _r->check, 2 );
        drop( _r->flag, PLAYERS );
        drop( _r->team, PLAYERS );
        drop( _r->kind, TOWNS + 1 );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
        _small.close();
        _tiny.close();
    }

    /* ---- the list ---- */
    void Begin::list()
    {
        const bool inside = static_cast<int>( strlen( _r->folder ) ) > _root;
        _many = 0;
        if ( inside ) {
            _r->card[0] = {};
            snprintf( _r->card[0].file, sizeof _r->card[0].file, ".." );
            _r->card[0].folder = true;
            _many = 1;
        }
        const int all = _many + _list( _r->folder, _r->card + _many, MOST - _many );
        for ( int i = _many; i < all; ++i ) {
            MapCard c = _r->card[i];
            bool ok = c.folder;
            if ( !ok ) {
                snprintf( _r->path, sizeof _r->path, "%s/%s", _r->folder, c.file );
                MapHead & m = _r->head;
                if ( m.open( _r->path ) && m.human ) {
                    snprintf( c.name, sizeof c.name, "%.55s", m.name );
                    if ( !c.name[0] )
                        snprintf( c.name, sizeof c.name, "%.*s", static_cast<int>( std::min( strlen( c.file ) - 4, sizeof c.name - 1 ) ), c.file );
                    c.size = m.size;
                    c.level = m.level;
                    c.players = static_cast<uint8_t>( bits( m.playing ) );
                    c.humans = static_cast<uint8_t>( bits( m.human ) );
                    uint32_t sides = 0;
                    for ( int p = 0; p < PLAYERS; ++p )
                        sides |= m.playing >> p & 1 ? 1u << m.team[p] : 0;
                    c.teams = static_cast<uint8_t>( bits( sides ) );
                    c.needs = std::min<uint8_t>( m.addition, 2 );
                    c.many = m.many;
                    ok = true;
                }
            }
            if ( ok )
                _r->card[_many++] = c;
            if ( _done )
                _done( static_cast<uint32_t>( i + 1 ), static_cast<uint32_t>( all ) );
            h3::alive();
        }
        _r->path[0] = 0;
        _r->head = {};
        _chosen = -1;
        _first = 0;
        sort();
    }
    void Begin::sort()
    {
        const uint8_t by = _by;
        const bool back = _back;
        std::sort( _r->card, _r->card + _many, [by, back]( const MapCard & a, const MapCard & b ) {
            if ( a.folder != b.folder )
                return a.folder;
            if ( a.folder )
                return strcasecmp( a.file, b.file ) < 0;
            const auto value = [by]( const MapCard & m ) { return by == SIZE ? m.size : by == LEVEL ? m.level : by == PLAYERS_ ? m.players : by == HUMANS ? m.humans : by == ALLIES ? m.teams : by == TYPE ? m.needs + m.many * 3 : 0; };
            const int is = value( a ) - value( b );
            const int name = strcasecmp( a.name, b.name );
            const int whole = is ? is : name ? name : strcasecmp( a.file, b.file );
            return ( by == TITLE || is ) && back ? whole > 0 : whole < 0;
        } );
    }
    Box Begin::thumbBox() const
    {
        const Box b = _r->bar[3].ref.box();
        const int most = _many - LINES;
        return most > 0 ? b.moved( 0, ( _r->track.y1 - _r->track.y0 - ( b.y1 - b.y0 ) ) * _first / most ) : Box{};
    }
    void Begin::scroll( const int to )
    {
        const int now = std::clamp<int>( to, 0, std::max<int>( 0, _many - LINES ) );
        if ( now == _first )
            return;
        _first = now;
        for ( const Box & b : _r->line )
            paint( b );
        paint( _r->track );
    }
    void Begin::choose( const int i )
    {
        const int was = _chosen;
        _chosen = i;
        _r->told = {};
        _r->path[0] = 0;
        if ( i >= 0 && !_r->card[i].folder ) {
            snprintf( _r->path, sizeof _r->path, "%s/%s", _r->folder, _r->card[i].file );
            if ( !_r->head.open( _r->path, &_r->told ) )
                _r->path[0] = 0;
        }
        for ( const int k : { was, i } )
            if ( k >= _first && k < _first + LINES )
                paint( _r->line[k - _first] );
        paint( _r->about );
        paint( _r->place[0][0] );
    }
    Begin::Did Begin::takes()
    {
        if ( _chosen < 0 )
            return STAYS;
        const MapCard & c = _r->card[_chosen];
        if ( c.folder ) {
            char left[112] = "";
            if ( !strcmp( c.file, ".." ) ) {
                if ( char * const last = strrchr( _r->folder, '/' ) ) {
                    snprintf( left, sizeof left, "%s", last + 1 );
                    *last = 0;
                }
            }
            else {
                const size_t n = strlen( _r->folder );
                if ( n + strlen( c.file ) + 2 > sizeof _r->folder )
                    return STAYS;
                snprintf( _r->folder + n, sizeof _r->folder - n, "/%s", c.file );
            }
            list();
            for ( int i = 0; i < _many && left[0]; ++i ) /* where one came from */
                if ( _r->card[i].folder && !strcmp( _r->card[i].file, left ) )
                    _chosen = i;
            all();
            return STAYS;
        }
        if ( !_r->path[0] )
            return STAYS;
        const MapHead & m = _r->head;
        const uint8_t may = static_cast<uint8_t>( m.playing & m.human );
        _how.persons = static_cast<uint8_t>( _how.persons & may );
        if ( !_how.persons && _how.man < PLAYERS )
            _how.persons = static_cast<uint8_t>( may & 1 << _how.man );
        if ( !_how.persons ) /* the first who can be one */
            _how.persons = static_cast<uint8_t>( may & -may );
        first();
        for ( int p = 0; p < PLAYERS; ++p )
            if ( !open_( p ) || !( m.kinds[p] >> std::min<int>( _how.kind[p], 7 ) & 1 ) )
                _how.kind[p] = 255;
        _options = true;
        all();
        return STAYS;
    }

    /* ---- who plays ---- */
    void Begin::first()
    {
        for ( _how.man = 0; _how.man < PLAYERS - 1 && !( _how.persons >> _how.man & 1 ); )
            ++_how.man;
    }
    /* several persons play by turns; one has to be left */
    void Begin::turnMan( const int p )
    {
        const auto may = [this]( const int k ) { return ( _r->head.playing & _r->head.human ) >> k & 1; };
        _how.persons = static_cast<uint8_t>( _how.persons ^ 1 << p );
        for ( int k = 1; k <= PLAYERS && !_how.persons; ++k )
            if ( may( ( p + k ) % PLAYERS ) )
                _how.persons = static_cast<uint8_t>( 1 << ( p + k ) % PLAYERS );
        first();
        for ( int i = 0; i < PLAYERS; ++i )
            if ( seat( i ) >= 0 )
                paint( _r->row[i] );
    }
    Box Begin::nameBox( const int row ) const
    {
        return Box{ _r->name_.ref.x0 + 10, _r->flagAt.y0, _r->manAt.x0 - 4, _r->flagAt.y1 }.moved( 0, _r->row[row].y0 - _r->row[0].y0 );
    }
    void Begin::typed( const int player )
    {
        const int was = _typing;
        _typing = static_cast<int8_t>( player );
        for ( int i = 0, p; i < PLAYERS && ( p = seat( i ) ) >= 0; ++i )
            if ( p == was || p == player )
                paint( nameBox( i ) );
    }
    int Begin::seat( const int row ) const
    {
        for ( int p = 0, n = 0; p < PLAYERS; ++p )
            if ( _r->head.playing >> p & 1 && n++ == row )
                return p;
        return -1;
    }
    bool Begin::open_( const int p ) const
    {
        return bits( _r->head.kinds[p] ) > 1;
    }
    void Begin::turnKind( const int p, const int by )
    {
        uint8_t & k = _how.kind[p];
        int now = k < TOWNS ? k : TOWNS;
        do
            now = ( now + by + TOWNS + 1 ) % ( TOWNS + 1 );
        while ( now < TOWNS && !( _r->head.kinds[p] >> now & 1 ) );
        k = static_cast<uint8_t>( now < TOWNS ? now : 255 );
        for ( int i = 0; i < PLAYERS; ++i )
            if ( seat( i ) == p )
                paint( Box{ _r->flagAt.x0 - 8, _r->flagAt.y0 - 8, _r->flagAt.x1 + 8, _r->flagAt.y1 + 8 }.moved( 0, _r->row[i].y0 - _r->row[0].y0 ) ); /* the signs are larger than their place */
    }
    void Begin::harder( const int by )
    {
        const int to = std::clamp( _how.level + by, 0, 4 );
        if ( to == _how.level )
            return;
        _how.level = static_cast<uint8_t>( to );
        paint( _r->square.ref.box().with( { _r->hardAt.x0 - 6, _r->hardAt.y0, _r->hardAt.x1 + 6, _r->hardAt.y1 } ).with( _r->left.ref.box() ).with( _r->right.ref.box() ) );
    }

    /* ---- drawn ---- */
    void Begin::drawList( const Canvas & c ) const
    {
        const Box all_ = c.box();
        put( c, all_, _r->back );
        put( c, all_, _r->grid );
        put( c, all_, _r->story );
        words( c, _large, _r->name, _r->word[W_TITLE], false, INK, GLINT );
        Box at[COLUMNS] = {};
        for ( int i = 1; i < COLUMNS; ++i ) {
            put( c, all_, _r->head_[i][i == _by] );
            const Box h = _r->head_[i][0].ref.box();
            at[i] = { h.x0 - 6, 0, h.x1 + 6, 0 };
        }
        for ( int i = 0; i < LINES && i + _first < _many; ++i ) {
            const Box & b = _r->line[i];
            if ( !reaches( c, b ) )
                continue;
            const MapCard & m = _r->card[i + _first];
            const bool on = i + _first == _chosen;
            if ( on )
                blue( c, b );
            const uint16_t colour = on ? WHITE : INK, shade = on ? INK : GLINT;
            const auto cell = [&]( const Column k ) { return Box{ at[k].x0, b.y0, at[k].x1, b.y1 }; };
            const Box name{ b.x0 + 4, b.y0, at[SIZE].x0, b.y1 };
            char s[120];
            if ( m.folder ) {
                snprintf( s, sizeof s, strcmp( m.file, ".." ) ? "[%s]" : "%s", m.file );
                words( c, _font, name, s, false, colour, shade );
                continue;
            }
            words( c, _font, name, m.name, false, colour, shade );
            words( c, _font, cell( SIZE ), SIZE_[sizeOf( m.size )], true, colour, shade );
            middle( c, _r->level[m.level], cell( LEVEL ), true );
            const struct
            {
                Column at;
                int n;
            } NUMBERS[3] = { { PLAYERS_, m.players }, { HUMANS, m.humans }, { ALLIES, m.teams < m.players ? m.teams : 0 } };
            for ( const auto & k : NUMBERS )
                if ( k.n ) {
                    snprintf( s, sizeof s, "%d", k.n );
                    words( c, _font, cell( k.at ), s, true, colour, shade );
                }
            middle( c, _r->type[m.needs + ( m.many ? 3 : 0 )], cell( TYPE ), true );
        }
        const Font * const FONTS[] = { &_small, &_tiny };
        rows( c, FONTS, 2, _r->about, _r->told.about );
        const int tile = _r->bar[0].ref.y1 - _r->bar[0].ref.y0;
        for ( int y = -1; tile > 1 && y < _r->track.y1 - _r->track.y0; y += tile - 1 )
            put( c, _r->track.cut( all_ ), _r->bar[0], 0, y );
        put( c, all_, _r->bar[1] );
        put( c, all_, _r->bar[2] );
        if ( const Box t = thumbBox(); !t.empty() )
            put( c, all_, _r->bar[3], 0, t.y0 - _r->bar[3].ref.y0 );
        for ( int i = 1; i < COLUMNS; ++i ) /* between the columns, over the rows */
            put( c, all_, _r->rule, ( 1 - i ) * 66 * 4 / 5, 0 );
    }
    void Begin::drawOptions( const Canvas & c ) const
    {
        const Box all_ = c.box();
        const MapHead & m = _r->head;
        put( c, all_, _r->field );
        for ( int i = 0; i < 4; ++i )
            words( c, _tiny, { _r->title[i].x0 - 8, _r->title[i].y0, _r->title[i].x1 + 8, _r->title[i].y1 }, _r->word[i == 0 ? W_COLOR : i == 1 ? W_ALIGNMENT : i == 2 ? W_NAME : W_TEAM], true, INK, GLINT );
        uint32_t sides = 0;
        for ( int p = 0; p < PLAYERS; ++p )
            sides |= m.playing >> p & 1 ? 1u << m.team[p] : 0;
        const bool allied = bits( sides ) < bits( m.playing );
        for ( int i = 0, p; i < PLAYERS && ( p = seat( i ) ) >= 0; ++i ) {
            if ( _r->row[i].with( _r->name_.ref.box().moved( 0, _r->row[i].y0 - _r->row[0].y0 ) ).cut( all_ ).empty() ) /* its ground reaches below the next one */
                continue;
            const int by = _r->row[i].y0 - _r->row[0].y0;
            const auto on = [by]( const Box & b ) { return b.moved( 0, by ); };
            put( c, all_, _r->name_, 0, by );
            middle( c, _r->flag[p], on( _r->flagAt ) );
            int kind = _how.kind[p] < TOWNS ? _how.kind[p] : static_cast<int>( TOWNS );
            for ( int k = 0; k < TOWNS && !open_( p ); ++k )
                kind = m.kinds[p] >> k & 1 ? k : kind;
            middle( c, _r->kind[kind], on( _r->flagAt ) );
            if ( open_( p ) ) {
                const Box b = on( _r->kindAt );
                middle( c, _r->arrows[0], { b.x0, b.y0, b.x1, ( b.y0 + b.y1 ) / 2 } );
                middle( c, _r->arrows[1], { b.x0, ( b.y0 + b.y1 ) / 2, b.x1, b.y1 } );
            }
            const Box text = nameBox( i );
            const bool man = _how.persons >> p & 1;
            char who[80];
            if ( man && ( _how.name[p][0] || _typing == p ) )
                snprintf( who, sizeof who, "%s", _how.name[p] );
            else if ( man && bits( _how.persons ) > 1 )
                snprintf( who, sizeof who, "%s %d", _r->word[W_PLAYER], bits( _how.persons & ( ( 2u << p ) - 1 ) ) );
            else
                snprintf( who, sizeof who, "%s", _r->word[man ? W_PLAYER : W_COMPUTER] );
            words( c, _large, text, who, false, INK, GLINT );
            if ( _typing == p ) {
                const int x = std::min( text.x0 + _large.width( who ) + 1, text.x1 - 1 );
                const Box caret = Box{ x, ( text.y0 + text.y1 - _large.height() ) / 2, x + 1, ( text.y0 + text.y1 + _large.height() ) / 2 }.cut( all_ );
                for ( int y = caret.y0; y < caret.y1 && caret.x0 < caret.x1; ++y )
                    *c.at( caret.x0, y ) = INK;
            }
            if ( m.human >> p & 1 )
                middle( c, _r->check[man], on( _r->manAt ) );
            if ( allied && m.team[p] < PLAYERS )
                middle( c, _r->team[m.team[p]], on( _r->teamAt ) );
        }
        const Font * const FONTS[] = { &_font, &_small, &_tiny };
        static char s[1700] H3_COLD;
        snprintf( s, sizeof s, "%s%s\n%s%s", _r->word[W_WINS], _r->told.wins[0] ? _r->told.wins : m.usual ? _r->word[W_USUAL_WIN] : "?", _r->word[W_LOSES], _r->told.loses[0] ? _r->told.loses : _r->word[W_USUAL_LOSS] );
        rows( c, FONTS, 3, _r->wins, s );
        snprintf( s, sizeof s, "%s\n\n%s", m.name, _r->told.about );
        rows( c, FONTS, 3, _r->tale, s );
        put( c, all_, _r->guards[_how.roams] );
        put( c, all_, _r->square );
        middle( c, _r->hard[_how.level], _r->mark );
        put( c, all_, _r->left );
        put( c, all_, _r->right );
        words( c, _small, { _r->hardAt.x0 - 6, _r->hardAt.y0, _r->hardAt.x1 + 6, _r->hardAt.y1 }, _r->word[W_EASY + _how.level], true, INK, GLINT );
        rows( c, FONTS + 2, 1, guardsBox(), _r->word[_how.roams ? W_MOVE : W_REMAIN] ); /* a translation may need three rows ("Стражи остаются на месте"): then they begin higher, there is room on the parchment */
    }
    void Begin::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        _options ? drawOptions( c ) : drawList( c );
        static const uint8_t WHICH[2][3] = { { W_NEXT, W_CANCEL, W_LOAD }, { W_BEGIN, W_BACK, WORDS } };
        for ( int i = 0; i < 3 - _options; ++i ) {
            const Box & b = _r->place[_options][i];
            put( c, c.box(), _r->button, b.x0 - _r->button.ref.x0, b.y0 - _r->button.ref.y0 );
            words( c, _small, _r->words.moved( b.x0, b.y0 ), _r->word[WHICH[_options][i]], true, INK, GLINT );
        }
        if ( _ask.is() )
            _ask.draw( c );
    }
    void Begin::paint( const Box & b )
    {
        if ( _screen )
            pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Begin::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    void Begin::count()
    {
        const bool was = _options;
        for ( const bool page : { true, false } ) {
            _options = page;
            all();
        }
        _options = was;
    }

    /* ---- the mouse and the keys ---- */
    Box Begin::guardsBox() const
    {
        int most = 1; /* of the two captions, so that the box is the same for both */
        for ( const int w : { W_MOVE, W_REMAIN } ) {
            static char text[96] H3_COLD;
            most = std::max( most, wrapped( _tiny, _r->word[w], _r->moves.x1 - _r->moves.x0, text, sizeof text ) );
        }
        const int high = most * _tiny.height();
        const int y = ( _r->moves.y0 + _r->moves.y1 - high ) / 2;
        return { _r->moves.x0, std::min<int>( y, _r->moves.y0 ), _r->moves.x1, std::max<int>( y + high, _r->moves.y1 ) };
    }
    Box Begin::boxOf( const int b ) const
    {
        const auto half = [&]( const Box & a, const int i ) { return Box{ a.x0, i ? ( a.y0 + a.y1 ) / 2 : a.y0, a.x1, i ? a.y1 : ( a.y0 + a.y1 ) / 2 }; };
        if ( b >= B_FIRST && b <= B_THIRD )
            return _r->place[_options][b - B_FIRST];
        if ( !_options )
            return b == B_UP ? _r->bar[1].ref.box() : b == B_DOWN ? _r->bar[2].ref.box() : b == B_COLUMN ? _r->name : b > B_COLUMN && b < B_COLUMN + COLUMNS ? _r->head_[b - B_COLUMN][0].ref.box() : b >= B_LINE && b < B_LINE + LINES && b - B_LINE + _first < _many ? _r->line[b - B_LINE] : Box{};
        if ( b == B_LEFT || b == B_RIGHT )
            return ( b == B_LEFT ? _r->left : _r->right ).ref.box();
        if ( b == B_GUARDS )
            return _r->guards[0].ref.box();
        if ( b >= B_NAME && b < B_LINE ) {
            const int p = seat( b - B_NAME );
            return p >= 0 && _how.persons >> p & 1 ? nameBox( b - B_NAME ) : Box{};
        }
        const int row = b >= B_KIND && b < B_MAN ? ( b - B_KIND ) / 2 : b >= B_MAN && b < B_NAME ? b - B_MAN : -1, p = row < 0 ? -1 : seat( row );
        if ( p < 0 || ( b < B_MAN ? !open_( p ) : !( _r->head.human >> p & 1 ) ) )
            return {};
        return ( b < B_MAN ? half( _r->kindAt, ( b - B_KIND ) % 2 ) : _r->manAt ).moved( 0, _r->row[row].y0 - _r->row[0].y0 );
    }
    int Begin::at( const int x, const int y ) const
    {
        for ( int b = B_FIRST; b < B_LINE + LINES; ++b )
            if ( in( boxOf( b ), x, y ) )
                return b;
        return NONE_;
    }
    void Begin::point( const int x, const int y )
    {
        Box changed;
        if ( _ask.is() && _ask.point( x, y, changed ) )
            paint( changed );
    }
    void Begin::drag( const int x, const int y )
    {
        (void)x;
        if ( !_dragging || _ask.is() )
            return;
        const int high = _r->bar[3].ref.y1 - _r->bar[3].ref.y0, way = std::max( 1, _r->track.y1 - _r->track.y0 - high );
        scroll( ( ( y - _r->track.y0 - high / 2 ) * ( _many - LINES ) + way / 2 ) / way );
    }
    void Begin::wheel( const int by )
    {
        if ( _ask.is() )
            return;
        _options ? harder( by ) : scroll( _first - by );
    }
    void Begin::tells( const char * const key, const char * const otherwise )
    {
        memset( static_cast<void *>( &_r->say ), 0, sizeof _r->say );
        _r->say.kind = Say::TELLS;
        _r->say.x = SHOW_W / 2;
        _r->say.y = SHOW_H / 2;
        for ( Table t( _pack->store(), "strings.text" ); key[0] && t.row(); ) /* a row without a key is the table's own */
            if ( t.cell( 0 ).is( key ) )
                copy( _r->say.text, sizeof _r->say.text, t.cell( 1 ) );
        if ( !_r->say.text[0] )
            snprintf( _r->say.text, sizeof _r->say.text, "%s", otherwise );
        if ( _r->say.text[0] && _ask.open( *_pack, _small, _r->say, 0, 0 ) )
            paint( _ask.box() );
    }
    void Begin::ask( const int x, const int y )
    {
        if ( _ask.is() || !_options )
            return;
        if ( in( _r->square.ref.box().with( _r->hardAt ), x, y ) )
            tells( HELP[_how.level] );
        else if ( in( boxOf( B_GUARDS ).with( guardsBox() ), x, y ) )
            tells( _how.roams ? "new_map_guards_pressed.misc" : "new_map_guards_released.misc" );
    }
    Begin::Did Begin::click( const int x, const int y, const uint32_t ms )
    {
        _dragging = false;
        if ( _ask.is() ) {
            Box changed = {};
            const int choice = _ask.click( x, y, changed );
            if ( !changed.empty() )
                paint( changed );
            if ( choice >= 0 ) {
                const Box b = _ask.box();
                _ask.close();
                paint( b );
            }
            return STAYS;
        }
        const int b = at( x, y );
        if ( _typing >= 0 && ( b < B_NAME || b >= B_LINE || seat( b - B_NAME ) != _typing ) )
            typed( -1 );
        switch ( b ) {
        case B_FIRST:
            if ( !_options )
                return takes();
            for ( int p = 0; p < PLAYERS; ++p ) /* the computer's players have none */
                if ( !( _how.persons >> p & 1 ) )
                    _how.name[p][0] = 0;
            return BEGINS;
        case B_SECOND:
            if ( !_options )
                return LEAVES;
            _options = false;
            all();
            return STAYS;
        case B_THIRD:
            return LOADS;
        case B_UP:
        case B_DOWN:
            scroll( _first + ( b == B_UP ? -1 : 1 ) );
            return STAYS;
        case B_LEFT:
        case B_RIGHT:
            harder( b == B_LEFT ? -1 : 1 );
            return STAYS;
        case B_GUARDS:
            _how.roams = !_how.roams;
            paint( boxOf( B_GUARDS ).with( guardsBox() ) );
            return STAYS;
        default:
            break;
        }
        if ( !_options && b == NONE_ && in( _r->track, x, y ) && _many > LINES ) {
            _dragging = true;
            drag( x, y );
        }
        else if ( !_options && b >= B_COLUMN && b < B_COLUMN + COLUMNS ) {
            const uint8_t by = static_cast<uint8_t>( b - B_COLUMN );
            _back = by == _by && !_back;
            _by = by;
            char file[112] = "";
            if ( _chosen >= 0 )
                memcpy( file, _r->card[_chosen].file, sizeof file );
            sort();
            for ( int i = 0; i < _many && file[0]; ++i )
                if ( !strcmp( _r->card[i].file, file ) )
                    _chosen = i;
            _first = 0;
            all();
        }
        else if ( b >= B_KIND && b < B_MAN )
            turnKind( seat( ( b - B_KIND ) / 2 ), ( b - B_KIND ) % 2 ? 1 : -1 );
        else if ( b >= B_MAN && b < B_NAME )
            turnMan( seat( b - B_MAN ) );
        else if ( b >= B_NAME && b < B_LINE )
            typed( seat( b - B_NAME ) );
        else if ( b >= B_LINE ) {
            const int i = b - B_LINE + _first;
            const bool twice = _chosen == i && _clicked && ms - _clicked < 500;
            _clicked = twice ? 0 : ms;
            if ( twice )
                return takes();
            choose( i );
        }
        return STAYS;
    }
    Begin::Did Begin::key( const uint8_t k )
    {
        if ( _ask.is() ) {
            Box changed = {};
            const int choice = k == ENTER || k == ESC ? _ask.key( k == ENTER, changed ) : -1;
            if ( !changed.empty() )
                paint( changed );
            if ( choice >= 0 ) {
                const Box b = _ask.box();
                _ask.close();
                paint( b );
            }
            return STAYS;
        }
        if ( _typing >= 0 ) {
            char * const s = _how.name[_typing];
            const size_t n = strlen( s );
            int row = 0;
            while ( seat( row ) != _typing )
                ++row;
            const Box at_ = nameBox( row );
            if ( k == ENTER || k == ESC )
                typed( -1 );
            else if ( k == BACK && n )
                s[n - 1] = 0;
            else if ( k >= ' ' && k < 127 && ( n || k != ' ' ) && n + 1 < sizeof *_how.name ) {
                s[n] = static_cast<char>( k ), s[n + 1] = 0;
                if ( _large.width( s ) > at_.x1 - at_.x0 - 3 )
                    s[n] = 0;
            }
            if ( _typing >= 0 )
                paint( at_ );
            return STAYS;
        }
        const auto press = [this]( const int b ) {
            const Box is = boxOf( b );
            return click( ( is.x0 + is.x1 ) / 2, ( is.y0 + is.y1 ) / 2, 0 );
        };
        if ( k == ENTER || k == ESC )
            return press( k == ENTER ? B_FIRST : B_SECOND );
        if ( _options ) {
            if ( k == LEFT || k == RIGHT )
                harder( k == LEFT ? -1 : 1 );
            else if ( k == 'g' )
                press( B_GUARDS );
            return STAYS;
        }
        if ( k == 'l' )
            return LOADS;
        if ( k < UP || k > LATER || !_many )
            return STAYS;
        const int by = k == UP ? -1 : k == DOWN ? 1 : k == EARLIER ? -LINES : LINES, to = _chosen < 0 ? 0 : std::clamp( _chosen + by, 0, _many - 1 );
        if ( to < _first || to >= _first + LINES )
            scroll( to < _first ? to : to - LINES + 1 );
        choose( to );
        return STAYS;
    }

    const char * Begin::wrong() const
    {
        for ( const auto & w : _r->word )
            if ( !w[0] )
                return "a word is missing";
        for ( const Part * const a : { &_r->back, &_r->grid, &_r->rule, &_r->story, &_r->button, &_r->field, &_r->name_, &_r->left, &_r->right, &_r->square, &_r->guards[0], &_r->guards[1], &_r->arrows[0], &_r->arrows[1], &_r->check[0], &_r->check[1] } )
            if ( !a->data )
                return "a picture is missing";
        for ( const Box & b : { _r->line[LINES - 1], _r->track, _r->about, _r->name, _r->flagAt, _r->kindAt, _r->teamAt, _r->manAt, _r->row[PLAYERS - 1], _r->wins, _r->tale, _r->mark, _r->hardAt, _r->moves, _r->place[0][2], _r->place[1][1] } )
            if ( b.empty() )
                return "a part of the window has no place";
        if ( _first < 0 || ( _first && _first + LINES > _many ) || _chosen >= _many )
            return "the list is out of its place";
        if ( _typing >= 0 && ( !_options || !( _how.persons >> _typing & 1 ) ) )
            return "the name of nobody is typed";
        for ( int i = 0; i < PLAYERS && seat( i ) >= 0; ++i )
            if ( _large.width( _how.name[seat( i )] ) > nameBox( i ).x1 - nameBox( i ).x0 )
                return "a name is too long";
        if ( _options && ( _how.man >= PLAYERS || !( _r->head.playing & _r->head.human & 1 << _how.man ) || !_r->path[0] ) )
            return "nobody is a person";
        return nullptr;
    }
}
