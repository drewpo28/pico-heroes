/*
 * pico-heroes - see tip.h. Places of things in the windows follow VCMI's (GPL-2.0-or-later) and the pictures.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tip.h"

#include "cues.h"
#include "hero.h"
#include "panel.h"
#include "words.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace h3
{
    namespace
    {
        constexpr int SIDE = 28, CORNER = 64, IN_X = 9, IN_Y = 10; /* IN: where the box of the panel begins in the window */
        struct State
        {
            bool open;
            Tip is;
            int mark, x, y, w, h;
            uint32_t cache;
            Under before;
            Image back, face, card;
            Sprite *frame, *army, *town, *halls, *forts, *morale, *luck, *creature, *spells;
            char can[400]; /* what a creature is able to do */
            Sprite * button[3];
            int armed;
            bool inside;
        };
        State t H3_COLD;

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, x, y );
        }

        void drawText( const Band & b )
        {
            for ( int v = t.y; v < t.y + t.h; v += t.back.h )
                for ( int u = t.x; u < t.x + t.w; u += t.back.w )
                    t.back.draw( b, u, v );
            const int right = t.x + t.w - CORNER, low = t.y + t.h - CORNER;
            const Band across = b.cut( t.x + CORNER, t.y, t.w - 2 * CORNER, t.h ), down = b.cut( t.x, t.y + CORNER, t.w, t.h - 2 * CORNER );
            for ( int u = t.x + CORNER; across.w && u < right; u += CORNER ) {
                put( across, t.frame, 6, u, t.y );
                put( across, t.frame, 7, u, low );
            }
            for ( int v = t.y + CORNER; down.w && v < low; v += CORNER ) {
                put( down, t.frame, 4, t.x, v );
                put( down, t.frame, 5, right, v );
            }
            for ( int i = 0; i < 4; ++i )
                put( b, t.frame, i, i & 1 ? right : t.x, i & 2 ? low : t.y );
            int y = t.y + SIDE;
            if ( t.is.title[0] ) {
                const int lines = textLines( Band{}, 0, 0, t.w - 2 * SIDE, 0, t.is.title, 0, MEDIUM, 0 );
                textBox( b, t.x + SIDE, y, t.w - 2 * SIDE, lines * ( textHeight( MEDIUM ) + 1 ), t.is.title, inkYellow, MEDIUM );
                y += lines * ( textHeight( MEDIUM ) + 1 ) + 10;
            }
            textBox( b, t.x + SIDE, y, t.w - 2 * SIDE, t.y + t.h - SIDE - y, t.is.text, PAL_WHITE, MEDIUM );
        }

        void drawHero( const Band & b )
        {
            const Hero & h = *t.is.hero;
            const int x = t.x + IN_X, y = t.y + IN_Y;
            char s[16];
            t.back.draw( b, t.x, t.y );
            t.face.draw( b, x + 3, y + 2 );
            textDraw( b, x + 66, y + 2, h.name, PAL_WHITE );
            if ( t.is.close ) {
                for ( int i = 0; i < 4; ++i ) {
                    snprintf( s, sizeof s, "%d", h.value( i ) );
                    textMiddle( b, x + 77 + 28 * i, y + 52, s, PAL_WHITE );
                }
                snprintf( s, sizeof s, "%d", h.mana );
                textMiddle( b, x + 158, y + 92, s, PAL_WHITE );
                put( b, t.morale, 3 + heroMorale( h ), x + 5, y + 74 );
                put( b, t.luck, 3 + heroLuck( h ), x + 5, y + 91 );
            }
            armyDraw( b, t.army, x, y, h.army, t.is.close );
        }

        void drawTown( const Band & b )
        {
            const Town & o = *t.is.town;
            const int x = t.x + IN_X, y = t.y + IN_Y;
            t.back.draw( b, t.x, t.y );
            put( b, t.town, townFrame( o ) - ( !t.is.close && o.built ), x + 3, y + 2 );
            textDraw( b, x + 66, y + 2, o.name, PAL_WHITE );
            put( b, t.forts, fortLevel( o ), x + 105, y + 31 );
            if ( t.is.close ) {
                put( b, t.halls, hallLevel( o ), x + 66, y + 31 );
                char s[16];
                snprintf( s, sizeof s, "%d", worldTownIncome( o ) );
                textMiddle( b, x + 157, y + 51, s, PAL_WHITE );
            }
            if ( t.is.army )
                armyDraw( b, t.army, x, y, t.is.army, t.is.close );
        }

        constexpr int16_t BUTTON[3][4] = { { 215, 237, 64, 30 }, { 21, 237, 46, 32 }, { 76, 237, 46, 32 } }; /* TipDo */
        void drawBeast( const Band & b )
        {
            constexpr int CARD_X = 20, CARD_Y = 47, CARD_W = 100, CARD_H = 130;
            const Tip & o = t.is;
            const Creature & c = worldCreature( o.who );
            t.back.draw( b, t.x, t.y );
            cardDraw( b, t.card, t.creature, t.x + CARD_X, t.y + CARD_Y );
            char s[80];
            if ( o.many ) {
                snprintf( s, sizeof s, "%d", o.many );
                textDraw( b, t.x + CARD_X + CARD_W - 3 - textWidth( s, BIG ), t.y + CARD_Y + CARD_H - 1 - textHeight( BIG ), s, PAL_WHITE, BIG );
            }
            textMiddle( b, t.x + 149, t.y + 24, o.many == 1 || !o.many ? c.name : c.plural, inkYellow, MEDIUM );
            const auto line = [&]( const int i, const char * name, const char * value ) {
                const int y = t.y + 49 + 19 * i;
                textDraw( b, t.x + 155, y, name, PAL_WHITE );
                textDraw( b, t.x + 274 - textWidth( value ), y, value, PAL_WHITE );
            };
            const auto two = [&s]( const int base, const int now ) { /* as the game has it: its own, and with the hero */
                snprintf( s, sizeof s, base == now ? "%d" : "%d (%d)", base, now );
                return s;
            };
            line( 0, phrase( 191 ), two( c.attack, o.attack ) );
            line( 1, phrase( 192 ), two( c.defense, o.defense ) );
            if ( c.shots )
                line( 2, phrase( 199 ), two( o.left ? o.shots : c.shots, o.shots ) );
            snprintf( s, sizeof s, o.low == o.high ? "%d" : "%d-%d", o.low, o.high );
            line( 3, phrase( 200 ), s );
            line( 4, phrase( 389 ), two( c.hp, o.health ) );
            if ( o.left ) {
                snprintf( s, sizeof s, "%d", o.left );
                line( 5, phrase( 201 ), s );
            }
            line( 6, phrase( 194 ), two( c.speed, o.speed ) );
            if ( o.many && o.who < CREATURES ) {
                put( b, t.morale, 3 + o.morale, t.x + 24, t.y + 187 );
                put( b, t.luck, 3 + o.luck, t.x + 77, t.y + 187 );
            }
            for ( int i = 0; i < std::min( o.spells, 3 ); ++i ) {
                const int x = t.x + 127 + 52 * i, y = t.y + 186;
                put( b, t.spells, o.spell[i].id + 1, x, y );
                if ( o.spell[i].turns && o.spell[i].turns != 255 ) {
                    snprintf( s, sizeof s, "%u", o.spell[i].turns );
                    textDraw( b, x + 46 - textWidth( s ), y + 36 - textHeight( SMALL ), s, PAL_WHITE );
                }
            }
            if ( !o.stays ) {
                textBox( b, t.x + 22, t.y + 232, 254, 42, t.can, PAL_WHITE );
                textMiddle( b, t.x + 149, t.y + 287, o.text, PAL_WHITE );
                return;
            }
            for ( int i = 0; i < 3; ++i )
                put( b, t.button[i], !tipMay( static_cast<TipDo>( i ) ) ? 2 : t.armed == i && t.inside, t.x + BUTTON[i][0], t.y + BUTTON[i][1] );
            textMiddle( b, t.x + 149, t.y + 287, textWidth( t.can ) < 270 ? t.can : "", PAL_WHITE );
        }

        void drawTip( const Band & b )
        {
            sceneUnder( b, t.before.draw );
            textCover( t.x, t.y, t.w, t.h );
            const Band in = b.cut( t.x, t.y, t.w, t.h );
            if ( !in.w || !in.h )
                return;
            ( t.is.kind == Tip::HERO ? drawHero : t.is.kind == Tip::TOWN ? drawTown : t.is.kind == Tip::BEAST ? drawBeast : drawText )( in );
        }

        void size() /* of a text's window */
        {
            const int widest = textWidth( t.is.title, MEDIUM );
            for ( t.w = 256;; t.w += 64 ) {
                const int in = t.w - 2 * SIDE, lines = textLines( Band{}, 0, 0, in, 0, t.is.text, 0, MEDIUM, 0 );
                if ( ( lines > 8 || widest > in ) && t.w < 640 )
                    continue;
                const int above = t.is.title[0] ? textLines( Band{}, 0, 0, in, 0, t.is.title, 0, MEDIUM, 0 ) : 0, line = textHeight( MEDIUM ) + 1;
                t.h = 2 * SIDE + ( above + ( t.is.text[0] ? lines : 0 ) ) * line + ( above && t.is.text[0] ? 10 : 0 );
                break;
            }
            t.h = std::max( 2 * CORNER, std::min( t.h, GAME_H ) );
        }
    }

    void cardDraw( const Band & b, const Image & card, Sprite * const creature, const int x, const int y )
    {
        constexpr int W = 100, H = 130;
        const Band p = b.cut( x, y, W, H );
        if ( !p.w || !p.h )
            return;
        card.draw( p, p.x < 0 ? 0 : x, y );
        const Group * g = creature ? creature->find( 2 ) : nullptr;
        if ( !g || !g->count )
            g = creature ? creature->find( 0 ) : nullptr;
        if ( g && g->count ) {
            const Frame & f = creature->frame[g->first];
            draw( p, *creature, g->first, x + W / 2 - f.x - f.w / 2, y - 155 );
        }
    }

    void tipText( Tip & to, const char * title, const char * text )
    {
        to.kind = Tip::TEXT;
        snprintf( to.title, sizeof to.title, "%s", title );
        snprintf( to.text, sizeof to.text, "%s", text );
    }

    void tipRead( Tip & to, char * s )
    {
        char * const end = s[0] == '{' ? strchr( s, '}' ) : nullptr;
        if ( !end )
            return tipText( to, "", s );
        *end = 0;
        const char * from = end + 1;
        while ( *from == ' ' || *from == '\n' )
            ++from;
        tipText( to, s + 1, from );
    }

    bool tipHelp( Tip & to, const Archives & a, const int line )
    {
        static char s[400] H3_COLD;
        worldCell( a.pictures, "help.txt", line, 1, s, sizeof s );
        tipRead( to, s );
        return to.title[0] || to.text[0];
    }

    bool tipBar( Tip & to, const Archives & a, const int x, const int y, const int first, const int step, const int date )
    {
        static const uint16_t lines[RESOURCES] = { 310, 311, 312, 313, 314, 315, 309 };
        if ( y < 575 )
            return false;
        if ( x >= date )
            return tipHelp( to, a, 316 );
        const int r = x < first - 30 ? -1 : ( x - first + 30 ) / step;
        if ( r < 0 || r >= RESOURCES )
            return false;
        tipHelp( to, a, lines[r] );
        worldResource( r, to.title, sizeof to.title );
        return true;
    }

    void tipBeast( Tip & to, const int who, const int many, const Hero * h, const Force * army )
    {
        const Creature & c = worldCreature( who );
        to.kind = Tip::BEAST;
        to.who = static_cast<uint16_t>( who );
        to.many = many;
        const auto gift = [&]( const int what ) { return h ? specialGift( h->facts(), h->level, who, what ) : 0; };
        const int blows = h && who == BALLISTA ? h->value( 0 ) + 1 : 1;
        to.attack = c.attack + ( h ? h->value( 0 ) : 0 ) + gift( 0 );
        to.defense = c.defense + ( h ? h->value( 1 ) : 0 ) + gift( 1 );
        to.low = c.low * blows;
        to.high = c.high * blows;
        to.shots = c.shots;
        to.health = c.hp;
        to.speed = c.speed + gift( 2 );
        const bool dead = who < CREATURES && NATURES[who].does & ( UNDEAD | LIFELESS );
        if ( dead )
            return;
        to.morale = h ? heroMorale( *h ) : army ? std::max( -3, std::min( armyMorale( army, false ), 3 ) ) : 0;
        to.luck = h ? heroLuck( *h ) : 0;
    }

    void tipHero( Tip & to, const Hero & h, const bool close )
    {
        to.kind = Tip::HERO;
        to.hero = &h;
        to.close = close;
    }

    void tipTown( Tip & to, const int town, const bool close )
    {
        if ( town < 0 || town >= worldTowns() )
            return;
        to.kind = Tip::TOWN;
        to.town = &worldTown( town );
        to.army = worldGuard( *to.town );
        to.close = close;
    }

    void tipSpell( Tip & to, const Archives & a, const int spell )
    {
        to.kind = Tip::TEXT;
        snprintf( to.title, sizeof to.title, "%s", worldSpell( spell ).name );
        worldSpellAbout( a.pictures, spell, to.text, sizeof to.text );
    }

    void tipAble( Tip & to, const int what, const int level )
    {
        to.kind = Tip::TEXT;
        worldAbility( what, level, to.title, sizeof to.title, to.text, sizeof to.text );
    }

    void tipArt( Tip & to, const uint16_t art )
    {
        to.kind = Tip::TEXT;
        worldArt( art, to.title, sizeof to.title, to.text, sizeof to.text );
    }

    bool mapTip( Tip & tip, const Archives & archives, const int x, const int y )
    {
        int tx, ty;
        if ( tileAt( x, y, tx, ty ) ) {
            static Shows s H3_COLD;
            if ( !worldTell( archives.pictures, tx, ty, viewZ(), s ) )
                return false;
            if ( s.hero )
                tipHero( tip, *s.hero, s.close );
            else if ( s.town )
                tipTown( tip, static_cast<int>( s.town - &worldTown( 0 ) ), s.close );
            else
                tipText( tip, s.title, s.text );
            return true;
        }
        if ( x >= 630 && x < 774 && y >= 26 && y < 170 )
            return tipHelp( tip, archives, 291 );
        const int item = panelAt( x, y );
        return item >= 0 ? panelTip( archives, item, tip ) : tipBar( tip, archives, x, y, 36, 85, 610 );
    }

    static bool tipTry( const Archives & a, const Tip & is, const int x, const int y )
    {
        new ( &t ) State();
        t.is = is;
        t.cache = cacheLend( 768 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        lastError = nullptr;
        bool ok = true;
        char name[24];
        const auto sprite = [&]( Sprite *& to, const char * n ) { ok = ok && ( to = spriteLoad( a.sprites, n ) ); };
        const auto window = [&]( const char * n ) {
            ok = ok && t.back.load( a.pictures, n );
            t.w = t.back.w;
            t.h = t.back.h;
        };
        switch ( is.kind ) {
        case Tip::TEXT:
            window( "diboxbck.pcx" );
            sprite( t.frame, "dialgbox.def" );
            size();
            break;
        case Tip::HERO:
            window( "heroqvbk.pcx" );
            portraitName( is.hero->portrait(), name, sizeof name, true );
            ok = ok && t.face.load( a.pictures, name );
            sprite( t.army, "cprsmall.def" );
            sprite( t.morale, "imrl22.def" );
            sprite( t.luck, "ilck22.def" );
            break;
        case Tip::TOWN:
            window( "townqvbk.pcx" );
            sprite( t.army, "cprsmall.def" );
            sprite( t.town, "itpt.def" );
            sprite( t.halls, "itmtls.def" );
            sprite( t.forts, "itmcls.def" );
            break;
        case Tip::BEAST:
            window( "crstkpu.pcx" );
            snprintf( name, sizeof name, "%s.pcx", creatureGround( is.who ) );
            ok = ok && t.card.load( a.pictures, name );
            snprintf( name, sizeof name, "%s.def", CREATURE_DEF[is.who] );
            sprite( t.creature, name );
            sprite( t.morale, "imrl42.def" );
            sprite( t.luck, "ilck42.def" );
            if ( is.spells )
                sprite( t.spells, "spellint.def" );
            if ( is.stays )
                sprite( t.button[TIP_OKAY], "iokay.def" );
            if ( is.stays && is.dismiss )
                sprite( t.button[TIP_DISMISS], "iviewcr2.def" );
            if ( is.stays && is.better )
                sprite( t.button[TIP_BETTER], "iviewcr.def" );
            t.armed = -1;
            worldCreatureAbout( a.pictures, is.who, t.can, sizeof t.can );
            break;
        }
        if ( !ok || !swapSync() ) {
            const char * const why = lastError;
            tipClose();
            lastError = why ? why : "a picture of the window is missing";
            return false;
        }
        for ( Image * i : { &t.back, &t.face, &t.card } )
            i->remap();
        cacheGive( t.cache );
        t.x = std::max( 0, std::min( x - t.w / 2, GAME_W - t.w ) );
        t.y = std::max( 0, std::min( y - t.h / 2, GAME_H - t.h ) );
        t.before = sceneOver( drawTip, t.x, t.y, t.w, t.h );
        return true;
    }

    bool tipOpen( const Archives & a, const Tip & is, const int x, const int y )
    {
        const uint32_t cache = cacheSize();
        if ( tipTry( a, is, x, y ) )
            return true;
        if ( !cacheSize() )
            return false;
        cacheSize( 0 ); /* over a window over a town there is little left: the cache of the pictures' pages waits */
        const bool ok = tipTry( a, is, x, y );
        cacheGive( cache );
        return ok;
    }

    void tipClose()
    {
        if ( !t.open )
            return;
        t.open = false;
        if ( t.before.there )
            sceneBack( t.before );
        for ( Image * i : { &t.back, &t.face, &t.card } )
            i->drop();
        spritesRelease( t.mark );
        cacheGive( t.cache );
    }

    bool tipMay( const TipDo what )
    {
        return what == TIP_OKAY || ( what == TIP_DISMISS ? t.is.dismiss : t.is.better ) == 1;
    }

    TipDo tipMouse( const int x, const int y, const bool click, const bool held )
    {
        int under = -1;
        for ( int i = 0; i < 3; ++i )
            if ( tipMay( static_cast<TipDo>( i ) ) && x >= t.x + BUTTON[i][0] && x < t.x + BUTTON[i][0] + BUTTON[i][2] && y >= t.y + BUTTON[i][1] && y < t.y + BUTTON[i][1] + BUTTON[i][3] )
                under = i;
        const int was = t.armed;
        const bool in = t.inside;
        if ( click ) {
            t.armed = under;
            if ( under >= 0 )
                buttonSound();
        }
        t.inside = under == t.armed;
        if ( !click && !held )
            t.armed = -1;
        if ( was != t.armed || in != t.inside )
            touch( t.x + 15, t.y + 230, t.w - 30, 45 );
        return !click && !held && was >= 0 && under == was ? static_cast<TipDo>( was ) : TIP_NOTHING;
    }
}
