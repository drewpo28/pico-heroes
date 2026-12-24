/*
 * pico-heroes3 - the right side of the adventure screen, see panel.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "panel.h"

#include "tip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int ROWS = 5, MOST_TOWNS = 48;
        constexpr int HERO_X = 610, TOWN_X = 748, LIST_Y = 212, BOX_X = 612, BOX_Y = 392, BOX_W = 176, BOX_H = 166;

        struct Place
        {
            const char * def;
            int16_t x, y, w, h;
        };
        const Place BUTTON[PANEL_BUTTONS] = {
            { "iam002.def", 679, 196, 32, 32 }, { "iam003.def", 711, 196, 32, 32 }, { "iam004.def", 679, 228, 32, 32 }, { "iam005.def", 711, 228, 32, 32 },
            { "iam006.def", 679, 260, 32, 32 }, { "iam007.def", 711, 260, 32, 32 }, { "iam008.def", 679, 292, 32, 32 }, { "iam009.def", 711, 292, 32, 32 },
            { "iam000.def", 679, 324, 64, 32 }, { "iam001.def", 679, 356, 64, 32 }, { "iam012.def", 609, 196, 64, 16 }, { "iam013.def", 609, 373, 64, 16 },
            { "iam014.def", 747, 196, 48, 16 }, { "iam015.def", 747, 373, 48, 16 } };

        struct State
        {
            Sprite *button[PANEL_BUTTONS], *up, *wake; /* the last two: out of the underground, awake */
            Sprite *points, *mana, *towns, *town, *halls, *forts, *army;
            Image none, boxHero, boxTown;
            struct Face
            {
                Image small, large;
                bool there;
                uint8_t id;
            } face[MOST_HEROES]; /* the player's heroes, by their numbers */
            const Lod * pictures;
            int chosen, first, firstHero, pressed, level;
            uint32_t buttons, lists, box; /* what is in the picture */
        };
        State p H3_COLD;

        int mine( int * to )
        {
            int n = 0;
            for ( int i = 0; i < worldTowns() && n < MOST_TOWNS; ++i )
                if ( worldPlays() && worldTown( i ).owner == world().player )
                    to[n++] = i;
            return n;
        }

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, x, y );
        }

        struct Sum /* FNV */
        {
            uint32_t v = 2166136261u;
            void add( const void * from, const size_t n )
            {
                for ( size_t i = 0; i < n; ++i )
                    v = ( v ^ static_cast<const uint8_t *>( from )[i] ) * 16777619u;
            }
            void add( const uint32_t i )
            {
                add( &i, sizeof i );
            }
        };

        void changed( uint32_t & was, const Sum & s, const int x, const int y, const int w, const int h )
        {
            if ( was != s.v )
                touch( x, y, w, h );
            was = s.v;
        }

        /* false: there was nothing new */
        bool loadFaces()
        {
            bool fresh = false;
            for ( int i = 0; i < world().heroes; ++i ) {
                State::Face & f = p.face[i];
                const uint8_t id = static_cast<uint8_t>( world().list[i].portrait() );
                if ( ( f.there && f.id == id ) || !p.pictures ) /* the numbers change when a hero is lost */
                    continue;
                f.small.drop();
                f.large.drop();
                f.id = id;
                char name[16];
                portraitName( id, name, sizeof name, false );
                f.small.load( *p.pictures, name );
                portraitName( id, name, sizeof name, true );
                f.large.load( *p.pictures, name );
                f.there = fresh = true;
                if ( !paletteCounting() ) {
                    f.small.remap();
                    f.large.remap();
                }
            }
            return fresh;
        }

        void drawBox( const Band & all )
        {
            const Band b = all.cut( BOX_X, BOX_Y, BOX_W, BOX_H );
            if ( !b.w || !b.h || !worldPlays() )
                return;
            char s[16];
            if ( p.chosen >= 0 ) {
                const Town & t = worldTown( p.chosen );
                p.boxTown.draw( b, BOX_X, BOX_Y );
                put( b, p.town, townFrame( t ), BOX_X + 3, BOX_Y + 2 );
                textDraw( b, BOX_X + 66, BOX_Y + 1, t.name, PAL_WHITE );
                put( b, p.halls, hallLevel( t ), BOX_X + 66, BOX_Y + 31 );
                put( b, p.forts, fortLevel( t ), BOX_X + 105, BOX_Y + 31 );
                snprintf( s, sizeof s, "%d", worldTownIncome( t ) );
                textMiddle( b, BOX_X + 157, BOX_Y + 50, s, PAL_WHITE );
                armyDraw( b, p.army, BOX_X, BOX_Y, worldGuard( t ), true );
                return;
            }
            if ( world().now == MOST_HEROES )
                return;
            const Hero & h = world().hero();
            p.boxHero.draw( b, BOX_X, BOX_Y );
            p.face[world().now].large.draw( b, BOX_X + 3, BOX_Y + 2 );
            textDraw( b, BOX_X + 66, BOX_Y + 1, h.name, PAL_WHITE );
            for ( int i = 0; i < 4; ++i ) {
                snprintf( s, sizeof s, "%d", h.value( i ) );
                textMiddle( b, BOX_X + 76 + 28 * i, BOX_Y + 50, s, PAL_WHITE );
            }
            snprintf( s, sizeof s, "%d", h.mana );
            textMiddle( b, BOX_X + 158, BOX_Y + 90, s, PAL_WHITE );
            armyDraw( b, p.army, BOX_X, BOX_Y, h.army, true );
        }
    }

    int townFrame( const Town & t )
    {
        return ( t.has >> FORT & 1 ? 0 : 18 ) + t.type * 2 + t.built;
    }

    int hallLevel( const Town & t )
    {
        return t.has >> CAPITOL & 1 ? 3 : t.has >> CITY_HALL & 1 ? 2 : t.has >> TOWN_HALL & 1 ? 1 : 0;
    }

    int fortLevel( const Town & t )
    {
        return t.has >> CASTLE & 1 ? 2 : t.has >> CITADEL & 1 ? 1 : t.has >> FORT & 1 ? 0 : 3;
    }

    void armyDraw( const Band & b, Sprite * s, const int x, const int y, const Force * army, const bool exact )
    {
        static const int16_t cell[ARMY][2] = { { 36, 73 }, { 72, 73 }, { 108, 73 }, { 18, 122 }, { 54, 122 }, { 90, 122 }, { 126, 122 } };
        for ( int i = 0; i < ARMY; ++i ) {
            if ( army[i].who == NOBODY || !army[i].many )
                continue;
            if ( s && army[i].who + 2 < s->frames )
                draw( b, *s, army[i].who + 2, x + cell[i][0], y + cell[i][1] );
            char n[12];
            if ( exact )
                snprintf( n, sizeof n, "%u", army[i].many );
            else { /* as one tells it from afar; the game says Several for some: two of them would run into each other */
                static const struct
                {
                    uint16_t from;
                    const char * word;
                } words[9] = { { 1000, "Legion" }, { 500, "Zounds" }, { 250, "Swarm" }, { 100, "Throng" }, { 50, "Horde" }, { 20, "Lots" }, { 10, "Pack" }, { 5, "Some" }, { 0, "Few" } };
                int k = 0;
                while ( army[i].many < words[k].from )
                    ++k;
                snprintf( n, sizeof n, "%s", words[k].word );
            }
            textMiddle( b, x + cell[i][0] + 17, y + cell[i][1] + 32, n, PAL_WHITE );
        }
    }

    void portraitName( const int id, char * to, const uint32_t size, const bool large )
    {
        static const char kind[16][3] = { "kn", "cl", "rn", "dr", "al", "wz", "hr", "dm", "dk", "nc", "ov", "wl", "br", "bm", "bs", "wh" };
        /* the campaigns' heroes, then portraits that only a map gives somebody */
        static const char others[][6] = { "130kn", "000sh", "128qc", "003sh", "004sh", "005sh", "006sh", "007sh", "009sh", "008sh", "001sh", "131dm",
                                          "129mk", "002sh", "132wl", "133nc", "134nc", "135wi", "136wi" };
        const char side = large ? 'l' : 's';
        if ( id >= 144 )
            snprintf( to, size, "hp%c%s.pcx", side, others[std::min<int>( id - 144, sizeof others / sizeof others[0] - 1 )] );
        else
            snprintf( to, size, "hp%c%03d%s.pcx", side, id < 128 ? id : id < 136 ? id - 128 : id - 136, id < 128 ? kind[id / 8] : id < 136 ? "pl" : "el" );
    }

    bool panelLoad( const Archives & a )
    {
        p = {};
        p.chosen = p.pressed = -1;
        for ( int i = 0; i < PANEL_BUTTONS; ++i )
            if ( !( p.button[i] = spriteLoad( a.sprites, BUTTON[i].def ) ) )
                return false;
        p.up = spriteLoad( a.sprites, "iam010.def" );
        p.wake = spriteLoad( a.sprites, "iam011.def" );
        p.none.load( a.pictures, "hpsxxx.pcx" );
        p.towns = spriteLoad( a.sprites, "itpa.def" );
        if ( !worldPlays() )
            return true;
        p.points = spriteLoad( a.sprites, "imobil.def" );
        p.mana = spriteLoad( a.sprites, "imana.def" );
        p.town = spriteLoad( a.sprites, "itpt.def" );
        p.halls = spriteLoad( a.sprites, "itmtls.def" );
        p.forts = spriteLoad( a.sprites, "itmcls.def" );
        p.army = spriteLoad( a.sprites, "cprsmall.def" );
        p.pictures = &a.pictures;
        loadFaces();
        p.boxHero.load( a.pictures, "adstathr.pcx" );
        p.boxTown.load( a.pictures, "adstatcs.pcx" );
        return true;
    }

    void panelRemap()
    {
        for ( Image * i : { &p.none, &p.boxHero, &p.boxTown } )
            i->remap();
        for ( State::Face & f : p.face ) {
            f.small.remap();
            f.large.remap();
        }
    }

    void panelDrop()
    {
        for ( Image * i : { &p.none, &p.boxHero, &p.boxTown } )
            i->drop();
        for ( State::Face & f : p.face ) {
            f.small.drop();
            f.large.drop();
        }
        p = {};
        p.chosen = p.pressed = -1;
    }

    void panelStep( const int level )
    {
        const World & w = world();
        int own[MOST_TOWNS];
        const int n = mine( own );
        loadFaces();
        int heroes[WANDERING];
        const int many = worldWanderers( heroes );
        p.first = std::max( 0, std::min( p.first, n - ROWS ) );
        p.firstHero = std::max( 0, std::min( p.firstHero, many - ROWS ) );
        p.level = level;
        if ( p.chosen >= 0 && worldTown( p.chosen ).owner != w.player )
            p.chosen = -1;

        Sum b;
        b.add( p.pressed );
        b.add( level | w.hero().sleeps << 1 | panelWorks( PANEL_MOVE ) << 2 | panelWorks( PANEL_TOWN_UP ) << 3 | panelWorks( PANEL_TOWN_DOWN ) << 4 | panelWorks( PANEL_HERO_UP ) << 5 | panelWorks( PANEL_HERO_DOWN ) << 6
               | panelWorks( PANEL_NEXT ) << 7 );
        changed( p.buttons, b, 603, 194, 194, 196 );

        Sum l, t;
        l.add( w.now );
        for ( int i = p.firstHero; i < std::min( many, p.firstHero + ROWS ); ++i ) {
            const Hero & h = w.list[heroes[i]];
            l.add( heroes[i] << 16 | std::min( h.points / 100, 25 ) << 8 | std::min( h.mana / 5, 25 ) );
        }
        l.add( p.chosen );
        for ( int i = p.first; i < std::min( n, p.first + ROWS ); ++i )
            l.add( own[i] << 8 | townFrame( worldTown( own[i] ) ) );
        changed( p.lists, l, 603, 194, 194, 196 );

        t.add( p.chosen );
        if ( p.chosen >= 0 ) {
            const Town & town = worldTown( p.chosen );
            t.add( &town.has, sizeof town.has );
            t.add( town.built );
            t.add( worldGuard( town ), sizeof town.guard );
        }
        else {
            t.add( w.now );
            for ( int i = 0; i < 4; ++i ) /* with his artifacts, as it is written */
                t.add( w.hero().value( i ) );
            t.add( w.hero().mana );
            t.add( w.hero().army, sizeof w.hero().army );
        }
        changed( p.box, t, BOX_X, BOX_Y, BOX_W, BOX_H );
    }

    void panelDraw( const Band & all )
    {
        const Band b = all.cut( 603, 190, GAME_W - 603, GAME_H - 190 );
        if ( !b.w || !b.h )
            return;
        for ( int i = 0; i < PANEL_BUTTONS; ++i ) {
            Sprite * const s = i == PANEL_LEVEL && p.level ? p.up : i == PANEL_SLEEP && world().hero().sleeps ? p.wake : p.button[i];
            put( b, s, p.pressed == i ? 1 : panelWorks( i ) ? 0 : 2, BUTTON[i].x, BUTTON[i].y );
        }
        int own[MOST_TOWNS];
        const int n = mine( own );
        int heroes[WANDERING];
        const int many = worldPlays() ? worldWanderers( heroes ) : 0;
        for ( int i = 0; i < ROWS; ++i ) {
            const int y = LIST_Y + 32 * i;
            if ( p.firstHero + i < many ) {
                const int number = heroes[p.firstHero + i];
                const Hero & h = world().list[number];
                put( b, p.points, std::min( h.points / 100, 25 ), HERO_X, y + 1 );
                p.face[number].small.draw( b, HERO_X + 7, y );
                if ( p.chosen < 0 && number == world().now )
                    frameDraw( b, HERO_X + 7, y, 48, 32, inkYellow );
                put( b, p.mana, std::min( h.mana / 5, 25 ), HERO_X + 56, y + 1 );
            }
            else
                p.none.draw( b, HERO_X + 7, y );
            const int at = p.first + i;
            put( b, p.towns, at < n ? 2 + townFrame( worldTown( own[at] ) ) : 0, TOWN_X, y );
            if ( at < n && own[at] == p.chosen )
                put( b, p.towns, 1, TOWN_X, y );
        }
        drawBox( b );
    }

    int panelAt( const int x, const int y )
    {
        const auto in = [&]( const int l, const int t, const int w, const int h ) { return x >= l && x < l + w && y >= t && y < t + h; };
        for ( int i = 0; i < PANEL_BUTTONS; ++i )
            if ( in( BUTTON[i].x, BUTTON[i].y, BUTTON[i].w, BUTTON[i].h ) )
                return i;
        if ( !worldPlays() )
            return -1;
        if ( in( HERO_X, LIST_Y, 62, 32 * ROWS ) ) {
            int heroes[WANDERING];
            const int n = worldWanderers( heroes ), at = p.firstHero + ( y - LIST_Y ) / 32;
            return at < n ? PANEL_HERO + heroes[at] : -1;
        }
        if ( in( BOX_X, BOX_Y, BOX_W, BOX_H ) )
            return PANEL_BOX;
        if ( in( TOWN_X, LIST_Y, 48, 32 * ROWS ) ) {
            int own[MOST_TOWNS];
            const int n = mine( own ), at = p.first + ( y - LIST_Y ) / 32;
            if ( at < n )
                return PANEL_TOWN + own[at];
        }
        return -1;
    }

    bool panelWorks( const int item )
    {
        const World & w = world();
        int own[MOST_TOWNS];
        switch ( item ) {
        case PANEL_LEVEL:
            return map().levels > 1;
        case PANEL_MOVE:
            return worldPlays() && w.hero().at < w.hero().steps;
        case PANEL_NEXT:
            return worldPlays() && worldNext() >= 0;
        case PANEL_SLEEP:
        case PANEL_SPELLS:
            return worldPlays() && w.now < MOST_HEROES;
        case PANEL_HERO_UP:
            return p.firstHero > 0;
        case PANEL_HERO_DOWN:
            return p.firstHero + ROWS < worldWanderers();
        case PANEL_TOWN_UP:
            return p.first > 0;
        case PANEL_TOWN_DOWN:
            return p.first + ROWS < mine( own );
        case PANEL_SYSTEM:
        case PANEL_SCENARIO:
            return true;
        default:
            return worldPlays();
        }
    }

    void panelPress( const int item )
    {
        p.pressed = item < PANEL_BUTTONS && panelWorks( item ) ? item : -1;
    }

    void panelHint( const int item, char * to, const uint32_t size )
    {
        static const char * const names[PANEL_BUTTONS] = { "Kingdom overview", "", "Quest log", "", "Move the hero", "Spell book", "Scenario information",
                                                           "Game menu", "Next hero", "End turn", "", "", "", "" };
        const char * s = item >= 0 && item < PANEL_BUTTONS ? names[item] : "";
        if ( item == PANEL_LEVEL && panelWorks( item ) )
            s = viewZ() ? "To the surface" : "To the underground";
        else if ( item == PANEL_SLEEP )
            s = !worldPlays() ? "" : world().hero().sleeps ? "Wake the hero" : "Let the hero sleep";
        else if ( item == PANEL_LEVEL )
            s = "This map has no underground";
        else if ( item == PANEL_MOVE && !panelWorks( item ) )
            s = "Move the hero: choose where to go on the map first";
        if ( item >= PANEL_TOWN ) {
            const Town & t = worldTown( item - PANEL_TOWN );
            snprintf( to, size, "%s", t.name );
        }
        else if ( item >= PANEL_HERO )
            snprintf( to, size, "%s, %s", world().list[item - PANEL_HERO].name, world().list[item - PANEL_HERO].rank );
        else
            snprintf( to, size, "%s", s );
    }

    void panelChoose( const int town )
    {
        p.chosen = town;
        if ( town < 0 ) {
            int heroes[WANDERING];
            for ( int i = 0, n = worldWanderers( heroes ); i < n; ++i )
                if ( heroes[i] == world().now )
                    p.firstHero = std::max( i - ROWS + 1, std::min( p.firstHero, i ) );
        }
        int own[MOST_TOWNS];
        const int n = mine( own );
        for ( int i = 0; i < n; ++i )
            if ( own[i] == town )
                p.first = std::max( i - ROWS + 1, std::min( p.first, i ) );
    }

    int panelChosen()
    {
        return p.chosen;
    }

    void panelScroll( const int by, const bool heroes )
    {
        if ( heroes ) {
            p.firstHero = std::max( 0, std::min( p.firstHero + by, worldWanderers() - ROWS ) );
            return;
        }
        int own[MOST_TOWNS];
        p.first = std::max( 0, std::min( p.first + by, mine( own ) - ROWS ) );
    }

    bool panelTip( const Archives & a, const int item, Tip & to )
    {
        static const uint16_t lines[PANEL_BUTTONS] = { 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304, 306, 307 };
        if ( item < 0 )
            return false;
        if ( item < PANEL_BUTTONS ) {
            if ( item == PANEL_SCENARIO ) /* the original has more behind this button */
                tipHelp( to, a, 372 );
            else
                tipHelp( to, a, lines[item] );
            return true;
        }
        const int town = item == PANEL_BOX ? p.chosen : item >= PANEL_TOWN ? item - PANEL_TOWN : -1;
        const int hero = town >= 0 ? -1 : item == PANEL_BOX ? world().now : item - PANEL_HERO;
        if ( town < 0 && ( hero < 0 || hero >= world().heroes ) )
            return false;
        tipTown( to, town );
        if ( town < 0 )
            tipHero( to, world().list[hero] );
        return true;
    }
}
