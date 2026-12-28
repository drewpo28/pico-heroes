/*
 * pico-heroes - see trail.h. The game's own windows, 4/5 as large. The large pictures are unpacked when they are wanted: there are 75 of them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "trail.h"
#include "sound.h"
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
        const char * const SELECT[3] = { "layers.dialog.campaign_selection", "layers.dialog.storm_campaign_selection", "layers.dialog.wow_campaign_selection" };
        const char * const WINDOW[] = { nullptr, "layers.dialog.campaign", "layers.dialog.campaign_epilogue", "layers.dialog.campaign_score" };
        const char *const LARGE = "layers.button.large", *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel", *const HARD = "layers.icons.difficulty_60", *const SIZE = "layers.icons.map_size",
                          *const FRAME = "frame 001";
        const char * const LEVEL[5] = { "easy", "normal", "hard", "expert", "impossible" };
        const char * const SIZES[4] = { "Small", "Medium", "Large", "X_Large" };
        const char * const SPLASH[TOURS] = { "life_intro",  "might_intro", "order_intro", "nature_intro", "death_intro", "chaos_intro", "Campaign3A", "Campaign2A", "Campaign5A",
                                              "Campaign4A", "Campaign1A",  "Campaign6A",  "spazza",       "mongoa",      "mysterioa",   "erutana",    "tarkina",    "wowpro" };
        const char * const GREYED[TOURS] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "Campaign6A_grayed", nullptr, nullptr, nullptr, nullptr, nullptr, "wowpro_grayed" };
        constexpr int BACK = 0;
        enum { C_BACK, C_FRAME, C_DONE, C_CANCEL, C_PICTURE };
        enum { P_BACK, P_BUTTON, P_FRAME, P_TITLE, P_REPLAY, P_PAUSE, P_PAUSED, P_PICTURE, P_HARD_BOX, P_LEFT, P_LEFT_OFF, P_RIGHT, P_RIGHT_OFF, P_GUARD, P_GUARDS, P_TAB, P_SIZE = P_TAB + 6, P_HARD };
        enum { R_BACK, R_OK, R_LINE };
        constexpr uint32_t EACH = 100; /* ms for a letter of a story nobody tells */

        void small( char * to, const size_t room, const char * const group, const char * const name )
        {
            snprintf( to, room, "layers.campaign_splashscreens.%s.%s", group, name );
        }
    }

    bool Trail::prepare( Pack & p )
    {
        const char * const names[] = { WINDOW[1], WINDOW[2], WINDOW[3], LARGE, OK, CANCEL, HARD, SIZE, "layers.control.vertical_scroll" };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( int set = 0; set < 3; ++set ) {
            if ( !there( p, set ) )
                continue;
            ok = groups( p, SELECT + set, 1 ) && ok;
            for ( int i = set * 6; i < set * 6 + 6; ++i )
                for ( const char * const s : { SPLASH[i], GREYED[i] } )
                    if ( s ) {
                        char name[80];
                        small( name, sizeof name, "192x154", s );
                        const char * const one = name;
                        ok = groups( p, &one, 1 ) && ok;
                    }
        }
        return ok;
    }
    bool Trail::there( const Pack & p, const int set )
    {
        for ( int i = set * 6; i < set * 6 + 6; ++i )
            if ( !p.store().find( Store::hash( ".h4d", 4, hashed( tourPath( i ) ) ) ) )
                return false;
        return true;
    }
    int Trail::called( const char * const name )
    {
        Tour * const t = static_cast<Tour *>( bigAlloc( sizeof( Tour ) ) );
        int is = -1;
        for ( int i = 0; t && i < TOURS && is < 0; ++i )
            if ( t->open( i ) && !strcasecmp( t->name, name ) )
                is = i;
        bigFree( t );
        return is;
    }
    bool Trail::possible( const Tour & t, const uint32_t won )
    {
        for ( int i = 0; i < t.needed; ++i )
            if ( const int is = called( t.needs[i] ); is < 0 || !( won >> is & 1 ) )
                return false;
        return true;
    }

    /* ---- its parts ---- */
    int Trail::part( const char * const group, const char * const layer )
    {
        if ( _parts == PARTS_ ) {
            lastError = "too many pictures in a window";
            _ok = false;
            return 0;
        }
        Head * const h = _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[_parts], h, hashed( layer ) ) && _ok;
        bigFree( h );
        h3::alive();
        return _parts++;
    }
    Box Trail::box( Head * const h, const char * const layer )
    {
        for ( int i = 0; h && i < h->refs; ++i )
            if ( h->ref()[i].name == hashed( layer ) )
                return h->ref()[i].box().moved( _dx, _dy );
        lastError = layer;
        _ok = false;
        return {};
    }
    void Trail::phrase( const char * const key, char * const to, const size_t room )
    {
        _world->phrase( key, to, static_cast<uint32_t>( room ) );
        for ( size_t n = strlen( to ); n && to[n - 1] == ' '; )
            to[--n] = 0;
    }

    /* ---- it opens ---- */
    bool Trail::open( Pack & p, const World & w, const Kind k, const About & about, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _about = about;
        _screen = screen;
        _canvas = canvas;
        _kind = k;
        _asks = _paused = false;
        _tab = 2;
        _parts = _first = _rows = _up = _range = 0;
        _time = _since = _gone = 0;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->notice ) Notice;
        new ( &_r->head ) MapHead;
        _ok = _huge.open( p.store(), "font.prose_antique.22" ) && _large.open( p.store(), "font.prose_antique.18" ) && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _tiny.open( p.store(), "font.prose_antique.10" );
        _dx = _dy = 0;
        if ( _ok ) {
            part( k == CHOICE ? SELECT[std::clamp( about.tour / 6, 0, 2 )] : WINDOW[k], "Background" );
            const Ref & back = _r->part[BACK].ref;
            _dx = ( SHOW_W - back.x1 ) / 2;
            _dy = ( SHOW_H - back.y1 ) / 2;
            _ok = _ok && _r->part[BACK].data && ( k == CHOICE ? choice() : k == RESULTS ? results() : scene() );
        }
        if ( _ok )
            return true;
        const char * const why = lastError ? lastError : "the pictures of a window are not there";
        close();
        lastError = why;
        return false;
    }
    void Trail::close()
    {
        if ( !_r )
            return;
        if ( _r->voice[0] )
            musicEnds();
        _r->notice.close();
        for ( Part & a : _r->part )
            bigFree( a.data );
        _r->slider.drop();
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_huge, &_large, &_font, &_small, &_tiny } )
            f->close();
    }

    bool Trail::choice()
    {
        const int set = std::clamp( _about.tour / 6, 0, 2 );
        Head * const h = _pack->group( SELECT[set], 4, 5 );
        _r->title = box( h, "Title" );
        char name[80];
        for ( int i = 0; i < LINES; ++i ) {
            snprintf( name, sizeof name, "Campaign_%d", i );
            _r->at[i] = box( h, name );
        }
        const Box cancel = box( h, "Cancel_Button" );
        bigFree( h );
        part( SELECT[set], "Frame" );
        part( SELECT[set], "Completed" );
        _r->press[0] = _r->part[part( CANCEL, "Released" )].ref.box().moved( cancel.x0, cancel.y0 );
        for ( int i = 0; i < LINES; ++i ) {
            const int is = set * 6 + i;
            _r->can[i] = _r->tour.open( is ) && possible( _r->tour, _about.won );
            _r->won[i] = _about.won >> is & 1;
            small( name, sizeof name, "192x154", !_r->can[i] && GREYED[is] ? GREYED[is] : SPLASH[is] );
            const Ref & a = _r->part[part( name, FRAME )].ref;
            _r->at[i].x1 = _r->at[i].x0 + a.x1 - a.x0;
            _r->at[i].y1 = _r->at[i].y0 + a.y1 - a.y0;
        }
        phrase( "title.campaign_selection", _r->head_, sizeof _r->head_ );
        return _ok;
    }

    /* the first game calls a voice by the campaign and the map, "life_a_prologue"; its file is "life a", and of the last one "life e - intro" */
    void Trail::voiceOf( const char * const key )
    {
        _r->voice[0] = 0;
        if ( !*key )
            return;
        const auto is = [&]() { return _pack->store().find( soundName( _r->voice ) ) != nullptr; };
        snprintf( _r->voice, sizeof _r->voice, "voice_over.%s", key );
        const char * const word = strchr( key, '_' );
        if ( is() || !word ) {
            if ( !is() )
                _r->voice[0] = 0;
            return;
        }
        const int n = static_cast<int>( word - key );
        for ( char a = 'a'; a <= 'h' && !strcasecmp( word, "_epilogue" ); ++a ) {
            snprintf( _r->voice, sizeof _r->voice, "voice_over.%.*s %c - epilogue", n, key, a );
            if ( is() )
                return;
        }
        for ( const char * const more : { "", " - intro" } ) {
            snprintf( _r->voice, sizeof _r->voice, "voice_over.%.*s %c%s", n, key, word[1], more );
            if ( is() )
                return;
        }
        _r->voice[0] = 0;
    }

    /* the story before the map, or after it */
    bool Trail::scene()
    {
        const bool before = _kind == PROLOGUE;
        char name[120];
        tourMap( _about.tour, _about.map, name, sizeof name );
        if ( !_r->head.open( name, &_r->told ) )
            return false;
        if ( !_r->tour.open( _about.tour ) )
            return false;
        const Scene & s = _r->told.scene[!before];
        const char * const window = WINDOW[_kind];
        Head * h = _pack->group( window, 4, 5 );
        _r->title = box( h, "Title" );
        _r->story = box( h, "Voice_Text" );
        const Box picture = box( h, "Picture" ), one = box( h, before ? "Back" : "Next" ), two = before ? box( h, "Begin" ) : Box{};
        _r->replay = box( h, "Replay_Released" );
        _r->pause = box( h, "Pause_released" );
        if ( before ) {
            _r->words = box( h, "Map_Description" );
            _r->sizeAt = box( h, "Map_Size" );
            _r->hardAt = box( h, "Player_Difficulty" );
            _r->hardText = box( h, "Player_difficulty_Text" );
            _r->guard = box( h, "Creature_Guard_Released" ).with( box( h, "Creature_Guard_Pressed" ) );
            _r->guardText = box( h, "creature_guard_text" );
            _r->left = box( h, "Left_Released" );
            _r->right = box( h, "Right_Released" );
            for ( int i = 0; i < TABS; ++i ) {
                snprintf( name, sizeof name, "Tab_%d_Released", i + 1 );
                _r->tab[i] = box( h, name );
            }
        }
        bigFree( h );
        const Ref & b = _r->part[part( LARGE, "Released" )].ref;
        const Box is = Box{ 0, 0, b.x1 - b.x0, b.y1 - b.y0 };
        _r->press[before ? 1 : 0] = is.moved( one.x0, one.y0 );
        if ( before )
            _r->press[0] = is.moved( two.x0, two.y0 );
        h = _pack->group( LARGE, 4, 5 );
        const int x = _dx, y = _dy;
        _dx = _dy = 0;
        _r->pressed = box( h, "released_text" );
        _dx = x, _dy = y;
        bigFree( h );
        for ( const char * const l : { "Picture_Frame", "Title_Background", "Replay_Released", "Pause_released", "Pause_Pressed" } )
            part( window, l );
        /* a map may have none */
        small( name, sizeof name, "426x340", s.picture );
        if ( s.picture[0] && _pack->store().find( Store::hash( ".h4d", 4, hashed( name ) ) ) ) {
            const int is_ = part( name, FRAME );
            _r->at[0] = _r->part[is_].ref.box().moved( picture.x0, picture.y0 );
        }
        else
            ++_parts;
        if ( before ) {
            for ( const char * const l : { "Player_Difficulty_Box", "Left_Released", "Left_Disabled", "Right_Released", "Right_Disabled", "Creature_Guard_Released", "Creature_Guard_Pressed", "Tab_1_Released", "Tab_2_Released", "Tab_3_Released", "Tab_1_Pressed", "Tab_2_Pressed", "Tab_3_Pressed" } )
                part( window, l );
            const int cells = _r->head.size;
            part( SIZE, SIZES[cells <= 76 ? 0 : cells <= 152 ? 1 : cells <= 228 ? 2 : 3] );
            for ( int i = 0; i < 5; ++i ) {
                part( HARD, LEVEL[i] );
                snprintf( name, sizeof name, "new_map_difficulty_balloon_help_%s.misc", LEVEL[i] );
                phrase( name, _r->hard[i], sizeof _r->hard[i] );
            }
            static const char * const TAB[TABS] = { "campaign_info.campaign", "scenario_info.campaign", "scenario_details.campaign" };
            for ( int i = 0; i < TABS; ++i )
                phrase( TAB[i], _r->tabs[i], sizeof _r->tabs[i] );
            phrase( "guards_dont_move.shared", _r->guards[0], sizeof _r->guards[0] );
            phrase( "guards_move.shared", _r->guards[1], sizeof _r->guards[1] );
            phrase( "begin", _r->button[0], sizeof _r->button[0] );
            phrase( "cancel", _r->button[1], sizeof _r->button[1] );
            snprintf( _r->tale[0], sizeof _r->tale[0], "%s", _r->tour.about );
            snprintf( _r->tale[1], sizeof _r->tale[1], "%s", _r->told.about );
            /* what is won and lost by, how hard the map is, who and what goes on */
            char * const to = _r->tale[2];
            const size_t room = sizeof _r->tale[2];
            size_t n = 0;
            const auto row = [&]( const char * const key, const char * const text ) {
                char word[48];
                phrase( key, word, sizeof word );
                if ( n < room )
                    n += static_cast<size_t>( std::max( 0, snprintf( to + n, room - n, "%s%s:   %s", n ? "\n" : "", word, text ) ) );
                while ( n && n < room && to[n - 1] == '\n' )
                    to[--n] = 0;
            };
            for ( const bool loses : { false, true } ) {
                char * const is_ = loses ? _r->told.loses : _r->told.wins;
                if ( !*is_ )
                    phrase( loses ? "default_loss_condition" : "default_victory_condition", is_, sizeof _r->told.wins );
                row( loses ? "loss_condition.campaign" : "win_condition.campaign", is_ );
            }
            row( "map_difficulty.campaign", _r->hard[std::min<int>( _r->head.level, 4 )] );
            row( "carryover.campaign", _r->told.carries );
            _ok = _r->slider.read( *_pack ) && _ok;
            leaf();
        }
        else
            phrase( "new_map_next.misc", _r->button[0], sizeof _r->button[0] );
        snprintf( _r->head_, sizeof _r->head_, "%s", _r->head.name );

        /* the story comes up from below while it is told */
        _rows = wrapped( _huge, s.text, _r->story.x1 - _r->story.x0, _r->rows, sizeof _r->rows );
        _range = _rows ? ( _r->story.y1 - _r->story.y0 ) / _huge.height() * _huge.height() + _rows * _huge.height() - ( _r->story.y1 - _r->story.y0 ) : 0;
        voiceOf( s.voice );
        _time = static_cast<uint32_t>( strlen( s.text ) ) * EACH;
        if ( _r->voice[0] ) {
            uint8_t head[19]; /* its bits, channels and rate, and how large it is unpacked */
            if ( _pack->store().head( soundName( _r->voice ), head, sizeof head ) ) {
                Bytes b( head + 3, 16 );
                const uint32_t bits = b.u8(), channels = b.u8(), rate = b.u32(), size = b.u32(), second = bits * channels * rate / 8;
                if ( second && size / second < 600 )
                    _time = static_cast<uint32_t>( uint64_t{ size } * 1000 / second );
            }
        }
        begins( false );
        return _ok;
    }
    void Trail::begins( const bool again )
    {
        _up = 16;
        _gone = _since = 0;
        if ( _r->voice[0] )
            musicTune( _r->voice );
        if ( again )
            paint( _r->story );
    }

    bool Trail::results()
    {
        const Journey::Told & j = _about.journey->told;
        if ( !_r->tour.open( j.tour ) )
            return false;
        Head * const h = _pack->group( WINDOW[RESULTS], 4, 5 );
        _r->title = box( h, "Title" );
        for ( int i = 0; i < LINES; ++i ) {
            char name[12];
            snprintf( name, sizeof name, "Line_%d", i + 1 );
            _r->line[i] = box( h, name );
        }
        _r->line[LINES] = box( h, "map_average" );
        _r->line[LINES + 1] = box( h, "multiplier" );
        _r->line[LINES + 2] = box( h, "Campaign" );
        const Box from = box( h, "Map_Background" );
        _r->lineName = box( h, "Map_Name" ).moved( -from.x0, -from.y0 );
        _r->lineScore = box( h, "Map_Score" ).moved( -from.x0, -from.y0 );
        const Box ok = box( h, "Close_Button" );
        bigFree( h );
        for ( Box & b : _r->line )
            b = { b.x0, b.y0, b.x0 + from.x1 - from.x0, b.y0 + from.y1 - from.y0 };
        _r->press[0] = _r->part[part( OK, "Released" )].ref.box().moved( ok.x0, ok.y0 );
        part( WINDOW[RESULTS], "Map_Background" );
        _r->count = std::min<int>( _r->tour.maps, Journey::MAPS );
        for ( int i = 0; i < _r->count; ++i ) {
            char name[8];
            tourMap( j.tour, i, name, sizeof name );
            if ( !_r->head.open( name ) )
                return false;
            snprintf( _r->map[i], sizeof _r->map[i], "%.47s", _r->head.name );
            _r->score += j.score[i];
            _r->days += j.days[i];
        }
        _r->mean = _r->count ? _r->score / _r->count : 0;
        _r->score = _r->mean * 5;
        phrase( "title.campaign_score", _r->head_, sizeof _r->head_ );
        phrase( "average.campaign_score", _r->average, sizeof _r->average );
        return _ok;
    }

    /* ---- the picture ---- */
    void Trail::draws( const Canvas & c, const int i, const int x, const int y ) const
    {
        put( c, c.box(), _r->part[i], x, y );
    }
    void Trail::fitted( const Canvas & c, const Box & b, const char * const s, const int side ) const
    {
        const Font * f = &_tiny;
        for ( const Font * const k : { &_huge, &_large, &_font, &_small } )
            if ( k->height() <= b.y1 - b.y0 + 3 && k->width( s ) <= b.x1 - b.x0 ) {
                f = k;
                break;
            }
        Box to = b;
        if ( side == 2 )
            to.x0 = static_cast<decltype( to.x0 )>( std::max<int>( b.x0, b.x1 - f->width( s ) ) );
        h4::words( c, *f, to, s, side == 1, INK, GLINT );
    }
    void Trail::button( const Canvas & c, const int i ) const
    {
        const Box & b = _r->press[i];
        draws( c, P_BUTTON, b.x0, b.y0 );
        h4::words( c, _font, _r->pressed.moved( b.x0, b.y0 ), _r->button[i], true, INK, GLINT );
    }
    void Trail::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        draws( c, BACK, _dx, _dy );
        if ( _kind == CHOICE )
            drawChoice( c );
        else if ( _kind == RESULTS )
            drawResults( c );
        else
            drawScene( c );
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    void Trail::drawChoice( const Canvas & c ) const
    {
        for ( int i = 0; i < LINES; ++i ) {
            draws( c, C_PICTURE + i, _r->at[i].x0, _r->at[i].y0 );
            if ( _r->won[i] )
                draws( c, C_DONE, _r->at[i].x0 - ( _r->at[0].x0 - _dx ) + _dx, _r->at[i].y0 - ( _r->at[0].y0 - _dy ) + _dy );
        }
        draws( c, C_FRAME, _dx, _dy );
        fitted( c, _r->title, _r->head_, 1 );
        draws( c, C_CANCEL, _r->press[0].x0, _r->press[0].y0 );
    }
    void Trail::drawStory( const Canvas & c ) const
    {
        const Box & b = _r->story;
        const int high = _huge.height();
        if ( !_rows || Box{ b.x0, b.y0 - high, b.x1 + 4, b.y1 + high }.cut( c.box() ).empty() )
            return;
        int y = b.y0 + ( b.y1 - b.y0 ) / high * high - _up;
        const char * r = _r->rows;
        for ( int i = 0; i < _rows; ++i, r += strlen( r ) + 1, y += high )
            if ( y > b.y0 - high && y < b.y1 )
                _huge.draw( c, b.x0, y, r, INK, GLINT );
        /* what looks out of its box is covered again */
        for ( const Box & over : { Box{ b.x0 - 2, b.y0 - high - 4, b.x1 + 8, b.y0 }, Box{ b.x0 - 2, b.y1, b.x1 + 8, b.y1 + high + 8 } } )
            if ( const Box clip = over.cut( c.box() ); !clip.empty() )
                put( c, clip, _r->part[BACK], _dx, _dy );
    }
    void Trail::drawScene( const Canvas & c ) const
    {
        drawStory( c );
        if ( _r->part[P_PICTURE].data )
            draws( c, P_PICTURE, _r->at[0].x0, _r->at[0].y0 );
        draws( c, P_FRAME, _dx, _dy );
        draws( c, P_TITLE, _dx, _dy );
        fitted( c, _r->title, _r->head_, 1 );
        if ( _rows ) {
            draws( c, P_REPLAY, _dx, _dy );
            draws( c, _paused ? P_PAUSED : P_PAUSE, _dx, _dy );
        }
        button( c, 0 );
        if ( _kind != PROLOGUE )
            return;
        button( c, 1 );
        for ( int i = 0; i < TABS; ++i ) {
            draws( c, P_TAB + ( i == _tab ? TABS : 0 ) + i, _dx, _dy );
            const int top = _r->tab[i].y0, middle = top + ( i == _tab ? 25 : 21 );
            Canvas seen = c; /* the labels of the others go under the sheet */
            if ( i != _tab )
                seen.h = std::min( c.h, top + 26 - c.y );
            if ( seen.h > 0 )
                h4::words( seen, _font.width( _r->tabs[i] ) <= _r->tab[i].x1 - _r->tab[i].x0 - 24 ? _font : _small, { _r->tab[i].x0 + 6, middle - 10, _r->tab[i].x1 - 6, middle + 10 }, _r->tabs[i], true, INK, GLINT );
        }
        const Box & b = _r->words;
        if ( reaches( c, b ) ) {
            const char * r = _r->text;
            for ( int i = 0; i < _first; ++i )
                r += strlen( r ) + 1;
            for ( int i = _first, y = b.y0; i < std::min( _r->lines, _first + _r->seen ); ++i, r += strlen( r ) + 1, y += _small.height() )
                _small.draw( c, b.x0, y, r, INK, GLINT );
            _r->slider.draw( c, slide(), _first, _r->seen, _r->lines );
        }
        const auto at = [&]( const int i, const Box & to ) {
            draws( c, i, to.x0, to.y0 );
        };
        at( P_SIZE, _r->sizeAt );
        draws( c, P_HARD_BOX, _dx, _dy );
        at( P_HARD + std::min<int>( _about.how.level, 4 ), _r->hardAt );
        const bool first = !_about.map;
        draws( c, first && _about.how.level > 0 ? P_LEFT : P_LEFT_OFF, _dx, _dy );
        draws( c, first && _about.how.level < 4 ? P_RIGHT : P_RIGHT_OFF, _dx, _dy );
        fitted( c, { _r->hardText.x0, _r->hardText.y0, _r->hardText.x1, ( _r->hardText.y0 + _r->hardText.y1 ) / 2 + 4 }, _r->hard[std::min<int>( _about.how.level, 4 )], 1 );
        draws( c, _about.how.roams ? P_GUARDS : P_GUARD, _dx, _dy );
        block( c, _small, _tiny, _r->guardText, _r->guards[_about.how.roams] );
    }
    void Trail::drawResults( const Canvas & c ) const
    {
        fitted( c, _r->title, _r->head_, 1 );
        const auto line = [&]( const int i, const char * const name, const int32_t n, const char * const other = nullptr ) {
            const Box & b = _r->line[i];
            const Ref & a = _r->part[R_LINE].ref;
            draws( c, R_LINE, b.x0 - a.x0, b.y0 - a.y0 );
            char s[16];
            snprintf( s, sizeof s, "%d", static_cast<int>( n ) );
            fitted( c, _r->lineName.moved( b.x0, b.y0 ), name, 0 );
            fitted( c, _r->lineScore.moved( b.x0, b.y0 ), other ? other : s, 2 );
        };
        for ( int i = 0; i < std::min( LINES, _r->count - _first ); ++i )
            line( i, _r->map[_first + i], _about.journey->told.score[_first + i] );
        line( LINES, _r->average, _r->mean );
        line( LINES + 1, "", 0, "x5" );
        line( LINES + 2, _r->tour.name, _r->score );
        draws( c, R_OK, _r->press[0].x0, _r->press[0].y0 );
    }
    void Trail::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Trail::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    /* ---- what one does ---- */
    void Trail::step( const uint32_t ms )
    {
        if ( ( _kind != PROLOGUE && _kind != EPILOGUE ) || !_rows || _paused || _r->notice.is() || _up > _range ) {
            _since = 0;
            return;
        }
        if ( !_since )
            _since = ms;
        _gone += ms - _since;
        _since = ms;
        const int to = 16 + static_cast<int>( uint64_t{ _gone } * static_cast<uint32_t>( std::max( 1, _range ) ) / std::max<uint32_t>( 1, _time ) );
        if ( to == _up )
            return;
        _up = std::min( to, _range + 1 );
        paint( { _r->story.x0 - 2, _r->story.y0 - 2, _r->story.x1 + 8, _r->story.y1 + 2 } );
    }
    void Trail::pauses()
    {
        if ( !_rows )
            return;
        _paused = !_paused;
        if ( _r->voice[0] )
            musicHold( _paused );
        paint( _r->pause );
    }
    void Trail::harder( const int by )
    {
        const int to = std::clamp( _about.how.level + by, 0, 4 );
        if ( _kind != PROLOGUE || _about.map || to == _about.how.level )
            return;
        _about.how.level = static_cast<uint8_t>( to );
        paint( _r->left.with( _r->right ).with( _r->hardText ).with( { _r->hardAt.x0 - 8, _r->hardAt.y0 - 8, _r->hardAt.x1 + 8, _r->hardAt.y1 + 8 } ) );
    }
    void Trail::scroll( const int to )
    {
        if ( _kind == PROLOGUE ) {
            const int now = std::clamp( to, 0, std::max( 0, _r->lines - _r->seen ) );
            if ( now != _first ) {
                _first = now;
                paint( _r->words );
            }
            return;
        }
        const int now = std::clamp( to, 0, std::max( 0, _r->count - LINES ) );
        if ( _kind != RESULTS || now == _first )
            return;
        _first = now;
        paint( _r->line[0].with( _r->line[LINES - 1] ) );
    }
    void Trail::leaf()
    {
        const Box & b = _r->words;
        _first = 0;
        _r->seen = std::max( 1, ( b.y1 - b.y0 + 3 ) / _small.height() );
        _r->lines = wrapped( _small, _r->tale[_tab], b.x1 - b.x0, _r->text, sizeof _r->text );
        if ( _r->lines > _r->seen )
            _r->lines = wrapped( _small, _r->tale[_tab], slide().x0 - 4 - b.x0, _r->text, sizeof _r->text );
    }
    Box Trail::slide() const
    {
        const Box & b = _r->words;
        return { b.x1 - Slider::WIDE, b.y0, b.x1, b.y1 };
    }
    void Trail::tells( const char * const title, const char * const text )
    {
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        s.x = SHOW_W / 2;
        s.y = SHOW_H / 2;
        snprintf( s.title, sizeof s.title, "%.50s", title );
        snprintf( s.text, sizeof s.text, "%s", text );
        if ( _r->notice.open( *_pack, _font, s, 0, 0 ) )
            paint( _r->notice.box() );
    }
    /* it begins; whom one plays is asked first where the map leaves that open */
    Trail::Did Trail::takes()
    {
        if ( _kind != PROLOGUE || !_r->tour.chooses || !_about.journey )
            return GOES;
        Say & s = _r->say;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::CHOOSES;
        s.x = SHOW_W / 2;
        s.y = SHOW_H / 2;
        snprintf( s.text, sizeof s.text, "%s", _r->tour.question );
        for ( int p = 0; p < PLAYERS; ++p ) {
            if ( !_r->tour.man[p].is || !( _r->head.playing >> p & 1 ) )
                continue;
            const Pool & waits = _about.journey->came;
            const char * name = _r->tour.man[p].name;
            for ( uint32_t i = 0; i < waits.heroes && !*name; ++i )
                if ( waits.hero[i].mans && waits.hero[i].owner == p && waits.hero[i].hero.named )
                    name = waits.hero[i].hero.name;
            static const char * const COLOUR[PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
            _men[s.rows] = static_cast<int8_t>( p );
            snprintf( s.row[s.rows++], sizeof s.row[0], "%s", *name ? name : COLOUR[p] );
        }
        if ( s.rows < 2 || !_r->notice.open( *_pack, _font, s, 0, 0 ) )
            return GOES;
        _asks = true;
        paint( _r->notice.box() );
        return STAYS;
    }
    Trail::Did Trail::answered( const int choice )
    {
        if ( choice < 0 )
            return STAYS;
        const Box b = _r->notice.box();
        _r->notice.close();
        const bool asked = _asks;
        _asks = false;
        if ( asked && choice > 0 ) {
            _about.how.man = static_cast<uint8_t>( _men[choice - 1] );
            return GOES;
        }
        paint( b );
        return STAYS;
    }
    Trail::Did Trail::click( const int x, const int y )
    {
        if ( _r->notice.is() ) {
            Box b = {};
            const int done = _r->notice.click( x, y, b );
            if ( !b.empty() )
                paint( b );
            return answered( done );
        }
        if ( _kind == CHOICE ) {
            if ( in( _r->press[0], x, y ) )
                return LEAVES;
            for ( int i = 0; i < LINES; ++i )
                if ( in( _r->at[i], x, y ) && _r->can[i] ) {
                    _about.tour = std::clamp( _about.tour / 6, 0, 2 ) * 6 + i;
                    return GOES;
                }
            return STAYS;
        }
        if ( in( _r->press[0], x, y ) )
            return takes();
        if ( _kind == RESULTS )
            return STAYS;
        if ( _rows && in( _r->pause, x, y ) )
            pauses();
        else if ( _rows && in( _r->replay, x, y ) && !_paused )
            begins( true );
        if ( _kind != PROLOGUE )
            return STAYS;
        if ( in( _r->press[1], x, y ) )
            return LEAVES;
        if ( in( _r->left, x, y ) )
            harder( -1 );
        else if ( in( _r->right, x, y ) )
            harder( 1 );
        else if ( in( _r->guard, x, y ) && !_about.map ) {
            _about.how.roams = !_about.how.roams;
            paint( _r->guard.with( _r->guardText ) );
        }
        for ( int i = 0; i < TABS; ++i )
            if ( in( _r->tab[i], x, y ) && i != _tab ) {
                _tab = static_cast<int8_t>( i );
                leaf();
                paint( _r->tab[0].with( _r->tab[TABS - 1] ).with( _r->words ).with( { _r->tab[0].x0, _r->tab[0].y0, _r->tab[0].x1, _r->tab[0].y1 + 16 } ) );
            }
        if ( const int by = _r->lines > _r->seen ? Slider::hit( slide(), x, y, _r->seen ) : 0 )
            scroll( _first + by );
        return STAYS;
    }
    void Trail::point( const int x, const int y )
    {
        Box b;
        if ( _r->notice.is() && _r->notice.point( x, y, b ) )
            paint( b );
    }
    void Trail::ask( const int x, const int y )
    {
        if ( _r->notice.is() )
            return;
        if ( _kind == PROLOGUE && in( _r->words, x, y ) )
            return tells( _r->tabs[_tab], _r->tale[_tab] );
        for ( int i = 0; _kind == CHOICE && i < LINES; ++i )
            if ( const int is = std::clamp( _about.tour / 6, 0, 2 ) * 6 + i; in( _r->at[i], x, y ) && _r->tour.open( is ) ) {
                char text[sizeof _r->tour.about];
                snprintf( text, sizeof text, "%s", _r->tour.about );
                if ( !_r->can[i] )
                    phrase( is < 2 * 6 ? "campaign.grayed_out_help.gathering_storm" : "campaign.grayed_out_help.winds_of_war", text, sizeof text );
                return tells( _r->tour.name, text );
            }
    }
    Trail::Did Trail::key( const uint8_t k )
    {
        if ( _r->notice.is() ) {
            Box b = {};
            const int done = k == '\n' || k == 27 ? _r->notice.key( k == '\n', b ) : -1;
            if ( !b.empty() )
                paint( b );
            if ( _asks && k == 27 ) {
                _asks = false;
                const Box was = _r->notice.box();
                _r->notice.close();
                paint( was );
                return STAYS;
            }
            return answered( done );
        }
        if ( k == 27 )
            return _kind == CHOICE || _kind == PROLOGUE ? LEAVES : GOES;
        if ( k == '\n' )
            return _kind == CHOICE ? STAYS : takes();
        if ( k == '<' || k == '>' )
            harder( k == '<' ? -1 : 1 );
        else if ( k == 'g' && _kind == PROLOGUE )
            return click( ( _r->guard.x0 + _r->guard.x1 ) / 2, ( _r->guard.y0 + _r->guard.y1 ) / 2 );
        else if ( k == 'p' && ( _kind == PROLOGUE || _kind == EPILOGUE ) )
            pauses();
        else if ( k == 1 || k == 2 )
            scroll( _first + ( k == 1 ? -1 : 1 ) );
        return STAYS;
    }
    void Trail::wheel( const int by )
    {
        if ( !_r->notice.is() )
            scroll( _first + by );
    }

    const char * Trail::wrong() const
    {
        if ( !_r->head_[0] )
            return "a word is missing";
        for ( int i = 0; i < ( _kind == PROLOGUE ? 2 : 1 ); ++i )
            if ( _r->press[i].empty() || _r->press[i].x1 > SHOW_W || _r->press[i].y1 > SHOW_H || ( _kind != CHOICE && _kind != RESULTS && !_r->button[i][0] ) )
                return "a button has no place";
        if ( _kind == PROLOGUE ) {
            for ( int i = 0; i < TABS; ++i )
                if ( !_r->tabs[i][0] || ( i && !_r->tale[i][0] ) )
                    return "a tab has no words";
            if ( !_r->guards[0][0] || !_r->guards[1][0] || !_r->hard[4][0] )
                return "words are missing";
        }
        if ( ( _kind == PROLOGUE || _kind == EPILOGUE ) && ( !_r->part[P_PICTURE].data || !_rows || !_time ) )
            return "the story is missing";
        if ( _kind == RESULTS && ( !_r->count || !_r->map[_r->count - 1][0] || !_r->average[0] ) )
            return "the results are missing";
        return nullptr;
    }
    Box Trail::spot( const int i ) const
    {
        if ( _r->notice.is() )
            return _r->notice.box();
        if ( _kind == CHOICE )
            return i < LINES ? _r->at[i] : _r->press[0];
        if ( _kind == RESULTS )
            return _r->press[0];
        return i < 2 ? _r->press[i] : i < 2 + TABS ? _r->tab[i - 2] : i == 5 ? _r->left : i == 6 ? _r->right : i == 7 ? _r->guard : i < 10 ? _r->pause : i < 12 ? _r->replay : _r->words;
    }
}
