/*
 * pico-heroes - see files.h. The windows are the game's own (layers.dialog.save_game, load_game and scroll_menu), 4/5 as large as all the others.
 * There is no clock here: where the game has the time of a file stands the day in it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "files.h"
#include "window.h"

#include <cstdio>
#include <strings.h>

namespace h4
{
    namespace
    {
        const char *const SAVES = "layers.dialog.save_game", *const LOADS = "layers.dialog.load_game", *const BUTTON = "layers.button.large", *const BAR = "layers.control.vertical_scroll",
                   *const MENU = "layers.dialog.scroll_menu";
        const char * const STATE[] = { "Released", "Pressed", "Disabled" };
        constexpr uint16_t BLACK = INK, LIGHT = GLINT, WHITE = 0xFFFF, BLUE = 25;
        void blue( const Canvas & c, const Box & b )
        {
            const Box on = b.cut( c.box() );
            for ( int y = on.y0; y < on.y1; ++y ) {
                uint16_t * p = c.at( on.x0, y );
                for ( int x = on.x0; x < on.x1; ++x, ++p )
                    *p = mix( *p, BLUE, 8 );
            }
        }
    }

    bool Files::prepare( Pack & p )
    {
        const char * const names[] = { SAVES, LOADS, BUTTON, BAR };
        return groups( p, names, 4 );
    }
    bool Files::allowed( const char c )
    {
        return c >= ' ' && c < 127 && !strchr( "<>*?.:|/\"'\\", c );
    }

    bool Files::open( Pack & p, const World & w, const SaveCard * const cards, const int many, const bool saving, const char * const name, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _card = cards;
        _many = many;
        _saving = saving;
        _screen = screen;
        _canvas = canvas;
        _first = 0;
        _chosen = -1;
        _clicked = 0;
        _dragging = false;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the saved games";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        Head * h = p.group( saving ? SAVES : LOADS, 4, 5 );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        const auto box = [&]( const char * const layer ) {
            Part a = {};
            read( a, layer );
            bigFree( a.data );
            return a.ref.box();
        };
        read( _r->back, "Background" );
        _r->title = box( "title" );
        for ( int i = 0; i < LINES; ++i ) {
            char layer[12];
            snprintf( layer, sizeof layer, "line %02d", i + 1 );
            _r->line[i] = box( layer );
        }
        _r->name = box( "file_name" ).moved( -_r->line[0].x0, -_r->line[0].y0 );
        _r->time = box( "file_time" ).moved( -_r->line[0].x0, -_r->line[0].y0 );
        if ( saving )
            _r->edit = box( "edit_box" );
        const Box yes = box( saving ? "save_location" : "load_location" ), no = box( "cancel_location" ), bar = box( "scrollbar_location" );
        bigFree( h );

        h = p.group( BUTTON, 4, 5 );
        ok = ok && h;
        for ( int i = 0; i < 3; ++i )
            read( _r->button[i], STATE[i] );
        _r->words = box( "released_text" );
        bigFree( h );
        const Box one = _r->button[0].ref.box();
        _r->yes = one.moved( yes.x0 - one.x0, yes.y0 - one.y0 );
        _r->no = one.moved( no.x0 - one.x0, no.y0 - one.y0 );
        _r->words = _r->words.moved( -one.x0, -one.y0 );

        /* the bar is as long as it has to be: its middle is repeated */
        h = p.group( BAR, 4, 5 );
        ok = ok && h;
        const char * const PIECE[] = { "Background", "Up_Released", "Down_Released", "Thumb" };
        for ( int i = 0; i < 4; ++i )
            read( _r->bar[i], PIECE[i] );
        bigFree( h );
        const auto to = []( Part & a, const int x, const int y ) {
            a.ref.x1 = static_cast<int16_t>( a.ref.x1 - a.ref.x0 + x );
            a.ref.y1 = static_cast<int16_t>( a.ref.y1 - a.ref.y0 + y );
            a.ref.x0 = static_cast<int16_t>( x );
            a.ref.y0 = static_cast<int16_t>( y );
        };
        const auto high = []( const Part & a ) { return a.ref.y1 - a.ref.y0; };
        const int thumbX = _r->bar[3].ref.x0 - _r->bar[1].ref.x0;
        to( _r->bar[1], bar.x0, bar.y0 );
        to( _r->bar[2], bar.x0, bar.y1 - high( _r->bar[2] ) );
        _r->track = { bar.x0, _r->bar[1].ref.y1, _r->bar[1].ref.x1, _r->bar[2].ref.y0 };
        to( _r->bar[0], bar.x0, _r->track.y0 );
        to( _r->bar[3], bar.x0 + thumbX, _r->track.y0 );

        w.phrase( saving ? "save_game.dialog" : "load_game.dialog", _r->head, sizeof _r->head );
        w.phrase( saving ? "Save.dialog" : "Load.dialog", _r->yes_, sizeof _r->yes_ );
        if ( !_r->yes_[0] )
            snprintf( _r->yes_, sizeof _r->yes_, saving ? "Save" : "Load" );
        w.phrase( "cancel", _r->no_, sizeof _r->no_ );
        w.phrase( "overwrite.dialog", _r->over, sizeof _r->over );
        w.phrase( "date.adventure_frame", _r->date, sizeof _r->date );
        ok = ok && _large.open( p.store(), "font.prose_antique.24" ) && _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" );
        if ( ok && saving )
            type( name );
        else if ( ok && _many )
            _chosen = 0;
        if ( !ok )
            close();
        return ok;
    }
    void Files::close()
    {
        if ( !_r )
            return;
        _ask.close();
        bigFree( _r->back.data );
        for ( Part & a : _r->button )
            bigFree( a.data );
        for ( Part & a : _r->bar )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _large.close();
        _font.close();
        _small.close();
    }

    const char * Files::name() const
    {
        return _saving ? _r->typed : _chosen >= 0 ? _card[_chosen].name : "";
    }
    bool Files::ready() const
    {
        return _saving ? _r->typed[0] && _r->typed[0] != ' ' : _chosen >= 0;
    }
    void Files::type( const char * s )
    {
        int n = 0;
        for ( ; *s && n < SaveCard::NAME - 1; ++s )
            if ( allowed( *s ) && ( n || *s != ' ' ) )
                _r->typed[n++] = *s;
        do
            _r->typed[n] = 0;
        while ( _font.width( _r->typed ) > _r->edit.x1 - _r->edit.x0 - 4 && n-- );
    }
    /* "Day %day of Week %week\nMonth %month" in one row */
    void Files::dateOf( const int day, char * const to, const size_t room ) const
    {
        const int d = std::max( day, 1 ) - 1;
        const struct
        {
            const char * hole;
            int n;
        } what[] = { { "%day", d % 7 + 1 }, { "%week", d / 7 % 4 + 1 }, { "%month", d / 28 + 1 } };
        size_t n = 0;
        for ( const char * s = _r->date; *s && n + 12 < room; ) {
            bool is = false;
            for ( const auto & a : what )
                if ( !strncmp( s, a.hole, strlen( a.hole ) ) ) {
                    n += static_cast<size_t>( snprintf( to + n, room - n, "%d", a.n ) );
                    s += strlen( a.hole );
                    is = true;
                    break;
                }
            if ( is )
                continue;
            if ( *s == '\n' )
                to[n++] = ',', to[n++] = ' ';
            else if ( *s != '\r' )
                to[n++] = *s;
            ++s;
        }
        to[n] = 0;
    }

    Box Files::rowBox( const int i ) const
    {
        return _r->name.with( _r->time ).moved( _r->line[i].x0, _r->line[i].y0 );
    }
    Box Files::thumbBox() const
    {
        const Box b = _r->bar[3].ref.box();
        const int most = _many - LINES;
        return most > 0 ? b.moved( 0, ( _r->track.y1 - _r->track.y0 - ( b.y1 - b.y0 ) ) * _first / most ) : Box{};
    }

    void Files::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        put( c, all_, _r->back );
        words( c, _large, _r->title, _r->head, true, BLACK, LIGHT );
        for ( int i = 0; i < LINES && i + _first < _many; ++i ) {
            if ( !reaches( c, rowBox( i ) ) )
                continue;
            const SaveCard & s = _card[i + _first];
            const Box name_ = _r->name.moved( _r->line[i].x0, _r->line[i].y0 ), time = _r->time.moved( _r->line[i].x0, _r->line[i].y0 );
            const bool on = i + _first == _chosen;
            if ( on )
                blue( c, name_ ), blue( c, time );
            const uint16_t colour = on ? WHITE : BLACK, shade = on ? BLACK : LIGHT;
            char date[48];
            dateOf( s.day, date, sizeof date );
            words( c, _font, { name_.x0 + 3, name_.y0, name_.x1, name_.y1 }, s.name, false, colour, shade );
            words( c, _small, time, date, true, colour, shade );
        }
        if ( _saving ) {
            const Box e{ _r->edit.x0 + 2, _r->edit.y0, _r->edit.x1, _r->edit.y1 };
            words( c, _font, e, _r->typed, false, BLACK, LIGHT );
            const int x = std::min( e.x0 + _font.width( _r->typed ), e.x1 - 1 );
            const Box caret = Box{ x, ( e.y0 + e.y1 - _font.height() ) / 2, x + 1, ( e.y0 + e.y1 + _font.height() ) / 2 }.cut( all_ );
            for ( int y = caret.y0; y < caret.y1 && caret.x0 < caret.x1; ++y )
                *c.at( caret.x0, y ) = BLACK;
        }
        const int tile = _r->bar[0].ref.y1 - _r->bar[0].ref.y0;
        for ( int y = -1; tile > 1 && y < _r->track.y1 - _r->track.y0; y += tile - 1 ) /* one over the other: smaller pictures end in half a row */
            put( c, _r->track.cut( all_ ), _r->bar[0], 0, y );
        put( c, all_, _r->bar[1] );
        put( c, all_, _r->bar[2] );
        if ( const Box t = thumbBox(); !t.empty() )
            put( c, all_, _r->bar[3], 0, t.y0 - _r->bar[3].ref.y0 );
        const auto button = [&]( const Box & b, const char * const s, const bool can ) {
            const Part & a = _r->button[can ? 0 : 2];
            put( c, all_, a, b.x0 - a.ref.x0, b.y0 - a.ref.y0 );
            words( c, _small, _r->words.moved( b.x0, b.y0 ), s, true, BLACK, LIGHT );
        };
        button( _r->yes, _r->yes_, ready() );
        button( _r->no, _r->no_, true );
        if ( _ask.is() )
            _ask.draw( c );
    }
    void Files::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Files::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    void Files::scroll( const int to )
    {
        const int now = std::clamp<int>( to, 0, std::max<int>( 0, _many - LINES ) );
        if ( now == _first )
            return;
        _first = now;
        for ( int i = 0; i < LINES; ++i )
            paint( rowBox( i ) );
        paint( _r->track );
    }
    void Files::choose( const int i )
    {
        const int was = _chosen;
        _chosen = i;
        if ( _saving && i >= 0 )
            type( _card[i].name );
        for ( const int k : { was, i } )
            if ( k >= _first && k < _first + LINES )
                paint( rowBox( k - _first ) );
        paint( _r->edit );
        paint( _r->yes );
    }

    void Files::point( const int x, const int y )
    {
        Box changed;
        if ( _ask.is() && _ask.point( x, y, changed ) )
            paint( changed );
    }
    void Files::drag( const int x, const int y )
    {
        if ( !_dragging || _ask.is() )
            return;
        (void)x;
        const int high = _r->bar[3].ref.y1 - _r->bar[3].ref.y0, way = std::max( 1, _r->track.y1 - _r->track.y0 - high );
        scroll( ( ( y - _r->track.y0 - high / 2 ) * ( _many - LINES ) + way / 2 ) / way );
    }
    void Files::wheel( const int by )
    {
        if ( !_ask.is() )
            scroll( _first - by );
    }

    Files::Did Files::finish()
    {
        if ( !ready() )
            return STAYS;
        bool there = false;
        for ( int i = 0; i < _many; ++i )
            there = there || !strcasecmp( _card[i].name, name() ); /* the card knows no large letters */
        if ( !_saving || !there )
            return TAKES;
        memset( static_cast<void *>( &_r->say ), 0, sizeof _r->say );
        _r->say.kind = Say::ASKS;
        _r->say.x = SHOW_W / 2;
        _r->say.y = SHOW_H / 2;
        const char * const hole = strstr( _r->over, "%file_name" );
        snprintf( _r->say.text, sizeof _r->say.text, "%.*s%s%s", hole ? static_cast<int>( hole - _r->over ) : 0, _r->over, _r->typed, hole ? hole + 10 : "?" );
        if ( !_ask.open( *_pack, _small, _r->say, 0, 0 ) )
            return STAYS;
        paint( _ask.box() );
        return STAYS;
    }
    Files::Did Files::asked( const int choice )
    {
        if ( choice < 0 )
            return STAYS;
        const Box b = _ask.box();
        _ask.close();
        if ( choice )
            return TAKES;
        paint( b );
        return STAYS;
    }

    Files::Did Files::click( const int x, const int y, const uint32_t ms )
    {
        _dragging = false;
        if ( _ask.is() ) {
            Box changed = {};
            const int choice = _ask.click( x, y, changed );
            if ( !changed.empty() )
                paint( changed );
            return asked( choice );
        }
        if ( in( _r->no, x, y ) )
            return LEAVES;
        if ( in( _r->yes, x, y ) )
            return finish();
        if ( in( _r->bar[1].ref.box(), x, y ) )
            scroll( _first - 1 );
        else if ( in( _r->bar[2].ref.box(), x, y ) )
            scroll( _first + 1 );
        else if ( in( _r->track, x, y ) && _many > LINES ) {
            _dragging = true;
            drag( x, y );
        }
        for ( int i = 0; i < LINES && i + _first < _many; ++i )
            if ( in( rowBox( i ), x, y ) ) {
                const bool twice = _chosen == i + _first && _clicked && ms - _clicked < 500;
                _clicked = ms;
                if ( twice )
                    return finish();
                choose( i + _first );
                break;
            }
        return STAYS;
    }
    Files::Did Files::key( const uint8_t k )
    {
        if ( _ask.is() ) {
            Box changed = {};
            const int choice = k == ENTER || k == ESC ? _ask.key( k == ENTER, changed ) : -1;
            if ( !changed.empty() )
                paint( changed );
            return asked( choice );
        }
        switch ( k ) {
        case ESC:
            return LEAVES;
        case ENTER:
            return finish();
        case UP:
        case DOWN:
        case EARLIER:
        case LATER: {
            if ( !_many )
                return STAYS;
            const int by = k == UP ? -1 : k == DOWN ? 1 : k == EARLIER ? -LINES : LINES;
            const int to = _chosen < 0 ? 0 : std::clamp( _chosen + by, 0, _many - 1 );
            if ( to < _first || to >= _first + LINES )
                scroll( to < _first ? to : to - LINES + 1 );
            choose( to );
            return STAYS;
        }
        default:
            break;
        }
        if ( !_saving )
            return STAYS;
        char s[SaveCard::NAME + 1];
        const size_t n = strlen( _r->typed );
        memcpy( s, _r->typed, n + 1 );
        if ( k == BACK && n )
            s[n - 1] = 0;
        else if ( allowed( static_cast<char>( k ) ) )
            s[n] = static_cast<char>( k ), s[n + 1] = 0;
        else
            return STAYS;
        type( s );
        paint( _r->edit );
        paint( _r->yes );
        return STAYS;
    }
    const char * Files::wrong() const
    {
        if ( _first < 0 || ( _first && _first + LINES > _many ) || _chosen >= _many )
            return "the list is out of its place";
        if ( _r->title.empty() || _r->yes.empty() || _r->no.empty() || _r->track.empty() || rowBox( LINES - 1 ).empty() || ( _saving && _r->edit.empty() ) )
            return "a part of the window has no place";
        if ( !_r->head[0] || !_r->yes_[0] || !_r->no_[0] || !_r->over[0] || !_r->date[0] )
            return "a word is missing";
        if ( _font.width( _r->typed ) > _r->edit.x1 - _r->edit.x0 && _saving )
            return "the name is too long";
        for ( int i = 0; i < _many; ++i ) {
            char date[48];
            dateOf( _card[i].day, date, sizeof date );
            if ( _small.width( date ) > _r->time.x1 - _r->time.x0 )
                return "a date is too long";
        }
        return nullptr;
    }

    /* ---- the menu ---- */
    bool Scroll::prepare( Pack & p )
    {
        return groups( p, &MENU, 1 );
    }
    void Scroll::count( Pack & p, uint16_t * const canvas )
    {
        const Canvas c{ canvas, 0, 0, 128, 64 };
        Head * const h = p.group( MENU, 4, 5 );
        for ( const char * const layer : { "background", "top_bar", "frame 010" } ) {
            Part a = {};
            if ( !h || !partRead( p, a, h, hashed( layer ) ) || !a.data )
                continue;
            memset( canvas, 0, c.w * c.h * sizeof *canvas );
            put( c, c.box(), a, -a.ref.x0, -a.ref.y0 );
            for ( int k = 0; k < c.w * c.h; k += 3 )
                if ( const uint16_t v = canvas[k] )
                    h3::paletteCount( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3, 1 );
            bigFree( a.data );
        }
        bigFree( h );
    }

    bool Scroll::open( Pack & p, const World & w, const int right, const int top, const Item first, const Item last, const uint32_t off )
    {
        close();
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the menu";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        Head * const h = p.group( MENU, 4, 5 );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const layer ) { ok = ok && partRead( p, to, h, hashed( layer ) ); };
        read( _r->top, "top_bar" );
        read( _r->back, "background" );
        read( _r->left, "left" );
        read( _r->right, "right" );
        read( _r->parchment, "parchment" );
        read( _r->border, "bottom_border" );
        for ( int i = 0; i < FRAMES; ++i ) {
            char layer[12];
            snprintf( layer, sizeof layer, "frame %03d", i + 1 );
            read( _r->frame[i], layer );
        }
        Part size = {}, end = {};
        read( size, "text_size" );
        read( end, "bottom_border_size" );
        bigFree( size.data );
        bigFree( end.data );
        bigFree( h );
        _text = size.ref.box();
        _end = end.ref.y1 - end.ref.y0;
        static const char * const WORD[ITEMS] = { "new_scenario", "new_campaign", "load_game", "save_game", "restart_game", "options", "main_menu", "quit", "scenario_information", "kingdom_overview", "quests", "marketplace", "thieves_guild", "trade", "view_world", "view_puzzle", "dig_treasure", "view_caravans", "replay_turn", "main_menu_scenario.misc", "new_campaign_x2", "storm_new_campaign_storm", "storm_new_campaign_original", "main_menu_tutorial.misc", "main_menu_settings.misc", "main_menu_high_score.misc", "main_menu_replay_intro.misc", "main_menu_credits.misc" };
        _r->first = first;
        _r->rows = static_cast<int8_t>( last - first + 1 );
        for ( int i = 0; i < _r->rows; ++i )
            if ( !w.phrase( WORD[first + i], _r->word[i], sizeof _r->word[i] ) && first + i == CAMPAIGNS ) /* without the additions */
                w.phrase( "main_menu_campaign.misc", _r->word[i], sizeof _r->word[i] );
        ok = ok && _font.open( p.store(), "font.prose_antique.16" );
        for ( int i = 0; ok && i < _r->rows; ++i ) { /* a long one takes two rows */
            char lines[64];
            _r->lines[i] = static_cast<int8_t>( std::max( 1, wrapped( _font, _r->word[i], _text.x1 - _text.x0, lines, sizeof lines ) ) );
        }
        if ( !ok ) {
            close();
            return false;
        }
        _over = NOTHING;
        _off = off;
        _x = right - _r->top.ref.x1;
        _y = top;
        if ( const int under = box().y1 - SHOW_H; under > 0 )
            _y -= under;
        _open = std::max( 0, high() - ( FRAMES - 1 ) * STEP );
        _since = 0;
        return true;
    }
    void Scroll::close()
    {
        if ( !_r )
            return;
        for ( Part * const a : { &_r->top, &_r->back, &_r->left, &_r->right, &_r->parchment, &_r->border } )
            bigFree( a->data );
        for ( Part & a : _r->frame )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
    }
    int Scroll::high() const
    {
        return row( _r->rows ).y0 - _y - _r->back.ref.y0 + _end;
    }
    Box Scroll::row( const int i ) const
    {
        int y = _y + _r->back.ref.y0;
        for ( int k = 0; k < i; ++k )
            y += _r->lines[k] * _font.height() + 10;
        return { _x + _text.x0, y, _x + _text.x1, y + ( i < _r->rows ? _r->lines[i] : 1 ) * _font.height() + 10 };
    }
    Box Scroll::box() const
    {
        Box b = _r->top.ref.box();
        for ( const Part & a : _r->frame )
            b = b.with( a.ref.box().moved( 0, _r->back.ref.y0 + high() - _r->back.ref.y1 ) );
        return b.with( { _r->left.ref.x0, _r->back.ref.y0, _r->right.ref.x1, _r->back.ref.y0 + high() } ).moved( _x, _y );
    }
    void Scroll::draw( const Canvas & c ) const
    {
        if ( box().cut( c.box() ).empty() )
            return;
        const int from = _r->back.ref.y0, tile = _r->back.ref.y1 - from;
        const Box all_ = c.box(), on = Box{ _x, _y + from - 1, _x + _r->right.ref.x1, _y + from + _open }.cut( all_ );
        put( c, all_, _r->top, _x, _y );
        if ( !on.empty() ) {
            for ( int y = -1; tile > 2 && y < _open; y += tile - 2 ) /* their first and last rows are not whole: they are smaller than the game's */
                for ( const Part * const a : { &_r->back, &_r->right, &_r->left } )
                    put( c, on, *a, _x, _y + y );
            const int end = row( _r->rows ).y0;
            put( c, on, _r->parchment, _x, end - _r->parchment.ref.y0 );
            put( c, on, _r->border, _x, end - _r->border.ref.y0 );
            for ( int i = 0; i < _r->rows && row( i ).y1 <= _y + from + _open; ++i ) {
                if ( _r->first + i == _over )
                    blue( c, row( i ) );
                char lines[64];
                const Box b = row( i );
                const char * r = lines;
                wrapped( _font, _r->word[i], b.x1 - b.x0, lines, sizeof lines );
                for ( int k = 0; k < _r->lines[i]; ++k, r += strlen( r ) + 1 )
                    words( c, _font, { b.x0, b.y0 + 5 + k * _font.height(), b.x1, b.y0 + 5 + ( k + 1 ) * _font.height() }, r, false, _off >> ( _r->first + i ) & 1 ? 0x7BCF : _r->first + i == _over ? WHITE : BLACK, 0 );
            }
        }
        const int left = ( high() - _open + STEP - 1 ) / STEP;
        put( c, all_, _r->frame[std::clamp( FRAMES - 1 - left, 0, FRAMES - 1 )], _x, _y + from + _open - _r->back.ref.y1 );
    }
    bool Scroll::step( const uint32_t ms, Box & changed )
    {
        if ( _open >= high() )
            return false;
        if ( !_since )
            _since = ms;
        const int n = static_cast<int>( ( ms - _since ) / 20 );
        if ( n < 1 )
            return false;
        _since += n * 20;
        _open = std::min<int>( _open + n * STEP, high() );
        changed = box();
        return true;
    }
    Scroll::Item Scroll::at( const int x, const int y ) const
    {
        for ( int i = 0; i < _r->rows; ++i )
            if ( !( _off >> ( _r->first + i ) & 1 ) && in( row( i ), x, y ) && row( i ).y1 <= _y + _r->back.ref.y0 + _open )
                return static_cast<Item>( _r->first + i );
        return NOTHING;
    }
    bool Scroll::point( const int x, const int y, Box & changed )
    {
        const int was = _over;
        _over = at( x, y );
        if ( was == _over )
            return false;
        changed = {};
        for ( const int i : { was, _over } )
            if ( i >= 0 )
                changed = changed.with( row( i - _r->first ) );
        return true;
    }
}
