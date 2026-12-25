/*
 * pico-heroes3 - see book.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "book.h"

#include "battle.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int X = 90, Y = 2, PAGE = 12, TABS = 5;
        /* the original's yellow names are hard to read on this paper in the scaled picture: they are white */
        constexpr uint8_t ORANGE = PAL_PLAYER + 4;
        /* by the frames of the bookmarks and of the schools' pictures */
        constexpr uint8_t SCHOOL[TABS] = { AIR, FIRE, WATER, EARTH, 15 };
        constexpr uint8_t TAB_AT[TABS] = { 0, 3, 1, 2, 4 }; /* from the top: air, earth, fire, water, all */
        constexpr int16_t MARK_Y[TABS] = { 94, 151, 210, 270, 330 };

        struct State
        {
            bool open, done, told, battle;
            const Fight * fight;
            const Hero * reader;
            Cover before;
            int chosen, mana;
            int tab, page, under; /* the spell under the pointer, 255 */
            int mark;
            uint32_t cache;
            const Archives * a;
            Image back, left, right, line;
            Sprite *spells, *tabs, *schools, *border[4];
            uint8_t list[SPELLS], price[SPELLS];
            int count;
            char caption[32], level[GUILD][20];
            uint8_t about; /* the spell that is told of */
        };
        State t H3_COLD;

        void touchBook()
        {
            touch( X, Y, 620, 595 );
        }

        /* the first page of a school begins with its picture */
        int lead()
        {
            return t.tab < 4 ? 2 : 0;
        }
        int pages()
        {
            return std::max( 1, ( t.count + lead() + PAGE - 1 ) / PAGE );
        }
        int spellOf( const int cell )
        {
            const int i = t.page * PAGE + cell - lead();
            return i >= 0 && i < t.count ? t.list[i] : 255;
        }
        void place( const int cell, int & x, int & y )
        {
            x = X + ( cell < PAGE / 2 ? 117 : 336 ) + 85 * ( cell & 1 );
            y = Y + 90 + 97 * ( cell % ( PAGE / 2 ) / 2 );
        }

        void fill()
        {
            t.count = 0;
            for ( int l = 1; l <= GUILD; ++l )
                for ( int i = 0; i < SPELLS; ++i ) {
                    const Spell & s = worldSpell( i );
                    if ( s.level == l && s.battle == t.battle && s.schools & SCHOOL[t.tab] && worldKnows( *t.reader, i ) )
                        t.list[t.count++] = static_cast<uint8_t>( i );
                }
            t.page = 0;
            t.under = 255;
            touchBook();
        }

        void drawBook( const Band & b )
        {
            sceneUnder( b, t.before );
            textCover( X, Y, t.back.w, t.back.h );
            t.back.draw( b, X, Y );
            if ( t.page )
                t.left.draw( b, X + 97, Y + 77 );
            if ( t.page + 1 < pages() )
                t.right.draw( b, X + 487, Y + 72 );
            draw( b, *t.tabs, t.tab, X + 524, Y + 88 );
            if ( lead() && !t.page )
                draw( b, *t.schools, t.tab, X + 117, Y + 74 );
            char s[64];
            for ( int c = 0; c < PAGE; ++c ) {
                const int id = spellOf( c );
                if ( id >= SPELLS )
                    continue;
                int x, y;
                place( c, x, y );
                const Spell & k = worldSpell( id );
                draw( b, *t.spells, id, x, y );
                for ( int i = 0; i < 4; ++i )
                    if ( t.tab < 4 ? i == t.tab : ( k.schools & SCHOOL[i] ) != 0 ) {
                        draw( b, *t.border[i], 0, x, y );
                        break;
                    }
                const bool can = t.price[id] <= t.mana;
                textMiddle( b, x + 39, y + 64, k.brief[0] ? k.brief : k.name, PAL_WHITE );
                textMiddle( b, x + 39, y + 76, t.level[k.level - 1], can ? PAL_WHITE : ORANGE );
                snprintf( s, sizeof s, "%s: %u", t.caption, t.price[id] );
                textMiddle( b, x + 39, y + 88, s, can ? PAL_WHITE : ORANGE );
            }
            snprintf( s, sizeof s, "%d", t.mana );
            textMiddle( b, X + 435, Y + 420, s, inkYellow );
            t.line.draw( b, X + 7, Y + 569 );
            if ( t.under < SPELLS )
                textMiddle( b, X + 310, Y + 572, worldSpell( t.under ).name, PAL_WHITE );
        }

        int spellAt( const int x, const int y )
        {
            for ( int c = 0; c < PAGE; ++c ) {
                int l, u;
                place( c, l, u );
                if ( x >= l && x < l + 78 && y >= u && y < u + 97 )
                    return spellOf( c );
            }
            return 255;
        }
    }

    bool bookOpen( const Archives & a, const Fight * const fight )
    {
        t = {};
        t.cache = cacheLend( 1280 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        t.a = &a;
        t.tab = 4;
        const int side = fight && fight->now >= 0 ? fight->team( fight->now ) : 0;
        t.reader = fight && battleHero() ? battleHero() : &world().hero();
        for ( int i = 0; i < SPELLS; ++i )
            t.price[i] = static_cast<uint8_t>( fight ? fight->price( side, i ) : worldSpell( i ).cost[worldMastery( world().hero(), i )] );
        t.fight = fight;
        t.battle = fight != nullptr;
        t.chosen = -1;
        t.mana = fight ? fight->side[side].mana : world().hero().mana;
        t.before = sceneCover();
        lastError = nullptr;
        bool ok = t.back.load( a.pictures, "spelback.pcx" );
        const struct
        {
            Sprite ** to;
            const char * name;
        } list[] = { { &t.spells, "spells.def" }, { &t.tabs, "speltab.def" }, { &t.schools, "schools.def" }, { &t.border[0], "spleva.def" },
                     { &t.border[1], "splevf.def" }, { &t.border[2], "splevw.def" }, { &t.border[3], "spleve.def" } };
        for ( const auto & l : list )
            ok = ok && ( *l.to = spriteLoad( a.sprites, l.name ) );
        ok = ok && swapSync();
        if ( ok ) {
            t.left.load( a.pictures, "speltrnl.pcx", true );
            t.right.load( a.pictures, "speltrnr.pcx", true );
            t.line.load( a.pictures, "spelroll.pcx" );
            static const int lines[1 + GUILD] = { 388, 173, 174, 175, 176, 177 };
            worldLine( a.pictures, lines, 1, t.caption, sizeof t.caption );
            worldLine( a.pictures, lines + 1, GUILD, t.level[0], sizeof t.level[0] );
            for ( Image * i : { &t.back, &t.left, &t.right, &t.line } )
                i->remap();
            ok = t.back.px;
        }
        if ( !ok ) {
            const char * const why = lastError;
            bookClose();
            lastError = why ? why : "a picture of the book is missing";
            return false;
        }
        cacheGive( t.cache );
        fill();
        if ( !t.count && !fight ) { /* the original opens it at the spells for the map: here not when there are only others */
            t.battle = true;
            fill();
            if ( !t.count ) {
                t.battle = false;
                fill();
            }
        }
        sceneWindow( drawBook, X, Y, t.back.w, t.back.h );
        return true;
    }

    void bookClose()
    {
        if ( !t.open )
            return;
        sceneCover( t.before );
        for ( Image * i : { &t.back, &t.left, &t.right, &t.line } )
            i->drop();
        const uint32_t bytes = t.cache;
        spritesRelease( t.mark );
        t = {};
        cacheGive( bytes );
    }

    void bookTurn( const int by )
    {
        const int to = std::max( 0, std::min( t.page + by, pages() - 1 ) );
        if ( to != t.page )
            touchBook();
        t.page = to;
    }

    void bookSchool( const int by )
    {
        int at = 0;
        while ( TAB_AT[at] != t.tab )
            ++at;
        t.tab = TAB_AT[( at + by + TABS ) % TABS];
        fill();
    }

    void bookBattle( const bool yes )
    {
        if ( t.battle != yes ) {
            t.battle = yes;
            fill();
        }
    }

    void bookMouse( const int x, const int y, const bool click, const int wheel )
    {
        const auto in = [x, y]( const int l, const int u, const int w, const int h ) { return x >= X + l && x < X + l + w && y >= Y + u && y < Y + u + h; };
        if ( wheel )
            bookTurn( -wheel );
        if ( click ) {
            if ( in( 479, 405, 36, 56 ) )
                t.done = true;
            else if ( in( 221, 405, 36, 56 ) )
                bookBattle( true );
            else if ( in( 355, 405, 36, 56 ) && !t.fight )
                bookBattle( false );
            else if ( t.page && in( 97, 77, 33, 39 ) )
                bookTurn( -1 );
            else if ( in( 487, 72, 29, 32 ) )
                bookTurn( 1 );
            else if ( const int id = spellAt( x, y ); id < SPELLS ) {
                if ( t.fight ? !t.fight->cannot( id ) : !t.battle ) { /* on the map worldCast() has the say */
                    t.chosen = id;
                    t.done = true;
                    return;
                }
                t.about = static_cast<uint8_t>( id );
                t.told = true;
            }
            for ( int i = 0; i < TABS; ++i )
                if ( in( 540, MARK_Y[i], 55, 45 ) && t.tab != TAB_AT[i] ) {
                    t.tab = TAB_AT[i];
                    fill();
                }
        }
        const int under = spellAt( x, y );
        if ( under != t.under )
            touch( X + 7, Y + 566, 606, 24 );
        t.under = under;
    }

    int bookChosen()
    {
        return t.chosen;
    }

    bool bookDone()
    {
        return t.done;
    }

    /* why it cannot be cast in this battle */
    static void why( const Fight & f, const int id, const int line, char * const to, const uint32_t size )
    {
        const Hero *const his[2] = { battleHeroOf( 0 ), battleHeroOf( 1 ) };
        const int me = f.now >= 0 ? f.team( f.now ) : 0;
        char art[48] = "";
        if ( line == 537 || line == 701 ) /* whose artifact forbids it, or allows only the simple ones */
            for ( const Hero * const h : his )
                for ( int i = 0; h && i < WORN; ++i )
                    if ( const int n = artNumber( h->worn[i] ); n && artGives( n, line == 701 ? NO_MAGIC : CEILING ) )
                        worldArt( h->worn[i], art, sizeof art );
        const char * const name = his[me] ? his[me]->name : "";
        if ( line == 701 && !art[0] )
            said( to, size, 685 );
        else if ( line == 537 || line == 701 )
            said( to, size, line, { art, name } );
        else if ( line == 207 )
            said( to, size, line, { t.price[id], t.mana } );
        else if ( line == 539 ) {
            char whose[8];
            said( whose, sizeof whose, 540 );
            static const uint8_t was[4] = { 114, 113, 115, 112 }; /* fire, earth, water, air */
            said( to, size, line, { name, worldCreature( was[( f.summons - FIRE_ELEMENTAL ) & 3] ).plural, whose } );
        }
        else
            said( to, size, line );
    }

    bool bookSays( Ask & to )
    {
        if ( !t.told )
            return false;
        t.told = false;
        memset( &to, 0, sizeof to );
        if ( const int line = t.fight ? t.fight->cannot( t.about ) : 0 ) {
            why( *t.fight, t.about, line, to.text, sizeof to.text );
            return true;
        }
        askShow( to, ASK_SPELL, t.about, worldSpell( t.about ).name );
        worldSpellAbout( t.a->pictures, t.about, to.text, sizeof to.text );
        return true;
    }

    bool bookTip( const int x, const int y, Tip & to )
    {
        const auto in = [x, y]( const int l, const int u, const int w, const int h ) { return x >= X + l && x < X + l + w && y >= Y + u && y < Y + u + h; };
        if ( const int id = spellAt( x, y ); id < SPELLS ) {
            tipSpell( to, *t.a, id );
            const size_t n = strlen( to.text );
            const int hurts = t.fight && worldSpell( id ).power && spellMood( id ) < 0 && id != HYPNOTIZE && t.fight->now >= 0
                                  ? static_cast<int>( t.fight->spellForce( id, t.fight->grade( t.fight->team( t.fight->now ), id ), t.fight->team( t.fight->now ) ) )
                                  : 0;
            if ( hurts > 0 )
                snprintf( to.text + n, sizeof to.text - n, "\n\nIt does %d damage.", hurts );
            return true;
        }
        static const uint16_t marks[5] = { 454, 457, 455, 456, 458 };
        for ( int i = 0; i < TABS; ++i )
            if ( in( 540, MARK_Y[i], 55, 45 ) )
                return tipHelp( to, *t.a, marks[TAB_AT[i]] );
        const int line = in( 479, 405, 36, 56 ) ? 460 : in( 221, 405, 36, 56 ) ? 453 : in( 355, 405, 36, 56 ) ? 452 : in( 415, 405, 40, 56 ) ? 459 : in( 97, 77, 33, 39 ) ? 450 : in( 487, 72, 29, 32 ) ? 451 : -1;
        return line >= 0 && tipHelp( to, *t.a, line );
    }
}
