/*
 * pico-heroes - see guild.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "guild.h"

#include "cues.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace h3
{
    namespace
    {
        struct Spot
        {
            int16_t x, y;
        };
        constexpr Spot PLACE[GUILD][SCROLLS] = { { { 222, 445 }, { 312, 445 }, { 402, 445 }, { 520, 445 }, { 610, 445 }, { 700, 445 } },
                                                 { { 48, 53 }, { 48, 147 }, { 48, 241 }, { 48, 335 }, { 48, 429 }, {} },
                                                 { { 570, 82 }, { 672, 82 }, { 570, 157 }, { 672, 157 }, {}, {} },
                                                 { { 183, 42 }, { 183, 148 }, { 183, 253 }, {}, {}, {} },
                                                 { { 491, 325 }, { 591, 325 }, {}, {}, {}, {} } };
        constexpr int SCROLL_W = 83, SCROLL_H = 61, OKAY_X = 748, OKAY_Y = 556, OKAY_W = 48, OKAY_H = 40;

        struct State
        {
            bool open, done, armed, inside, told;
            int town, under; /* the spell under the pointer, 255 */
            void * palette;
            int mark;
            uint32_t cache;
            Cover cover;
            const Archives * a;
            Image back, view, bar;
            Sprite *scrolls, *rolled, *okay;
            uint8_t about;
        };
        State t H3_COLD;

        void drawGuild( const Band & b )
        {
            t.back.draw( b, 0, 0 );
            t.view.draw( b, 332, 76 );
            t.bar.draw( b, 3, 575 );
            resourcesDraw( b, 32, 76, 554, 180 );
            const Town & town = worldTown( t.town );
            for ( int l = 0; l < GUILD; ++l )
                for ( int i = 0; i < worldScrolls( town, l ); ++i ) {
                    const Spot & p = PLACE[l][i];
                    const int id = l < worldGuild( town ) ? town.spells[l][i] : 255;
                    if ( id < SPELLS && id < t.scrolls->frames )
                        draw( b, *t.scrolls, id, p.x, p.y );
                    else if ( t.rolled->frames > 1 )
                        draw( b, *t.rolled, 1, p.x, p.y );
                }
            draw( b, *t.okay, t.armed && t.inside && t.okay->frames > 1, OKAY_X, OKAY_Y );
            if ( t.under < SPELLS )
                textMiddle( b, 370, 556, worldSpell( t.under ).name, PAL_WHITE );
        }

        int spellAt( const int x, const int y )
        {
            const Town & town = worldTown( t.town );
            for ( int l = 0; l < worldGuild( town ); ++l )
                for ( int i = 0; i < worldScrolls( town, l ); ++i ) {
                    const Spot & p = PLACE[l][i];
                    if ( x >= p.x && x < p.x + SCROLL_W && y >= p.y && y < p.y + SCROLL_H )
                        return town.spells[l][i];
                }
            return 255;
        }
    }

    bool guildOpen( const Archives & a, const int number )
    {
        /* the town's picture, by its type */
        static const char * const views[9] = { "cs", "rm", "tw", "in", "nc", "dn", "st", "fr", "el" };
        t = {};
        t.cache = cacheLend( 2304 * 1024 ); /* the large picture is a megabyte till it has the palette's colours */
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the guild";
            return false;
        }
        t.mark = spritesMark();
        t.cover = sceneCover( nullptr );
        t.open = true;
        t.town = number;
        t.under = 255;
        t.a = &a;
        lastError = nullptr;
        char name[16];
        snprintf( name, sizeof name, "tpmage%s.pcx", views[worldTown( number ).type % 9] );
        /* the scrolls first: to unpack them takes a megabyte for a moment, and the large picture is one all the time */
        bool ok = paletteBegin() && ( t.scrolls = spriteLoad( a.sprites, "spellscr.def" ) ) && ( t.rolled = spriteLoad( a.sprites, "tpmages.def" ) )
             && ( t.okay = spriteLoad( a.sprites, "tpmage1.def" ) ) && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        ok = ok && t.back.load( a.pictures, "tpmage.pcx" ) && t.view.load( a.pictures, name, true );
        if ( ok ) {
            t.bar.load( a.pictures, "kresbar.pcx" );
            inksCount();
        }
        if ( paletteCounting() )
            paletteEnd( ok );
        if ( ok ) {
            inksFind();
            spritesRemap();
            lastError = nullptr;
            for ( Image * i : { &t.back, &t.view, &t.bar } )
                i->remap();
            ok = t.back.px;
        }
        if ( !ok ) {
            const char * const why = lastError;
            guildClose();
            lastError = why ? why : "a picture of the guild is missing";
            return false;
        }
        cacheGive( 512 * 1024 );
        sceneCover( drawGuild );
        return true;
    }

    void guildClose()
    {
        if ( !t.open )
            return;
        sceneCover( t.cover );
        for ( Image * i : { &t.back, &t.view, &t.bar } )
            i->drop();
        spritesRelease( t.mark );
        paletteBack( t.palette );
        inksFind();
        const uint32_t bytes = t.cache;
        t = {};
        cacheGive( bytes );
    }

    void guildMouse( const int x, const int y, const bool click, const bool held )
    {
        const bool in = x >= OKAY_X && x < OKAY_X + OKAY_W && y >= OKAY_Y && y < OKAY_Y + OKAY_H;
        const int under = spellAt( x, y );
        if ( under != t.under )
            touch( 0, 553, 744, 22 );
        t.under = under;
        if ( click && in ) {
            t.armed = true;
            buttonSound();
        }
        else if ( click && under < SPELLS ) {
            t.about = static_cast<uint8_t>( under );
            t.told = true;
        }
        if ( t.armed && ( click || in != t.inside || !held ) )
            touch( OKAY_X, OKAY_Y, OKAY_W, OKAY_H );
        t.inside = in;
        if ( t.armed && !held && !click ) {
            t.armed = false;
            t.done = in;
        }
    }

    bool guildDone()
    {
        return t.done;
    }

    bool guildSays( Ask & to )
    {
        const bool told = t.told;
        t.told = false;
        if ( told ) {
            memset( &to, 0, sizeof to );
            askShow( to, ASK_SPELL, t.about, worldSpell( t.about ).name );
            worldSpellAbout( t.a->pictures, t.about, to.text, sizeof to.text );
        }
        return told;
    }

    bool guildTip( const int x, const int y, Tip & to )
    {
        const int id = spellAt( x, y );
        if ( id >= SPELLS )
            return tipBar( to, *t.a, x, y, 32, 76, 554 );
        tipSpell( to, *t.a, id );
        return true;
    }
}
