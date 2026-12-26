/*
 * pico-heroes - see h1.h: a hero's screen with his army, his artifacts and his book, and the window where two heroes meet.
 *
 * The places, the words and what may be given to whom are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found
 * and wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace h1
{
    const char * const MORALE[7] = { "Treason", "Awful", "Poor", "Normal", "Good", "Great", "Blood!" };
    const char * const LUCK[7] = { "Cursed", "Awful", "Bad", "Normal", "Good", "Great", "Irish" };

    namespace
    {
        constexpr int BIG = 12, SMALL = 9; /* from the upper edge of a line to its foot */
        constexpr int ROW1 = 101, ROW2 = 200, CELL_W = 82, CELL_H = 93, FACE_X = 49, FACE_W = 101, STATES_X = 508, SKILL_X = 156, SKILL_STEP = 88; /* the hero's screen */
        constexpr int BAG_X = 51, BAG_Y = 308, BAG_STEP = 79, RELIC_W = 64, BAR_Y = 456;
        constexpr int MEET_X = 96, MEET_Y = 16, MEET_W = 448, MEET_H = 448, SLOT = 32, SLOT_STEP = 35; /* the meeting */
        constexpr int BOOK_X = 146, BOOK_Y = 145, PAGE_W = 164, PAGE_H = 194, CHARM_H = 65, CORNER = 36, ON_PAGES = 4;
        constexpr int SPLIT_X = 177, SPLIT_Y = 130, TROOP_X = 119, TROOP_Y = 20;
        constexpr int FIZBIN = 12, THE_BOOK = 37;
        constexpr uint8_t PICKED = 236;
        const char * const SKILL[4] = { "Attack Skill", "Defense Skill", "Spell Power", "Knowledge" };

        Box room( const int x, const int y, const int w, const int h )
        {
            return { x, y, x + w, y + h };
        }
        bool inside( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1;
        }
        void paste( const Canvas & c, const uint8_t * const px, const Box & b ) /* px is as large as the box */
        {
            const Box on = b.cut( c.box );
            for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, px + ( y - b.y0 ) * ( b.x1 - b.x0 ) + on.x0 - b.x0, on.x1 - on.x0 );
        }
        void border( const Canvas & c, const Box & b )
        {
            for ( const Box & line : { Box{ b.x0, b.y0, b.x1, b.y0 + 1 }, Box{ b.x0, b.y1 - 1, b.x1, b.y1 }, Box{ b.x0, b.y0, b.x0 + 1, b.y1 }, Box{ b.x1 - 1, b.y0, b.x1, b.y1 } } ) {
                const Box on = line.cut( c.box );
                for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                    memset( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, PICKED, on.x1 - on.x0 );
            }
        }
        int moraleOf( const Hero & h )
        {
            return std::clamp( h.morale() + h.mixed(), -3, 3 );
        }
        const char * spirit( const int v, const char * const good, const char * const none, const char * const bad )
        {
            return v > 0 ? good : v < 0 ? bad : none;
        }
    }

    /* ---- creatures ---- */
    bool Troop::load( const Agg & a, const int kind, Icn & paper, Icn & body )
    {
        char name[16];
        snprintf( name, sizeof name, "%s.wip", BREED[kind].file );
        if ( !paper.load( a, "viewarmy.icn" ) )
            return false;
        if ( body.load( a, name ) )
            return true;
        snprintf( name, sizeof name, "%s.wlk", BREED[kind].file );
        return body.load( a, name );
    }
    Box Troop::buttonBox( const int x, const int y, const int i ) const
    {
        return held || ( i == DISMISS && !dismiss ) ? Box{} : room( x + ( i == DISMISS ? 200 : dismiss ? 295 : 282 ), y + 181, 72, 27 );
    }
    void Troop::draw( const Canvas & c, const Icn & paper, const Icn & body, const Font & font, const int x, const int y, const int tick, const int pressed ) const
    {
        const Breed & b = BREED[kind];
        char s[64];
        h1::draw( c, paper.frame( 0 ), x, y );
        const Frame first = body.frame( 0 );
        h1::draw( c, body.frame( tick % 6 ), x + 110 - first.x - first.w / 2, y + 168 );
        h1::draw( c, paper.frame( 1 ), x + 41, y + 174 );
        for ( int i = 0; i < 2; ++i )
            if ( const Box at = buttonBox( x, y, i ); !at.empty() )
                h1::draw( c, paper.frame( ( i == EXIT ? 4 : 2 ) + ( pressed == i ) ), at.x0, at.y0 );
        snprintf( s, sizeof s, "%d", many );
        font.middle( c, x + 112, y + 198, s );
        snprintf( s, sizeof s, "%s", b.name );
        s[0] = static_cast<char>( s[0] - 'a' + 'A' );
        font.middle( c, x + 283, y + 36, s );
        int base = y + ( shots > 0 ? 55 : 59 );
        const auto row = [&]( const char * const fmt, const auto... what ) {
            snprintf( s, sizeof s, fmt, what... );
            font.middle( c, x + 283, base, s );
            base += shots > 0 ? 15 : 16;
        };
        static const char * const SPEEDS[4] = { "Slow", "Medium", "Fast", "Very Fast" };
        const auto skill = [&]( const char * const fmt, const char * const both, const int mine, const int all ) { own && mine != all ? row( both, mine, all ) : row( fmt, all ); };
        skill( "Attack Skill: %d", "Attack Skill: %d (%d)", b.attack, attack );
        skill( "Defense Skill: %d", "Defense Skill: %d (%d)", b.defense, defense );
        if ( shots > 0 )
            row( "Shots: %d", shots );
        if ( own && b.least == b.most )
            row( "Damage: %d", b.least );
        else
            row( "Damage: %d-%d", b.least, b.most );
        row( "Hit Points: %d", b.health );
        row( "Speed: %s", SPEEDS[b.speed - 1] );
        row( "Morale: %s", own ? MORALE[morale + 3] : spirit( morale, "Good", "Normal", "Bad" ) );
        row( "Luck: %s", own ? LUCK[luck + 3] : spirit( luck, "Good", "Normal", "Bad" ) );
    }

    /* ---- opened and closed ---- */
    bool Papers::begin( const Agg & a, World & w, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        close();
        _agg = &a;
        _world = &w;
        _screen = screen;
        _band = band;
        _bandSize = bandSize;
        _under = static_cast<uint8_t *>( bigAlloc( W * H ) );
        if ( !_under || !darkMake( a, _dark ) || !_font.load( a, "font.icn" ) || !_little.load( a, "smalfont.icn" ) )
            return false;
        memcpy( _under, screen, W * H );
        return true;
    }
    bool Papers::open( const Agg & a, World & w, const int hero, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        if ( !begin( a, w, screen, band, bandSize ) || !heroOpen( hero ) ) {
            close();
            return false;
        }
        all();
        return true;
    }
    bool Papers::meet( const Agg & a, World & w, const int mover, const int other, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        bool ok = begin( a, w, screen, band, bandSize );
        _pair[0] = mover;
        _pair[1] = other;
        _meets = true;
        for ( int i = 0; i < 2 && ok; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "port%04d.icn", w.hero( _pair[i] ).id );
            ok = _faces[i].load( a, name );
        }
        _table = ok && _swap.load( a, "swapbtn.icn" ) && _small.load( a, "mons32.icn" ) && _smallRelics.load( a, "artfx.icn" ) ? pictureLoad( a, "swapwin.bmp", MEET_W, MEET_H ) : nullptr;
        if ( !_table ) {
            close();
            return false;
        }
        all();
        return true;
    }
    bool Papers::heroOpen( const int hero )
    {
        const Hero & h = _world->hero( hero );
        char face[16], crest[16];
        snprintf( face, sizeof face, "port%04d.icn", h.id );
        snprintf( crest, sizeof crest, "crst%04d.icn", h.owner * ANY_SIDE + CREST[h.side] );
        const bool ok = _parts.load( *_agg, "heroscrn.icn" ) && _strip.load( *_agg, "strip.icn" ) && _bodies.load( *_agg, "monsters.icn" ) && _relics.load( *_agg, "artifact.icn" ) && _face.load( *_agg, face )
                        && _crest.load( *_agg, crest );
        _paper = ok ? pictureLoad( *_agg, "heroscrn.bmp", W, H ) : nullptr;
        if ( !_paper ) {
            heroClose();
            return false;
        }
        _view = hero;
        _side = _slot = _relicSide = _relic = -1;
        *_hint = 0;
        hint( -1, -1 );
        return true;
    }
    void Papers::heroClose()
    {
        for ( Icn * const i : { &_parts, &_strip, &_bodies, &_relics, &_face, &_crest } )
            i->drop();
        bigFree( _paper );
        _paper = nullptr;
        _view = _side = _slot = -1;
    }
    void Papers::close()
    {
        if ( _under && _screen )
            memcpy( _screen, _under, W * H );
        heroClose();
        for ( Icn * const i : { &_swap, &_small, &_smallRelics, &_faces[0], &_faces[1], &_pages, &_charms, &_frame, &_plates, &_buttons, &_sheet, &_body } )
            i->drop();
        _font.drop();
        _little.drop();
        _message.close();
        bigFree( _under );
        bigFree( _table );
        _under = _table = nullptr;
        _agg = nullptr;
        _meets = _bookOpen = _troopOpen = _splits = _held = false;
        _pressed = _hot = NONE;
        _relicSide = _relic = -1;
        _then = 0;
    }

    /* ---- where all is ---- */
    Box Papers::boxOf( const int i ) const
    {
        const auto small = []( const int side, const int x, const int y ) { return room( MEET_X + x + side, MEET_Y + y, SLOT, SLOT ); };
        if ( i == YES || i == NO )
            return _message.isOpen() && i <= _message.buttonLast() ? _message.buttonBox( i ) : Box{};
        if ( i == EXIT_TROOP || i == DISMISS_TROOP )
            return _troop.buttonBox( TROOP_X, TROOP_Y, i - EXIT_TROOP );
        if ( i >= CHARMS && i < CHARMS + ON_PAGES )
            return room( BOOK_X + ( i - CHARMS ) / 2 * PAGE_W + 8, BOOK_Y + 8 + ( i - CHARMS ) % 2 * CHARM_H, PAGE_W - 16, CHARM_H );
        if ( i >= SKILLS && i < SKILLS + 4 )
            return room( SKILL_X + ( i - SKILLS ) * SKILL_STEP, ROW1, CELL_W, CELL_H );
        if ( i >= ARMY && i < ARMY + STACKS )
            return room( SKILL_X + ( i - ARMY ) * SKILL_STEP, ROW2, CELL_W, CELL_H );
        if ( i >= BAGS && i < BAGS + BAG )
            return room( BAG_X + ( i - BAGS ) % 7 * BAG_STEP, BAG_Y + ( i - BAGS ) / 7 * BAG_STEP, RELIC_W, RELIC_W );
        if ( i == FACES || i == FACES + 1 )
            return room( MEET_X + ( i == FACES ? 28 : 319 ), MEET_Y + 44, FACE_W, CELL_H );
        if ( i >= ARMIES && i < ARMIES + 2 * STACKS )
            return small( i >= ARMIES + STACKS ? 228 : 0, 24 + ( i - ARMIES ) % STACKS * SLOT_STEP, 148 );
        if ( i >= BOTH_BAGS && i < ITEMS )
            return small( i >= BOTH_BAGS + BAG ? 229 : 0, 76 + ( i - BOTH_BAGS ) % BAG / 7 * SLOT_STEP, 194 + ( i - BOTH_BAGS ) % 7 * SLOT_STEP );
        switch ( i ) {
        case MORE:
        case LESS: {
            if ( !_splits )
                return {};
            const Frame f = _plates.frame( i == MORE ? 5 : 7 );
            return room( SPLIT_X + 179, SPLIT_Y + ( i == MORE ? 115 : 130 ), f.w, f.h );
        }
        case OKAY:
        case CANCEL:
            return room( SPLIT_X + ( i == OKAY ? 23 : 165 ), SPLIT_Y + 168, 96, 25 );
        case EXIT_BOOK:
            return room( 416, 317, 30, 63 );
        case FIGHTS:
            return room( 336, 312, 28, 58 );
        case TRAVELS_:
            return room( 364, 298, 31, 61 );
        case BEFORE:
            return room( BOOK_X, BOOK_Y, CORNER, CORNER );
        case NEXT:
            return room( BOOK_X + 2 * PAGE_W - CORNER, BOOK_Y, CORNER, CORNER );
        case EXIT_HERO:
            return room( 602, 318, 28, 121 );
        case DISMISS_HERO:
            return _meets || _view < 0 || !_world->mayDismiss( _view ) ? Box{} : room( 8, 318, 28, 121 );
        case OF_MORALE:
            return room( STATES_X, ROW1, CELL_W, 30 );
        case OF_LUCK:
            return room( STATES_X, ROW1 + 30, CELL_W, 30 );
        case OF_EXPERIENCE:
            return room( STATES_X, ROW1 + 60, CELL_W, 33 );
        case EXIT_MEETING:
            return room( MEET_X + 184, MEET_Y + 413, 80, 25 );
        default:
            return {};
        }
    }
    int Papers::at( const int x, const int y ) const
    {
        int from, to;
        if ( _message.isOpen() )
            from = YES, to = NO + 1;
        else if ( _splits )
            from = MORE, to = CANCEL + 1;
        else if ( _troopOpen )
            from = EXIT_TROOP, to = DISMISS_TROOP + 1;
        else if ( _bookOpen )
            from = EXIT_BOOK, to = CHARMS + ON_PAGES;
        else if ( _view >= 0 )
            from = EXIT_HERO, to = BAGS + BAG;
        else
            from = EXIT_MEETING, to = ITEMS;
        for ( int i = from; i < to; ++i )
            if ( inside( boxOf( i ), x, y ) )
                return i;
        return NONE;
    }

    /* ---- the picture, layer upon layer ---- */
    void Papers::part( Box b )
    {
        b = b.cut( { 0, 0, W, H } );
        if ( b.empty() )
            return;
        const int w = b.x1 - b.x0, most = _bandSize / w;
        for ( int y = b.y0; y < b.y1; y += most ) {
            const Canvas c = { _band, w, { b.x0, y, b.x1, std::min( y + most, b.y1 ) } };
            draw( c );
            for ( int i = y; i < c.box.y1; ++i )
                memcpy( _screen + i * W + b.x0, _band + ( i - y ) * w, w );
        }
    }
    void Papers::all()
    {
        part( { 0, 0, W, H } );
    }
    void Papers::draw( const Canvas & c ) const
    {
        if ( _view >= 0 )
            drawHero( c );
        else
            drawMeeting( c );
        if ( _bookOpen )
            drawBook( c );
        if ( _troopOpen )
            _troop.draw( c, _sheet, _body, _font, TROOP_X, TROOP_Y, _tick, _hot == EXIT_TROOP ? Troop::EXIT : _hot == DISMISS_TROOP ? Troop::DISMISS : -1 );
        if ( _splits )
            drawSplit( c );
        if ( _message.isOpen() )
            _message.draw( c );
    }
    void Papers::drawHero( const Canvas & c ) const
    {
        const Hero & h = of( 0 );
        char s[64];
        paste( c, _paper + 6, { 0, 0, W, H } );
        h1::draw( c, _face.frame( 0 ), FACE_X, ROW1 );
        h1::draw( c, _crest.frame( 0 ), FACE_X, ROW2 );
        snprintf( s, sizeof s, "%s the %s", HERO_NAMES[h.id], SIDE_NAMES[h.side] );
        _font.middle( c, W / 2, 73 + BIG, s );
        static const uint8_t PANEL[4] = { 4, 1, 2, 0 };
        for ( int i = 0; i < 4; ++i ) {
            const int x = SKILL_X + i * SKILL_STEP;
            h1::draw( c, _parts.frame( PANEL[i] ), x, ROW1 );
            _little.middle( c, x + CELL_W / 2, ROW1 + 3 + SMALL, SKILL[i] );
            snprintf( s, sizeof s, "%d", h.skillOf( i ) );
            _font.middle( c, x + CELL_W / 2, ROW1 + 72 + BIG, s );
        }
        h1::draw( c, _parts.frame( 3 ), STATES_X, ROW1 );
        /* as many birds, rainbows or clouds */
        const auto signs = [&]( const int n, const int good, const int bad, const int up, const int down, const int badX ) {
            const int k = std::min( n < 0 ? -n : n, 3 );
            static const uint8_t FIRST[4] = { 0, 28, 9, 2 };
            for ( int i = 0; i < k; ++i )
                h1::draw( c, _parts.frame( n > 0 ? good : bad ), STATES_X + FIRST[k] + ( n < 0 ? badX : 0 ) + i * 21, ROW1 + ( n > 0 ? up : down ) );
        };
        if ( const int m = moraleOf( h ) )
            signs( m, 13, 14, 4, 4, 1 );
        else
            h1::draw( c, _parts.frame( 17 ), STATES_X + 14, ROW1 + 7 );
        if ( const int l = h.luck() )
            signs( l, 11, 12, 34, 34, 0 );
        else
            h1::draw( c, _parts.frame( 16 ), STATES_X + 13, ROW1 + 34 );
        h1::draw( c, _parts.frame( 10 ), STATES_X + 9, ROW1 + 60 );
        snprintf( s, sizeof s, "%d", static_cast<int>( h.experience ) );
        _little.text( c, STATES_X + 48, ROW1 + 70 + SMALL, s );
        for ( int i = 0; i < STACKS; ++i ) {
            const Stack & k = h.army[i];
            const int x = SKILL_X + i * SKILL_STEP, side = BREED[k.kind].from;
            if ( k.many <= 0 )
                h1::draw( c, _strip.frame( 2 ), x, ROW2 );
            else {
                h1::draw( c, _strip.frame( side < ANY_SIDE ? 3 + CREST[side] : 7 ), x, ROW2 );
                h1::draw( c, _bodies.frame( k.kind ), x + 6, ROW2 + 13 );
                snprintf( s, sizeof s, "%d", k.many );
                _little.text( c, x + 77 - _little.width( s ), ROW2 + 80 + SMALL, s );
            }
            if ( _slot == i )
                h1::draw( c, _strip.frame( 1 ), x, ROW2 );
        }
        for ( int i = 0; i < BAG; ++i ) {
            const int k = i - h.book;
            if ( k >= h.relics )
                break;
            const Box b = boxOf( BAGS + i );
            const int what = k < 0 ? THE_BOOK : h.bag[k];
            h1::draw( c, _relics.frame( what ), b.x0, b.y0 );
            if ( what < ULTIMATES )
                h1::draw( c, _parts.frame( 15 ), b.x0 - 6, b.y0 - 6 );
        }
        for ( const int i : { EXIT_HERO, DISMISS_HERO } )
            if ( const Box b = boxOf( i ); !b.empty() )
                h1::draw( c, _parts.frame( ( i == EXIT_HERO ? 6 : 8 ) + ( _hot == i ) ), b.x0, b.y0 );
        _font.middle( c, W / 2, 461 + BIG, _hint );
    }
    void Papers::drawMeeting( const Canvas & c ) const
    {
        char s[64];
        paste( c, _under, { 0, 0, W, H } );
        paste( c, _table + 6, { MEET_X, MEET_Y, MEET_X + MEET_W, MEET_Y + MEET_H } );
        snprintf( s, sizeof s, "%s meets %s", HERO_NAMES[of( 0 ).id], HERO_NAMES[of( 1 ).id] );
        _font.middle( c, MEET_X + MEET_W / 2, MEET_Y + 12 + BIG, s );
        for ( int i = 0; i < 4; ++i ) {
            const int base = MEET_Y + 48 + 20 * i + SMALL;
            _little.middle( c, MEET_X + MEET_W / 2, base, SKILL[i] );
            snprintf( s, sizeof s, "%d", of( 0 ).skillOf( i ) );
            _little.text( c, MEET_X + 173 - _little.width( s ), base, s );
            snprintf( s, sizeof s, "%d", of( 1 ).skillOf( i ) );
            _little.text( c, MEET_X + 276, base, s );
        }
        for ( int side = 0; side < 2; ++side ) {
            const Hero & h = of( side );
            const Box face = boxOf( FACES + side );
            h1::draw( c, _faces[side].frame( 0 ), face.x0, face.y0 );
            for ( int i = 0; i < STACKS; ++i ) {
                const Box b = boxOf( ARMIES + side * STACKS + i );
                if ( const Stack & k = h.army[i]; k.many > 0 ) {
                    h1::draw( c, _small.frame( k.kind ), b.x0, b.y0 );
                    snprintf( s, sizeof s, "%d", k.many );
                    _little.text( c, b.x1 - _little.width( s ), MEET_Y + 181 + SMALL, s );
                }
                if ( _side == side && _slot == i )
                    border( c, { b.x0 - 1, b.y0 - 1, b.x1 + 1, b.y1 + 1 } );
            }
            for ( int i = 0; i < BAG && i - h.book < h.relics; ++i ) {
                const Box b = boxOf( BOTH_BAGS + side * BAG + i );
                h1::draw( c, _smallRelics.frame( i < h.book ? THE_BOOK : h.bag[i - h.book] ), b.x0, b.y0 );
                if ( _relicSide == side && _relic == i )
                    border( c, { b.x0 - 1, b.y0 - 1, b.x1 + 1, b.y1 + 1 } );
            }
        }
        const Box b = boxOf( EXIT_MEETING );
        h1::draw( c, _swap.frame( _hot == EXIT_MEETING ), b.x0, b.y0 );
    }
    void Papers::drawBook( const Canvas & c ) const
    {
        const Hero & h = of( 0 );
        drawMirror( c, _pages.frame( 0 ), BOOK_X + PAGE_W - 1, BOOK_Y );
        h1::draw( c, _pages.frame( 0 ), BOOK_X + PAGE_W, BOOK_Y );
        int all[SPELLS];
        const int n = charms( all );
        for ( int i = 0; i < ON_PAGES && _page * ON_PAGES + i < n; ++i ) {
            const Charm & k = SPELL[all[_page * ON_PAGES + i]];
            const Box b = boxOf( CHARMS + i );
            char s[40];
            h1::draw( c, _charms.frame( k.icon ), b.x0 - 8 + ( PAGE_W - 44 ) / 2, b.y0 );
            snprintf( s, sizeof s, "%s[%d]", k.name, h.skillOf( 3 ) );
            _little.middle( c, b.x0 - 8 + PAGE_W / 2, b.y0 + 44 + SMALL, s );
        }
        h1::draw( c, _pages.frame( 4 ), 336, 312 );
        h1::draw( c, _pages.frame( 3 ), 364, 298 );
        h1::draw( c, _pages.frame( 5 ), 416, 317 );
    }
    void Papers::drawSplit( const Canvas & c ) const
    {
        char s[96];
        Message::sheet( c, _frame, _dark, SPLIT_X - 8, SPLIT_Y + 1, 2 );
        snprintf( s, sizeof s, "Move how many %s troops from %s to %s?", BREED[of( _side ).army[_slot].kind].name, HERO_NAMES[of( _side ).id], HERO_NAMES[of( _toSide ).id] );
        _font.block( &c, SPLIT_X + 143, SPLIT_Y + 53 + BIG, 240, 16, s );
        h1::draw( c, _plates.frame( 4 ), SPLIT_X + 110, SPLIT_Y + 120 );
        snprintf( s, sizeof s, "%d", _many );
        _font.middle( c, SPLIT_X + 110 + 34, SPLIT_Y + 120 + BIG, s );
        for ( int i = MORE; i <= CANCEL; ++i ) {
            static const uint8_t FRAMES[4] = { 5, 7, 9, 11 };
            const Box b = boxOf( i );
            const Frame f = ( i < OKAY ? _plates : _buttons ).frame( FRAMES[i - MORE] + ( _hot == i ) );
            h1::draw( c, f, b.x0 - f.x, b.y0 - f.y );
        }
    }

    /* ---- what is said ---- */
    void Papers::tell( const Tale & t, const int then )
    {
        _then = then;
        if ( !_message.open( *_agg, t, Message::ELSEWHERE ) ) {
            _then = 0;
            return;
        }
        _held = t.held;
        part( _message.box() );
    }
    void Papers::tellClose()
    {
        const Box b = _message.box();
        _message.close();
        _held = false;
        _then = 0;
        part( b );
    }
    namespace
    {
        struct Lines /* a line for each thing that counts */
        {
            char text[260] = "";
            int n = 0;
            __attribute__( ( format( printf, 2, 3 ) ) ) void add( const char * const fmt, ... )
            {
                va_list va;
                va_start( va, fmt );
                n = std::min<int>( n + vsnprintf( text + n, sizeof text - n, fmt, va ), sizeof text - 1 );
                va_end( va );
            }
            void relics( const Hero & h, const int effect )
            {
                for ( int i = 0; i < h.relics; ++i )
                    if ( const Relic & r = RELIC[h.bag[i]]; r.effect == effect && std::find( h.bag, h.bag + i, h.bag[i] ) == h.bag + i )
                        add( "\n%s %+d", r.name, r.value );
            }
        };
    }
    void Papers::moraleTale( Tale & t ) const
    {
        const Hero & h = of( 0 );
        Lines l;
        if ( h.side == KNIGHT )
            l.add( "\nKnight bonus +1" );
        static const char * const LANDS[5] = { "human", "forest", "plains", "mountain", "neutral" };
        const int mixed = h.mixed();
        for ( const Stack & s : h.army )
            if ( mixed > 0 && s.many > 0 ) {
                l.add( "\nAll %s troops +1", LANDS[BREED[s.kind].from] );
                break;
            }
        if ( mixed < 0 )
            l.add( "\nTroops of %d alignments %d", 2 - mixed, mixed );
        l.relics( h, CHEERS );
        if ( h.blessed & BY_OASIS )
            l.add( "\nOasis visited +1" );
        if ( h.blessed & BY_STATUE )
            l.add( "\nStatue visited +2" );
        if ( h.blessed & BY_BUOY )
            l.add( "\nBuoy visited +1" );
        if ( h.blessed & OF_GRAVES )
            l.add( "\nGraveyard robber -1" );
        if ( h.blessed & OF_WRECKS )
            l.add( "\nShipwreck robber -1" );
        const int m = moraleOf( h );
        t.say( false, "%s Morale\n\n%s\n\n\nCurrent Morale Modifiers:%s", spirit( m, "Good", "Neutral", "Bad" ),
               spirit( m, "Good morale may give your armies extra attacks in combat.", "Neutral morale means your armies will never be blessed with extra attacks or freeze in combat.",
                       "Bad morale may cause your armies to freeze in combat." ),
               l.n ? l.text : "\nnone" );
    }
    void Papers::luckTale( Tale & t ) const
    {
        const Hero & h = of( 0 );
        Lines l;
        l.relics( h, LUCKY );
        if ( h.blessed & BY_RING )
            l.add( "\nFaerie ring visited +1" );
        if ( h.blessed & BY_FOUNTAIN )
            l.add( "\nFountain visited +1" );
        const int m = h.luck();
        t.say( false, "%s Luck\n\n%s\n\n\nCurrent Luck Modifiers:%s", spirit( m, "Good", "Neutral", "Bad" ),
               spirit( m, "Good luck sometimes lets your armies get lucky attacks (double strength) in combat.", "Neutral luck means your armies will never get lucky or unlucky attacks on the enemy.",
                       "Bad luck sometimes falls on your armies in combat, causing their attacks to only do half damage." ),
               l.n ? l.text : "\nnone" );
    }
    int Papers::charms( int to[SPELLS] ) const
    {
        int n = 0;
        for ( int i = 0; i < SPELLS; ++i )
            if ( of( 0 ).spells >> i & 1 && SPELL[i].fight == _fight )
                to[n++] = i;
        return n;
    }

    /* the bar under the hero's screen: what a click does */
    void Papers::hint( const int x, const int y )
    {
        if ( _view < 0 || _message.isOpen() || _troopOpen )
            return;
        const Hero & h = of( 0 );
        const int i = at( x, y ), slot = i - ARMY, relic = i - BAGS - h.book;
        char s[sizeof _hint];
        const auto say = [&s]( const char * const fmt, const auto... what ) { snprintf( s, sizeof s, fmt, what... ); };
        if ( _bookOpen )
            say( "%s", i == BEFORE ? "View previous page" : i == NEXT ? "View next page" : i == EXIT_BOOK ? "Close Spellbook" : i == TRAVELS_ ? "View adventure spells" : i == FIGHTS ? "View combat spells" : "View Spells" );
        else if ( i == OF_MORALE )
            say( "View %s Morale Info", spirit( moraleOf( h ), "Good", "Neutral", "Bad" ) );
        else if ( i == OF_LUCK )
            say( "View %s Luck Info", spirit( h.luck(), "Good", "Neutral", "Bad" ) );
        else if ( i == OF_EXPERIENCE )
            say( "%s", "View Experience Info" );
        else if ( i >= SKILLS && i < SKILLS + 4 )
            say( "View %s Info", SKILL[i - SKILLS] );
        else if ( i == DISMISS_HERO )
            say( "Dismiss %s the %s", HERO_NAMES[h.id], SIDE_NAMES[h.side] );
        else if ( i == EXIT_HERO )
            say( "%s", "Exit Hero Screen" );
        else if ( slot >= 0 && slot < STACKS ) {
            const Stack & k = h.army[slot];
            if ( _slot >= 0 && slot != _slot && !_meets ) {
                if ( k.many > 0 )
                    say( "Exchange %s with %s", BREED[h.army[_slot].kind].name, BREED[k.kind].name );
                else
                    say( "Move %s", BREED[h.army[_slot].kind].name );
            }
            else if ( k.many > 0 )
                say( "Select %s", BREED[k.kind].name );
            else
                say( "%s", "Empty" );
        }
        else if ( i >= BAGS && i < BAGS + BAG ) {
            if ( relic < 0 )
                say( "%s", "View Spells" );
            else if ( relic < h.relics )
                say( "View %s Info", RELIC[h.bag[relic]].name );
            else
                say( "%s", "Empty" );
        }
        else if ( _slot >= 0 )
            say( "Select %s", BREED[h.army[_slot].kind].name );
        else
            say( "%s the %s has %d experience.", HERO_NAMES[h.id], SIDE_NAMES[h.side], static_cast<int>( h.experience ) );
        if ( !strcmp( s, _hint ) )
            return;
        memcpy( _hint, s, sizeof _hint );
        part( { 0, BAR_Y, W, H } );
    }

    /* ---- what is done ---- */
    void Papers::troop( const int side, const int i, const bool held )
    {
        const Hero & h = of( side );
        const Stack & s = h.army[i];
        const Breed & b = BREED[s.kind];
        _troop = {};
        _troop.kind = s.kind;
        _troop.many = s.many;
        _troop.attack = b.attack + h.skillOf( 0 );
        _troop.defense = b.defense + h.skillOf( 1 );
        _troop.shots = b.shots;
        _troop.morale = b.can & DEAD ? 0 : moraleOf( h );
        _troop.luck = h.luck();
        _troop.own = true;
        _troop.held = held;
        _troop.dismiss = !held && h.stacks() > 1 && !( _meets && _view >= 0 );
        _troopSide = side;
        _troopSlot = i;
        if ( !Troop::load( *_agg, s.kind, _sheet, _body ) )
            return;
        _troopOpen = true;
        _held = held;
        part( room( TROOP_X, TROOP_Y, Troop::W, Troop::H ) );
    }

    void Papers::slot( const int side, const int i, const bool right, const bool shift )
    {
        const Stack & s = of( side ).army[i];
        const bool looksOnly = _meets && _view >= 0;
        if ( right ) {
            if ( s.many > 0 )
                troop( side, i, true );
            return;
        }
        _relicSide = _relic = -1;
        const int from = _side, picked = _slot;
        if ( picked < 0 || ( looksOnly && i != picked ) ) {
            if ( s.many > 0 ) {
                _side = side;
                _slot = i;
            }
        }
        else if ( from == side && picked == i ) {
            _side = _slot = -1;
            troop( side, i, false );
        }
        else if ( const Stack & k = of( from ).army[picked]; shift && from != side && ( s.many <= 0 || s.kind == k.kind ) ) {
            if ( !_frame.load( *_agg, "buybuild.icn" ) || !_plates.load( *_agg, "townwind.icn" ) || !_buttons.load( *_agg, "system.icn" ) )
                return;
            _toSide = side;
            _toSlot = i;
            _many = 0;
            _most = k.many - 1;
            _splits = true;
        }
        else {
            of( from ).give( picked, of( side ), i );
            _side = _slot = -1;
        }
        all();
    }

    void Papers::relic( const int side, const int i, const bool right )
    {
        Hero & h = of( side );
        const int k = i - h.book;
        const bool there = k < h.relics, book = k < 0, meets = _view < 0;
        Tale t;
        t.say( false, "%s", book ? "Magic Book\n\nThe Magic Book enables you to cast spells." : there ? RELIC[h.bag[k]].about : "" );
        if ( right ) {
            t.held = true;
            if ( there )
                tell( t );
            return;
        }
        _side = _slot = -1;
        if ( !meets ) {
            if ( book && _pages.load( *_agg, "book.icn" ) && _charms.load( *_agg, "spells.icn" ) ) {
                _bookOpen = true;
                _fight = false; /* those of the journey first */
                _page = 0;
            }
            else if ( there && !book )
                tell( t );
            all();
            return;
        }
        if ( book || ( there && h.bag[k] == FIZBIN ) ) {
            t.say( false, "This item can't be traded." );
            tell( t );
        }
        else if ( _relic < 0 ) {
            if ( there ) {
                _relicSide = side;
                _relic = i;
            }
        }
        else if ( _relicSide == side && _relic == i ) {
            _relicSide = _relic = -1;
            tell( t );
        }
        else {
            Hero & from = of( _relicSide );
            from.hand( _relic - from.book, h, k );
            _relicSide = _relic = -1;
        }
        all();
    }

    bool Papers::act( const int i, const bool right, const bool shift )
    {
        Tale t;
        t.say( false, "%s", "" );
        if ( i >= ARMY && i < ARMY + STACKS )
            slot( 0, i - ARMY, right, false );
        else if ( i >= BAGS && i < BAGS + BAG )
            relic( 0, i - BAGS, right );
        else if ( i >= ARMIES && i < ARMIES + 2 * STACKS )
            slot( ( i - ARMIES ) / STACKS, ( i - ARMIES ) % STACKS, right, shift );
        else if ( i >= BOTH_BAGS && i < ITEMS )
            relic( ( i - BOTH_BAGS ) / BAG, ( i - BOTH_BAGS ) % BAG, right );
        else if ( i >= CHARMS && i < CHARMS + ON_PAGES ) {
            int all[SPELLS];
            const int n = charms( all ), k = _page * ON_PAGES + i - CHARMS;
            if ( k < n ) {
                t.say( false, "%s", SPELL[all[k]].about );
                t.show( Tale::SPELL, all[k] );
            }
        }
        else if ( i >= SKILLS && i < SKILLS + 4 ) {
            static const char * const ABOUT[4] = { "Your attack skill is a bonus added to each creature's attack skill.", "Your defense skill is a bonus added to each creature's defense skill.",
                                                   "Your spell power determines the length or power of a spell.", "Your Knowledge is the number of each spell you are able to memorize." };
            t.say( false, "%s\n\n%s", SKILL[i - SKILLS], ABOUT[i - SKILLS] );
        }
        else if ( right && _bookOpen && !_message.isOpen() && ( i == BEFORE || i == NEXT || i == FIGHTS || i == TRAVELS_ ) )
            t.say( false, "%s", i == BEFORE ? "View previous page" : i == NEXT ? "View next page" : i == TRAVELS_ ? "View adventure spells" : "View combat spells" );
        else if ( i == OF_MORALE )
            moraleTale( t );
        else if ( i == OF_LUCK )
            luckTale( t );
        else if ( i == OF_EXPERIENCE ) {
            const int32_t e = of( 0 ).experience;
            t.say( false, "Level %d\n\nCurrent experience %d\nNext level %d", levelOf( e ), static_cast<int>( e ), static_cast<int>( nextLevelAt( e ) ) );
        }
        else if ( !right )
            switch ( i ) {
            case YES:
            case NO: {
                const int then = i == YES ? _then : 0;
                tellClose();
                if ( then == DISMISS_HERO ) {
                    const int who = _view;
                    close();
                    _world->dismiss( who );
                    return false;
                }
                if ( then == DISMISS_TROOP ) {
                    of( _troopSide ).army[_troopSlot].many = 0;
                    _troopOpen = false;
                    _sheet.drop();
                    _body.drop();
                    all();
                }
                break;
            }
            case EXIT_TROOP:
                _troopOpen = false;
                _sheet.drop();
                _body.drop();
                part( room( TROOP_X, TROOP_Y, Troop::W, Troop::H ) );
                break;
            case DISMISS_TROOP:
                t.say( true, "Are you sure you want to dismiss this army?" );
                tell( t, DISMISS_TROOP );
                return true;
            case DISMISS_HERO:
                t.say( true, "Are you sure you want to dismiss this Hero?" );
                tell( t, DISMISS_HERO );
                return true;
            case MORE:
            case LESS:
                _many = std::clamp( _many + ( i == MORE ? 1 : -1 ), 0, _most );
                part( room( SPLIT_X + 110, SPLIT_Y + 115, 100, 40 ) );
                break;
            case OKAY:
            case CANCEL:
                if ( i == OKAY )
                    of( _side ).split( _slot, of( _toSide ), _toSlot, _many );
                _splits = false;
                _side = _slot = -1;
                for ( Icn * const k : { &_frame, &_plates, &_buttons } )
                    k->drop();
                all();
                break;
            case FIGHTS:
            case TRAVELS_:
                _fight = i == FIGHTS;
                _page = 0;
                all();
                break;
            case BEFORE:
            case NEXT: {
                int k[SPELLS];
                const int last = std::max( charms( k ) - 1, 0 ) / ON_PAGES;
                _page = std::clamp( _page + ( i == NEXT ? 1 : -1 ), 0, last );
                all();
                break;
            }
            case EXIT_BOOK:
                _bookOpen = false;
                _pages.drop();
                _charms.drop();
                all();
                break;
            case FACES:
            case FACES + 1:
                _relicSide = _relic = -1;
                heroOpen( _pair[i - FACES] );
                all();
                break;
            case EXIT_HERO:
                if ( _meets ) {
                    heroClose();
                    all();
                    break;
                }
                close();
                return false;
            case EXIT_MEETING:
                close();
                return false;
            default:
                break;
            }
        if ( *t.text ) {
            t.held = right;
            tell( t );
        }
        return true;
    }

    void Papers::press( const int i )
    {
        const int was = _hot;
        _hot = i;
        _message.pressed = i == YES || i == NO ? i : -1;
        for ( const int k : { was, i } )
            if ( k >= 0 && ( k < CHARMS || k == EXIT_HERO || k == DISMISS_HERO || k == EXIT_MEETING ) )
                part( boxOf( k ) );
    }
    bool Papers::mouse( const int x, const int y, const bool click, const bool held, const bool ask, const bool asks, const bool shift )
    {
        if ( _held ) {
            if ( asks )
                return true;
            if ( _message.isOpen() )
                tellClose();
            else
                act( EXIT_TROOP, false, false );
            _held = false;
            return true;
        }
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
        hint( x, y );
        return true;
    }
    bool Papers::key( const uint8_t k )
    {
        if ( _held )
            return true;
        const bool yes = k == ENTER || k == ' ' || k == 'Y', no = k == ESC || k == 'N';
        int i = NONE;
        if ( _message.isOpen() )
            i = yes ? YES : no ? _message.buttonLast() : NONE;
        else if ( _splits ) {
            const int many = _many;
            if ( k >= '0' && k <= '9' )
                _many = std::min( _many * 10 + k - '0', _most );
            else if ( k == BACK )
                _many /= 10;
            if ( many != _many )
                part( room( SPLIT_X + 110, SPLIT_Y + 115, 100, 40 ) );
            i = k == UP ? MORE : k == DOWN ? LESS : k == ENTER ? OKAY : k == ESC ? CANCEL : NONE;
        }
        else if ( _troopOpen )
            i = k == ENTER || k == ESC || k == ' ' ? EXIT_TROOP : NONE;
        else if ( _bookOpen )
            i = k == ESC || k == ENTER ? EXIT_BOOK : k == EARLIER ? BEFORE : k == LATER ? NEXT : NONE;
        else if ( k == ESC || k == ENTER || ( k == ' ' && _view < 0 ) )
            i = _view >= 0 ? EXIT_HERO : EXIT_MEETING;
        return i == NONE || act( i, false, false );
    }
    void Papers::step( const uint32_t ms )
    {
        const int tick = static_cast<int>( ms / 100 );
        if ( !_troopOpen || tick == _tick )
            return;
        _tick = tick;
        part( room( TROOP_X, TROOP_Y, 215, 180 ) );
    }
}
