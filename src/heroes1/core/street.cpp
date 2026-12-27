/*
 * pico-heroes - see h1.h: a town: its street, the castle where it is built and heroes are hired, the well, the tavern, the thieves'
 * and the mages' guild, its garrison and the hero at the gate.
 *
 * The places, the words and what each window shows are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found
 * and wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace h1
{
    namespace
    {
        constexpr int BIG = 12, SMALL = 9; /* from the upper edge of a line to its foot */
        constexpr int STREET_H = 256, PAGE_H = 262, STRIP_Y = 248, ROWS[2] = { 262, 361 }, SLOT_X = 112, SLOT_STEP = 88, CELL_W = 82, CELL_H = 93, FACE_X = 5, FACE_W = 101, BAR_Y = 460;
        constexpr int FUNDS_X = 552, WINDOW_X = 177, WINDOW_W = 286, TROOP_X = 119, TROOP_Y = 20, STRIP_H = 45, TOP = 78, FOOT = 48;
        constexpr Box THE_EXIT = { FUNDS_X + 1, 428, FUNDS_X + 81, 453 };
        constexpr int PLAN_Y = 17, HEROES_Y = 16, TAVERN_Y = 77, BOOK_Y = 108, PIC_W = 137, PIC_H = 61;
        constexpr int CELL_AT_X[4] = { 10, 171, 332, 493 }, CELL_AT_Y[3] = { 0, 79, 158 };
        constexpr int BEAT = 158, LEVELS = 64, THE_BOOK = 37;
        enum { CASTLE_CELLS = 12 };
        constexpr uint8_t CELL[CASTLE_CELLS] = { GUILD, THIEVES, TAVERN, DOCK, WELL, DWELLING, DWELLING + 1, DWELLING + 2, DWELLING + 3, DWELLING + 4, DWELLING + 5, BUILDINGS }; /* column by column; the last: a hero */
        /* from the farthest to the nearest; the river of the plains first, a tent last of what the side has */
        constexpr uint8_t ORDER[] = { BUILDINGS, WALLS, DWELLING + 4, DWELLING + 3, DWELLING + 2, DWELLING + 5, DWELLING + 1, DWELLING, NO_BUILDING, WELL, THIEVES, TAVERN, DOCK, GUILD };
        constexpr uint8_t FLOOR_FRAMES[FLOORS][FLOORS + 1] = { { 0, 1 }, { 0, 2, 3 }, { 0, 2, 4, 5 }, { 0, 2, 4, 6, 7 } };

        Box room( const int x, const int y, const int w, const int h )
        {
            return { x, y, x + w, y + h };
        }
        bool inside( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1;
        }
        bool meets( const Box & a, const Box & b )
        {
            return !a.cut( b ).empty();
        }
        Box both( const Box & a, const Box & b )
        {
            return a.empty() ? b : b.empty() ? a : Box{ std::min( a.x0, b.x0 ), std::min( a.y0, b.y0 ), std::max( a.x1, b.x1 ), std::max( a.y1, b.y1 ) };
        }
        void paste( const Canvas & c, const uint8_t * const px, const Box & b )
        {
            const Box on = b.cut( c.box );
            for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, px + ( y - b.y0 ) * ( b.x1 - b.x0 ) + on.x0 - b.x0, on.x1 - on.x0 );
        }
        void blacken( const Canvas & c, const Box & b )
        {
            const Box on = b.cut( c.box );
            for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                memset( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, 0, on.x1 - on.x0 );
        }
        void put( const Canvas & c, const Frame & f, const int x, const int y ) /* its corner exactly there */
        {
            h1::draw( c, f, x - f.x, y - f.y );
        }
        void upper( char * const to, const int size, const char * const s )
        {
            snprintf( to, size, "%s", s );
            if ( *to >= 'a' && *to <= 'z' )
                *to = static_cast<char>( *to - 'a' + 'A' );
        }
        /* in what order the points of a new building come: a square of 8 x 8, each once */
        int threshold( const int x, const int y )
        {
            static const uint8_t TWO[2][2] = { { 0, 2 }, { 3, 1 } };
            return 16 * TWO[y & 1][x & 1] + 4 * TWO[y >> 1 & 1][x >> 1 & 1] + TWO[y >> 2 & 1][x >> 2 & 1];
        }
        const char * const FILES[ANY_SIDE] = { "farm", "frst", "plns", "mtn" };
        const char * const STANDING[World::STANDINGS] = { "Number of Towns:", "Number of Castles:", "Number of Heroes:", "Gold in Treasury:", "Wood, Crystal & Ore:", "Gems, Sulfur & Mercury:", "Number Obelisks Found:", "Total Army Strength:" };
    }

    /* ---- opened and closed ---- */
    int Street::visitor() const
    {
        return _world->heroAt( town().x, town().y );
    }
    bool Street::open( const Agg & a, World & w, const Map & m, const int town_, Papers & papers, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        close();
        _agg = &a;
        _world = &w;
        _map = &m;
        _town = town_;
        _papers = &papers;
        _screen = screen;
        _band = band;
        _bandSize = bandSize;
        char name[16];
        snprintf( name, sizeof name, "townbkg%d.bmp", town().side );
        _ground = pictureLoad( a, name, W, STREET_H );
        if ( !_ground || !darkMake( a, _dark ) || !_font.load( a, "font.icn" ) || !_little.load( a, "smalfont.icn" ) || !_strip.load( a, "strip.icn" ) || !_bar.load( a, "bigbar.icn" ) || !_bodies.load( a, "monsters.icn" )
             || !_piles.load( a, "resource.icn" ) || !_swap.load( a, "swapbtn.icn" ) || !houses() ) {
            close();
            return false;
        }
        panel();
        hint( -1, -1 );
        all();
        return true;
    }
    void Street::close()
    {
        for ( Icn & i : _house )
            i.drop();
        for ( Icn * const i : { &_strip, &_bar, &_bodies, &_piles, &_swap, &_crest, &_face, &_parts, &_signs, &_sheet, &_body, &_buybuild, &_system, &_faces[0], &_faces[1], &_things, &_back } )
            i->drop();
        _font.drop();
        _little.drop();
        _message.close();
        _divide.close();
        _hire.close();
        bigFree( _ground );
        bigFree( _stone );
        _ground = _stone = nullptr;
        _agg = nullptr;
        _page = OUTSIDE;
        _window = NO_WINDOW;
        _hidden = NO_BUILDING;
        _held = _troopOpen = _heroHidden = _dismiss = _reads = false;
        _hot = _pressed = _row = _slot = NONE;
        _pending = 0;
        _beat = -1;
        _fresh = {};
        *_hint = 0;
    }
    /* the pictures of what stands here */
    bool Street::houses()
    {
        static const char * const OURS[DWELLING] = { "magegld.icn", "thievesg.icn", "tavern.icn", "dock.icn", "well.icn" };
        for ( int i = 0; i <= BUILDINGS; ++i ) {
            if ( _house[i].count() || ( i == RIVER ? town().side != BARBARIAN : i != WALLS && !burg().has( i ) ) )
                continue;
            char name[16];
            if ( i == RIVER )
                snprintf( name, sizeof name, "plns_e0.icn" );
            else if ( i < DWELLING )
                snprintf( name, sizeof name, "%s", OURS[i] );
            else if ( i == WALLS )
                snprintf( name, sizeof name, "%s%s.icn", FILES[town().side], town().castle ? "cast" : "tent" );
            else
                snprintf( name, sizeof name, "%s_d%d.icn", FILES[town().side], i - DWELLING );
            if ( !_house[i].load( *_agg, name ) )
                return false;
            _frame[i] = _house[i].count() > 1;
        }
        return true;
    }
    /* what is at the lower left: the crest of the hero or of the town, his face */
    void Street::panel()
    {
        char name[16];
        const int who = visitor();
        const Hero * const h = who >= 0 ? &_world->hero( who ) : nullptr;
        snprintf( name, sizeof name, "crst%04d.icn", std::max( _world->ownerOf( town() ), 0 ) * ANY_SIDE + CREST[h ? h->side : town().side] );
        _crest.load( *_agg, name );
        _face.drop();
        if ( h ) {
            snprintf( name, sizeof name, "port%04d.icn", h->id );
            _face.load( *_agg, name );
        }
    }

    /* ---- where all is ---- */
    bool Street::stands( const int house ) const
    {
        return house != _hidden && _house[house].count() > 0;
    }
    int Street::floors() const
    {
        return burg().floors - ( _hidden == GUILD );
    }
    Frame Street::floor( const int i ) const
    {
        const int n = floors();
        return n && i <= n && _house[GUILD].count() > 7 ? _house[GUILD].frame( FLOOR_FRAMES[n - 1][i] ) : Frame{};
    }
    Box Street::unionOf( const int house, const int first ) const
    {
        Box b;
        for ( int i = first; i < _house[house].count(); ++i )
            if ( const Frame f = _house[house].frame( i ); i < 1 || house == GUILD || f.w )
                b = both( b, room( f.x, f.y, f.w, f.h ) );
        return b.cut( { 0, 0, W, STREET_H } );
    }
    bool Street::hit( const int house, const int x, const int y ) const
    {
        const auto solid = [x, y]( const Frame & f ) { /* what is drawn hides whatever was there */
            if ( !f.w || !inside( room( f.x, f.y, f.w, f.h ), x, y ) )
                return false;
            uint8_t a = 0, b = 1;
            h1::draw( { &a, 1, room( x, y, 1, 1 ) }, f, 0, 0 );
            h1::draw( { &b, 1, room( x, y, 1, 1 ) }, f, 0, 0 );
            return a == b;
        };
        if ( y >= STREET_H || !stands( house ) )
            return false;
        if ( house != GUILD )
            return solid( _house[house].frame( 0 ) );
        for ( int i = 0; i <= FLOORS; ++i )
            if ( solid( floor( i ) ) )
                return true;
        return false;
    }
    Box Street::boxOf( const int i ) const
    {
        if ( i == YES || i == NO )
            return _message.isOpen() && i <= _message.buttonLast() ? _message.buttonBox( i ) : Box{};
        if ( i == EXIT_TROOP || i == DISMISS_TROOP )
            return _troopOpen ? _troop.buttonBox( TROOP_X, TROOP_Y, i - EXIT_TROOP ) : Box{};
        if ( i >= SHARE && i < SHARE + Divide::ITEMS )
            return _divide.boxOf( i - SHARE );
        if ( i >= HIRES && i < HIRES + Hire::BUTTONS )
            return _hire.isOpen() ? _hire.buttonBox( i - HIRES ) : Box{};
        if ( i >= CELLS && i < CELLS + CASTLE_CELLS )
            return room( CELL_AT_X[( i - CELLS ) / 3], CELL_AT_Y[( i - CELLS ) % 3], PIC_W, PIC_H + 14 );
        if ( i >= SCROLLS_ && i < SCROLLS_ + SCROLLS )
            return room( 170 + ( i - SCROLLS_ ) % 3 * 160, 156 - ( i - SCROLLS_ ) / 3 * 77, 140, 77 );
        if ( i >= SLOTS && i < SLOTS + 2 * STACKS )
            return i >= SLOTS + STACKS && visitor() < 0 ? Box{} : room( SLOT_X + ( i - SLOTS ) % STACKS * SLOT_STEP, ROWS[( i - SLOTS ) / STACKS], CELL_W, CELL_H );
        if ( i >= HOUSES && i < ITEMS )
            return stands( i - HOUSES ) ? unionOf( i - HOUSES, 0 ) : Box{};
        const int foot = TOP + _strips * STRIP_H;
        const bool bare = _held && !_message.isOpen(); /* only looked at, it has no buttons; a message over it may be held alone */
        switch ( i ) {
        case BUILD_IT:
            return _window == PLAN && !bare && _world->mayBuild( _town, _plan ) == World::MAY ? room( WINDOW_X + 23, PLAN_Y + foot, 96, 25 )
                   : _window == BOOK && _world->kingdom( _world->ownerOf( town() ) ).funds[GOLD] >= World::BOOK_COSTS ? room( WINDOW_X + 23, BOOK_Y + 216, 96, 25 )
                   : _window == SHIPYARD && _world->mayLaunch( _town ) == World::CAN_LAUNCH ? room( WINDOW_X + 23, BOOK_Y + 216, 96, 25 )
                                                                                                                     : Box{};
        case LEAVE_IT:
            return _window == PLAN && !bare ? room( WINDOW_X + 165, PLAN_Y + foot, 96, 25 ) : _window == BOOK ? room( WINDOW_X + 165, BOOK_Y + 216, 96, 25 )
                   : _window == SHIPYARD ? room( WINDOW_X + ( _world->mayLaunch( _town ) == World::CAN_LAUNCH ? 165 : 94 ), BOOK_Y + 216, 96, 25 ) : Box{}; /* alone it stands in the middle */
        case TAKE:
        case TAKE + 1:
            return _window == HEROES_ && !bare ? room( WINDOW_X + ( i == TAKE ? 26 : 149 ), HEROES_Y + 196, 111, 25 ) : Box{};
        case LOOK_AT:
        case LOOK_AT + 1:
            return _window == HEROES_ && !bare ? room( WINDOW_X + ( i == LOOK_AT ? 26 : 149 ), HEROES_Y + 74, 111, 122 ) : Box{};
        case LEAVE_THEM:
            return _window == HEROES_ && !bare ? room( WINDOW_X + 94, HEROES_Y + 261, 96, 25 ) : Box{};
        case LEAVE_TAVERN:
            return _window == TAVERN_ ? room( WINDOW_X + 94, TAVERN_Y + 261, 96, 25 ) : Box{};
        case EXIT_PAGE:
            return room( 550, 236, 80, 25 );
        case EXIT:
            return _page == OUTSIDE ? THE_EXIT : Box{}; /* first out of the house */
        case THE_HERO:
            return visitor() < 0 ? Box{} : room( FACE_X, ROWS[1], FACE_W, CELL_H );
        default:
            return {};
        }
    }
    int Street::at( const int x, const int y ) const
    {
        int from = EXIT, to = SLOTS + 2 * STACKS;
        if ( _message.isOpen() )
            from = YES, to = NO + 1;
        else if ( _divide.isOpen() )
            from = SHARE, to = SHARE + Divide::ITEMS;
        else if ( _hire.isOpen() )
            from = HIRES, to = HIRES + Hire::BUTTONS;
        else if ( _troopOpen )
            from = EXIT_TROOP, to = DISMISS_TROOP + 1;
        else if ( _window != NO_WINDOW )
            from = BUILD_IT, to = LEAVE_TAVERN + 1;
        else if ( _page != OUTSIDE ) {
            if ( inside( boxOf( EXIT_PAGE ), x, y ) )
                return EXIT_PAGE;
            from = _page == CASTLE_PAGE ? CELLS : _page == GUILD_PAGE ? SCROLLS_ : NONE;
            to = _page == CASTLE_PAGE ? CELLS + CASTLE_CELLS : _page == GUILD_PAGE ? SCROLLS_ + Burg::scrolls( burg().floors ) : NONE;
        }
        for ( int i = from; i < to; ++i )
            if ( inside( boxOf( i ), x, y ) )
                return i;
        if ( from == EXIT )
            for ( int i = std::size( ORDER ) - 1; i > 0; --i )
                if ( const int k = ORDER[i] == NO_BUILDING ? int( WALLS ) : ORDER[i]; k < BUILDINGS && hit( k, x, y ) )
                    return HOUSES + k;
        return NONE;
    }

    /* ---- the picture ---- */
    void Street::part( Box b, const int level )
    {
        b = b.cut( { 0, 0, W, H } );
        if ( b.empty() )
            return;
        const int w = b.x1 - b.x0, most = _bandSize / w;
        for ( int y = b.y0; y < b.y1; y += most ) {
            const Canvas c = { _band, w, { b.x0, y, b.x1, std::min( y + most, b.y1 ) } };
            draw( c );
            for ( int i = y; i < c.box.y1; ++i ) {
                uint8_t * const to = _screen + i * W;
                const uint8_t * const from = _band + ( i - y ) * w - b.x0;
                if ( level >= LEVELS )
                    memcpy( to + b.x0, from + b.x0, w );
                else {
                    uint8_t row[8];
                    for ( int k = 0; k < 8; ++k )
                        row[k] = threshold( k, i ) < level;
                    for ( int x = b.x0; x < b.x1; ++x )
                        if ( row[x & 7] )
                            to[x] = from[x];
                }
            }
        }
    }
    void Street::all()
    {
        if ( _papers->isOpen() ) /* they have kept what is under them */
            return _papers->all();
        _fresh = {};
        part( { 0, 0, W, H } );
    }
    void Street::draw( const Canvas & c ) const
    {
        if ( _page == OUTSIDE && c.box.y0 < STREET_H )
            drawStreet( { c.px, c.stride, c.box.cut( { 0, 0, W, STREET_H } ) } );
        if ( c.box.y1 > STRIP_Y )
            drawPanel( c );
        if ( _page != OUTSIDE && c.box.y0 < PAGE_H )
            drawPage( { c.px, c.stride, c.box.cut( { 0, 0, W, PAGE_H } ) } );
        if ( _window != NO_WINDOW && meets( windowBox(), c.box ) )
            drawWindow( c );
        if ( _troopOpen )
            _troop.draw( c, _sheet, _body, _font, TROOP_X, TROOP_Y, _troopTick, _hot == EXIT_TROOP ? Troop::EXIT : _hot == DISMISS_TROOP ? Troop::DISMISS : -1 );
        if ( _hire.isOpen() ) {
            _hire.shade( c );
            _hire.draw( c );
        }
        if ( _divide.isOpen() )
            _divide.draw( c, _dark, _font, _hot - SHARE );
        if ( _message.isOpen() )
            _message.draw( c );
    }
    void Street::drawStreet( const Canvas & c ) const
    {
        if ( c.box.empty() )
            return;
        paste( c, _ground + 6, { 0, 0, W, STREET_H } );
        for ( const uint8_t k : ORDER ) {
            const int i = k == NO_BUILDING ? int( WALLS ) : k;
            /* the castle is behind its village, a tent before it */
            if ( ( k == WALLS && !town().castle ) || ( k == NO_BUILDING && town().castle ) )
                continue;
            if ( i == GUILD ) {
                for ( int n = 0; n <= FLOORS; ++n )
                    if ( const Frame f = floor( n ); f.w )
                        h1::draw( c, f, 0, 0 );
                continue;
            }
            if ( !stands( i ) )
                continue;
            h1::draw( c, _house[i].frame( 0 ), 0, 0 );
            if ( _frame[i] )
                h1::draw( c, _house[i].frame( _frame[i] ), 0, 0 );
        }
    }
    void Street::drawPanel( const Canvas & c ) const
    {
        char s[32];
        blacken( c, { 0, STREET_H, W, H } );
        const int who = _heroHidden ? -1 : visitor();
        h1::draw( c, _crest.frame( 0 ), FACE_X, ROWS[0] );
        h1::draw( c, who >= 0 && _face.count() ? _face.frame( 0 ) : _strip.frame( 8 ), FACE_X, ROWS[1] );
        for ( int i = 0; i < 2 * STACKS; ++i ) {
            const int x = SLOT_X + i % STACKS * SLOT_STEP, y = ROWS[i / STACKS];
            const Stack k = i < STACKS || who >= 0 ? army( i / STACKS ).army[i % STACKS] : Stack{};
            const int side = BREED[k.kind].from;
            h1::draw( c, _strip.frame( k.many <= 0 ? 2 : side < ANY_SIDE ? 3 + CREST[side] : 7 ), x, y );
            if ( k.many > 0 )
                h1::draw( c, _bodies.frame( k.kind ), x + 6, y + 13 );
        }
        /* two of a kind beside each other, gold under them */
        static const uint8_t PLACE[GOLD] = { 0, 3, 4, 1, 2, 5 }; /* wood, mercury, ore, sulfur, crystal, gems */
        static const uint8_t DOWN[STUFFS] = { 11, 47, 95, 8, 45, 93, 132 }, NUMBER[3] = { 33, 76, 118 };
        const int32_t * const funds = _world->kingdom( std::max( _world->ownerOf( town() ), 0 ) ).funds;
        for ( int i = 0; i < STUFFS; ++i ) {
            const Frame f = _piles.frame( i );
            const int row = i < GOLD ? PLACE[i] / 2 : 0, x = FUNDS_X + 41 + ( i == GOLD ? 0 : PLACE[i] % 2 ? 21 : -21 );
            put( c, f, x - f.w / 2 + ( i == GOLD ), ROWS[0] + DOWN[i] );
            snprintf( s, sizeof s, "%d", static_cast<int>( funds[i] ) );
            _little.middle( c, x, ROWS[0] + ( i < GOLD ? NUMBER[row] : 155 ) + SMALL, s );
        }
        const Box exit = THE_EXIT;
        h1::draw( c, _swap.frame( _hot == EXIT ), exit.x0, exit.y0 );
        if ( _page != OUTSIDE )
            darken( c, exit, _dark );
        h1::draw( c, _strip.frame( 0 ), 0, STRIP_Y );
        for ( int i = 0; i < 2 * STACKS; ++i ) {
            const int x = SLOT_X + i % STACKS * SLOT_STEP, y = ROWS[i / STACKS];
            if ( _slot == i % STACKS && _row == i / STACKS )
                h1::draw( c, _strip.frame( 1 ), x, y );
            const Stack k = i < STACKS || who >= 0 ? army( i / STACKS ).army[i % STACKS] : Stack{};
            if ( k.many <= 0 )
                continue;
            snprintf( s, sizeof s, "%d", k.many );
            _little.text( c, x + 77 - _little.width( s ), y + 80 + SMALL, s );
        }
        _little.middle( c, W / 2, STRIP_Y + 1 + SMALL, _world->nameOf( town() ) );
        drawMirror( c, _bar.frame( 0 ), W / 2 - 1, BAR_Y );
        h1::draw( c, _bar.frame( 0 ), W / 2, BAR_Y );
        _font.middle( c, W / 2, BAR_Y + 4 + BIG, _hint );
    }
    void Street::drawBar( const Canvas & c, const char * const text ) const
    {
        drawMirror( c, _system.frame( 0 ), 278, 239 );
        h1::draw( c, _system.frame( 0 ), 279, 239 );
        _font.middle( c, 279, 240 + BIG, text );
        const Box b = boxOf( EXIT_PAGE );
        h1::draw( c, _swap.frame( _hot == EXIT_PAGE ), b.x0, b.y0 );
    }
    /* who is the first, the second...: a thieves' guild knows some of the rows, a seer all of them */
    void drawStandings( const Canvas & c, const World & w, const Font & font, const Icn & flags, const int rows )
    {
        static const char * const PLACES[PLAYERS] = { "First", "Second", "Third", "Fourth" };
        for ( int i = 0; i < PLAYERS; ++i )
            font.middle( c, 294 + i * 97, 3 + BIG, PLACES[i] );
        for ( int row = 0; row < World::STANDINGS; ++row ) {
            const int y = 30 + row * 26;
            font.text( c, 238 - font.width( STANDING[row] ), y + BIG, STANDING[row] );
            if ( row >= rows )
                continue;
            static const uint8_t TIED[PLAYERS] = { 0, 3, 1, 2 }; /* who are equal stand together: blue, yellow, green, red */
            bool told[PLAYERS] = {};
            for ( int place = 0; place < PLAYERS; ++place ) {
                int64_t best = -1;
                for ( int p = 0; p < PLAYERS; ++p )
                    if ( !told[p] && w.kingdom( p ).plays )
                        best = std::max( best, w.standing( p, row ) );
                int same = 0, who[PLAYERS];
                for ( const uint8_t p : TIED )
                    if ( best >= 0 && !told[p] && w.kingdom( p ).plays && w.standing( p, row ) == best ) {
                        who[same++] = p;
                        told[p] = true;
                    }
                for ( int k = 0; k < same; ++k )
                    put( c, flags.frame( who[k] * 2 + 1 ), 294 + place * 97 - ( 18 + ( same - 1 ) * 16 ) / 2 + k * 16, y );
            }
        }
    }
    void Street::drawPage( const Canvas & c ) const
    {
        if ( c.box.empty() )
            return;
        char s[80];
        const int side = town().side;
        paste( c, _stone + 6, { 0, 0, W, PAGE_H } );
        const auto picture = [&]( const int frame, const char * const name, const int x, const int y ) {
            h1::draw( c, _parts.frame( frame ), x, y );
            h1::draw( c, _parts.frame( 0 ), x, y + PIC_H );
            _little.middle( c, x + PIC_W / 2, y + PIC_H + 2 + SMALL, name );
        };
        if ( _page == CASTLE_PAGE ) {
            for ( int i = 0; i < CASTLE_CELLS; ++i ) {
                const Box b = boxOf( CELLS + i );
                int sign = 0;
                if ( CELL[i] == RECRUIT ) {
                    picture( 6, "Recruit Hero", b.x0, b.y0 );
                    const World::Hiring h = _world->mayHire( _town );
                    sign = h == World::NO_GOLD ? 13 : h == World::CAN_HIRE ? 0 : 12;
                }
                else {
                    const Plan & p = planOf( side, CELL[i] );
                    picture( p.picture, p.name, b.x0, b.y0 );
                    const World::May m = _world->mayBuild( _town, CELL[i] );
                    sign = m == World::IS_BUILT ? 11 : m == World::POOR ? 13 : m == World::MAY ? 0 : 12;
                }
                if ( sign )
                    put( c, _signs.frame( sign ), b.x0 + 128 - 12, b.y0 + 42 );
            }
            drawBar( c, _hint );
        }
        else if ( _page == WELL_PAGE ) {
            for ( int i = 0; i < TIERS; ++i ) {
                const Plan & p = planOf( side, DWELLING + i );
                const int right = i / 3, y = CELL_AT_Y[i % 3] + 2, kind = breedOf( side, i );
                picture( p.picture, p.name, right ? 493 : 10, y );
                if ( right )
                    drawMirror( c, _bodies.frame( kind ), 420 + 69, y + 3 );
                else
                    h1::draw( c, _bodies.frame( kind ), 150, y + 3 );
                const int x = right ? 328 : 223, middle = x + 44;
                h1::draw( c, _signs.frame( 2 ), x, y + 3 );
                upper( s, sizeof s, BREED[kind].name );
                _little.middle( c, middle, y + 4 + SMALL, s );
                const bool is = burg().has( DWELLING + i );
                const auto line = [&]( const int n, const char * const text ) { _little.middle( c, middle, y + 19 + n * 13 + SMALL, text ); };
                line( 0, "Available:" );
                snprintf( s, sizeof s, "%d", burg().many[i] );
                line( 1, is ? s : "NONE" );
                line( 2, "Growth Rate:" );
                snprintf( s, sizeof s, "%d/week", _world->growthOf( _town, i ) );
                line( 3, is ? s : "N/A" );
            }
            drawBar( c, "Town Population Information and Statistics" );
        }
        else if ( _page == THIEVES_PAGE ) {
            const int owner = _world->ownerOf( town() );
            int guilds = 0;
            for ( int i = 0; i < _map->towns; ++i )
                guilds += _world->ownerOf( _map->town[i] ) == owner && _world->burg( i ).has( THIEVES );
            static const uint8_t KNOWN_ROWS[5] = { 0, 3, 5, 7, World::STANDINGS };
            drawStandings( c, *_world, _font, _things, KNOWN_ROWS[std::min( guilds, 4 )] );
            drawBar( c, "Thieves' Guild: Player Rankings" );
        }
        else if ( _page == GUILD_PAGE ) {
            for ( int n = 0; n <= FLOORS; ++n )
                if ( const Frame f = floor( n ); f.w )
                    h1::draw( c, f, -250, 40 );
            const int open = Burg::scrolls( burg().floors );
            for ( int i = 0; i < SCROLLS; ++i ) {
                const Box b = boxOf( SCROLLS_ + i );
                if ( i >= open ) {
                    put( c, _signs.frame( 1 ), b.x0 + 41, b.y0 + 10 );
                    continue;
                }
                const Charm & k = SPELL[burg().scroll[i]];
                put( c, _signs.frame( 0 ), b.x0, b.y0 );
                const Frame f = _things.frame( k.icon );
                put( c, f, b.x0 + 52 + ( 40 - f.w ) / 2, b.y0 + 10 + ( 40 - f.h ) / 2 );
                _little.middle( c, b.x0 + 70, b.y0 + 50 + SMALL, k.name );
            }
            drawBar( c, _reads ? "The above spells have been added to your book." : "The above spells are available here." );
        }
    }

    /* ---- the windows in the middle: one paper, four things on it ---- */
    Box Street::windowBox() const
    {
        const int y = _window == PLAN ? PLAN_Y : _window == BOOK || _window == SHIPYARD ? BOOK_Y : _window == HEROES_ ? HEROES_Y : TAVERN_Y;
        return _window == NO_WINDOW ? Box{} : room( WINDOW_X - 8, y, WINDOW_W + 20, TOP + _strips * STRIP_H + FOOT + 16 );
    }
    void Street::drawWindow( const Canvas & c ) const
    {
        const int top = windowBox().y0, middle = WINDOW_X + WINDOW_W / 2;
        char s[32];
        Message::sheet( c, _buybuild, _dark, WINDOW_X - 8, top + 1, _strips );
        const auto button = [&]( const int item, const Icn & from, const int up ) {
            if ( const Box b = boxOf( item ); !b.empty() )
                put( c, from.frame( up + ( _hot == item ) ), b.x0, b.y0 );
        };
        if ( _window == PLAN )
            drawPlan( c );
        else if ( _window == BOOK ) {
            _font.middle( c, middle, top + 53 + BIG, "Buy Spellbook:" );
            h1::draw( c, _things.frame( THE_BOOK ), WINDOW_X + 111, top + 74 );
            _font.middle( c, middle, top + 151 + BIG, "Resource cost:" );
            h1::draw( c, _piles.frame( GOLD ), WINDOW_X + 103, top + 177 );
            _little.middle( c, middle, top + 202 + SMALL, "500" );
        }
        else if ( _window == SHIPYARD ) {
            constexpr int SHOWN = 26; /* of the ship's pictures */
            _font.middle( c, middle, top + 53 + BIG, "Build a new ship:" );
            h1::draw( c, _faces[0].frame( SHOWN ), WINDOW_X + 125, top + 136 );
            _font.middle( c, middle, top + 151 + BIG, "Resource cost:" );
            h1::draw( c, _piles.frame( GOLD ), WINDOW_X + 82, top + 177 );
            h1::draw( c, _piles.frame( WOOD ), WINDOW_X + 164, top + 170 );
            snprintf( s, sizeof s, "%d", World::SHIP_GOLD );
            _little.middle( c, WINDOW_X + 122, top + 202 + SMALL, s );
            snprintf( s, sizeof s, "%d", World::SHIP_WOOD );
            _little.middle( c, WINDOW_X + 184, top + 202 + SMALL, s );
        }
        else if ( _window == HEROES_ ) {
            const int owner = _world->ownerOf( town() );
            _font.middle( c, middle, top + 53 + BIG, "Recruit Hero" );
            for ( int i = 0; i < 2; ++i ) {
                const int x = WINDOW_X + ( i ? 149 : 26 );
                h1::draw( c, _signs.frame( 18 ), x, top + 74 );
                h1::draw( c, _faces[i].frame( 0 ), x + 5, top + 80 );
                _little.middle( c, x + 55, top + 182 + SMALL, SIDE_NAMES[_world->offer( owner, i ).side] );
                button( TAKE + i, _signs, 20 );
            }
            h1::draw( c, _piles.frame( GOLD ), WINDOW_X + 103, top + 223 );
            snprintf( s, sizeof s, "%d", World::HERO_COSTS );
            _little.middle( c, middle, top + 248 + SMALL, s );
            button( LEAVE_THEM, _system, 3 );
        }
        else {
            _font.middle( c, middle, top + 53 + BIG, "Tavern" );
            h1::draw( c, _things.frame( 0 ), WINDOW_X + 49, top + 73 );
            h1::draw( c, _things.frame( 1 + _tavernTick % 8 ), WINDOW_X + 49, top + 73 );
            _font.block( &c, middle, top + 204 + BIG, 240, 16, "The tavern increases the morale of all garrisoned troops." );
            button( LEAVE_TAVERN, _system, 1 );
        }
        if ( _window == PLAN || _window == BOOK || _window == SHIPYARD ) {
            if ( _window == PLAN && ( !_held || _message.isOpen() ) && boxOf( BUILD_IT ).empty() ) { /* not now */
                const Box b = room( WINDOW_X + 23, PLAN_Y + TOP + _strips * STRIP_H, 96, 25 );
                put( c, _system.frame( 9 ), b.x0, b.y0 );
                darken( c, b, _dark );
            }
            button( BUILD_IT, _system, 9 );
            button( LEAVE_IT, _system, 11 );
        }
    }
    namespace
    {
        void planText( const int side, const int building, char * const to, const int size )
        {
            const Plan & p = planOf( side, building );
            int n = snprintf( to, size, "%s", p.about );
            if ( p.needs )
                n += snprintf( to + n, size - n, "\n\nRequires:" );
            for ( int i = 0; i < BUILDINGS; ++i )
                if ( p.needs >> i & 1 )
                    n += snprintf( to + n, size - n, "\n%s", planOf( side, i ).name );
        }
    }
    void Street::drawPlan( const Canvas & c ) const
    {
        const Plan & p = planOf( town().side, _plan );
        const int x = WINDOW_X, y = PLAN_Y;
        char s[320];
        _font.middle( c, x + 143, y + 53 + BIG, "Build improvement:" );
        h1::draw( c, _parts.frame( p.picture ), x + 73, y + 74 );
        h1::draw( c, _parts.frame( 0 ), x + 73, y + 135 );
        if ( _plan == GUILD )
            snprintf( s, sizeof s, "Mage Guild, Level %d", std::min( burg().floors + 1, FLOORS ) );
        else
            snprintf( s, sizeof s, "%s", p.name );
        _little.middle( c, x + 73 + PIC_W / 2, y + 137 + SMALL, s );
        planText( town().side, _plan, s, sizeof s );
        const int costs = y + 180 + 16 * _font.block( &c, x + 143, y + 152 + BIG, 238, 16, s ); /* they stand under the text, however high the window is */
        int32_t cost[STUFFS];
        _world->costOf( _town, _plan, cost );
        int kinds[STUFFS], n = 0;
        for ( int k = 0; k < STUFFS; ++k )
            if ( cost[k] )
                kinds[n++] = k;
        const auto line = [&]( const int from, const int to, const int top ) { /* the gaps between them are all alike */
            int sum = 0;
            for ( int i = from; i < to; ++i )
                sum += _piles.frame( kinds[i] ).x + _piles.frame( kinds[i] ).w;
            const int gap = ( 260 - sum ) / ( to - from + 1 );
            for ( int i = from, at = x + 11 + gap; i < to; ++i ) {
                const Frame f = _piles.frame( kinds[i] );
                h1::draw( c, f, at, top );
                char number[12];
                snprintf( number, sizeof number, "%d", static_cast<int>( cost[kinds[i]] ) );
                _little.middle( c, at + ( f.x + f.w ) / 2, top + 32 + SMALL, number );
                at += f.x + f.w + gap;
            }
        };
        if ( n > 4 ) {
            line( 0, n / 2, costs );
            line( n / 2, n, costs + 44 );
        }
        else if ( n )
            line( 0, n, costs );
    }

    /* ---- opened and closed, layer by layer ---- */
    void Street::page( const Page p )
    {
        for ( Icn * const i : { &_parts, &_signs, &_system, &_things } )
            i->drop();
        bigFree( _stone );
        _stone = nullptr;
        _page = OUTSIDE;
        if ( p != OUTSIDE && _parts.load( *_agg, "building.icn" ) && _signs.load( *_agg, "townwind.icn" ) && _system.load( *_agg, "system.icn" )
             && ( p == CASTLE_PAGE || p == WELL_PAGE || _things.load( *_agg, p == GUILD_PAGE ? "spells.icn" : "flag32.icn" ) ) )
            _stone = pictureLoad( *_agg, "stonebak.bmp", W, PAGE_H );
        if ( _stone )
            _page = p;
        part( { 0, 0, W, PAGE_H } );
        part( THE_EXIT );
    }
    bool Street::window( const Window w )
    {
        /* a page has loaded some of it already; with the river or the tent there may be none */
        bool ok = _buybuild.load( *_agg, "buybuild.icn" ) && _system.load( *_agg, "system.icn" );
        if ( ok && w == PLAN )
            ok = _parts.load( *_agg, "building.icn" );
        else if ( ok && w == HEROES_ ) {
            ok = _signs.load( *_agg, "townwind.icn" );
            for ( int i = 0; i < 2 && ok; ++i ) {
                char name[16];
                snprintf( name, sizeof name, "port%04d.icn", _world->offer( _world->ownerOf( town() ), i ).id );
                ok = _faces[i].load( *_agg, name );
            }
        }
        else if ( ok && w == SHIPYARD )
            ok = _faces[0].load( *_agg, "boat32.icn" );
        else if ( ok )
            ok = _things.load( *_agg, w == BOOK ? "artifact.icn" : "tavwin.icn" );
        if ( !ok )
            return false;
        if ( w != PLAN )
            _strips = w == BOOK || w == SHIPYARD ? 3 : 4;
        _window = w;
        part( windowBox() );
        return true;
    }
    void Street::windowClose()
    {
        const Box b = windowBox();
        for ( Icn * const i : { &_buybuild, &_faces[0], &_faces[1] } )
            i->drop();
        if ( _page == OUTSIDE )
            for ( Icn * const i : { &_parts, &_signs, &_system, &_things } )
                i->drop();
        _window = NO_WINDOW;
        _held = false;
        part( b );
    }
    void Street::plan( const int building, const bool held )
    {
        char s[320];
        int32_t cost[STUFFS];
        _plan = static_cast<uint8_t>( building );
        planText( town().side, building, s, sizeof s );
        _world->costOf( _town, building, cost );
        const int kinds = static_cast<int>( std::count_if( cost, cost + STUFFS, []( const int32_t n ) { return n > 0; } ) );
        const int height = 151 + 16 * ( _font.block( nullptr, 0, 0, 238, 16, s ) + 1 ) + ( kinds > 4 ? 88 : 44 ) + 39;
        _strips = static_cast<uint8_t>( std::clamp( ( height - 53 ) / STRIP_H, 3, 7 ) );
        _held = held;
        if ( !window( PLAN ) )
            _held = false;
    }
    void Street::tell( const Tale & t, const bool dismiss )
    {
        if ( !_message.open( *_agg, t, Message::ELSEWHERE ) )
            return;
        _dismiss = dismiss;
        _held = t.held;
        part( _message.box() );
    }
    /* what is there anew comes point by point */
    void Street::appear( const Box & b, const uint32_t wait, const uint32_t takes )
    {
        _fresh = b;
        _freshAt = _now + wait;
        _freshTakes = takes;
    }

    /* ---- what is done ---- */
    void Street::enter( const int house )
    {
        Tale t;
        const int who = visitor();
        switch ( house ) {
        case WALLS:
            if ( town().castle )
                page( CASTLE_PAGE );
            else
                plan( WALLS, false );
            break;
        case WELL:
            page( WELL_PAGE );
            break;
        case THIEVES:
            page( THIEVES_PAGE );
            break;
        case TAVERN:
            window( TAVERN_ );
            break;
        case DOCK:
            if ( _world->mayLaunch( _town ) != World::NO_PLACE )
                window( SHIPYARD );
            else {
                t.say( false, "Cannot build another boat." );
                tell( t );
            }
            break;
        case GUILD:
            if ( who >= 0 && !_world->hero( who ).book ) {
                if ( _world->hero( who ).relics < BAG )
                    window( BOOK );
                else {
                    t.say( false, "You must purchase a spell book to use the mage guild, but you currently have no room for a spell book.  Try giving one of your artifacts to another hero." );
                    tell( t );
                }
                break;
            }
            _reads = who >= 0;
            if ( _reads )
                _world->teach( who, _town );
            page( GUILD_PAGE );
            break;
        default: {
            _tier = static_cast<uint8_t>( house - DWELLING );
            const int kind = breedOf( town().side, _tier );
            if ( !burg().guard.room( kind ) ) {
                t.say( false, "There is no room in the garrison for this army." );
                tell( t );
                break;
            }
            quick( house );
        }
        }
    }
    /* what lives there: to hire them, or as long as the button is held only to look */
    void Street::quick( const int house )
    {
        const int kind = breedOf( town().side, house - DWELLING );
        int32_t cost[STUFFS] = {};
        cost[GOLD] = TRADE[kind].gold;
        if ( TRADE[kind].rare )
            cost[TRADE[kind].rare - 1] = 1;
        if ( _hire.open( *_agg, kind, burg().many[house - DWELLING], cost, _world->mostToHire( _town, house - DWELLING ), _held ) )
            part( Hire::box() );
        else
            _held = false;
    }
    void Street::troop( const int row, const int i, const bool held )
    {
        const Hero & h = army( row );
        const Stack & s = h.army[i];
        const Breed & b = BREED[s.kind];
        const int more = burg().has( TAVERN );
        _troop = {};
        _troop.kind = s.kind;
        _troop.many = s.many;
        _troop.attack = b.attack + ( row ? h.skillOf( 0 ) : 0 );
        _troop.defense = b.defense + ( row ? h.skillOf( 1 ) : 0 );
        _troop.shots = b.shots;
        _troop.morale = b.can & DEAD ? 0 : std::clamp( ( row ? h.morale() + h.mixed() : 0 ) + more, -3, 3 );
        _troop.luck = row ? h.luck() : 0;
        _troop.own = true;
        _troop.held = held;
        _troop.dismiss = !held && ( !row || h.stacks() > 1 );
        _troopRow = row;
        _troopSlot = i;
        if ( !Troop::load( *_agg, s.kind, _sheet, _body ) )
            return;
        _troopOpen = true;
        _held = held;
        part( room( TROOP_X, TROOP_Y, Troop::W, Troop::H ) );
    }
    void Street::slot( const int row, const int i, const bool right, const bool shift )
    {
        Hero & h = army( row );
        if ( right ) {
            if ( h.army[i].many > 0 )
                troop( row, i, true );
            return;
        }
        const int from = _row, picked = _slot;
        _row = _slot = NONE;
        if ( picked < 0 ) {
            if ( h.army[i].many > 0 ) {
                _row = row;
                _slot = i;
            }
        }
        else if ( from == row && picked == i )
            troop( row, i, false );
        else {
            const Stack & s = army( from ).army[picked];
            const bool there = std::any_of( h.army, h.army + STACKS, [&s]( const Stack & k ) { return k.many > 0 && k.kind == s.kind; } );
            if ( shift && from != row && ( there || h.army[i].many <= 0 ) ) {
                if ( _divide.open( *_agg, s.kind, from ? "Hero's Army" : "Garrison", from ? "Garrison" : "Hero's Army", s.many - 1 ) ) {
                    _row = from;
                    _slot = picked;
                    _toRow = row;
                    _toSlot = i;
                    part( Divide::BOX );
                }
            }
            else
                army( from ).give( picked, h, i );
        }
        part( { 0, STREET_H, W, H } );
    }

    const char * Street::cellText( const int cell, char * const to, const int size ) const
    {
        if ( CELL[cell] == RECRUIT ) {
            const World::Hiring h = _world->mayHire( _town );
            if ( h == World::TOO_MANY )
                snprintf( to, size, "Cannot recruit - you already have %d Heroes.", OF_ONE );
            else
                snprintf( to, size, "%s", h == World::NO_GOLD ? "Cannot afford a Hero." : h == World::GATE_TAKEN ? "Cannot recruit - you already have a Hero in this town." : "Recruit a new Hero" );
            return to;
        }
        const char * const name = planOf( town().side, CELL[cell] ).name;
        const World::May m = _world->mayBuild( _town, CELL[cell] );
        if ( m == World::MAY && CELL[cell] == GUILD && burg().floors )
            snprintf( to, size, "Add another level to %s", name );
        else if ( m == World::IS_BUILT && CELL[cell] != GUILD )
            snprintf( to, size, "%s is already built", name );
        else
            snprintf( to, size, "%s %s", m == World::MAY ? "Build" : m == World::POOR ? "Cannot afford" : "Cannot build", name );
        return to;
    }
    /* the bar below, or the castle's own: what a click does */
    void Street::hint( const int x, const int y )
    {
        if ( _message.isOpen() || _troopOpen || _hire.isOpen() || _divide.isOpen() || _window != NO_WINDOW || ( _page != OUTSIDE && _page != CASTLE_PAGE ) )
            return;
        const int i = at( x, y );
        char s[sizeof _hint];
        const auto say = [&s]( const char * const fmt, const auto... what ) { snprintf( s, sizeof s, fmt, what... ); };
        say( "%s", "" );
        if ( _page == CASTLE_PAGE ) {
            if ( i >= CELLS )
                cellText( i - CELLS, s, sizeof s );
            else
                say( "%s", i == EXIT_PAGE ? "Exit Castle" : "Castle Options:  Town Improvements/Recruit Hero" );
        }
        else if ( i == EXIT )
            say( "%s", "Exit town" );
        else if ( i == THE_HERO )
            say( "%s", "View Hero" );
        else if ( i >= SLOTS && i < SLOTS + 2 * STACKS ) {
            const int row = ( i - SLOTS ) / STACKS, k = ( i - SLOTS ) % STACKS;
            const Hero & h = army( row );
            const Stack & to = h.army[k];
            if ( _slot < 0 )
                to.many > 0 ? say( "Select %s", BREED[to.kind].name ) : say( "%s", "Empty" );
            else {
                const Stack & from = army( _row ).army[_slot];
                const char * const name = BREED[from.kind].name;
                const bool last = _row == 1 && !row && army( 1 ).stacks() == 1;
                const bool same = row != _row ? std::any_of( h.army, h.army + STACKS, [&from]( const Stack & n ) { return n.many > 0 && n.kind == from.kind; } ) : to.many > 0 && to.kind == from.kind;
                if ( row == _row && k == _slot )
                    say( "View %s", name );
                else if ( same )
                    last ? say( "%s", "Cannot combine Hero's last army" ) : say( "Combine %s armies", name );
                else if ( to.many <= 0 )
                    last ? say( "%s", "Cannot move last army to garrison." ) : say( "Move %s", name );
                else
                    say( "Exchange %s with %s", name, BREED[to.kind].name );
            }
        }
        else if ( i >= HOUSES + DWELLING && i < HOUSES + WALLS )
            say( "Recruit %s", BREED[breedOf( town().side, i - HOUSES - DWELLING )].name );
        else if ( i >= HOUSES )
            say( "%s", i - HOUSES == WALLS ? town().castle ? "Castle" : "Tent" : i - HOUSES == DOCK ? "Dock" : planOf( town().side, i - HOUSES ).name );
        if ( !strcmp( s, _hint ) )
            return;
        memcpy( _hint, s, sizeof _hint );
        part( { 0, BAR_Y, W, H } );
        if ( _page == CASTLE_PAGE )
            part( { 10, 236, 550, PAGE_H } );
    }

    bool Street::act( const int i, const bool right, const bool shift )
    {
        if ( i >= SLOTS && i < SLOTS + 2 * STACKS )
            slot( ( i - SLOTS ) / STACKS, ( i - SLOTS ) % STACKS, right, shift );
        else if ( i >= HOUSES ) {
            const int house = i - HOUSES;
            if ( !right ) {
                if ( _slot >= 0 ) {
                    _row = _slot = NONE;
                    part( { 0, STREET_H, W, H } );
                }
                enter( house );
            }
            else if ( house >= DWELLING && house < WALLS ) {
                _held = true;
                quick( house );
            }
        }
        else if ( i >= CELLS && i < CELLS + CASTLE_CELLS ) {
            const int building = CELL[i - CELLS];
            if ( building == RECRUIT ) {
                _held = right;
                if ( !( right || _world->mayHire( _town ) == World::CAN_HIRE ) || !window( HEROES_ ) )
                    _held = false;
            }
            else if ( const World::May m = _world->mayBuild( _town, building ); right || m == World::MAY || m == World::POOR )
                plan( building, right );
        }
        else if ( i >= SCROLLS_ && i < SCROLLS_ + SCROLLS ) {
            Tale t;
            const int k = burg().scroll[i - SCROLLS_];
            t.say( false, "%s", SPELL[k].about );
            t.show( Tale::SPELL, k );
            t.held = right;
            tell( t );
        }
        else if ( i == THE_HERO || i == LOOK_AT || i == LOOK_AT + 1 ) {
            if ( i == THE_HERO ) {
                _row = _slot = NONE;
                _papers->open( *_agg, *_world, visitor(), _screen, _band, _bandSize );
                return true;
            }
            const Hero & h = _world->offer( _world->ownerOf( town() ), i - LOOK_AT );
            Tale t;
            t.say( false, "%s the %s\n\nLevel %d\n\nAttack Skill %d\nDefense Skill %d\nSpell Power %d\nKnowledge %d", HERO_NAMES[h.id], SIDE_NAMES[h.side], h.level, h.skillOf( 0 ), h.skillOf( 1 ), h.skillOf( 2 ), h.skillOf( 3 ) );
            t.held = right;
            tell( t );
        }
        else if ( !right && i >= SHARE && i < SHARE + Divide::ITEMS ) {
            const int k = i - SHARE;
            if ( k == Divide::MORE || k == Divide::LESS ) {
                if ( _divide.change( k ) )
                    part( Divide::FIELD );
            }
            else {
                if ( k == Divide::OKAY )
                    army( _row ).split( _slot, army( _toRow ), _toSlot, _divide.many );
                _divide.close();
                _row = _slot = NONE;
                part( both( Divide::BOX, { 0, STREET_H, W, H } ) );
            }
        }
        else if ( !right && i >= HIRES && i < HIRES + Hire::BUTTONS ) {
            if ( _hire.press( i - HIRES ) ) {
                _world->hire( _town, _tier, _hire.many );
                _hire.close();
                part( both( Hire::box(), { 0, STREET_H, W, H } ) );
            }
            else
                part( Hire::box() );
        }
        else if ( !right )
            switch ( i ) {
            case YES:
            case NO: {
                const bool gone = i == YES && _dismiss;
                const Box b = _message.box();
                _message.close();
                _dismiss = false;
                part( b );
                if ( gone ) {
                    army( _troopRow ).army[_troopSlot].many = 0;
                    act( EXIT_TROOP, false, false );
                    part( { 0, STREET_H, W, H } );
                }
                break;
            }
            case EXIT_TROOP:
                _troopOpen = false;
                _sheet.drop();
                _body.drop();
                part( room( TROOP_X, TROOP_Y, Troop::W, Troop::H ) );
                break;
            case DISMISS_TROOP: {
                Tale t;
                t.say( true, "Are you sure you want to dismiss this army?" );
                tell( t, true );
                break;
            }
            case BUILD_IT:
                if ( _window == BOOK ) {
                    const bool sold = visitor() >= 0 && _world->sellBook( visitor() );
                    windowClose();
                    part( { 0, STREET_H, W, H } );
                    if ( sold )
                        enter( GUILD );
                    break;
                }
                if ( _window == SHIPYARD ) {
                    _world->launch( _town );
                    windowClose();
                    part( { 0, STREET_H, W, H } );
                    break;
                }
                if ( _world->build( _town, _plan ) ) {
                    sound( "buildtwn.82m" );
                    /* the castle's page goes too; the street is shown as it was, and then the new building */
                    const Box tent = _plan == WALLS ? unionOf( WALLS, 0 ) : Box{};
                    _hidden = _plan;
                    if ( _plan == WALLS )
                        _house[WALLS].drop();
                    windowClose();
                    if ( _page != OUTSIDE )
                        page( OUTSIDE );
                    part( { 0, STREET_H, W, H } );
                    _hidden = NO_BUILDING;
                    if ( houses() )
                        appear( both( tent, unionOf( _plan, 0 ) ), 260, 240 );
                }
                break;
            case TAKE:
            case TAKE + 1:
                if ( _world->hireHero( _town, i - TAKE ) ) {
                    _heroHidden = true;
                    windowClose();
                    page( OUTSIDE );
                    part( { 0, STREET_H, W, H } );
                    _heroHidden = false;
                    panel();
                    appear( { 0, PAGE_H, FUNDS_X - 4, BAR_Y }, 0, 1000 );
                }
                break;
            case LEAVE_IT:
            case LEAVE_THEM:
            case LEAVE_TAVERN:
                windowClose();
                break;
            case EXIT_PAGE:
                page( OUTSIDE );
                break;
            case EXIT:
                close();
                return false;
            default:
                break;
            }
        return true;
    }

    void Street::press( const int i )
    {
        const int was = _hot;
        _hot = i;
        _message.pressed = i == YES || i == NO ? i : -1;
        _hire.pressed = i >= HIRES && i < HIRES + Hire::BUTTONS ? i - HIRES : Hire::NONE;
        for ( const int k : { was, i } )
            if ( k >= 0 && ( k <= EXIT_PAGE || k == EXIT ) && k != LOOK_AT && k != LOOK_AT + 1 )
                if ( const Box b = boxOf( k ); !b.empty() )
                    part( { b.x0 - 4, b.y0 - 4, b.x1 + 4, b.y1 + 4 } ); /* pressed some are a little larger */
    }
    bool Street::mouse( const int x, const int y, const bool click, const bool held, const bool ask, const bool asks, const bool shift )
    {
        if ( _papers->isOpen() ) {
            if ( !_papers->mouse( x, y, click, held, ask, asks, shift ) ) {
                panel();
                all();
            }
            return true;
        }
        if ( _held ) {
            if ( asks )
                return true;
            _held = false;
            if ( _message.isOpen() ) {
                const Box b = _message.box();
                _message.close();
                part( b );
            }
            else if ( _hire.isOpen() ) {
                _hire.close();
                part( Hire::box() );
            }
            else if ( _troopOpen )
                act( EXIT_TROOP, false, false );
            else if ( _window != NO_WINDOW )
                windowClose();
            return true;
        }
        if ( !_fresh.empty() )
            return true;
        const int i = at( x, y );
        if ( click )
            _pressed = i;
        if ( const int hot = held && i == _pressed ? i : NONE; hot != _hot )
            press( hot );
        const int done = _pressed;
        if ( done != NONE && !held ) {
            _pressed = NONE;
            if ( done == i && !act( i, false, shift ) )
                return false;
        }
        else if ( ask && i != NONE && !held )
            act( i, true, false );
        if ( _fresh.empty() && !_papers->isOpen() )
            hint( x, y );
        return true;
    }
    bool Street::key( const uint8_t k )
    {
        if ( _papers->isOpen() ) {
            if ( !_papers->key( k ) ) {
                panel();
                all();
            }
            return true;
        }
        if ( _held || !_fresh.empty() )
            return true;
        const bool yes = k == Papers::ENTER || k == ' ' || k == 'Y', no = k == Papers::ESC || k == 'N', enter_ = k == Papers::ENTER, esc = k == Papers::ESC;
        int i = NONE;
        if ( _message.isOpen() )
            i = yes ? YES : no ? _message.buttonLast() : NONE;
        else if ( _divide.isOpen() ) {
            const int many = _divide.many;
            i = _divide.key( k );
            i = i < 0 ? NONE : i + SHARE;
            if ( many != _divide.many )
                part( Divide::FIELD );
        }
        else if ( _hire.isOpen() ) {
            i = k == Papers::UP ? Hire::MORE : k == Papers::DOWN ? Hire::LESS : k == 'M' ? Hire::MOST : enter_ ? Hire::OKAY : esc ? Hire::CANCEL : Hire::NONE;
            i = i < 0 ? NONE : i + HIRES;
        }
        else if ( _troopOpen )
            i = yes || esc ? EXIT_TROOP : NONE;
        else if ( _window == PLAN || _window == BOOK || _window == SHIPYARD )
            i = enter_ && !boxOf( BUILD_IT ).empty() ? BUILD_IT : esc ? LEAVE_IT : NONE;
        else if ( _window != NO_WINDOW )
            i = enter_ || esc ? ( _window == HEROES_ ? LEAVE_THEM : LEAVE_TAVERN ) : NONE;
        else if ( esc || ( enter_ && _page != OUTSIDE ) )
            i = _page != OUTSIDE ? EXIT_PAGE : EXIT;
        return i == NONE || act( i, false, false );
    }

    void Street::step( const uint32_t ms )
    {
        _now = ms;
        if ( _papers->isOpen() )
            return _papers->step( ms );
        if ( !_fresh.empty() ) {
            const int32_t gone = static_cast<int32_t>( ms - _freshAt );
            const int level = gone <= 0 ? 0 : static_cast<int>( std::min<uint32_t>( gone * LEVELS / _freshTakes, LEVELS ) );
            if ( level )
                part( _fresh, level );
            if ( level == LEVELS )
                _fresh = {};
            return;
        }
        if ( const int tick = static_cast<int>( ms / 100 ); _troopOpen && tick != _troopTick ) {
            _troopTick = tick;
            part( room( TROOP_X, TROOP_Y, 215, 180 ) );
        }
        if ( const int beat = static_cast<int>( ms / BEAT ); beat != _beat ) {
            _beat = beat;
            if ( _page == OUTSIDE )
                _pending = ( 1u << ( BUILDINGS + 1 ) ) - 1;
            if ( _window == TAVERN_ ) {
                _tavernTick = static_cast<uint8_t>( beat & 7 );
                part( room( WINDOW_X + 49 + 93, TAVERN_Y + 73 + 63, 92, 34 ) );
            }
        }
        /* one of those that move at a time */
        for ( int i = 0; _pending; ++i ) {
            if ( !( _pending >> i & 1 ) )
                continue;
            _pending &= ~( 1u << i );
            if ( _page != OUTSIDE || i == GUILD || !stands( i ) || _house[i].count() < 2 )
                continue;
            _frame[i] = static_cast<uint8_t>( _frame[i] + 1 < _house[i].count() ? _frame[i] + 1 : 1 );
            part( unionOf( i, 1 ) );
            break;
        }
    }
}
