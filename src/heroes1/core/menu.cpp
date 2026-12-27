/*
 * pico-heroes - see h1.h: all that is around a game: the menu, a new game's settings, the lists of maps and of saved games, the options,
 * what is told of the scenario, the best players.
 *
 * The places, the words, the rating and the score are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and
 * wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <utility>

namespace h1
{
    namespace
    {
        constexpr int BIG = 12, SMALL = 9; /* from the top of a line to the feet of its letters */
        constexpr int LIST_Y = 40, ROW_H = 20, THUMB_Y = 56, THUMB_WAY = 156;

        const char * const HARDNESS[4] = { "Easy", "Normal", "Hard", "Expert" };
        const char * const OF_MAPS[4] = { "Easy", "Normal", "Hard", "Impossible" };
        const char * const SIZES[3] = { "Small", "Medium", "Large" };
        const char * const LEVELS_[Setup::LEVELS] = { "None", "Dumb", "Average", "Smart", "Genius" };

        Box room( const int x, const int y, const int w, const int h )
        {
            return { x, y, x + w, y + h };
        }
        bool inside( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1;
        }
    }

    bool mapCard( const char * const path, const char * const file, MapCard & to )
    {
        constexpr uint32_t HEAD = 0x9A + 121;
        uint8_t head[HEAD];
        h3::File * const f = h3::fileOpen( path, false );
        const bool ok = f && h3::fileRead( f, 0, head, sizeof head ) && strlen( file ) < sizeof to.file;
        if ( f )
            h3::fileClose( f );
        if ( !ok || head[2] > 3 || head[3] > 2 )
            return false;
        to = {};
        snprintf( to.file, sizeof to.file, "%s", file );
        memcpy( to.name, head + 4, sizeof to.name - 1 );
        memcpy( to.about, head + 0x9A, 121 );
        to.difficulty = head[2];
        to.size = head[3];
        to.order = static_cast<uint8_t>( toupper( static_cast<uint8_t>( *file ) ) );
        /* the last four letters before the dot say how many persons can play it: AES31000 one, HNM11234 one to four */
        const char * const dot = strrchr( file, '.' );
        for ( int n = 1; n <= PLAYERS && dot && dot - file == 8; ++n )
            to.humans |= file[3 + n] == '0' + n ? 1 << ( n - 1 ) : 0;
        if ( !to.humans )
            to.humans = 15;
        return isprint( static_cast<uint8_t>( *to.name ) );
    }

    /* ---- the best players ---- */
    namespace
    {
        constexpr uint8_t RANKS[CREATURES] = { 0, 6, 12, 18, 24, 7, 1, 19, 13, 2, 8, 25, 14, 20, 3, 9, 15, 21, 4, 26, 16, 10, 22, 5, 27, 11, 17, 23 };
        constexpr int16_t DAYS_FOR[CREATURES] = { 3600, 3400, 3200, 3000, 2600, 2400, 2200, 2000, 1800, 1600, 1500, 1400, 1300, 1200, 1100, 1000, 900, 800, 750, 700, 650, 600, 550, 500, 450, 400, 350, 300 };
    }
    void Scores::begin()
    {
        static const Line FIRST[2][LINES] = { { { "Lord Kilburn", "The Jester", 130, 0 }, { "Tsabu", "Two if by Sea", 110, 0 }, { "Sir Galant", "Knight's Quest", 90, 0 }, { "Thundax", "Crossroads", 70, 0 }, { "Lord Haart", "Shangri-La", 60, 0 },
                                                { "Ariel", "River's End", 50, 0 }, { "Rebecca", "Pathways", 40, 0 }, { "Sandro", "Squirrel Lake", 30, 0 }, { "Crodo", "Continentia", 20, 0 }, { "Barok", "The Claw", 10, 0 } },
                                              { { "Maximus", "", 500, 0 }, { "Antoine", "", 700, 1 }, { "Astra", "", 900, 2 }, { "Agar", "", 1200, 3 }, { "Vatawna", "", 1500, 2 }, { "Vesper", "", 1700, 3 }, { "Ambrose", "", 2000, 0 },
                                                { "Troyan", "", 2400, 2 }, { "Jojosh", "", 3200, 1 }, { "Wrathmont", "", 4400, 3 } } };
        memcpy( line, FIRST, sizeof line );
    }
    bool Scores::right() const
    {
        for ( const auto & l : line )
            for ( int i = 0; i < LINES; ++i )
                if ( l[i].who[sizeof l[i].who - 1] || l[i].land[sizeof l[i].land - 1] || l[i].lord > 3 || l[i].value < 0 || !*l[i].who )
                    return false;
        return true;
    }
    int Scores::place( const bool campaign, const int value ) const
    {
        int i = 0;
        while ( i < LINES && ( campaign ? line[1][i].value <= value : line[0][i].value >= value ) )
            ++i;
        return i;
    }
    void Scores::add( const bool campaign, const Line & l )
    {
        Line * const to = line[campaign];
        const int at = place( campaign, l.value );
        for ( int i = LINES - 1; i > at; --i )
            to[i] = to[i - 1];
        if ( at < LINES )
            to[at] = l;
    }
    int Scores::points( const int days )
    {
        const int n = std::max( days, 1 );
        return std::max( n <= 60 ? 200 - n : n <= 120 ? ( 340 - n ) / 2 : n <= 360 ? ( 560 - n ) / 4 : ( 760 - n ) / 8, 20 );
    }
    int Scores::creature( const bool campaign, const int value )
    {
        int i = campaign ? static_cast<int>( std::count_if( DAYS_FOR, DAYS_FOR + CREATURES, [value]( const int d ) { return value <= d; } ) ) - 1 : value / 7;
        return RANKS[std::clamp( i, 0, CREATURES - 1 )];
    }

    int Taste::stepMs() const
    {
        static const uint16_t MS[5] = { 1330, 460, 200, 167, 112 };
        return MS[speed % 5];
    }

    /* ---- the desk ---- */
    bool Desk::open( const Agg & a, const Pane p, uint8_t * const screen )
    {
        close();
        _agg = &a;
        _screen = screen;
        _front = p != SYSTEM && p != INFO && p != SAVE && p != MISSION;
        _page = static_cast<uint8_t *>( bigAlloc( W * H ) );
        _back = _front ? nullptr : static_cast<uint8_t *>( bigAlloc( W * H ) );
        uint8_t rgb[256][3];
        if ( !_page || ( !_front && !_back ) || !darkMake( a, _dark ) || !paletteRead( a, rgb ) || !_font.load( a, "font.icn" ) || !_little.load( a, "smalfont.icn" ) ) {
            close();
            if ( !lastError )
                lastError = "no memory for the menu";
            return false;
        }
        const auto nearest = [&rgb]( const int r, const int g, const int b ) {
            int best = 0, least = 1 << 30;
            for ( int i = 0; i < 256; ++i )
                if ( const int d = ( rgb[i][0] - r ) * ( rgb[i][0] - r ) + ( rgb[i][1] - g ) * ( rgb[i][1] - g ) + ( rgb[i][2] - b ) * ( rgb[i][2] - b ); d < least && !( i >= WATER && i < WATER + WATERS ) && !( i >= FOAM && i < FOAM + FOAMS ) ) {
                    least = d;
                    best = i;
                }
            return static_cast<uint8_t>( best );
        };
        _gold = nearest( 255, 234, 120 );
        _grey = nearest( 230, 230, 230 );
        if ( _back )
            memcpy( _back, screen, W * H );
        if ( !to( p ) ) {
            const char * const why = lastError;
            close();
            lastError = why;
            return false;
        }
        return true;
    }
    void Desk::close()
    {
        if ( _back && _pane != NO_PANE )
            memcpy( _screen, _back, W * H );
        _message.close();
        for ( uint8_t *& p : _art ) {
            bigFree( p );
            p = nullptr;
        }
        for ( Icn & i : _set )
            i.drop();
        _font.drop();
        _little.drop();
        bigFree( _page );
        bigFree( _back );
        _page = _back = nullptr;
        _agg = nullptr;
        _pane = NO_PANE;
        _pressed = _msgPressed = NONE;
        _asked = _held = false;
        _then = NOTHING;
    }

    /* another pane: its pictures are fetched the first time */
    bool Desk::to( const Pane p )
    {
        static const struct
        {
            const char * name;
            int16_t w, h;
        } ARTS_[ARTS] = { { "heroes.bmp", 640, 480 }, { "redback.bmp", 194, 410 }, { "newgame.bmp", 322, 459 }, { "request.bmp", 320, 331 }, { "reqextra.bmp", 320, 141 }, { "cpanel.bmp", 322, 459 }, { "sceninfo.bmp", 322, 459 },
                          { "hiscore.bmp", 640, 480 }, { "credits.bmp", 640, 480 }, { "congrats.bmp", 640, 480 }, { "campback.bmp", 428, 287 } };
        static const char * const SETS_[SETS] = { "btnmain.icn", "btnnewgm.icn", "btnhotst.icn", "newgame.icn", "request.icn", "scroll2.icn", "scroll.icn", "cpanel.icn", "sceninfo.icn", "hiscore.icn", "minimon.icn", "system.icn", "buybuild.icn", "btncmpgn.icn", "campaign.icn" };
        const auto bit = []( const int i ) { return 1u << i; };
        const uint32_t menu = bit( HEROES_ ) | bit( RED ), list = bit( OF_LIST ) | bit( OF_SCROLL ) | bit( OF_THUMB );
        const uint32_t arts[PANES] = { 0, menu, menu, menu, bit( HEROES_ ) | bit( STONE_ ), bit( HEROES_ ) | bit( LIST ) | bit( MORE_ ), bit( HEROES_ ) | bit( LIST ), bit( LIST ), bit( SCORES_ ), bit( CREDITS_ ), bit( PANEL ), bit( INFO_ ), menu, bit( HEROES_ ) | bit( BRIEF_ ), bit( BRIEF_ ), bit( TRIUMPH_ ), bit( TRIUMPH_ ), bit( TRIUMPH_ ), bit( TRIUMPH_ ) };
        const uint32_t sets[PANES] = { 0, bit( OF_MAIN ), bit( OF_NEW ), bit( OF_SEATS ), bit( OF_SETUP ), list, list, list, bit( OF_SCORES ) | bit( SMALL_ONES ), 0, bit( OF_SYSTEM ), bit( OF_INFO ) | bit( OF_SETUP ), bit( OF_LORDS ), bit( OF_BRIEF ), bit( OF_BRIEF ), 0, bit( OF_NAME ) | bit( OF_FRAME ), 0, bit( OF_NAME ) };
        for ( int i = 0; i < ARTS; ++i )
            if ( arts[p] >> i & 1 && !_art[i] && !( _art[i] = pictureLoad( *_agg, ARTS_[i].name, ARTS_[i].w, ARTS_[i].h ) ) )
                return false;
        for ( int i = 0; i < SETS; ++i )
            if ( sets[p] >> i & 1 && !_set[i].count() && !_set[i].load( *_agg, SETS_[i] ) )
                return false;
        const Pane was = _pane;
        _pane = p;
        _pressed = NONE;
        _first = 0;
        _chosen = -1;
        _fresh = p == NAME;
        if ( ( p == SETUP || p == SEATS ) && setup.mission ) { /* the last game was a campaign's */
            const uint8_t humans = setup.humans;
            setup = {};
            setup.humans = humans;
        }
        if ( p == SETUP )
            fit();
        if ( p == MAPS )
            for ( int i = 0; i < count(); ++i )
                if ( mapOf( i ) == map )
                    pick( i );
        if ( p == LOAD && saveCount )
            pick( 0 );
        if ( p == MAPS )
            _first = std::clamp( _chosen - LINES / 2, 0, std::max( count() - LINES, 0 ) );
        if ( was != p || _front )
            all();
        return true;
    }

    int Desk::mapOf( const int i ) const
    {
        for ( int k = 0, n = 0; k < mapCount; ++k )
            if ( maps[k].humans >> ( std::max<int>( setup.humans, 1 ) - 1 ) & 1 && n++ == i )
                return k;
        return -1;
    }
    int Desk::count() const
    {
        if ( _pane != MAPS )
            return saveCount;
        int n = 0;
        while ( mapOf( n ) >= 0 )
            ++n;
        return n;
    }
    void Desk::pick( const int i )
    {
        const int all = count();
        if ( !all )
            return;
        _chosen = std::clamp( i, 0, all - 1 );
        _first = std::clamp( _first, _chosen - LINES + 1, _chosen );
        _first = std::clamp( _first, 0, std::max( all - LINES, 0 ) );
        if ( _pane != MAPS )
            snprintf( name, sizeof name, "%s", saves[_chosen].name );
    }
    /* a map for so many persons, and no more computers than it has room for */
    void Desk::fit()
    {
        if ( map < 0 || map >= mapCount || !( maps[map].humans >> ( setup.humans - 1 ) & 1 ) )
            map = std::max( mapOf( 0 ), 0 );
        _seats = PLAYERS;
        if ( map < mapCount ) {
            char path[80];
            snprintf( path, sizeof path, "%s/%s", folder, maps[map].file );
            Map m;
            if ( m.open( path ) )
                _seats = std::max( m.seats(), 1 );
        }
        for ( int i = std::max( _seats - setup.humans, 0 ); i < PLAYERS - 1; ++i )
            setup.level[i] = Setup::NO_ONE;
    }

    /* ---- where all is ---- */
    Box Desk::paneBox() const
    {
        switch ( _pane ) {
        case SYSTEM:
            return room( 159, 10, 322, 459 );
        case INFO:
            return room( 159, 14, 322, 459 );
        case SAVE:
            return room( 160, 40, 320, 331 );
        case MAPS:
            return room( 310, 14, 320, 459 );
        case LOAD:
            return room( 310, 14, 320, 331 );
        case SETUP:
            return room( 311, 10, 322, 459 );
        case BRIEF:
        case MISSION:
            return room( 106, 96, 428, 287 );
        case MAIN:
        case NEW_GAME:
        case LORD:
        case SEATS:
            return room( 399, 35, 194, 410 );
        default:
            return room( 0, 0, W, H );
        }
    }
    int Desk::spots( Spot out[SPOTS] ) const
    {
        const Box p = paneBox();
        int n = 0;
        const auto add = [&]( const int item, const int x, const int y, const int w, const int h, const int set, const int frame, const uint8_t key ) {
            out[n++] = { item, room( p.x0 + x, p.y0 + y, w, h ), static_cast<int8_t>( set ), static_cast<int16_t>( frame ), key };
        };
        const auto column = [&]( const int set, const char * const keys, const int lastSlot ) {
            for ( int i = 0; keys[i]; ++i )
                add( keys[i + 1] ? FIRST + i : static_cast<int>( CANCEL ), 33, 33 + ( keys[i + 1] ? i : lastSlot ) * 70, 127, 63, set, i * 2, static_cast<uint8_t>( keys[i] ) );
        };
        switch ( _pane ) {
        case MAIN:
            column( OF_MAIN, "NLHCQ", 4 );
            std::swap( out[0].frame, out[1].frame );
            break;
        case NEW_GAME:
            column( OF_NEW, "SCM\x1b", 4 );
            break;
        case LORD:
            column( OF_LORDS, "ISLA\x1b", 4 );
            break;
        case BRIEF:
            add( CANCEL, 163, 234, 99, 28, OF_BRIEF, 0, 27 );
            break;
        case MISSION:
            add( CANCEL, 27, 234, 99, 28, OF_BRIEF, 0, 27 );
            add( FIRST, 180, 234, 220, 28, OF_BRIEF, 2, 'R' );
            break;
        case KING:
            add( CANCEL, 400, 258, 96, 25, OF_NAME, 1, 27 );
            break;
        case SEATS:
            column( OF_SEATS, "234\x1b", 4 );
            break;
        case SETUP:
            for ( int i = 0; i < 4; ++i )
                add( HARD + i, 22 + i * 71, 36, 64, 64, -1, 0, 0 );
            for ( int i = 0; i < 3; ++i )
                add( FOES + i, 55 + i * 72, 149, 65, 65, -1, 0, 0 );
            add( COLOUR, 51, 270, 59, 44, -1, 0, 0 );
            add( HILL, 210, 272, 44, 39, -1, 0, 0 );
            add( OKAY, 24, 412, 96, 25, OF_SETUP, 23, 13 );
            add( CANCEL, 202, 412, 96, 25, OF_SETUP, 21, 27 );
            add( SCENARIO, 24, 350, 273, 28, -1, 0, 0 );
            break;
        case MAPS:
        case LOAD:
        case SAVE:
            for ( int i = 0; i < LINES; ++i )
                if ( _first + i < count() )
                    add( ROWS + i, 56, LIST_Y + i * ROW_H, 207, ROW_H, -1, 0, 0 );
            if ( count() > LINES ) {
                add( UP, 278, 35, 17, 17, OF_SCROLL, 0, 0 );
                add( DOWN, 278, 233, 17, 17, OF_SCROLL, 2, 0 );
            }
            add( OKAY, 36, 280, 96, 25, OF_LIST, 1, 13 );
            add( CANCEL, 189, 280, 96, 25, OF_LIST, 3, 27 );
            break;
        case SCORES:
            add( FIRST, 8, 314, 28, 134, OF_SCORES, campaigns ? 0 : 2, ' ' );
            add( CANCEL, 604, 314, 28, 134, OF_SCORES, 4, 27 );
            break;
        case SYSTEM:
            add( FIRST, 46, 31, 96, 56, OF_SYSTEM, 0, 'N' );
            add( FIRST + 1, 179, 31, 96, 56, OF_SYSTEM, 2, 'L' );
            add( FIRST + 2, 46, 107, 96, 56, OF_SYSTEM, 4, 'S' );
            add( FIRST + 3, 179, 107, 96, 56, OF_SYSTEM, 6, 'Q' );
            add( CANCEL, 24, 407, 96, 27, OF_SYSTEM, 8, 27 );
            add( FIRST + 4, 201, 407, 96, 27, OF_SYSTEM, 25, 'I' );
            for ( int i = 0; i < 6; ++i )
                add( SWITCHES + i, 36 + i % 3 * 92, i < 3 ? 194 : 314, 65, 65, -1, 0, 0 );
            break;
        case INFO:
            add( CANCEL, 112, 407, 96, 25, OF_INFO, 0, 27 );
            break;
        case NAME:
            add( OKAY, 169 + 102, 122 + 168, 96, 25, OF_NAME, 1, 13 );
            break;
        default: /* a click anywhere */
            add( CANCEL, 0, 0, W, H, -1, 0, 27 );
            break;
        }
        return n;
    }
    int Desk::at( const int x, const int y ) const
    {
        Spot s[SPOTS];
        for ( int i = 0, n = spots( s ); i < n; ++i )
            if ( inside( s[i].box, x, y ) )
                return s[i].item;
        return NONE;
    }
    Box Desk::boxOf( const int item ) const
    {
        Spot s[SPOTS];
        for ( int i = 0, n = spots( s ); i < n; ++i )
            if ( s[i].item == item )
                return s[i].box;
        return {};
    }

    /* ---- the picture ---- */
    void Desk::art( const Canvas & c, const int which, const int x, const int y ) const
    {
        const uint8_t * const p = _art[which];
        if ( !p )
            return;
        const int w = static_cast<int>( le2( p + 2 ) ), h = static_cast<int>( le2( p + 4 ) );
        const Box on = room( x, y, w, h ).cut( c.box );
        for ( int r = on.y0; r < on.y1 && on.x0 < on.x1; ++r )
            memcpy( c.px + ( r - c.box.y0 ) * c.stride + on.x0 - c.box.x0, p + 6 + ( r - y ) * w + on.x0 - x, on.x1 - on.x0 );
    }
    void Desk::line( const Canvas & c, const Font & f, const int x, const int y, const int w, const int how, const char * const s, const uint8_t colour ) const
    {
        const int free = w - f.width( s );
        f.text( c, x + ( how < 0 ? 0 : how ? free : free / 2 ), y + ( &f == &_font ? BIG : SMALL ), s, colour );
    }
    /* what the author says of his map, at most three lines */
    void Desk::about( const Canvas & c, const int x, const int y, const MapCard & m ) const
    {
        line( c, _font, x + 25, y, 90, 0, SIZES[m.size % 3] );
        line( c, _font, x + 162, y, 130, 0, OF_MAPS[m.difficulty % 4] );
        _font.block( &c, x + 34 + 125, y + 30 + BIG, 250, 16, m.about );
    }
    void Desk::draw( const Canvas & c ) const
    {
        const Box p = paneBox();
        char s[80];
        if ( _back )
            for ( int y = c.box.y0; y < c.box.y1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride, _back + y * W + c.box.x0, c.box.x1 - c.box.x0 );
        else
            art( c, _pane == SCORES ? SCORES_ : _pane == CREDITS ? CREDITS_ : _pane >= TRIUMPH ? TRIUMPH_ : HEROES_, 0, 0 );
        if ( p.x1 - p.x0 < W ) {
            const int far = _pane == MAIN || _pane == NEW_GAME || _pane == LORD || _pane == SEATS || _pane == SETUP || _pane == BRIEF || _pane == MISSION ? 12 : 0;
            darken( c, { p.x0 + far, p.y1, p.x1 + far, p.y1 + far }, _dark );
            darken( c, { p.x1, p.y0 + far, p.x1 + far, p.y1 }, _dark );
        }
        switch ( _pane ) {
        case MAIN:
        case NEW_GAME:
        case LORD:
        case SEATS:
            art( c, RED, p.x0, p.y0 );
            break;
        case SETUP: {
            art( c, STONE_, p.x0, p.y0 );
            line( c, _font, p.x0, p.y0 + 18, 322, 0, "Choose Game Difficulty:" );
            for ( int i = 0; i < 4; ++i )
                line( c, _little, p.x0 + 19 + i * 71, p.y0 + 110, 71, 0, HARDNESS[i] );
            h1::draw( c, _set[OF_SETUP].frame( 25 ), p.x0 + 19 + setup.difficulty * 71, p.y0 + 33 );
            line( c, _font, p.x0, p.y0 + 132, 322, 0, "Customize Opponents:" );
            for ( int i = 0; i < 3; ++i ) {
                const int x = p.x0 + 55 + i * 72, ai = i - setup.humans + 1;
                h1::draw( c, _set[OF_SETUP].frame( ai < 0 ? 26 : 5 + setup.level[ai] ), x, p.y0 + 149 );
                if ( ai < 0 ) {
                    line( c, _little, x, p.y0 + 216, 65, 0, "Human" );
                    line( c, _little, x, p.y0 + 228, 65, 0, HARDNESS[setup.other[i] % 4] );
                }
                else
                    line( c, _little, x, p.y0 + 216, 65, 0, LEVELS_[setup.level[ai] % Setup::LEVELS] );
            }
            line( c, _font, p.x0 + 15, p.y0 + 251, 130, 0, "Choose Color:" );
            h1::draw( c, _set[OF_SETUP].frame( 10 + 2 * setup.colour ), p.x0 + 51, p.y0 + 270 );
            line( c, _font, p.x0 + 155, p.y0 + 251, 150, 0, "King of the Hill:" );
            h1::draw( c, _set[OF_SETUP].frame( setup.hill ? 28 : 27 ), p.x0 + 210, p.y0 + 272 );
            line( c, _font, p.x0, p.y0 + 334, 322, 0, "Choose Scenario:" );
            if ( map < mapCount ) {
                line( c, _font, p.x0 + 24, p.y0 + 356, 249, 0, maps[map].name );
                Map m;
                m.difficulty = maps[map].difficulty;
                m.size = maps[map].size;
                snprintf( s, sizeof s, "Difficulty Rating: %d%%", setup.rating( m ) );
                line( c, _font, p.x0 + 24, p.y0 + 384, 274, 0, s );
            }
            break;
        }
        case MAPS:
        case LOAD:
        case SAVE: {
            art( c, LIST, p.x0, p.y0 );
            line( c, _font, p.x0 + 12, p.y0 + 22, 296, 0, _pane == SAVE ? "File to Save:" : "File to Load:" );
            const int all = count(), more = std::max( all - LINES, 0 );
            for ( int i = 0; i < LINES && _first + i < all; ++i )
                line( c, _font, p.x0 + 56, p.y0 + LIST_Y + i * ROW_H + 2, 207, 0, _pane == MAPS ? maps[mapOf( _first + i )].name : saves[_first + i].name, _first + i == _chosen ? _gold : _grey );
            h1::draw( c, _set[OF_THUMB].frame( 4 ), p.x0 + 283, p.y0 + THUMB_Y + ( more ? THUMB_WAY * _first / more : THUMB_WAY / 2 ) );
            const char * const now = _pane != MAPS ? name : _chosen >= 0 ? maps[mapOf( _chosen )].name : "";
            snprintf( s, sizeof s, "%s%s", now, _pane == SAVE && _tick / 4 % 2 ? "_" : "" );
            _font.text( c, p.x0 + 48 + ( 225 - _font.width( now ) ) / 2, p.y0 + 254 + BIG, s );
            if ( _pane == MAPS ) {
                art( c, MORE_, p.x0, p.y0 + 318 );
                if ( _chosen >= 0 )
                    about( c, p.x0, p.y0 + 354, maps[mapOf( _chosen )] );
            }
            break;
        }
        case SCORES: {
            const Icn & i = _set[OF_SCORES];
            h1::draw( c, i.frame( 6 ), 99, 31 );
            h1::draw( c, i.frame( campaigns ? 12 : 7 ), 269, 31 );
            h1::draw( c, i.frame( campaigns ? 8 : 9 ), 373, 31 );
            h1::draw( c, i.frame( 10 ), 461, 31 );
            h1::draw( c, i.frame( 11 ), 538, 54 );
            static const char * const LORDS[4] = { "Lord Ironfist", "Lord Slayer", "Queen Lamanda", "Lord Alamar" };
            for ( int k = 0; k < Scores::LINES; ++k ) {
                const Scores::Line & l = scores.line[campaigns][k];
                const int y = 72 + k * 40, who = Scores::creature( campaigns, l.value );
                line( c, _font, 85, y, 160, -1, l.who );
                line( c, _font, 255, y, 140, -1, campaigns ? LORDS[l.lord % 4] : l.land );
                snprintf( s, sizeof s, "%d", l.value );
                line( c, _font, 405, y, 50, -1, s );
                snprintf( s, sizeof s, "%s", BREED[who].name );
                *s = static_cast<char>( toupper( static_cast<uint8_t>( *s ) ) );
                line( c, _font, 445, y, 92, -1, s );
                h1::draw( c, _set[SMALL_ONES].frame( who * 7 + ( _tick / 3 + k * 5 ) % 6 ), 538, 54 + k * 40 );
            }
            break;
        }
        case SYSTEM: {
            art( c, PANEL, p.x0, p.y0 );
            const uint8_t frames[6] = { static_cast<uint8_t>( taste.music ? 11 : 10 ), static_cast<uint8_t>( taste.effects ? 13 : 12 ), static_cast<uint8_t>( 14 + taste.speed ), static_cast<uint8_t>( taste.saves ? 20 : 19 ), static_cast<uint8_t>( taste.path ? 22 : 21 ),
                                        static_cast<uint8_t>( taste.sees ? 24 : 23 ) };
            static const char * const TITLES[6] = { "Music", "Effects", "Speed", "Auto Save", "Show Path", "View Enemy" }, * const SPEEDS[5] = { "Walk", "Trot", "Canter", "Gallop", "Jump" };
            const auto loud = [&]( const int v ) {
                if ( v > 1 )
                    snprintf( s, sizeof s, "Volume %d", 11 - v );
                return v > 1 ? s : "";
            };
            for ( int i = 0; i < 6; ++i ) {
                const int x = p.x0 + 26 + i % 3 * 92, y = p.y0 + ( i < 3 ? 181 : 301 );
                line( c, _little, x, i == 5 ? y - 12 : y, 85, 0, TITLES[i] );
                if ( i == 5 )
                    line( c, _little, x, y, 85, 0, "Movement" );
                h1::draw( c, _set[OF_SYSTEM].frame( frames[i] ), x + 10, y + 13 );
                const bool on = i == 0 ? taste.music : i == 1 ? taste.effects : i == 3 ? taste.saves : i == 4 ? taste.path : taste.sees;
                line( c, _little, x, y + 80, 85, 0, i == 2 ? SPEEDS[taste.speed % 5] : on ? "On" : "Off" );
                if ( i < 2 )
                    line( c, _little, x, y + 92, 85, 0, loud( i ? taste.effects : taste.music ) );
            }
            break;
        }
        case INFO: {
            art( c, INFO_, p.x0, p.y0 );
            if ( map >= mapCount || map < 0 )
                break;
            line( c, _font, p.x0 + 100, p.y0 + 38, 195, 1, maps[map].name );
            line( c, _font, p.x0 + 161, p.y0 + 72, 135, 1, HARDNESS[setup.difficulty % 4] );
            int y = p.y0 + 107;
            for ( int i = 0; i < PLAYERS - 1; ++i ) {
                const int ai = i - setup.humans + 1;
                if ( ai < 0 )
                    snprintf( s, sizeof s, "Human %s", HARDNESS[setup.other[i] % 4] );
                else if ( setup.level[ai] || !setup.computers() )
                    snprintf( s, sizeof s, "%s", LEVELS_[setup.level[ai] % Setup::LEVELS] );
                else
                    continue;
                line( c, _font, p.x0 + 83, y, 212, 1, s );
                y += 16;
                if ( ai >= 0 && !setup.computers() )
                    break;
            }
            h1::draw( c, _set[OF_SETUP].frame( 10 + setup.colour * 2 ), p.x0 + 124, p.y0 + 153 );
            line( c, _font, p.x0 + 200, p.y0 + 209, 95, 1, setup.hill ? "Yes" : "No" );
            snprintf( s, sizeof s, "%d%%", percent );
            line( c, _font, p.x0 + 200, p.y0 + 241, 95, 1, s );
            about( c, p.x0, p.y0 + 316, maps[map] );
            break;
        }
        case BRIEF:
        case MISSION: {
            const Mission & m = missionOf( setup.mission );
            art( c, BRIEF_, p.x0, p.y0 );
            h1::draw( c, _set[OF_BRIEF].frame( std::max<int>( setup.mission, 1 ) + 3 ), p.x0 + 150, p.y0 + 49 );
            line( c, _font, p.x0 + 185, p.y0 + 51, 200, -1, m.title );
            _font.block( &c, p.x0 + 29 + 181, p.y0 + 81 + BIG, 362, 16, m.story );
            break;
        }
        case ENDING:
            _font.block( &c, 309 + 141, 136 + BIG, 282, 16, missionOf( ended ).ending );
            break;
        case KING:
            snprintf( s, sizeof s, "Our victory was achieved in %d days!", days );
            _font.block( &c, 300 + 150, 130 + BIG, 300, 14, "My heroes, our foes have been scattered, their castles broken and laid bare.  The great campaign is now complete, and I stand before you as the undisputed High King!" );
            line( c, _font, 300, 220, 300, 0, s );
            break;
        case TRIUMPH:
        case NAME: {
            const int base = Scores::points( days ), all = base * percent / 100;
            if ( !setup.mission )
                line( c, _font, 309, 136, 282, 0, "A Glorious Victory!" );
            static const char * const WHAT[5] = { "Days Spent:", "Base Score:", "Difficulty Rating:", "Final Score:", "Ranking:" };
            for ( int i = 0; i < 5 && !setup.mission; ++i ) {
                line( c, _font, 309, 162 + i * 16, 150, -1, WHAT[i] );
                snprintf( s, sizeof s, i == 2 ? "%d%%" : "%d", i == 0 ? days : i == 1 ? base : i == 2 ? percent : all );
                if ( i == 4 ) {
                    snprintf( s, sizeof s, "%s", BREED[Scores::creature( false, all )].name );
                    *s = static_cast<char>( toupper( static_cast<uint8_t>( *s ) ) );
                }
                line( c, _font, 479, 162 + i * 16, 111, 1, s );
            }
            if ( _pane == TRIUMPH )
                break;
            Message::sheet( c, _set[OF_FRAME], _dark, 169, 123, 2 );
            snprintf( s, sizeof s, setup.mission ? "\nVictory in %d days!" : "Victory!\nYour enemies are vanquished.", days );
            _font.block( &c, 169 + 151, 164 + BIG, 240, 16, s );
            line( c, _font, 200, 215, 240, 0, "Please enter your name" );
            line( c, _font, 200, 231, 240, 0, "for the high score list." );
            h1::draw( c, _set[OF_FRAME].frame( 3 ), 169 + 25, 122 + 134 );
            snprintf( s, sizeof s, "%s%s", name, _tick / 4 % 2 ? "_" : "" );
            _font.text( c, 169 + 25 + ( 251 - _font.width( name ) ) / 2, 122 + 137 + BIG, s );
            break;
        }
        default:
            break;
        }
        Spot out[SPOTS];
        for ( int i = 0, n = spots( out ); i < n; ++i )
            if ( out[i].set >= 0 )
                h1::draw( c, _set[out[i].set].frame( out[i].frame + ( _pressed == out[i].item ) ), out[i].box.x0, out[i].box.y0 );
        if ( _message.isOpen() )
            _message.draw( c );
    }
    void Desk::part( const Box & b )
    {
        const Box on = b.cut( { 0, 0, W, H } );
        if ( on.empty() )
            return;
        draw( { _page + on.y0 * W + on.x0, W, on } );
        for ( int y = on.y0; y < on.y1; ++y )
            memcpy( _screen + y * W + on.x0, _page + y * W + on.x0, on.x1 - on.x0 );
    }
    void Desk::all()
    {
        if ( _agg )
            part( { 0, 0, W, H } );
    }
    void Desk::step( const uint32_t ms )
    {
        const int now = static_cast<int>( ms / 128 );
        if ( now == _tick || !_agg )
            return;
        const bool blinks = now / 4 != _tick / 4, moves = now / 3 != _tick / 3;
        _tick = now;
        if ( _pane == SCORES && moves )
            part( room( 538, 54, 50, 400 ) );
        if ( _pane == SAVE && blinks )
            part( room( paneBox().x0 + 48, paneBox().y0 + 253, 225, 19 ) );
        if ( _pane == NAME && blinks )
            part( room( 169 + 25, 122 + 134, 251, 20 ) );
    }

    /* ---- what is done ---- */
    void Desk::say( const char * const text )
    {
        Tale t;
        t.say( false, "%s", text );
        _asked = false;
        _msgPressed = NONE;
        if ( _message.open( *_agg, t, Message::ELSEWHERE ) )
            part( _message.box() );
    }
    void Desk::ask( const char * const text, const Wish then )
    {
        Tale t;
        t.say( true, "%s", text );
        _then = then;
        _msgPressed = NONE;
        _asked = _message.open( *_agg, t, Message::ELSEWHERE );
        part( _message.box() );
    }
    Desk::Wish Desk::act( const int item )
    {
        const auto go = [this]( const Pane p ) {
            if ( !to( p ) )
                say( lastError );
            return NOTHING;
        };
        if ( item == NONE )
            return NOTHING;
        if ( item == CANCEL ) {
            switch ( _pane ) {
            case MAIN:
                return QUIT;
            case NEW_GAME:
            case LOAD:
            case SCORES:
            case CREDITS:
                return go( MAIN );
            case LORD:
            case SEATS:
            case SETUP:
                setup.humans = 1;
                return go( NEW_GAME );
            case MAPS:
                return go( SETUP );
            case BRIEF:
                return BEGIN;
            case ENDING: {
                char text[160];
                snprintf( text, sizeof text, "Your campaign has been saved as %s.  Would you like to start the next scenario?", name );
                ask( text, NOTHING );
                return NOTHING;
            }
            case KING:
                if ( scores.place( true, days ) < Scores::LINES ) {
                    snprintf( name, sizeof name, "%s", LORDS[setup.lord % 4] );
                    return go( NAME );
                }
                return CLOSED;
            case TRIUMPH:
                if ( scores.place( false, Scores::points( days ) * percent / 100 ) < Scores::LINES ) {
                    snprintf( name, sizeof name, "Player" );
                    return go( NAME );
                }
                return CLOSED;
            default:
                return CLOSED;
            }
        }
        switch ( _pane ) {
        case MAIN:
            if ( item == FIRST + 2 )
                campaigns = false;
            return go( item == FIRST ? NEW_GAME : item == FIRST + 1 ? LOAD : item == FIRST + 2 ? SCORES : CREDITS );
        case NEW_GAME:
            if ( item == FIRST + 1 )
                return go( LORD );
            else {
                setup.humans = 1;
                return go( item == FIRST ? SETUP : SEATS );
            }
            break;
        case LORD:
            setup.campaign( item - FIRST, 1, 1 );
            return go( BRIEF );
        case MISSION:
            ask( "Are you sure you want to restart? (Your current game will be lost)", BEGIN );
            break;
        case SEATS:
            setup.humans = static_cast<uint8_t>( 2 + item - FIRST );
            return go( SETUP );
        case SETUP:
            if ( item == OKAY )
                return map < mapCount ? BEGIN : NOTHING;
            if ( item == SCENARIO )
                return go( MAPS );
            if ( item >= HARD && item < HARD + 4 )
                setup.difficulty = static_cast<uint8_t>( item - HARD );
            else if ( item >= FOES && item < FOES + 3 ) {
                const int i = item - FOES, ai = i - setup.humans + 1;
                if ( ai < 0 )
                    setup.other[i] = static_cast<uint8_t>( ( setup.other[i] + 1 ) % 4 );
                else if ( ai < _seats - setup.humans )
                    setup.level[ai] = static_cast<uint8_t>( ( setup.level[ai] + 1 ) % Setup::LEVELS );
            }
            else if ( item == COLOUR )
                setup.colour = static_cast<uint8_t>( ( setup.colour + 1 ) % PLAYERS );
            else if ( item == HILL )
                setup.hill = !setup.hill;
            part( paneBox() );
            break;
        case MAPS:
        case LOAD:
        case SAVE: {
            const int was = _chosen;
            if ( item == UP || item == DOWN )
                _first = std::clamp( _first + ( item == UP ? -1 : 1 ), 0, std::max( count() - LINES, 0 ) );
            else if ( item >= ROWS && item < ROWS + LINES )
                pick( _first + item - ROWS );
            if ( item == OKAY || ( item >= ROWS && was == _chosen ) ) {
                if ( _pane == MAPS && _chosen >= 0 ) {
                    map = mapOf( _chosen );
                    for ( uint8_t & l : setup.level ) /* those the last map had no room for */
                        l = l ? l : static_cast<uint8_t>( Setup::AVERAGE );
                    return go( SETUP );
                }
                if ( _pane == LOAD && _chosen >= 0 )
                    return LOADS;
                if ( _pane == SAVE && *name )
                    return SAVES;
            }
            part( paneBox() );
            break;
        }
        case SCORES:
            campaigns = !campaigns;
            all();
            break;
        case SYSTEM:
            if ( item == FIRST )
                ask( "Are you sure you want to restart? (Your current game will be lost)", NEW );
            else if ( item == FIRST + 1 )
                ask( "Are you sure you want to load a new game?  (Your current game will be lost)", OLD );
            else if ( item == FIRST + 2 )
                return go( SAVE );
            else if ( item == FIRST + 3 )
                ask( "Are you sure you want to quit? (Your current game will be lost)", QUIT );
            else if ( item == FIRST + 4 )
                return go( setup.mission ? MISSION : INFO );
            else {
                switch ( item - SWITCHES ) {
                case 0:
                    taste.music = static_cast<uint8_t>( ( taste.music + 1 ) % 11 );
                    break;
                case 1:
                    taste.effects = static_cast<uint8_t>( ( taste.effects + 1 ) % 11 );
                    break;
                case 2:
                    taste.speed = static_cast<uint8_t>( ( taste.speed + 1 ) % 5 );
                    break;
                case 3:
                    taste.saves = !taste.saves;
                    break;
                case 4:
                    taste.path = !taste.path;
                    break;
                default:
                    taste.sees = !taste.sees;
                    break;
                }
                part( paneBox() );
                return TASTE;
            }
            break;
        case NAME:
            return *name ? TOLD : NOTHING;
        default:
            break;
        }
        return NOTHING;
    }
    Desk::Wish Desk::key( const uint8_t k )
    {
        if ( !_agg || _held )
            return NOTHING;
        if ( _message.isOpen() ) {
            const bool yes = k == Papers::ENTER || k == 'Y' || k == ' ', no = k == Papers::ESC || k == 'N';
            if ( !yes && !no )
                return NOTHING;
            const Box b = _message.box();
            _message.close();
            part( b );
            if ( _asked && _pane == ENDING ) {
                _asked = false;
                if ( !to( yes ? BRIEF : MAIN ) )
                    say( lastError );
                return NOTHING;
            }
            return _asked && yes ? _then : NOTHING;
        }
        const bool writes = _pane == SAVE || _pane == NAME;
        const size_t most = _pane == SAVE ? SaveCard::NAME - 1 : sizeof Scores::Line::who - 1;
        if ( size_t n = strlen( name ); writes && ( k == Papers::BACK || k == ' ' || isalnum( k ) ) ) {
            if ( _fresh ) /* the first letter takes the place of the name offered */
                name[n = 0] = 0;
            _fresh = false;
            const char letter = static_cast<char>( _pane == NAME && n && name[n - 1] != ' ' ? tolower( k ) : k );
            if ( k == Papers::BACK && n )
                name[n - 1] = 0;
            else if ( k != Papers::BACK && n < most && !( k == ' ' && !n ) ) {
                name[n] = letter;
                name[n + 1] = 0;
            }
            if ( _pane == SAVE )
                _chosen = -1;
            part( paneBox() );
            return NOTHING;
        }
        if ( _pane == MAPS || _pane == LOAD || _pane == SAVE )
            if ( const int d = k == Papers::UP ? -1 : k == Papers::DOWN ? 1 : k == Papers::EARLIER ? -LINES : k == Papers::LATER ? LINES : 0 ) {
                pick( _chosen + d );
                part( paneBox() );
                return NOTHING;
            }
        Spot s[SPOTS];
        for ( int i = 0, n = spots( s ); i < n; ++i )
            if ( s[i].key == k || ( k == Papers::ESC && s[i].item == CANCEL ) || ( k == Papers::ENTER && s[i].item == CANCEL && ( _pane == INFO || _pane == BRIEF || _pane == MISSION || _pane >= TRIUMPH || _pane == CREDITS ) ) )
                return act( s[i].item );
        return NOTHING;
    }
    Desk::Wish Desk::mouse( const int x, const int y, const bool click, const bool held, const bool wants, const bool wanted )
    {
        if ( !_agg )
            return NOTHING;
        if ( _held ) { /* as long as the right button is down */
            if ( !wanted ) {
                _held = false;
                const Box b = _message.box();
                _message.close();
                part( b );
            }
            return NOTHING;
        }
        if ( _message.isOpen() ) {
            const int under = _message.buttonAt( x, y );
            if ( click )
                _msgPressed = under;
            if ( const int looks = held && under == _msgPressed ? under : -1; looks != _message.pressed ) {
                _message.pressed = looks;
                part( _message.box() );
            }
            if ( held || _msgPressed < 0 )
                return NOTHING;
            const int was = _msgPressed;
            _msgPressed = NONE;
            return was != under ? NOTHING : key( static_cast<uint8_t>( was ? Papers::ESC : Papers::ENTER ) );
        }
        const int under = at( x, y );
        if ( wants && _pane == SYSTEM ) {
            static const char * const HELP[] = { "Start a single or multi-player game.", "Load a previously saved game.", "Save the current game.", "Quit Heroes of Might and Magic and return to the start screen.",
                                                 "View information on the scenario you are currently playing.", "Toggle ambient music on/off", "Toggle foreground sounds on/off", "Change the speed at which Heroes move on the main screen.",
                                                 "Toggle 'Autosave' on/off.  'Autosave' saves your game automatically at the end of each turn to a special file, called 'AUTOSAVE'.",
                                                 "Toggle 'Show Path' on/off.  If 'Show Path' is on, your first click on a map location will show the path to get there, your second will start you moving.  If it is off, your first click will start you moving.",
                                                 "Toggle 'Show Enemy Moves' on/off.  If on, all enemies moving within your visible area will be shown.  If off, no computer movement will be shown.", "Exit this menu without doing anything." };
            const int i = under == CANCEL ? 11 : under >= SWITCHES ? 5 + under - SWITCHES : under >= FIRST && under < FIRST + 5 ? under - FIRST : -1;
            Tale t;
            if ( i >= 0 ) {
                t.say( false, "%s", HELP[i] );
                t.held = true;
                _held = _message.open( *_agg, t, Message::ELSEWHERE );
                part( _message.box() );
            }
            return NOTHING;
        }
        const auto spot = [this]( const int item ) {
            if ( item != NONE )
                part( boxOf( item ) );
        };
        if ( click ) {
            _pressed = under;
            if ( under >= SWITCHES || ( under >= HARD && under < UP ) || ( under >= ROWS && under < SWITCHES ) ) { /* these have no pressed look: at once */
                _pressed = NONE;
                return act( under );
            }
            spot( under );
        }
        else if ( _pressed != NONE && !held ) {
            const int was = _pressed;
            _pressed = NONE;
            spot( was );
            if ( was == under )
                return act( was );
        }
        else if ( _pressed != NONE && _pressed != under ) { /* moved away: it is let go */
            const int was = _pressed;
            _pressed = NONE;
            spot( was );
        }
        return NOTHING;
    }
}
