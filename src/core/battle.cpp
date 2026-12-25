/*
 * pico-heroes3 - see battle.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "cues.h"
#include "panel.h"
#include "prefs.h"

namespace h3
{
    namespace
    {
        constexpr int FIELD_H = 556, HEX_W = 45, HEX_H = 52;
        constexpr int RESULT_X = 165, RESULT_Y = 19, OKAY_X = RESULT_X + 384, OKAY_Y = RESULT_Y + 505;
        constexpr int FRAME_MS = 75, IDLE_MS = 160;
        constexpr int ROCK_X = 233, ROCK_Y = 167; /* in the catapult's picture, when it throws */

        enum Move : uint8_t /* the groups of a creature's DEF */
        {
            MOVING = 0,
            FIDGET = 1,
            HOLDING = 2,
            HIT = 3,
            GUARD = 4,
            DEATH = 5,
            ATTACK = 11, /* up, straight, down */
            SHOT = 14,
            SPECIAL = 18
        };
        enum Button
        {
            OPTIONS,
            SURRENDER,
            RETREAT,
            AUTO,
            CAST,
            WAIT,
            DEFEND,
            NEXT, /* these two over the lines of text, before the battle */
            START,
            BUTTONS
        };
        constexpr int16_t BUTTON_X[BUTTONS] = { 4, 55, 106, 157, 646, 697, 748, 213, 419 };
        constexpr int16_t BUTTON_W[BUTTONS] = { 48, 48, 48, 48, 48, 48, 48, 198, 198 };
        constexpr int BUTTON_Y = 560, BUTTON_H = 36;
        constexpr int FAERIE = 134, PIT_LORD = 51;

        /* what is seen of a stack or of the hero, and what was drawn of it */
        struct Look2
        {
            int16_t x, y, frame, plate, plateY;
            uint16_t many;
            uint8_t flag, mood; /* mood: the plate's colour */
            bool left, there;
        };
        struct Actor
        {
            Sprite * s;
            uint8_t group;
            bool hidden; /* a guest that is not here yet, or no more */
            bool bare; /* without a plate: a war machine */
            bool once, left, dead; /* once: the group is played to its end, then it holds, or lies */
            uint32_t ms;
            uint16_t each;         /* ms a frame */
            uint32_t rest;         /* till it fidgets */
            Look2 is, was;
            /* the original's table of animations */
            uint16_t walk, attack; /* % */
            int8_t offset[3][2];
            uint8_t climax;
        };

        struct Aim
        {
            uint8_t frame; /* the pointer's */
            bool act;
            Order order;
            int about; /* the stack under the pointer, -1 */
            int hex, tail; /* to be shown, -1 */
            uint8_t hexes, area[19]; /* of a spell */
            bool operator==( const Aim & o ) const
            {
                return frame == o.frame && act == o.act && order.what == o.order.what && order.to == o.order.to && order.target == o.order.target && about == o.about
                       && hex == o.hex && tail == o.tail && hexes == o.hexes && !memcmp( area, o.area, hexes );
            }
        };

        /* the pictures of a spell: on each it touches, or where it comes down */
        enum How : uint8_t
        {
            ON_EACH,
            THERE,
            ALL_OVER
        };
        struct Sight
        {
            char first[9], second[9];
            How how;
            bool low;  /* the first one stands on the ground */
            char fly[9]; /* what the hero throws; with a 0 at its end there are five, from straight right to straight down */
        };
        constexpr Sight SIGHTS[SPELLS - QUICKSAND] = {
            {}, {}, {}, {}, {},
            { "c20spx", "", THERE, false, "c20spx0" },
            { "c08spw5", "", THERE, false, "c08spw0" },
            { "c03spa0", "c03spa1", ON_EACH, true, "" },
            { "c05spe0", "", ON_EACH, false, "" },
            { "c11spa0", "c11spa1", ON_EACH, true, "" },
            { "c07spw", "", THERE, false, "" },
            { "c13spf", "", THERE, false, "" },
            { "c04spf0", "", THERE, false, "" },
            { "c08spe0", "", THERE, false, "" },
            { "c04spe0", "", ON_EACH, false, "" },
            { "c14spa0", "", ON_EACH, false, "" },
            { "c06spf0", "", ALL_OVER, false, "" },
            { "c13spe0", "", ON_EACH, false, "" }, /* shield */
            { "c01spa0", "", ON_EACH, false, "" },
            { "c05spf0", "", ON_EACH, false, "" },
            { "c11spe0", "", ON_EACH, false, "" },
            { "c11spw0", "", ON_EACH, false, "" },
            { "c11spf0", "", ON_EACH, false, "" },
            { "c13spa0", "", ON_EACH, false, "" },
            { "c02spe0", "", ON_EACH, false, "" },
            { "c05spw", "", ON_EACH, false, "" }, /* dispel */
            { "c02spa0", "", ON_EACH, false, "" },
            { "c03spw", "", ON_EACH, false, "" },
            { "c01spe0", "", ON_EACH, false, "" },
            { "c01spe0", "", ON_EACH, false, "" },
            { "c12spf1", "", ON_EACH, false, "" },
            { "c01spw", "", ON_EACH, false, "" }, /* bless */
            { "c04spw", "", ON_EACH, false, "" },
            {}, /* bloodlust: the original makes them red */
            { "c12spa0", "", ON_EACH, false, "" },
            { "c17spw0", "", ON_EACH, false, "" },
            { "c16spe", "", ON_EACH, false, "" },
            { "c07spa1", "", ON_EACH, false, "c07spa" },
            { "c10spw", "", ON_EACH, true, "" },
            { "c09spw0", "", ON_EACH, false, "" }, /* mirth */
            { "c14spe0", "", ON_EACH, false, "" },
            { "c09spa0", "", ON_EACH, false, "" },
            { "c10spf0", "", ON_EACH, false, "" },
            { "c15spa0", "", ON_EACH, false, "" },
            { "c09spe0", "", ON_EACH, true, "" },
            { "c13spw0", "", ON_EACH, false, "" },
            { "c08spf0", "", ON_EACH, false, "" },
            { "c03spa0", "c03spa1", ON_EACH, true, "" },
            { "c04spa0", "", ON_EACH, false, "" },
            { "c01spf", "", ON_EACH, false, "" }, /* berserk */
            { "c10spa0", "", ON_EACH, false, "" },
            { "c06spw", "", ON_EACH, false, "" },
            { "c02spf0", "", ON_EACH, false, "" },
            {}, { "c18spw0", "", THERE, false, "" }, {}, {}, {}, {}, {} };
        struct Flash
        {
            Sprite * s;
            int16_t x, y, frame, each; /* frame -1: not now */
            uint32_t from;
        };
        constexpr int FLASHES = 2 * FIGHTERS, ALL = -32768;

        struct State
        {
            bool quick; /* nobody sees more of it than the result */
            bool open, automatic, over, read, asks, sells, told; /* sells: it is asked about the surrender */
            bool ponders;            /* a hero of the computer thinks of a spell */
            int thought[2];          /* the round he did it in last */
            const Hero * foe;        /* the other side's hero, nullptr */
            int ransom;
            int me; /* the person's side */
            bool both; /* the other side is a person too: me is who commands now */
            const Hero * own; /* his hero; nullptr: a town without one */
            void * palette;
            int mark;
            uint32_t cache;
            Cover cover;
            const Archives * a;
            Fight fight;
            Force mine[ARMY];
            Image back, bar, plate, good, ill, result, face, faceTheir;
            Image cliff;
            char field[16];
            Sprite *buttons[BUTTONS], *okay, *small, *large, *flag, *flagTheir, *shots[FIGHTERS], *stones[12];
            Actor actor[FIGHTERS], hero, rival; /* rival: s is nullptr if they have no hero */
            uint32_t clock;
            uint32_t luck;       /* for the looks only */
            int event;           /* the one that is shown */
            uint32_t at;         /* how long */
            bool begun, hit;     /* it, and its blow */
            uint32_t hitAt, end; /* when in it */
            struct
            {
                bool on, ray;
                int x0, y0, x1, y1, frame;
                uint32_t from, till;
                bool left;
                Sprite * s;
                int x, y; /* now */
            } shot;
            Flash flash[FLASHES];
            int flashes;
            int spell, first;     /* it is to be aimed: 0: none; the first choice, NO_HEX */
            bool wantsBook;
            int marked;           /* the sprites before the spell's, -1: there are none of it */
            Sprite *sight[2], *flies;
            Sprite *laid[4], *blast; /* what lies on the field, and a mine's */
            Sprite * wand;
            Sprite * omen[SPELLS + BEASTLY][2]; /* what is seen on those whom a creature does something to */
            bool fists;  /* the faerie dragons are to strike, not to cast */
            Image piece[PIECES], worn[PARTS][2]; /* a siege: whole, then broken a little and wholly; the gate: open and broken */
            uint8_t wall[PARTS];                 /* as they are to be seen now */
            uint8_t stood[FIGHTERS], goes;       /* the hexes where they are seen, and where one goes to */
            bool open_;                          /* the gate */
            Actor tower[3];                      /* the shooters, by TOWER_UPPER.. */
            Sprite *arrow, *boom, *dust;
            Sprite * cross;                      /* over those whom the tent heals */
            bool arc;                            /* what flies is a stone */
            Spot spot[SPOTS];     /* as they are to be seen now */
            int spots;
            uint32_t pause; /* before the next one goes */
            uint32_t steps; /* the sound of the one who goes, 0 */
            bool spoken;    /* the spell was heard */
            bool idle, wasIdle;
            Aim aim;
            int mouseX, mouseY;
            int armed, over_; /* buttons, -1 */
            char line[2][100], hover[100];
            char title[40], says[640], ask[200], ending[420];
            int experience;
            uint8_t learnt[SPELLS];
            int spells;
            Force raised; /* by necromancy */
            uint8_t hero0;
            char left[32], right[32];
        };
        State t H3_COLD;

        int row( const int hex )
        {
            return hex / HEX_COLS;
        }
        void corner( const int hex, int & x, int & y )
        {
            x = 14 + 22 * ( ( row( hex ) + 1 ) % 2 ) + 44 * ( hex % HEX_COLS );
            y = 86 + 42 * row( hex );
        }
        /* the pixels of a hex's row */
        void span( const int y, int & from, int & to )
        {
            const int in = y < 11 ? 21 - 2 * y : y > 40 ? 21 - 2 * ( 51 - y ) : 0;
            from = std::max( in, 0 );
            to = HEX_W - 1 - from;
        }
        int hexAt( const int x, const int y )
        {
            for ( int h = 0; h < HEXES; ++h ) {
                int l, u, from, to;
                corner( h, l, u );
                if ( !hexField( h ) || y < u || y >= u + HEX_H )
                    continue;
                span( y - u, from, to );
                if ( x >= l + from && x <= l + to )
                    return h;
            }
            return -1;
        }
        void shadeHex( const Band & all, const int hex, const uint8_t * by )
        {
            int x, y, from, to;
            corner( hex, x, y );
            const Band b = all.cut( x, y, HEX_W, HEX_H );
            for ( int i = 0; b.w && i < b.h; ++i ) {
                span( b.y + i - y, from, to );
                uint8_t * p = b.px + i * b.stride;
                for ( int k = std::max( 0, x + from + 1 - b.x ), e = std::min( b.w, x + to - b.x ); k < e; ++k )
                    p[k] = by[p[k]];
            }
        }

        constexpr uint64_t PONDER_US = 10000; /* of a frame, for the computer's hero */
        /* whose hero may leave for gold: there is another one to take it */
        bool maySell()
        {
            return t.own && t.foe && t.fight.canFlee( t.me );
        }
        void survivors( const int side, Force * to )
        {
            t.fight.remains( side, to );
        }

        const char * nameOf( const int i, const int many )
        {
            const Creature & c = worldCreature( t.fight.f[i].who );
            return many == 1 ? c.name : c.plural;
        }

        __attribute__( ( format( printf, 1, 2 ) ) ) void say( const char * fmt, ... )
        {
            char all[sizeof t.line[1]];
            va_list ap;
            va_start( ap, fmt );
            vsnprintf( all, sizeof all, fmt, ap );
            va_end( ap );
            strcpy( t.line[0], t.line[1] );
            strcpy( t.line[1], all );
            /* what is wider than the box takes both lines: broken after a sentence, or else at the last word that fits */
            if ( textWidth( all ) > 396 ) {
                int at = 0;
                for ( int i = 1; all[i]; ++i )
                    if ( all[i] == ' ' ) {
                        all[i] = 0;
                        const bool fits = textWidth( all ) <= 396;
                        all[i] = ' ';
                        if ( !fits )
                            break;
                        at = i;
                        if ( all[i - 1] == '.' )
                            break;
                    }
                if ( at ) {
                    all[at] = 0;
                    strcpy( t.line[0], all );
                    strcpy( t.line[1], all + at + 1 );
                }
            }
            touch( 212, 560, 412, 36 );
        }

        /* ---- the actors ---- */
        const Group * groupOf( const Actor & a, const int id )
        {
            const Group * g = a.s ? a.s->find( id ) : nullptr;
            return g && g->count ? g : nullptr;
        }
        const Group * groupNow( const Actor & a )
        {
            for ( const int id : { static_cast<int>( a.group ), static_cast<int>( HOLDING ), static_cast<int>( MOVING ) } )
                if ( const Group * g = groupOf( a, id ) )
                    return g;
            return nullptr;
        }
        void play( Actor & a, const int group, const int each, const bool once = true )
        {
            a.group = static_cast<uint8_t>( group );
            a.each = static_cast<uint16_t>( std::max( each, 1 ) );
            a.once = once;
            a.ms = 0;
        }
        void hold( Actor & a )
        {
            play( a, HOLDING, IDLE_MS, false );
        }
        bool wide( const int i )
        {
            return ( t.fight.nature( i ).does & WIDE ) != 0;
        }
        /* where the stack's picture is with its head on this hex */
        void place( const int i, const int hex, const bool left, int & x, int & y )
        {
            x = ( left ? -218 : -160 ) + 22 * ( ( row( hex ) + 1 ) % 2 ) + 44 * ( hex % HEX_COLS );
            y = -139 + 42 * row( hex );
            if ( wide( i ) && left == ( t.fight.f[i].side == 1 ) )
                x += left ? 44 : -44;
        }
        void put( const int i, const int hex )
        {
            Actor & a = t.actor[i];
            t.stood[i] = static_cast<uint8_t>( hex );
            int x, y;
            place( i, hex, a.left, x, y );
            a.is.x = static_cast<int16_t>( x );
            a.is.y = static_cast<int16_t>( y );
            /* the plate stands before the creature */
            corner( hex, x, y );
            const bool head = a.left == ( t.fight.f[i].side == 1 );
            if ( wide( i ) && !head )
                x += t.fight.f[i].side ? 44 : -44;
            const int front = hex + ( wide( i ) && !head ? ( t.fight.f[i].side ? 1 : -1 ) : 0 ) + ( a.left ? -1 : 1 );
            const bool inside = !hexField( front ) || t.fight.at( front ) >= 0 || t.fight.blocked[front];
            a.is.plate = static_cast<int16_t>( x + ( inside ? 7 : a.left ? -30 : 44 ) );
            a.is.plateY = static_cast<int16_t>( y + ( inside ? 27 : a.left ? 12 : 27 ) );
        }
        void face( const int i, const int hex, const bool left )
        {
            t.actor[i].left = left;
            put( i, hex );
        }

        void touchLook( const Actor & a, const Look2 & l )
        {
            if ( !l.there )
                return;
            const Frame & f = a.s->frame[l.frame];
            touch( l.x + ( l.left ? a.s->fullW - f.x - f.w : f.x ), l.y + f.y, f.w, f.h );
            if ( l.many && !a.bare )
                touch( l.plate, l.plateY, 30, 11 );
        }
        int moodOf( const int i ) /* 1 good spells on it, 2 bad ones, 3 both */
        {
            int n = t.fight.f[i].rays ? 2 : 0;
            for ( int k = 0; k < CHARMS; ++k )
                if ( t.fight.f[i].turns[k] )
                    n |= spellMood( SHIELD + k ) < 0 ? 2 : 1;
            for ( const uint8_t k : t.fight.f[i].ill )
                n |= k ? 2 : 0;
            return n;
        }
        /* its frame for now; what it was and what it is to be drawn anew, when they differ */
        void settle( Actor & a )
        {
            if ( a.hidden ) {
                touchLook( a, a.was );
                a.is.there = a.was.there = false;
                return;
            }
            const Group * g = groupNow( a );
            if ( !g )
                return;
            int k = static_cast<int>( a.ms / a.each );
            if ( a.once && k >= g->count ) {
                if ( a.group == DEATH )
                    k = g->count - 1;
                else {
                    hold( a );
                    g = groupNow( a );
                    k = 0;
                }
            }
            a.is.frame = static_cast<int16_t>( g->first + k % g->count );
            a.is.left = a.left;
            a.is.there = true;
            const Look2 &x = a.is, &y = a.was;
            if ( x.x == y.x && x.y == y.y && x.frame == y.frame && x.left == y.left && x.flag == y.flag && x.mood == y.mood && x.many == y.many && x.there == y.there
                 && x.plate == y.plate && x.plateY == y.plateY )
                return;
            touchLook( a, a.was );
            touchLook( a, a.is );
            a.was = a.is;
        }

        void touchShot()
        {
            if ( !t.shot.on )
                return;
            if ( t.shot.ray )
                touch( std::min( t.shot.x0, t.shot.x1 ) - 3, std::min( t.shot.y0, t.shot.y1 ) - 3, std::abs( t.shot.x1 - t.shot.x0 ) + 6,
                       std::abs( t.shot.y1 - t.shot.y0 ) + 6 );
            else
                touch( t.shot.x, t.shot.y, t.shot.s->fullW, t.shot.s->fullH );
        }

        /* ---- the picture ---- */
        void drawRay( const Band & b )
        {
            const int dx = t.shot.x1 - t.shot.x0, dy = t.shot.y1 - t.shot.y0, n = std::max( std::abs( dx ), std::abs( dy ) );
            for ( int i = 0; i <= n; ++i ) {
                const Band p = b.cut( t.shot.x0 + dx * i / std::max( n, 1 ), t.shot.y0 + dy * i / std::max( n, 1 ) - 1, 2, 3 );
                for ( int k = 0; p.w && k < p.h; ++k )
                    memset( p.px + k * p.stride, p.y + k == t.shot.y0 + dy * i / std::max( n, 1 ) ? PAL_WHITE : inkYellow, p.w );
            }
        }

        void drawPlate( const Band & b, const Actor & a )
        {
            if ( !a.is.many || !a.is.there || a.bare )
                return;
            textCover( a.is.plate, a.is.plateY, 30, 11 );
            ( a.is.mood == 1 ? t.good : a.is.mood == 2 ? t.ill : t.plate ).draw( b, a.is.plate, a.is.plateY );
            char s[12];
            snprintf( s, sizeof s, a.is.many > 9999 ? "%uk" : "%u", a.is.many > 9999 ? a.is.many / 1000 : a.is.many );
            textMiddle( b, a.is.plate + 15, a.is.plateY - 1, s, PAL_WHITE );
        }

        void drawActor( const Band & b, const Actor & a )
        {
            if ( !a.is.there )
                return;
            Look look;
            look.mirrorX = a.is.left;
            look.flag = a.is.flag;
            draw( b, *a.s, a.is.frame, a.is.x, a.is.y, look );
        }

        void drawResult( const Band & b )
        {
            const Fight & f = t.fight;
            constexpr int X = RESULT_X, Y = RESULT_Y;
            textCover( X, Y, t.result.w, t.result.h );
            t.result.draw( b, X, Y );
            t.face.draw( b, X + 21, Y + 38 );
            if ( t.faceTheir.px )
                t.faceTheir.draw( b, X + 392, Y + 38 );
            int best = -1;
            for ( int i = 0; i < f.count && !t.faceTheir.px; ++i )
                if ( f.f[i].side == 1 && ( best < 0 || worldCreature( f.f[i].who ).value > worldCreature( f.f[best].who ).value ) )
                    best = i;
            if ( best >= 0 && f.f[best].who + 2 < t.large->frames )
                draw( b, *t.large, f.f[best].who + 2, X + 392, Y + 38 );
            textDraw( b, X + 89, Y + 37, t.left, PAL_WHITE );
            textDraw( b, X + 381 - textWidth( t.right ), Y + 37, t.right, PAL_WHITE );
            textMiddle( b, X + 60, Y + 114, f.winner == 0 ? "Victorious" : "Defeated", PAL_WHITE );
            textMiddle( b, X + 410, Y + 114, f.winner == 1 ? "Victorious" : "Defeated", PAL_WHITE );
            /* where the original has a film: the field, and who stayed on it */
            const Band view = b.cut( X + 107, Y + 70, 256, 120 );
            if ( view.w && view.h ) {
                t.back.draw( view, X + 107 - ( t.quick ? 0 : 272 ), Y + 70 - ( t.quick ? 0 : 230 ) );
                for ( int i = 0, n = 0; i < f.count && n < 3; ++i )
                    if ( f.f[i].many && f.f[i].side == f.winner && t.actor[i].s && !f.machine( i ) ) {
                        const Group * g = groupOf( t.actor[i], HOLDING );
                        Look look;
                        look.mirrorX = f.winner == 1;
                        draw( view, *t.actor[i].s, g ? g->first : 0, X + 107 + ( n == 0 ? 128 : n == 1 ? 60 : 196 ) - ( look.mirrorX ? 250 : 200 ), Y + 70 - 155, look );
                        ++n;
                    }
            }
            textBox( b, X + 69, Y + 203, 330, 68, t.ending, PAL_WHITE );
            textMiddle( b, X + 235, Y + 295, "Battlefield Casualties", inkYellow, BIG );
            textMiddle( b, X + 235, Y + 324, "Attacker", PAL_WHITE );
            textMiddle( b, X + 235, Y + 421, "Defender", PAL_WHITE );
            for ( int s = 0; s < 2; ++s ) {
                uint16_t who[ARMY];
                int lost[ARMY], n = 0;
                for ( int i = 0; i < f.count; ++i ) {
                    const Fighter & o = f.f[i];
                    if ( o.side != s || o.guest || o.many - o.risen >= o.was )
                        continue;
                    int k = 0;
                    while ( k < n && who[k] != o.who )
                        ++k;
                    if ( k == n ) {
                        who[n] = o.who;
                        lost[n++] = 0;
                    }
                    lost[k] += o.was - o.many + o.risen;
                }
                const int y = Y + 344 + 97 * s;
                if ( !n )
                    textMiddle( b, X + 235, y + 9, "None", PAL_WHITE );
                for ( int k = 0; k < n; ++k ) {
                    const int x = X + 235 - ( n * 42 - 10 ) / 2 + k * 42;
                    char c[12];
                    snprintf( c, sizeof c, "%d", lost[k] );
                    draw( b, *t.small, who[k] + 2, x, y );
                    textMiddle( b, x + 16, y + 35, c, PAL_WHITE );
                }
            }
            draw( b, *t.okay, t.armed == BUTTONS && t.over_ == BUTTONS && t.okay->frames > 1, OKAY_X, OKAY_Y );
        }

        bool shown( const int i ) /* a button */
        {
            return i < NEXT || ( t.fight.arranging && battleWaits() );
        }
        int buttonFrame( const int i, const Sprite & s )
        {
            const bool early = t.fight.aiming() || t.fight.arranging;
            const bool off = ( i == SURRENDER && !maySell() ) || i == OPTIONS || ( i == CAST && ( !t.fight.side[t.me].book || t.fight.cast[t.me] ) ) || ( !battleWaits() && i != AUTO && i != RETREAT && i != SURRENDER ) || ( i == WAIT && t.idle && t.fight.now >= 0 && ( t.fight.f[t.fight.now].waited || t.fight.machine( t.fight.now ) ) ) || ( early && ( i == WAIT || i == DEFEND || i == CAST ) );
            const int f = ( i == AUTO && t.automatic ) || ( i == CAST && t.spell ) || ( t.armed == i && t.over_ == i ) ? 1 : off ? 2 : 0;
            return std::min<int>( f, s.frames - 1 );
        }

        /* ---- what lies on the field ---- */
        void spotPlace( const Spot & p, const int k, Sprite *& s, int & x, int & y )
        {
            s = p.grade == TOWN_MINE ? nullptr : t.laid[p.id - QUICKSAND]; /* nobody shows him the town's mines */
            corner( p.hex[k], x, y );
            if ( s ) {
                x += HEX_W / 2 - s->fullW / 2;
                y += HEX_H - 2 - s->fullH;
                if ( p.id == FORCE_FIELD )
                    x += p.hexes == 2 ? 11 : 0;
            }
        }
        void drawSpots( const Band & b, const bool flat, const int r )
        {
            for ( int i = 0; i < t.spots; ++i ) {
                const Spot & p = t.spot[i];
                if ( ( p.id == QUICKSAND || p.id == LAND_MINE ) != flat )
                    continue;
                for ( int k = 0; k < ( p.id == FORCE_FIELD ? 1 : p.hexes ); ++k ) {
                    Sprite * s;
                    int x, y;
                    spotPlace( p, k, s, x, y );
                    if ( s && ( flat || row( p.hex[k] ) == r ) )
                        draw( b, *s, static_cast<int>( t.clock / 100 ) % s->frames, x, y );
                }
            }
        }
        void touchSpots()
        {
            for ( int i = 0; i < t.spots; ++i )
                for ( int k = 0; k < t.spot[i].hexes; ++k ) {
                    Sprite * s;
                    int x, y;
                    spotPlace( t.spot[i], k, s, x, y );
                    if ( s && s->frames > 1 )
                        touch( x, y, s->fullW, s->fullH );
                }
        }
        void drawFlashes( const Band & b )
        {
            for ( int i = 0; i < t.flashes; ++i ) {
                const Flash & f = t.flash[i];
                if ( f.frame < 0 )
                    continue;
                if ( f.x != ALL )
                    draw( b, *f.s, f.frame, f.x, f.y );
                else
                    for ( int y = 0; y < FIELD_H; y += f.s->fullH )
                        for ( int x = 0; x < GAME_W; x += f.s->fullW )
                            draw( b.cut( 0, 0, GAME_W, FIELD_H ), *f.s, f.frame, x, y );
            }
        }

        /* ---- the walls ---- */
        const Image * wallNow( const int p )
        {
            const uint8_t full = t.fight.wallFull( p );
            if ( p == THE_GATE )
                return !t.wall[p] ? &t.worn[p][1] : t.open_ ? &t.worn[p][0] : nullptr;
            return t.wall[p] >= full ? &t.piece[p] : t.wall[p] && p <= WALL_LOWER ? &t.worn[p][0] : t.wall[p] ? &t.piece[p] : &t.worn[p][1];
        }
        void drawWall( const Band & b, const int p )
        {
            const auto & at = SIEGES[t.fight.siege.type].at;
            if ( const Image * const i = p < PARTS ? wallNow( p ) : &t.piece[p]; i && i->px )
                i->draw( b, at[p][0], at[p][1] );
            const int k = p - TOWER_UPPER;
            if ( k < 0 || k > 2 || !t.wall[p] )
                return;
            const Actor & a = t.tower[k]; /* his feet are behind the battlement, and it hides no more than these */
            drawActor( b.cut( a.is.x, a.is.y, 450, 232 ), a );
            t.piece[BATTLEMENT + k].draw( b, at[BATTLEMENT + k][0], at[BATTLEMENT + k][1] );
        }
        void touchWall( const int p )
        {
            const Image & i = p == THE_GATE ? t.worn[p][0] : t.piece[p];
            touch( SIEGES[t.fight.siege.type].at[p][0], SIEGES[t.fight.siege.type].at[p][1], i.w, i.h );
            if ( p >= TOWER_UPPER )
                touch( t.tower[p - TOWER_UPPER].is.x, t.tower[p - TOWER_UPPER].is.y, 450, 232 );
        }
        /* the part that is seen at a point, -1 */
        int wallAt( const int x, const int y )
        {
            for ( int p = 0; p < PARTS && t.fight.siege.fort; ++p ) {
                const Image * i = p == THE_GATE ? &t.piece[ARCH] : wallNow( p );
                const auto & at = SIEGES[t.fight.siege.type].at[p == THE_GATE ? static_cast<int>( ARCH ) : p];
                const int u = x - at[0], v = y - at[1];
                if ( t.wall[p] && i && i->px && u >= 0 && v >= 0 && u < i->w && v < i->h && i->px[v * i->w + u] != PAL_BLACK )
                    return p;
            }
            return -1;
        }
        void gateLook()
        {
            const Fight & f = t.fight;
            bool open = false;
            if ( !f.siege.fort )
                return;
            for ( int i = 0; i < f.count; ++i )
                if ( !t.actor[i].dead && !t.actor[i].hidden )
                    for ( const int h : { static_cast<int>( t.stood[i] ), f.tail( i, t.stood[i] ) } )
                        open |= h == GATE_OUT || h == GATE_IN;
            open |= t.goes == GATE_OUT || t.goes == GATE_IN;
            if ( open == t.open_ )
                return;
            t.open_ = open;
            soundPlay( "DRAWBRG" );
            touchWall( THE_GATE );
        }

        /* the heroes stand in the upper corners, as VCMI has them */
        constexpr int HERO_X = -43, RIVAL_X = 693, HERO_Y = -19, FLAG_X = 28, FLAG_THEIR = 756, FLAG_Y = 20;

        /* the last 32 colours of a picture are a player's */
        void ofPlayer( const Lod & pictures, Sprite & s, const int player )
        {
            uint32_t n = 0;
            uint8_t * const p = player < 8 ? pictures.load( "players.pal", n ) : nullptr;
            if ( p && n >= 24 + 8 * 32 * 4 )
                for ( int i = 0; i < 32; ++i ) {
                    memcpy( s.rgb[224 + i], p + 24 + ( player * 32 + i ) * 4, 3 );
                    paletteCount( s.rgb[224 + i][0], s.rgb[224 + i][1], s.rgb[224 + i][2], 20 );
                }
            bigFree( p );
        }

        void drawBattle( const Band & b )
        {
            const Fight & f = t.fight;
            t.back.draw( b, 0, 0 );
            if ( b.y < FIELD_H ) {
                if ( t.idle && !t.over ) {
                    for ( int h = 0; h < HEXES; ++h )
                        if ( !t.spell && hexField( h ) && f.canGo( h ) )
                            shadeHex( b, h, shade[0] );
                    for ( const int h : { t.aim.hex, t.aim.tail } )
                        if ( h >= 0 )
                            shadeHex( b, h, shade[1] );
                    for ( int i = 0; i < t.aim.hexes; ++i )
                        shadeHex( b, t.aim.area[i], shade[1] );
                }
                drawSpots( b, true, 0 );
                draw( b, *t.flag, static_cast<int>( t.clock / 120 ) % t.flag->frames, FLAG_X, FLAG_Y );
                drawActor( b, t.hero );
                if ( t.rival.s ) {
                    draw( b, *t.flagTheir, static_cast<int>( t.clock / 120 ) % t.flagTheir->frames, FLAG_THEIR, FLAG_Y );
                    drawActor( b, t.rival );
                }
                for ( int i = 0; i < f.count; ++i ) /* those who lie are under those who stand */
                    if ( t.actor[i].dead )
                        drawActor( b, t.actor[i] );
                const bool walls = f.siege.fort != 0;
                if ( walls )
                    for ( const int p : { static_cast<int>( THE_GATE ), static_cast<int>( TOWER_UPPER ) } )
                        drawWall( b, p );
                for ( int r = 0; r < HEX_ROWS; ++r ) {
                    const int low = -139 + 42 * r;
                    for ( int i = 0; i < f.stones; ++i )
                        if ( t.stones[i] && !f.stone[i].gone && OBSTACLES[f.stone[i].kind].front && row( f.stone[i].at ) == r ) {
                            int x, y;
                            corner( f.stone[i].at, x, y );
                            draw( b, *t.stones[i], 0, x, y + 42 - 42 * OBSTACLES[f.stone[i].kind].h );
                        }
                    drawSpots( b, false, r );
                    /* those before the wall, the wall, those behind it */
                    static const uint8_t pieces[HEX_ROWS] = { WALL_UPPER, 255, UPPER_STILL, WALL_OVER, 255, 255, ARCH, WALL_BELOW, 255, LOWER_STILL, WALL_LOWER };
                    static const uint8_t hexes[HEX_ROWS] = { 12, 0, 45, 62, 0, 0, 112, 130, 0, 165, 182 };
                    const bool wall = walls && pieces[r] != 255;
                    int from = 0, y;
                    if ( wall )
                        corner( hexes[r], from, y );
                    for ( int part = 0; part < 1 + wall; ++part ) {
                        for ( int i = 0; i < f.count; ++i ) {
                            const Actor & a = t.actor[i];
                            if ( !a.dead && !a.hidden && ( a.is.y > low - 42 || !r ) && ( a.is.y <= low || r == HEX_ROWS - 1 ) && ( !wall || ( a.is.x + 225 > from + HEX_W / 2 ) == ( part == 1 ) ) )
                                drawActor( b, a );
                        }
                        if ( wall && !part )
                            drawWall( b, pieces[r] );
                    }
                    if ( walls && r == 7 )
                        drawWall( b, TOWER_KEEP );
                }
                if ( walls )
                    drawWall( b, TOWER_LOWER );
                for ( int i = 0; i < f.count; ++i )
                    drawPlate( b, t.actor[i] );
                drawFlashes( b );
                if ( t.shot.on && t.shot.ray )
                    drawRay( b );
                else if ( t.shot.on ) {
                    Look look;
                    look.mirrorX = t.shot.left;
                    draw( b, *t.shot.s, t.shot.frame, t.shot.x, t.shot.y, look );
                }
            }
            if ( b.y + b.h > FIELD_H ) {
                t.bar.draw( b, 0, FIELD_H );
                for ( int i = 0; i < BUTTONS; ++i )
                    if ( shown( i ) )
                        draw( b, *t.buttons[i], buttonFrame( i, *t.buttons[i] ), BUTTON_X[i], BUTTON_Y );
                if ( shown( NEXT ) )
                    ;
                else if ( t.hover[0] )
                    textMiddle( b, 416, 571, t.hover, PAL_WHITE );
                else
                    for ( int i = 0; i < 2; ++i )
                        textMiddle( b, 416, 563 + 15 * i, t.line[i], PAL_WHITE );
            }
            if ( t.over )
                drawResult( b );
        }

        /* ---- what happened is shown, one after another ---- */
        /* where it is seen now, not where it is at the end: harpies go home after the blow */
        int middle( const int i )
        {
            const Fighter & o = t.fight.f[i];
            int x, y;
            corner( t.stood[i], x, y );
            return x + ( wide( i ) ? ( o.side ? 22 : -22 ) : 0 );
        }

        bool blow( const Told w )
        {
            return w == TOLD_HURT || w == TOLD_STARE || w == TOLD_RESIST || w == TOLD_CHARM || w == TOLD_RISE;
        }

        /* those who are hurt by the blow that is shown now; gives how long it takes */
        uint32_t hits( const bool shot )
        {
            uint32_t longest = 0;
            for ( int e = t.event + 1; e < t.fight.tells && blow( t.fight.tell[e].what ); ++e ) {
                const Tell & l = t.fight.tell[e];
                Actor & a = t.actor[l.whom];
                if ( l.what == TOLD_CHARM )
                    continue;
                if ( l.what == TOLD_RESIST ) {
                    soundPlay( "MAGICRES" );
                    say( l.sum ? "The %s reflect the spell!" : "The %s resist the spell!", nameOf( l.whom, l.many ) );
                    continue;
                }
                if ( l.what == TOLD_RISE ) {
                    if ( a.dead ) {
                        a.dead = false;
                        a.left = t.fight.f[l.whom].side == 1;
                        hold( a );
                        put( l.whom, t.fight.f[l.whom].at );
                    }
                    a.is.many = l.many;
                    if ( l.killed )
                        say( "%d %s rise from the dead!", l.killed, nameOf( l.whom, l.killed ) );
                    else
                        say( "The %s are healed of %d damage", nameOf( l.whom, l.many ), l.sum );
                    continue;
                }
                a.is.many = l.many;
                const Group * g;
                if ( !l.many ) {
                    a.dead = true;
                    creatureSound( t.fight.f[l.whom].who, SOUND_KILLED );
                    play( a, DEATH, FRAME_MS + 15 );
                    g = groupOf( a, DEATH );
                }
                else {
                    const int id = !shot && t.fight.f[l.whom].defends && groupOf( a, GUARD ) ? GUARD : HIT;
                    creatureSound( t.fight.f[l.whom].who, id == GUARD ? SOUND_DEFEND : SOUND_WINCE );
                    play( a, id, FRAME_MS );
                    g = groupOf( a, id );
                }
                longest = std::max<uint32_t>( longest, g ? g->count * a.each : 0 );
                if ( l.what == TOLD_STARE )
                    say( "%d %s die under the terrible gaze", l.killed, nameOf( l.whom, l.killed ) );
                else {
                    char dead[60] = "";
                    if ( l.killed )
                        snprintf( dead, sizeof dead, " %d %s perish%s.", l.killed, nameOf( l.whom, l.killed ), l.killed == 1 ? "es" : "" );
                    const int many = l.who < t.fight.count ? t.actor[l.who].is.many : 0;
                    if ( l.who >= t.fight.count ) {
                        if ( l.who == BY_TOWER || l.who == BY_MOAT )
                            say( "%s does %d damage to the %s.%s", l.who == BY_TOWER ? "The tower" : "The moat", l.sum, nameOf( l.whom, 2 ), dead );
                        else if ( l.sum )
                            say( "The magic does %d damage to the %s.%s", l.sum, nameOf( l.whom, 2 ), dead );
                        else
                            say( "%d %s are sacrificed", l.killed, nameOf( l.whom, l.killed ) );
                    }
                    else
                        say( "%s do%s %d damage.%s", nameOf( l.who, many ), many == 1 ? "es" : "", l.sum, dead );
                }
            }
            return longest;
        }

        void shoot( const Tell & l, const int kind )
        {
            const bool tower = l.what == TOLD_TOWER;
            Actor & a = tower ? t.tower[l.from - TOWER_UPPER] : t.actor[l.who];
            t.arc = false;
            const int sign = a.left ? -1 : 1;
            int x, y;
            t.shot.x0 = a.is.x + ( a.left ? 228 : 222 ) + sign * ( ( kind == 1 ? 0 : -25 ) + a.offset[kind][0] );
            t.shot.y0 = a.is.y + 265 + a.offset[kind][1];
            place( l.whom, t.stood[l.whom], t.actor[l.whom].left, x, y );
            t.shot.x1 = x + 225;
            t.shot.y1 = y + 225;
            const double dx = t.shot.x1 - t.shot.x0, dy = t.shot.y1 - t.shot.y0;
            t.shot.s = tower ? t.arrow : t.shots[l.who];
            t.shot.ray = !t.shot.s;
            t.shot.left = dx < 0;
            const uint32_t took = t.shot.ray ? 200 : static_cast<uint32_t>( std::sqrt( dx * dx + dy * dy ) / 2.0 );
            t.shot.from = t.at;
            t.shot.till = t.at + std::max<uint32_t>( took, 40 );
            if ( t.shot.s ) { /* its frames look from straight up to straight down */
                const double up = std::atan2( -dy, std::fabs( dx ) ) * 180 / 3.14159265;
                const int n = t.shot.s->frames;
                t.shot.frame = n < 2 ? 0 : std::max( 0, std::min( n - 1, static_cast<int>( ( 90 - up ) * ( n - 1 ) / 180 + 0.5 ) ) );
                if ( n != 9 ) /* those that turn as they fly */
                    t.shot.frame = 0;
            }
            t.shot.x = t.shot.x0 - ( t.shot.s ? t.shot.s->fullW / 2 : 0 );
            t.shot.y = t.shot.y0 - ( t.shot.s ? t.shot.s->fullH / 2 : 0 );
            t.shot.on = true;
            touchShot();
        }

        /* ---- spells ---- */
        bool ground();
        void readMoves( const Lod & lod, int from );
        bool wideArea( const int id )
        {
            return SIGHTS[id - QUICKSAND].how != ON_EACH && !SIGHTS[id - QUICKSAND].fly[0];
        }
        void flash( Sprite * s, const int x, const int y, const uint32_t from )
        {
            if ( s && t.flashes < FLASHES )
                t.flash[t.flashes++] = { s, static_cast<int16_t>( x ), static_cast<int16_t>( y ), -1, static_cast<int16_t>( std::max( 50, 1000 / std::max<int>( s->frames, 1 ) ) ), from };
        }
        void touchFlash( const Flash & f )
        {
            if ( f.x == ALL )
                touch( 0, 0, GAME_W, FIELD_H );
            else
                touch( f.x, f.y, f.s->fullW, f.s->fullH );
        }
        void flashAt( Sprite * s, const int hex, const int dx, const bool low, const uint32_t from )
        {
            int x, y;
            corner( hex, x, y );
            if ( s )
                flash( s, x + HEX_W / 2 + dx - s->fullW / 2, low ? y + HEX_H - s->fullH : y + ( dx || t.fight.at( hex ) >= 0 ? 4 : HEX_H / 2 ) - s->fullH / 2, from );
        }
        /* gives when the last one ends */
        uint32_t flashStep()
        {
            uint32_t end = 0;
            for ( int i = 0; i < t.flashes; ++i ) {
                Flash & f = t.flash[i];
                /* a lightning is one picture: it stays for a while */
                const uint32_t each = static_cast<uint32_t>( f.s->frames == 1 ? 350 : f.each ), till = f.from + each * f.s->frames;
                const int k = t.at < f.from || t.at >= till ? -1 : static_cast<int>( ( t.at - f.from ) / each );
                if ( k != f.frame )
                    touchFlash( f );
                f.frame = static_cast<int16_t>( k );
                end = std::max( end, till );
            }
            return end;
        }
        void spellDrop()
        {
            for ( int i = 0; i < t.flashes; ++i )
                if ( t.flash[i].frame >= 0 )
                    touchFlash( t.flash[i] );
            t.flashes = 0;
            t.sight[0] = t.sight[1] = t.flies = nullptr;
            if ( t.marked >= 0 )
                spritesRelease( t.marked );
            t.marked = -1;
        }
        /* on all whom the blows after this event touch */
        void onEach( Sprite * const * const p, const bool low, uint32_t from, const uint32_t step )
        {
            for ( int e = t.event + 1; e < t.fight.tells && blow( t.fight.tell[e].what ); ++e ) {
                const Tell & h = t.fight.tell[e];
                if ( h.what == TOLD_RESIST )
                    continue;
                int x, y;
                const int hex = t.stood[h.whom];
                corner( hex, x, y );
                flashAt( p[0], hex, middle( h.whom ) - x, low, from );
                flashAt( p[1], hex, middle( h.whom ) - x, false, from );
                from += step;
            }
        }
        /* where the spell comes down, from the moment on */
        void sights( const Tell & l, const uint32_t from )
        {
            const Sight & s = SIGHTS[l.sum - QUICKSAND];
            Sprite * const * const p = t.sight;
            if ( s.how == ALL_OVER )
                flash( p[0], ALL, 0, from );
            else if ( s.how == THERE ) {
                if ( l.to < HEXES )
                    flashAt( p[0], l.to, 0, s.low, from );
            }
            else
                onEach( p, s.low, from, l.sum == CHAIN ? 200 : 0 );
        }

        const char * partName( const int p )
        {
            return p == THE_GATE ? "The gate" : p == TOWER_KEEP ? "The keep" : p > THE_GATE ? "A tower" : "A wall";
        }
        /* where a stone hits; the part looks as it does then at once */
        void boom( const Tell & l, const uint32_t from )
        {
            Sprite * const s = l.sum ? t.boom : t.dust;
            int x, y;
            corner( l.to, x, y );
            flash( s, x + HEX_W / 2 - s->fullW / 2, l.sum ? y + HEX_H / 2 - s->fullH / 2 : y + HEX_H - s->fullH, from );
            t.flash[t.flashes - 1].each = 60;
            t.wall[l.from] = static_cast<uint8_t>( l.killed );
            touchWall( l.from );
        }

        /* false: it takes longer yet */
        bool show( const Tell & l )
        {
            Actor * const a = l.what == TOLD_TOWER ? &t.tower[l.from - TOWER_UPPER] : l.who < t.fight.count ? &t.actor[l.who] : nullptr;
            const bool begins = !t.begun;
            t.begun = true;
            const auto next = [&]() -> const Tell * { return t.event + 1 < t.fight.tells ? &t.fight.tell[t.event + 1] : nullptr; };
            switch ( l.what ) {
            case TOLD_WALK:
            case TOLD_FLY: {
                int x0, y0, x1, y1;
                corner( l.from, x0, y0 );
                corner( l.to, x1, y1 );
                const bool fly = l.what == TOLD_FLY;
                t.goes = l.to;
                if ( begins ) {
                    if ( x1 != x0 )
                        a->left = x1 < x0;
                    if ( a->group != MOVING ) {
                        play( *a, MOVING, 100, false );
                        creatureSound( t.fight.f[l.who].who, SOUND_START );
                    }
                    if ( !t.steps )
                        t.steps = creatureSound( t.fight.f[l.who].who, SOUND_MOVE, true );
                }
                const int dx = x1 - x0, dy = y1 - y0;
                const uint32_t took = fly ? static_cast<uint32_t>( std::max( 150.0, std::sqrt( double( dx * dx + dy * dy ) ) * a->walk / 50 ) ) : a->walk * 5 / 2;
                const Group * g = groupOf( *a, MOVING );
                /* a cycle a hex, or the feet slide */
                a->each = static_cast<uint16_t>( fly || !g ? FRAME_MS : std::max<uint32_t>( 1, took / g->count ) );
                const uint32_t done = std::min( t.at, took );
                put( l.who, l.from );
                a->is.x = static_cast<int16_t>( a->is.x + dx * static_cast<int>( done ) / static_cast<int>( took ) );
                a->is.y = static_cast<int16_t>( a->is.y + dy * static_cast<int>( done ) / static_cast<int>( took ) );
                a->is.many = 0; /* its plate waits for it */
                if ( t.at < took )
                    return false;
                t.at -= took;
                t.goes = NO_HEX;
                a->is.many = l.many;
                const Tell * const n = next();
                if ( !n || n->who != l.who || n->what != l.what ) {
                    soundStop( t.steps );
                    t.steps = 0;
                    creatureSound( t.fight.f[l.who].who, SOUND_END );
                    a->left = t.fight.f[l.who].side == 1;
                    hold( *a );
                    t.at = 0;
                }
                put( l.who, l.to );
                return true;
            }
            case TOLD_STRIKE:
            case TOLD_TOWER:
            case TOLD_SHOOT: {
                const bool tower = l.what == TOLD_TOWER, shot = l.what == TOLD_SHOOT || tower;
                if ( begins ) {
                    const int dx = middle( l.whom ) - ( tower ? a->is.x + 225 : middle( l.who ) ),
                              up = tower ? ( 86 + 42 * row( l.to ) - ( a->is.y + 225 ) ) / 42 : row( l.to ) - row( l.from );
                    if ( dx && !tower )
                        face( l.who, t.stood[l.who], dx < 0 );
                    if ( !shot && dx )
                        face( l.whom, t.stood[l.whom], dx > 0 );
                    const int steep = shot ? ( std::abs( up ) * 42 * 3 > std::abs( dx ) * 2 ? up : 0 ) : up;
                    const int kind = steep < 0 ? 0 : steep > 0 ? 2 : 1;
                    int id = ( shot ? SHOT : ATTACK ) + kind;
                    if ( !groupOf( *a, id ) )
                        id = shot ? SHOT + 1 : ATTACK + 1;
                    const Group * g = groupOf( *a, id );
                    if ( !g && shot && ( g = groupOf( *a, ATTACK + 1 ) ) != nullptr )
                        id = ATTACK + 1;
                    play( *a, id, shot ? std::max( 40, FRAME_MS * a->attack / 100 ) : FRAME_MS );
                    const int n = g ? g->count : 1;
                    if ( tower )
                        soundPlay( "KEEPSHOT" );
                    else
                        creatureSound( t.fight.f[l.who].who, shot ? SOUND_SHOOT : SOUND_ATTACK );
                    t.hitAt = static_cast<uint32_t>( a->each * ( shot ? std::min<int>( a->climax ? a->climax : n / 2, n - 1 ) : n / 2 ) );
                    t.end = static_cast<uint32_t>( a->each * n );
                    t.hit = false;
                    t.shot.frame = kind;
                }
                if ( !t.hit && t.at >= t.hitAt ) {
                    if ( shot && !t.shot.on )
                        shoot( l, t.shot.frame );
                    if ( shot && t.at < t.shot.till ) {
                        if ( !t.shot.ray ) {
                            touchShot();
                            const int k = static_cast<int>( t.at - t.shot.from ), n = static_cast<int>( t.shot.till - t.shot.from );
                            t.shot.x = t.shot.x0 + ( t.shot.x1 - t.shot.x0 ) * k / n - t.shot.s->fullW / 2;
                            t.shot.y = t.shot.y0 + ( t.shot.y1 - t.shot.y0 ) * k / n - t.shot.s->fullH / 2;
                            touchShot();
                        }
                        return false;
                    }
                    touchShot();
                    t.shot.on = false;
                    t.hit = true;
                    t.end = std::max( t.end, t.at + hits( shot ) ) + 60;
                }
                if ( !t.hit || t.at < t.end )
                    return false;
                while ( next() && blow( next()->what ) )
                    ++t.event;
                t.at = 0;
                for ( int i = 0; i < t.fight.count; ++i ) /* they look at the enemy's side again */
                    if ( !t.actor[i].dead ) {
                        const Tell * const n = next();
                        if ( n && ( n->what == TOLD_STRIKE || n->what == TOLD_SHOOT ) && ( n->who == i || n->whom == i ) )
                            continue;
                        t.actor[i].left = t.fight.f[i].side == 1;
                        put( i, t.stood[i] );
                    }
                return true;
            }
            case TOLD_WALL: {
                const bool engine = t.fight.f[l.who].who == CATAPULT;
                int x, y;
                corner( l.to, x, y );
                if ( begins ) {
                    const Group * const g = groupOf( *a, SHOT + 1 );
                    creatureSound( t.fight.f[l.who].who, SOUND_SHOOT );
                    play( *a, SHOT + 1, engine ? 80 : std::max( 40, FRAME_MS * a->attack / 100 ) );
                    const int n = g ? g->count : 1;
                    t.hitAt = static_cast<uint32_t>( a->each * ( engine ? 3 : std::min<int>( a->climax ? a->climax : n / 2, n - 1 ) ) );
                    t.end = static_cast<uint32_t>( a->each * n );
                    t.hit = false;
                }
                Sprite * const s = t.shots[l.who];
                if ( !t.hit && t.at >= t.hitAt ) {
                    if ( !t.shot.on ) {
                        t.shot = { true, false, a->is.x + ( engine ? ROCK_X : 247 + a->offset[1][0] ), a->is.y + ( engine ? ROCK_Y : 265 + a->offset[1][1] ), x + HEX_W / 2, y + HEX_H / 2, 0, t.at, t.at + 900, false, s, -1000, 0 };
                        t.arc = true;
                    }
                    touchShot();
                    if ( t.at < t.shot.till ) {
                        /* the original's curve: 0.005 x^2 + b x + c through both ends */
                        const double k = double( t.at - t.shot.from ) / ( t.shot.till - t.shot.from ), w = t.shot.x1 - t.shot.x0, u = w * k;
                        t.shot.x = static_cast<int>( t.shot.x0 + u ) - s->fullW / 2;
                        t.shot.y = static_cast<int>( t.shot.y0 + 0.005 * u * ( u - w ) + ( t.shot.y1 - t.shot.y0 ) * k ) - s->fullH / 2;
                        t.shot.frame = static_cast<int>( t.at / 60 ) % s->frames;
                        touchShot();
                        return false;
                    }
                    t.shot.on = false;
                    t.hit = true;
                    boom( l, t.at );
                    soundPlay( l.sum ? "WALLHIT" : "WALLMISS" );
                    t.end = std::max<uint32_t>( t.end, t.at + 60 * ( l.sum ? t.boom : t.dust )->frames );
                    say( !l.sum ? "The shot does no harm to the walls" : l.killed ? "%s is damaged" : "%s is destroyed!", partName( l.from ) );
                }
                if ( t.hit )
                    flashStep();
                if ( !t.hit || t.at < t.end )
                    return false;
                t.flashes = 0;
                break;
            }
            case TOLD_QUAKE: {
                if ( begins ) {
                    t.end = 60 * t.boom->frames;
                    for ( int e = t.event; e < t.fight.tells && t.fight.tell[e].what == TOLD_QUAKE; ++e )
                        boom( t.fight.tell[e], 0 );
                    say( "The walls tremble" );
                }
                flashStep();
                if ( t.at < t.end )
                    return false;
                while ( next() && next()->what == TOLD_QUAKE )
                    ++t.event;
                t.flashes = 0;
                break;
            }
            case TOLD_DRAIN:
                if ( begins ) {
                    a->is.many = l.many;
                    soundPlay( "DRAINLIF" );
                    say( "%s drain %d life%s", nameOf( l.who, l.many ), l.sum, l.killed ? ", and some rise from the dead" : "" );
                }
                break;
            case TOLD_HEAL:
                if ( begins ) {
                    soundPlay( "REGENER" );
                    say( "%s regenerate %d of life", nameOf( l.who, l.many ), l.sum );
                }
                break;
            case TOLD_TENT:
                if ( begins ) {
                    soundPlay( "REGENER" );
                    say( "The %s heals the %s of %d damage", nameOf( l.who, 1 ), nameOf( l.whom, l.many ), l.sum );
                    int x, y;
                    corner( l.to, x, y );
                    flashAt( t.cross, l.to, middle( l.whom ) - x, false, 0 );
                    t.end = t.flashes ? t.flash[0].each * t.flash[0].s->frames : 300;
                }
                flashStep();
                if ( t.at < t.end )
                    return false;
                t.flashes = 0;
                break;
            case TOLD_WAIT:
                if ( begins )
                    say( "The %s pause%s, and wait%s for a better time to act", nameOf( l.who, l.many ), l.many == 1 ? "s" : "", l.many == 1 ? "s" : "" );
                break;
            case TOLD_DEFEND:
                if ( begins )
                    say( "The %s defend%s", nameOf( l.who, l.many ), l.many == 1 ? "s" : "" );
                break;
            case TOLD_MORALE:
            case TOLD_FREEZE:
            case TOLD_LUCK:
            case TOLD_DEATH_BLOW:
                if ( begins ) {
                    const char * const n = nameOf( l.who, l.many );
                    soundPlay( l.what == TOLD_MORALE ? "GOODMRLE" : l.what == TOLD_FREEZE ? "BADMRLE" : l.what == TOLD_LUCK ? "GOODLUCK" : "DEATHBLO" );
                    if ( l.what == TOLD_MORALE )
                        say( "High morale enables the %s to attack again", n );
                    else if ( l.what == TOLD_FREEZE )
                        say( "Low morale causes the %s to freeze in panic", n );
                    else if ( l.what == TOLD_LUCK )
                        say( "Good luck shines on the %s", n );
                    else
                        say( "The %s strike%s a deadly blow", n, l.many == 1 ? "s" : "" );
                }
                if ( t.at < 600 )
                    return false;
                break;
            case TOLD_ROUND:
                if ( begins )
                    say( "Round %d", l.sum );
                break;
            case TOLD_CAST: {
                constexpr uint32_t THROWS = 450; /* when the hero's hand is up */
                if ( begins ) {
                    const bool right = l.killed;
                    const char * const name = a ? nameOf( l.who, l.many ) : right ? t.right : t.left;
                    if ( Actor & hero = right ? t.rival : t.hero; !a && hero.s )
                        play( hero, 4, 100 );
                    if ( a )
                        play( *a, groupOf( *a, SPECIAL ) ? SPECIAL : groupOf( *a, SHOT + 1 ) ? SHOT + 1 : ATTACK + 1, FRAME_MS );
                    const char * const verb = a && l.many > 1 ? "cast" : "casts";
                    const int j = l.to < HEXES ? t.fight.at( l.to ) : -1;
                    if ( a && l.sum == ANIMATE_DEAD )
                        say( "The %s raise%s demons from the dead!", name, l.many > 1 ? "" : "s" );
                    else if ( j >= 0 && !wideArea( l.sum ) )
                        say( "%s %s %s on the %s", name, verb, worldSpell( l.sum ).name, nameOf( j, 2 ) );
                    else
                        say( "%s %s %s", name, verb, worldSpell( l.sum ).name );
                    t.hit = t.spoken = false;
                    t.end = THROWS;
                    if ( t.flies && l.to < HEXES ) {
                        int x, y;
                        corner( l.to, x, y );
                        t.shot = { true, false, a ? middle( l.who ) + HEX_W / 2 : right ? GAME_W - 62 : 62, a ? a->is.y + 210 : 60, x + HEX_W / 2, y + ( j >= 0 ? 4 : HEX_H / 2 ), 0, THROWS, THROWS + 450, right, t.flies, 0, 0 };
                        t.shot.x = -1000; /* not yet */
                        t.end = t.shot.till;
                    }
                    t.hitAt = t.end;
                    sights( l, t.end );
                    for ( int i = 0; i < t.flashes; ++i )
                        t.end = std::max<uint32_t>( t.end, t.flash[i].from + ( t.flash[i].s->frames == 1 ? 350 : t.flash[i].each * t.flash[i].s->frames ) );
                    t.end = std::max( t.end, t.hitAt + 200 );
                }
                if ( !t.spoken && t.at >= THROWS ) {
                    t.spoken = true;
                    spellSound( l.sum );
                }
                if ( t.shot.on ) {
                    touchShot();
                    if ( t.at >= t.shot.till )
                        t.shot.on = false;
                    else if ( t.at >= t.shot.from ) {
                        const int k = static_cast<int>( t.at - t.shot.from ), n = static_cast<int>( t.shot.till - t.shot.from );
                        t.shot.x = t.shot.x0 + ( t.shot.x1 - t.shot.x0 ) * k / n - t.shot.s->fullW / 2;
                        t.shot.y = t.shot.y0 + ( t.shot.y1 - t.shot.y0 ) * k / n - t.shot.s->fullH / 2;
                        t.shot.frame = k / 60 % t.shot.s->frames;
                        touchShot();
                    }
                }
                flashStep();
                /* they fall in the middle of it */
                if ( !t.hit && t.at >= ( t.hitAt + t.end ) / 2 ) {
                    t.hit = true;
                    t.end = std::max( t.end, t.at + hits( false ) ) + 60;
                }
                if ( !t.hit || t.at < t.end )
                    return false;
                while ( next() && blow( next()->what ) )
                    ++t.event;
                spellDrop();
                break;
            }
            case TOLD_KNACK:
                if ( begins ) {
                    static const char * const words[BEASTLY] = { "The %s are turned to stone!", "The %s are poisoned!", "The %s are bound and cannot move!", "The %s fall ill", "The %s are paralyzed!",
                                                                 "The %s grow old!", "", "A bolt of lightning strikes the %s!", "The good spells on the %s are gone", "", "The acid burns the %s: their defense is weaker" };
                    if ( l.whom >= t.fight.count )
                        say( "%s cast%s %s", nameOf( l.who, l.many ), l.many == 1 ? "s" : "", worldSpell( l.sum ).name );
                    else if ( const Tell * const n = next(); n && n->what == TOLD_RESIST )
                        ;
                    else if ( l.sum >= SPELLS )
                        say( words[l.sum - SPELLS], nameOf( l.whom, 2 ) );
                    else
                        say( "%s cast%s %s on the %s", nameOf( l.who, t.actor[l.who].is.many ), t.actor[l.who].is.many == 1 ? "s" : "", worldSpell( l.sum ).name, nameOf( l.whom, 2 ) );
                    if ( const Tell * const n = next(); !n || n->what != TOLD_RESIST )
                        spellSound( l.sum );
                    onEach( t.omen[l.sum], l.sum == THUNDERBOLT || ( l.sum < SPELLS && SIGHTS[l.sum - QUICKSAND].low ), 0, 0 );
                    t.end = std::max<uint32_t>( 300, hits( false ) );
                    for ( int i = 0; i < t.flashes; ++i )
                        t.end = std::max<uint32_t>( t.end, t.flash[i].s->frames == 1 ? 350 : t.flash[i].each * t.flash[i].s->frames );
                }
                flashStep();
                if ( t.at < t.end )
                    return false;
                while ( next() && blow( next()->what ) )
                    ++t.event;
                t.flashes = 0;
                break;
            case TOLD_LEECH:
                if ( begins )
                    soundPlay( "MANADRAI" );
                if ( begins )
                    say( l.killed ? "%s give%s their hero %d of the enemy's spell points" : "%s drain%s %d spell points of the enemy's hero", nameOf( l.who, l.many ), l.many == 1 ? "s" : "", l.sum );
                if ( t.at < 300 )
                    return false;
                break;
            case TOLD_FEAR:
                if ( begins )
                    soundPlay( "FEAR" );
                if ( begins )
                    say( "The %s %s frozen with fear of the dragon", nameOf( l.who, l.many ), l.many == 1 ? "is" : "are" );
                if ( t.at < 600 )
                    return false;
                break;
            case TOLD_TRAP: {
                if ( begins ) {
                    say( !l.sum ? t.fight.siege.type == 3 ? "The %s come into the lava" : "The %s come into the moat" : l.sum == QUICKSAND ? "The %s sink into the quicksand" : l.sum == LAND_MINE ? "The %s step on a land mine!" : "The %s are burnt by the wall of fire", nameOf( l.who, 2 ) );
                    put( l.who, l.to );
                    if ( l.sum )
                        soundPlay( l.sum == QUICKSAND ? "QUIKSAND" : l.sum == LAND_MINE ? "LANDKILL" : "FIREWALL" );
                    if ( l.sum == LAND_MINE )
                        flashAt( t.blast, l.to, 0, true, 0 );
                    t.end = std::max<uint32_t>( 300, l.sum == QUICKSAND ? 0 : hits( false ) );
                    for ( int i = 0; i < t.flashes; ++i )
                        t.end = std::max<uint32_t>( t.end, t.flash[i].each * t.flash[i].s->frames );
                }
                flashStep();
                if ( t.at < t.end )
                    return false;
                while ( next() && blow( next()->what ) )
                    ++t.event;
                t.flashes = 0;
                break;
            }
            case TOLD_JUMP:
                a->left = t.fight.f[l.who].side == 1;
                put( l.who, l.to );
                break;
            case TOLD_COME:
                if ( begins ) {
                    a->hidden = false;
                    a->is.many = l.many;
                    put( l.who, l.to );
                    say( "%u %s join%s the battle", l.many, nameOf( l.who, l.many ), l.many == 1 ? "s" : "" );
                }
                if ( t.at < 300 )
                    return false;
                break;
            case TOLD_GO:
                a->hidden = true;
                if ( t.fight.f[l.who].gone ) /* it became demons */
                    break;
                say( "The clone of the %s is no more", nameOf( l.who, 2 ) );
                break;
            case TOLD_SPOTS:
                touchSpots();
                touch( 0, 0, GAME_W, FIELD_H );
                memcpy( t.spot, t.fight.spot, sizeof t.spot );
                t.spots = t.fight.spots;
                if ( t.fight.stones && ground() )
                    touch( 0, 0, GAME_W, FIELD_H );
                break;
            default:
                break;
            }
            t.at = 0;
            return true;
        }

        /* what was asked is told from the beginning */
        void tellAnew()
        {
            t.fight.tells = 0;
            t.event = 0;
            t.at = 0;
            t.begun = false;
            t.pause = 0;
            t.ponders = false;
            if ( t.idle ) { /* the hexes he could go to are not shown while something happens */
                t.idle = false;
                touch( 0, 0, GAME_W, GAME_H );
            }
        }
        Sprite * get( const char * name )
        {
            char s[16];
            snprintf( s, sizeof s, "%s.def", name );
            return spriteLoad( t.a->sprites, s );
        }
        /* the pictures for what happened: newcomers from before on, what creatures do, and the spell that was cast */
        void dress( const int before )
        {
            bool any = before != t.fight.count;
            for ( int i = before; i < t.fight.count; ++i ) {
                Actor & a = t.actor[i];
                const int who = t.fight.f[i].who;
                a = {};
                a.hidden = true;
                a.s = get( CREATURE_DEF[who] );
                a.walk = a.attack = 100;
                a.rest = 3000;
                if ( NATURES[who].missile != 255 )
                    t.shots[i] = get( MISSILES[NATURES[who].missile] );
                hold( a );
            }
            readMoves( t.a->pictures, before );
            const Tell * cast = nullptr;
            for ( int e = 0; e < t.fight.tells; ++e ) {
                const Tell & l = t.fight.tell[e];
                if ( l.what == TOLD_CAST && !cast )
                    cast = &l;
                if ( l.what != TOLD_KNACK || t.omen[l.sum][0] )
                    continue;
                static const char * const beastly[BEASTLY] = { "", "sp11_", "sp02_", "sp05_", "sp10_", "sp01_", "", "c03spa0", "c05spw", "", "c17spw0" };
                const char * const first = l.sum < SPELLS ? SIGHTS[l.sum - QUICKSAND].first : beastly[l.sum - SPELLS];
                const char * const second = l.sum < SPELLS ? SIGHTS[l.sum - QUICKSAND].second : l.sum == THUNDERBOLT ? "c11spa1" : "";
                any |= first[0] != 0;
                t.omen[l.sum][0] = first[0] ? get( first ) : nullptr;
                t.omen[l.sum][1] = second[0] ? get( second ) : nullptr;
            }
            if ( cast ) {
                const int id = cast->sum, hex = cast->to;
                const Sight & s = SIGHTS[id - QUICKSAND];
                t.marked = spritesMark();
                t.sight[0] = s.first[0] ? get( s.first ) : nullptr;
                t.sight[1] = s.second[0] ? get( s.second ) : nullptr;
                if ( s.fly[0] && hex < HEXES ) {
                    const bool beast = cast->who < t.fight.count;
                    int x, y;
                    corner( hex, x, y );
                    char name[9];
                    strcpy( name, s.fly );
                    char & last = name[strlen( name ) - 1];
                    const int from = beast ? middle( cast->who ) + HEX_W / 2 : cast->killed ? GAME_W - 62 : 62, high = beast ? t.actor[cast->who].is.y + 210 : 60;
                    const double a = std::atan2( std::abs( double( x + HEX_W / 2 - from ) ), double( std::max( 1, y + 4 - high ) ) ); /* from straight down */
                    if ( last == '0' )
                        last = a >= 1.5 ? '0' : a >= 1.2 ? '1' : a >= 0.9 ? '2' : a >= 0.6 ? '3' : '4';
                    else
                        strcat( name, "0" );
                    t.flies = get( name );
                }
                any = true;
            }
            if ( any )
                swapSync();
        }
        void order( const Order & o )
        {
            tellAnew();
            const int before = t.fight.count;
            t.fight.act( o );
            dress( before );
        }

        void spellEnd()
        {
            if ( t.spell )
                touch( 0, 0, GAME_W, GAME_H );
            t.spell = 0;
            t.first = NO_HEX;
        }

        /* all that it needs is loaded, then it is cast */
        void castNow( const int id, const int hex, const int to )
        {
            spellEnd();
            tellAnew();
            const int before = t.fight.count, g = t.fight.grade( t.fight.team( t.fight.now ), id );
            if ( !t.fight.castSpell( id, hex, to ) )
                return;
            if ( id <= FIRE_WALL ) {
                t.laid[id - QUICKSAND] = get( id == QUICKSAND ? "c17spe1" : id == LAND_MINE ? "c09spf1" : id == FIRE_WALL ? "c07spf61" : g > 1 ? "c15spe10" : "c15spe1" );
                if ( id == LAND_MINE )
                    t.blast = get( "c09spf3" );
            }
            dress( before );
            swapSync();
        }

        /* ---- the pointer ---- */
        void aimAt( Aim & a, const int x, const int y )
        {
            const Fight & f = t.fight;
            a = { 6, false, { DO_DEFEND, 0, 0 }, -1, -1, -1, 0, {} };
            if ( y >= FIELD_H || t.over )
                return;
            a.frame = 0;
            const int hex = hexAt( x, y ), at = hex < 0 ? -1 : f.at( hex );
            a.about = at;
            if ( !battleWaits() )
                return;
            if ( f.aiming() ) {
                a.frame = 6;
                a.about = -1;
                if ( const int p = wallAt( x, y ); p >= 0 )
                    a = { 16, true, { DO_BREAK, 0, PART_HEX[p] }, -1, -1, -1, 0, {} };
                return;
            }
            const int now = f.now;
            if ( f.arranging && at >= 0 ) {
                a.frame = 5;
                if ( f.f[at].side == f.f[now].side && at != now && !f.machine( at ) )
                    a = { 6, true, { DO_PICK, 0, static_cast<uint8_t>( hex ) }, at, -1, -1, 0, {} };
                return;
            }
            if ( const int p = t.spell || at >= 0 || !f.canBreak( now ) ? -1 : wallAt( x, y ); p >= 0 ) {
                a = { 16, true, { DO_BREAK, 0, PART_HEX[p] }, -1, -1, -1, 0, {} };
                return;
            }
            if ( hex < 0 )
                return;
            if ( t.spell ) {
                const bool second = t.first != NO_HEX;
                if ( at < 0 && ( t.spell == RESURRECTION || t.spell == ANIMATE_DEAD || t.spell == SACRIFICE ) && !second )
                    a.about = f.lying( hex, t.me );
                if ( !( second ? f.aimsNext( t.spell, t.first, hex ) : f.aims( t.spell, hex ) ) )
                    return;
                a.act = true;
                a.frame = static_cast<uint8_t>( SPELL_POINTER + t.clock / 80 % std::max<int>( t.wand->frames, 1 ) );
                a.order.to = static_cast<uint8_t>( hex );
                if ( f.wants( t.spell ) == WANTS_HEX )
                    a.hexes = static_cast<uint8_t>( f.area( t.spell, f.grade( t.me, t.spell ), hex, a.area ) );
                else if ( at < 0 )
                    a.area[a.hexes++] = static_cast<uint8_t>( hex );
                return;
            }
            if ( at >= 0 && f.canHeal( at ) ) {
                a = { 17, true, { DO_HEAL, 0, static_cast<uint8_t>( hex ) }, at, -1, -1, 0, {} };
                return;
            }
            if ( !( t.fists && f.f[now].who == FAERIE ) && f.canTrick( hex ) ) {
                a = { static_cast<uint8_t>( SPELL_POINTER + t.clock / 80 % std::max<int>( t.wand->frames, 1 ) ), true, { DO_TRICK, 0, static_cast<uint8_t>( hex ) }, at >= 0 ? at : f.lying( hex, t.me ), -1, -1, 0, {} };
                if ( at < 0 )
                    a.area[a.hexes++] = static_cast<uint8_t>( hex );
                return;
            }
            if ( at >= 0 && !f.foe( now, at ) ) {
                a.frame = 5;
                return;
            }
            if ( at >= 0 && f.canShoot( now ) ) {
                a = { static_cast<uint8_t>( f.farAway( now, at ) || f.walled( now, at ) ? 15 : 3 ), true, { DO_SHOOT, f.f[now].at, static_cast<uint8_t>( hex ) }, at, -1, -1, 0, {} };
                return;
            }
            if ( at >= 0 ) { /* from the side the pointer is at, or the nearest to it that can be come to */
                static const uint8_t frame[6] = { 9, 10, 11, 12, 7, 8 };
                static const int8_t way[6][2] = { { -22, -42 }, { 22, -42 }, { 44, 0 }, { 22, 42 }, { -22, 42 }, { -44, 0 } };
                int cx, cy;
                corner( hex, cx, cy );
                const double px = x - cx - 22, py = y - cy - 26;
                double best = -1e9;
                a.frame = 5;
                for ( int d = 0; d < 6; ++d ) {
                    const int n = hexNear( hex, d );
                    const double near = ( px * way[d][0] + py * way[d][1] ) / std::sqrt( double( way[d][0] * way[d][0] + way[d][1] * way[d][1] ) );
                    if ( n < 0 || near <= best )
                        continue;
                    const int heads[2] = { n, wide( now ) ? ( f.f[now].side ? n - 1 : n + 1 ) : -1 };
                    for ( const int h : heads )
                        if ( h >= 0 && f.canStrike( h, hex ) ) {
                            best = near;
                            a = { frame[d], true, { DO_STRIKE, static_cast<uint8_t>( h ), static_cast<uint8_t>( hex ) }, at, h, f.tail( now, h ), 0, {} };
                            break;
                        }
                }
                return;
            }
            const int heads[2] = { hex, wide( now ) ? ( f.f[now].side ? hex - 1 : hex + 1 ) : -1 };
            for ( const int h : heads )
                if ( h >= 0 && hexField( h ) && h != f.f[now].at && f.canGo( h ) ) {
                    a = { static_cast<uint8_t>( f.nature( now ).does & FLIES ? 2 : 1 ), true, { DO_MOVE, static_cast<uint8_t>( h ), NO_HEX }, -1, h, f.tail( now, h ), 0, {} };
                    return;
                }
        }

        void touchHex( const int hex )
        {
            int x, y;
            if ( hex < 0 )
                return;
            corner( hex, x, y );
            touch( x, y, HEX_W, HEX_H );
        }

        void aim()
        {
            Aim a;
            aimAt( a, t.mouseX, t.mouseY );
            char s[sizeof t.hover] = "";
            const Fight & f = t.fight;
            if ( t.spell && a.act ) {
                const char * const name = worldSpell( t.spell ).name;
                const int hurts = a.about >= 0 && spellMood( t.spell ) < 0 && worldSpell( t.spell ).power && t.spell != HYPNOTIZE
                                      ? f.spellDamage( t.spell, f.grade( t.me, t.spell ), t.me, a.about )
                                      : 0;
                if ( t.spell == SACRIFICE )
                    snprintf( s, sizeof s, t.first == NO_HEX ? "Raise the %s: then choose who is sacrificed" : "Sacrifice the %s", nameOf( a.about, 2 ) );
                else if ( t.spell == TELEPORT )
                    snprintf( s, sizeof s, t.first == NO_HEX ? "Teleport the %s" : "Teleport here", a.about < 0 ? "" : nameOf( a.about, 2 ) );
                else if ( hurts && f.wants( t.spell ) == WANTS_STACK )
                    snprintf( s, sizeof s, "Cast %s on the %s (%d damage)", name, nameOf( a.about, 2 ), hurts );
                else if ( a.about >= 0 && f.wants( t.spell ) != WANTS_HEX )
                    snprintf( s, sizeof s, "Cast %s on the %s", name, nameOf( a.about, 2 ) );
                else
                    snprintf( s, sizeof s, "Cast %s here", name );
            }
            else if ( t.spell && ( t.over_ < 0 || t.over_ >= BUTTONS ) )
                snprintf( s, sizeof s, "%s: choose %s, Esc: not now", worldSpell( t.spell ).name,
                          t.first != NO_HEX ? t.spell == TELEPORT ? "where to" : "the sacrifice" : f.wants( t.spell ) == WANTS_HEX ? "a place" : f.wants( t.spell ) == WANTS_STONE ? "an obstacle" : "a target" );
            else if ( a.act && a.order.what == DO_BREAK )
                snprintf( s, sizeof s, f.aiming() ? "Aim the catapult here" : "Shoot at the walls" );
            else if ( f.aiming() && battleWaits() && t.over_ < 0 )
                snprintf( s, sizeof s, "Aim the catapult: choose a part of the walls" );
            else if ( a.act && a.order.what == DO_HEAL )
                snprintf( s, sizeof s, "Apply first aid to the %s", nameOf( a.about, 2 ) );
            else if ( a.act && a.order.what == DO_TRICK ) {
                const int id = f.trickSpell( f.now ), who = f.f[f.now].who;
                if ( who == PIT_LORD )
                    snprintf( s, sizeof s, "Raise %d demons out of the %s", f.demons( a.about ), nameOf( a.about, 2 ) );
                else if ( who == FAERIE )
                    snprintf( s, sizeof s, "Cast a spell on the %s (F: attack them)", nameOf( a.about, 2 ) );
                else
                    snprintf( s, sizeof s, "Cast %s on the %s", id ? worldSpell( id ).name : "a spell", nameOf( a.about, 2 ) );
            }
            else if ( a.act && a.order.what == DO_PICK )
                snprintf( s, sizeof s, "Place the %s", nameOf( a.about, 2 ) );
            else if ( a.act && a.order.what == DO_MOVE )
                snprintf( s, sizeof s, "%s the %s here", f.nature( f.now ).does & FLIES ? "Fly" : "Move", nameOf( f.now, f.f[f.now].many ) );
            else if ( a.act ) {
                int low, high;
                const bool shot = a.order.what == DO_SHOOT;
                f.guess( f.now, a.about, shot, shot ? 0 : f.far[a.order.to], low, high );
                char left[24] = "";
                if ( shot && f.fed( f.now ) )
                    snprintf( left, sizeof left, "ammo cart, " );
                else if ( shot )
                    snprintf( left, sizeof left, "%d shot%s left, ", f.f[f.now].shots, f.f[f.now].shots == 1 ? "" : "s" );
                snprintf( s, sizeof s, low == high ? "%s %s (%s%d damage)" : "%s %s (%s%d-%d damage)", shot ? "Shoot" : "Attack", nameOf( a.about, f.f[a.about].many ), left, low, high );
            }
            else if ( a.about >= 0 && battleWaits() )
                snprintf( s, sizeof s, "View the %s", nameOf( a.about, f.f[a.about].many ) );
            else if ( t.over_ >= 0 && t.over_ < BUTTONS && !t.over ) {
                static const char * const names[BUTTONS] = { "", "There is nobody to surrender to", "Retreat from the battle", "Let the computer fight", "", "Wait", "Defend", "", "" };
                snprintf( s, sizeof s, "%s", t.over_ != CAST ? names[t.over_] : !t.fight.side[t.me].book ? "There is no book of magic" : t.fight.cast[t.me] ? "One spell a round" : "Cast a spell" );
            }
            if ( strcmp( s, t.hover ) ) {
                strcpy( t.hover, s );
                touch( 212, 560, 412, 36 );
            }
            if ( a == t.aim )
                return;
            if ( a.hex != t.aim.hex || a.tail != t.aim.tail )
                for ( const int h : { t.aim.hex, t.aim.tail, a.hex, a.tail } )
                    touchHex( h );
            if ( a.hexes != t.aim.hexes || memcmp( a.area, t.aim.area, a.hexes ) ) {
                for ( int i = 0; i < t.aim.hexes; ++i )
                    touchHex( t.aim.area[i] );
                for ( int i = 0; i < a.hexes; ++i )
                    touchHex( a.area[i] );
            }
            if ( a.about != t.aim.about && a.about >= 0 && t.idle ) {
                Actor & o = t.actor[a.about];
                if ( o.group == HOLDING && groupOf( o, FIDGET ) )
                    play( o, FIDGET, 100 );
            }
            t.aim = a;
        }

        void about( const int i )
        {
            const Fighter & o = t.fight.f[i];
            const Creature & c = worldCreature( o.who );
            const FightSide & s = t.fight.side[o.side];
            const int times = t.fight.machine( i ) ? s.attack + 1 : 1; /* the ballista's blows */
            snprintf( t.title, sizeof t.title, "%s", nameOf( i, o.many ) );
            int n = snprintf( t.says, sizeof t.says, "%u of %u, the first has %d of %u life\nAttack %u%+d, defense %u%+d\nDamage %u-%u, speed %d", o.many, o.was, o.hp, t.fight.full( i ), c.attack,
                              s.attack, c.defense, s.defense, c.low * times, c.high * times, t.fight.speed( i ) );
            if ( c.shots )
                n += snprintf( t.says + n, sizeof t.says - n, ", shots %u", o.shots );
            n += snprintf( t.says + n, sizeof t.says - n, "\nMorale %+d%s%s", t.fight.spirits( i ), o.defends ? ", defends" : "", o.waited && !o.acted ? ", waits" : "" );
            if ( o.rays )
                n += snprintf( t.says + n, sizeof t.says - n, "\nDefense -%d for the whole battle", o.rays );
            for ( int k = 0; k < ILLS; ++k )
                if ( o.ill[k] )
                    n += snprintf( t.says + n, sizeof t.says - n, o.ill[k] == 255 ? "\n%s" : "\n%s: %d round%s", worldSpell( STONE_GAZE + k ).name, o.ill[k], o.ill[k] == 1 ? "" : "s" );
            for ( int k = 0; k < CHARMS && n < static_cast<int>( sizeof t.says ) - 60; ++k )
                if ( o.turns[k] == 255 )
                    n += snprintf( t.says + n, sizeof t.says - n, "\n%s", worldSpell( SHIELD + k ).name );
                else if ( o.turns[k] )
                    n += snprintf( t.says + n, sizeof t.says - n, "\n%s: %d round%s", worldSpell( SHIELD + k ).name, o.turns[k], o.turns[k] == 1 ? "" : "s" );
            t.told = true;
        }

        constexpr int SKELETON = 56;
        /* both sides are persons: the one whose stack it is commands */
        void sits( const int side )
        {
            if ( side == t.me )
                return;
            t.me = side;
            std::swap( t.own, t.foe );
            touch( 0, FIELD_H, GAME_W, GAME_H - FIELD_H );
        }
        void finish()
        {
            Fight & f = t.fight;
            if ( t.both )
                sits( f.winner );
            t.over = true;
            t.experience = 0;
            for ( int i = 0; i < f.count; ++i )
                if ( f.f[i].side != f.winner )
                    t.experience += f.f[i].guest ? 0 : ( f.f[i].was - f.f[i].many + f.f[i].risen ) * worldCreature( f.f[i].who ).hp;
            const bool won = f.winner == t.me;
            cuesFought( won ? ( t.me && f.siege.fort ? "Defend Castle" : "Win Battle" ) : f.sold ? "Surrender Battle" : f.fled ? "Retreat Battle" : t.me && f.siege.fort ? "LoseCastle" : "LoseCombat" );
            const char * const name = t.me ? t.right : t.left;
            t.experience = won && t.own ? worldLearnt( *t.own, t.experience ) : 0;
            t.raised = { NOBODY, 0 };
            t.spells = won && t.own ? eagleEye( f, t.me, *t.own, t.learnt ) : 0;
            const int skill = f.side[t.me].can[NECROMANCY], cloak = f.side[t.me].betterDead;
            if ( ( skill || cloak ) && won ) {
                static const uint8_t DEAD[4] = { SKELETON, 58, 60, 64 }; /* with the cloak: walking dead, wights, liches */
                const int who = DEAD[cloak ? skill : 0], full = worldCreature( who ).hp;
                int life = 0;
                for ( int i = 0; i < f.count; ++i )
                    if ( f.f[i].side != t.me && !f.f[i].guest )
                        life += ( f.f[i].was - f.f[i].many + f.f[i].risen ) * std::min<int>( full, worldCreature( f.f[i].who ).hp );
                const int part = std::min( f.side[t.me].more( NECROMANCY, 10 * skill ) + f.side[t.me].raising, 100 );
                t.raised = { static_cast<uint16_t>( who ), static_cast<uint16_t>( std::max( 1, std::min( static_cast<int>( int64_t( life ) * part / 100 / full ), 9999 ) ) ) };
            }
            if ( won && !t.own )
                snprintf( t.ending, sizeof t.ending, f.fled ? "The enemy has fled!" : "A glorious victory!" );
            else if ( won ) {
                int n = snprintf( t.ending, sizeof t.ending, "%s\nFor valor in combat, %s receives %d experience.", f.fled ? "The enemy has fled!" : "A glorious victory!", name, t.experience );
                if ( t.raised.many )
                    n += snprintf( t.ending + n, sizeof t.ending - n, "\nNecromancy raises %u of the enemy's dead as %s.", t.raised.many,
                              t.raised.many == 1 ? worldCreature( t.raised.who ).name : worldCreature( t.raised.who ).plural );
                for ( int i = 0; i < t.spells && n < static_cast<int>( sizeof t.ending ) - 100; ++i )
                    n += snprintf( t.ending + n, sizeof t.ending - n, i ? "%s%s" : "\nThrough eagle-eyed observation, %s is able to learn %s", i ? i + 1 == t.spells ? " and " : ", " : name, worldSpell( t.learnt[i] ).name );
            }
            else if ( f.sold )
                snprintf( t.ending, sizeof t.ending, "%s surrenders to the enemy, and departs in shame.", name );
            else if ( f.fled )
                snprintf( t.ending, sizeof t.ending, "The cowardly %s flees from battle.", name );
            else
                snprintf( t.ending, sizeof t.ending, t.own ? "Your forces suffer a bitter defeat, and %s abandons your cause." : "Your forces suffer a bitter defeat, and %s is lost.", name );
            t.hover[0] = 0;
            touchAll();
        }

        void readMoves( const Lod & lod, const int first )
        {
            uint32_t n = 0;
            const bool towers = !first && t.fight.siege.fort;
            if ( first == t.fight.count )
                return;
            uint8_t * const p = lod.load( "cranim.txt", n );
            int who = 0;
            for ( uint32_t i = 0, line = 0; p && i < n; ++line ) {
                uint32_t e = i;
                while ( e < n && p[e] != '\n' )
                    ++e;
                char s[160];
                const uint32_t k = std::min<uint32_t>( e - i, sizeof s - 1 );
                memcpy( s, p + i, k );
                s[k] = 0;
                i = e + 1;
                if ( line < 2 || s[0] < '0' || s[0] > '9' )
                    continue;
                double v[24] = {};
                const char * c = s;
                for ( int f = 0; f < 24 && *c; ++f ) {
                    v[f] = atof( c );
                    while ( *c && *c != '\t' )
                        ++c;
                    c += *c == '\t';
                }
                for ( int f = first; f < t.fight.count + 3 * towers; ++f )
                    if ( ( f < t.fight.count ? static_cast<int>( t.fight.f[f].who ) : static_cast<int>( SIEGES[t.fight.siege.type].shooter ) ) == who ) {
                        Actor & a = f < t.fight.count ? t.actor[f] : t.tower[f - t.fight.count];
                        a.walk = static_cast<uint16_t>( std::max( 20.0, v[1] * 100 ) );
                        a.attack = static_cast<uint16_t>( std::max( 20.0, v[2] * 100 ) );
                        for ( int o = 0; o < 6; ++o )
                            a.offset[o / 2][o % 2] = static_cast<int8_t>( v[4 + o] );
                        a.climax = static_cast<uint8_t>( v[23] );
                    }
                ++who;
            }
            bigFree( p );
        }

        constexpr uint8_t LIGHTS[][3] = { { 255, 128, 32 }, { 255, 230, 90 }, { 96, 150, 255 }, { 190, 225, 255 }, { 80, 230, 90 }, { 200, 80, 230 } };
        uint32_t baked; /* the stones in it: bits */
        void cliffs()
        {
            static Image cliff H3_COLD;
            for ( int i = 0; i < t.fight.stones; ++i )
                if ( const Obstacle & o = OBSTACLES[t.fight.stone[i].kind]; o.whole ) {
                    char name[16];
                    snprintf( name, sizeof name, "%s.pcx", o.name );
                    if ( cliff.load( t.a->pictures, name, true ) )
                        cliff.remap();
                    cliff.draw( { t.back.px, t.back.w, 0, 0, t.back.w, t.back.h }, o.w, o.h );
                    cliff.drop();
                }
        }

        /* the plate again, with the violet of another colour */
        void plateLike( Image & to, const int r, const int g, const int b )
        {
            to.drop();
            to.px = static_cast<uint8_t *>( bigAlloc( static_cast<uint32_t>( t.plate.w * t.plate.h ) ) );
            if ( !to.px )
                return;
            to.w = t.plate.w;
            to.h = t.plate.h;
            for ( int i = 0; i < to.w * to.h; ++i ) {
                const uint8_t * const c = palette[t.plate.px[i]];
                const int light = c[2];
                to.px[i] = c[2] > c[1] + 24 ? paletteNearest( r * light / 255, g * light / 255, b * light / 255 ) : t.plate.px[i];
            }
        }

        /* the hexes' lines and what lies on the ground become part of the field */
        void bake()
        {
            baked = 0;
            Image & k = t.back;
            if ( t.fight.siege.fort )
                for ( const int p : { static_cast<int>( MOAT ), static_cast<int>( BANK ), static_cast<int>( BACK_WALL ) } ) {
                    const auto & at = SIEGES[t.fight.siege.type].at[p];
                    t.piece[p].draw( { k.px, k.w, 0, 0, k.w, k.h }, at[0], at[1] );
                    t.piece[p].drop();
                }
            for ( int h = 0; h < HEXES; ++h ) {
                int x, y, from, to;
                if ( !hexField( h ) )
                    continue;
                corner( h, x, y );
                for ( int i = 0; i < HEX_H && y + i < k.h; ++i ) { /* the last row is longer than the picture */
                    span( i, from, to );
                    uint8_t * p = k.px + ( y + i ) * k.w + x;
                    /* each line once: the right ones are the next hexes' left ones */
                    const bool lastCol = h % HEX_COLS == HEX_COLS - 2, slope = i < 11 || i > 40;
                    const bool below = row( h ) == HEX_ROWS - 1 || ( i > 40 && ( ( h % HEX_COLS == 1 && row( h ) % 2 ) || ( lastCol && row( h ) % 2 == 0 ) ) );
                    if ( i > 40 && !below )
                        continue;
                    p[from] = shade[0][p[from]];
                    if ( slope || lastCol )
                        p[to] = shade[0][p[to]];
                }
            }
            const Band all = { k.px, k.w, 0, 0, k.w, k.h };
            for ( int i = 0; i < t.fight.stones; ++i ) {
                const Obstacle & o = OBSTACLES[t.fight.stone[i].kind];
                if ( o.whole || o.front || !t.stones[i] || t.fight.stone[i].gone )
                    continue;
                int x, y;
                corner( t.fight.stone[i].at, x, y );
                draw( all, *t.stones[i], 0, x, y + 42 - 42 * o.h );
                baked |= 1u << i;
            }
        }

        /* a stone that lay on it is gone: the ground is made anew. false: nothing to do */
        bool ground()
        {
            bool gone = false;
            for ( int i = 0; i < t.fight.stones; ++i )
                gone |= t.fight.stone[i].gone && baked >> i & 1;
            if ( !gone )
                return false;
            if ( t.back.load( t.a->pictures, t.field ) )
                t.back.remap();
            if ( !t.back.px )
                return true;
            cliffs();
            bake();
            return true;
        }
    }

    /* the two sides, and what is known of them */
    static void begin( const Archives & a, const Battle & what )
    {
        t.a = &a;
        t.armed = t.over_ = t.marked = -1;
        t.first = NO_HEX;
        t.luck = what.seed | 1;
        t.aim.about = t.aim.hex = t.aim.tail = -1;
        const Hero & h = what.left ? *what.left : world().hero();
        t.me = what.mine;
        t.both = what.both;
        t.own = t.me ? what.hero : &h;
        FightSide side[2] = { fightSide( h ), what.hero ? fightSide( *what.hero ) : FightSide{} };
        worldAtHome( side[1], what );
        for ( int s = 0; s < 2; ++s )
            memcpy( side[s].army, what.army[s], sizeof side[s].army );
        side[1].noMagic = what.hush;
        t.foe = t.me ? &h : what.hero;
        t.thought[0] = t.thought[1] = -1;
        t.fight.begin( side[0], side[1], what.ground, what.field, what.seed, what.siege, what.around );
        memset( t.stood, NO_HEX, sizeof t.stood );
        t.goes = NO_HEX;
        snprintf( t.left, sizeof t.left, "%s", h.name );
        snprintf( t.right, sizeof t.right, "%.31s", what.name );

        static const char * const fields[][3] = { { "drtr", "drmt", "drdd" }, { "des", "des", "des" }, { "grmt", "grtr", "grtr" }, { "snmt", "sntr", "sntr" }, { "swmp", "swmp", "swmp" },
                                                  { "rgh", "rgh", "rgh" },    { "sub", "sub", "sub" }, { "lava", "lava", "lava" }, { "deck", "deck", "deck" } };
        static const char * const special[FIELDS] = { "", "bch", "deck", "cur", "mag", "hg", "ef", "cf", "lp", "ff", "rk", "mc", "boat" };
        snprintf( t.field, sizeof t.field, "cmbk%s.pcx", what.field ? special[what.field] : fields[std::min<int>( what.ground, 8 )][what.seed / 7 % 3] );
        if ( t.fight.siege.fort )
            snprintf( t.field, sizeof t.field, "sg%sback.pcx", SIEGES[t.fight.siege.type].name );
    }

    /* the original's Quick Combat: the computer plays for both, the result is over the map and in its palette */
    static void drawQuick( const Band & b )
    {
        sceneUnder( b );
        drawResult( b );
    }
    static bool quickOpen( const Archives & a, const Battle & what )
    {
        t = {};
        begin( a, what );
        for ( Haste h; !fightOut( t.fight, h, nowUs() + 50000, t.me ); )
            alive();
        if ( t.fight.winner < 0 )
            return false;
        t.cache = cacheSize();
        cacheSize( 0 );
        t.mark = spritesMark();
        t.open = t.quick = true;
        lastError = nullptr;
        bool ok = t.back.load( a.pictures, t.field );
        if ( ok ) { /* the part of it that is seen */
            t.back.remap();
            Image part;
            part.px = static_cast<uint8_t *>( bigAlloc( 256 * 120 ) );
            ok = part.px && t.back.px && t.back.w >= 272 + 256 && t.back.h >= 230 + 120;
            for ( int y = 0; y < 120 && ok; ++y )
                memcpy( part.px + y * 256, t.back.px + ( 230 + y ) * t.back.w + 272, 256 );
            part.w = 256;
            part.h = 120;
            t.back.drop();
            t.back = part;
        }
        char name[16];
        ok = ok && t.result.load( a.pictures, "cpresult.pcx" );
        portraitName( ( what.left ? *what.left : world().hero() ).portrait(), name, sizeof name, true );
        ok = ok && t.face.load( a.pictures, name );
        if ( ok && what.hero ) {
            portraitName( what.hero->portrait(), name, sizeof name, true );
            ok = t.faceTheir.load( a.pictures, name );
        }
        for ( int i = 0, n = 0; ok && i < t.fight.count && n < 3; ++i )
            if ( const Fighter & f = t.fight.f[i]; f.many && f.side == t.fight.winner && !t.fight.machine( i ) ) {
                snprintf( name, sizeof name, "%s.def", CREATURE_DEF[f.who] );
                ok = ( t.actor[i].s = spriteLoad( a.sprites, name ) ) != nullptr;
                ++n;
            }
        ok = ok && ( t.okay = spriteLoad( a.sprites, "iok6432.def" ) ) && ( t.small = spriteLoad( a.sprites, "cprsmall.def" ) ) && ( t.large = spriteLoad( a.sprites, "twcrport.def" ) ) && swapSync();
        for ( Image * const i : { &t.result, &t.face, &t.faceTheir } )
            i->remap();
        if ( !ok || !t.result.px ) {
            battleClose();
            return false;
        }
        cacheGive( t.cache );
        finish();
        sceneWindow( drawQuick, RESULT_X, RESULT_Y, t.result.w, t.result.h );
        touchAll();
        return true;
    }

    int battleSeen( const int who )
    {
        return t.stood[who];
    }
    const Fight & battleFight()
    {
        return t.fight;
    }

    const Hero * battleHero()
    {
        return t.open ? t.own : nullptr;
    }

    bool battleWaits()
    {
        return t.idle && !t.over && !t.automatic;
    }

    bool battleQuick()
    {
        return t.open && t.quick;
    }

    bool battleOpen( const Archives & a, const Battle & what )
    {
        /* two persons fight themselves; and if it finds no end, or no memory, it is seen as all the others */
        if ( prefs.quick && !what.both && quickOpen( a, what ) )
            return true;
        t = {};
        t.cache = cacheSize();
        cacheSize( 0 ); /* its memory is lent to the loading */
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the battle";
            return false;
        }
        t.mark = spritesMark();
        t.cover = sceneCover( nullptr );
        t.open = true;
        begin( a, what );
        const Hero & h = what.left ? *what.left : world().hero();
        const Siege & siege = t.fight.siege;
        const SiegeFacts & walls = SIEGES[siege.type];
        char name[16];
        lastError = nullptr;
        /* the largest pictures first: they take the most memory while they are unpacked */
        bool ok = paletteBegin() && t.back.load( a.pictures, t.field ) && t.result.load( a.pictures, "cpresult.pcx" ) && t.bar.load( a.pictures, "cbar.pcx" )
                  && t.plate.load( a.pictures, "cmnumwin.pcx" );
        /* the walls: whole, worn and broken */
        static const char * const pieces[PIECES] = { "wa6", "wa4", "wa3", "wa1", "drw", "tw2", "tw1", "man", "tpw", "wa5", "wa2", "arch", "moat", "mlip", "tw2c", "tw1c", "manc" };
        for ( int p = 0; ok && siege.fort && p < SHOOTER; ++p ) {
            if ( walls.at[p][0] < 0 || ( siege.fort == 1 && ( p == MOAT || p == BANK ) ) )
                continue;
            const auto one = [&]( Image & to, const char * end ) {
                snprintf( name, sizeof name, "sg%s%s%s.pcx", walls.name, pieces[p], end );
                ok = ok && to.load( a.pictures, name, true );
            };
            if ( p == BACK_WALL )
                one( t.piece[p], siege.type == 1 || ( siege.type >= 4 && siege.type <= 6 ) ? "1" : "l" );
            else if ( p >= PARTS )
                one( t.piece[p], "" );
            else {
                if ( p != THE_GATE )
                    one( t.piece[p], "1" );
                if ( p <= THE_GATE )
                    one( t.worn[p][0], "2" );
                one( t.worn[p][1], p <= THE_GATE ? "3" : "2" );
            }
            alive();
        }
        portraitName( h.portrait(), name, sizeof name, true );
        ok = ok && t.face.load( a.pictures, name );
        if ( ok && what.hero ) {
            portraitName( what.hero->portrait(), name, sizeof name, true );
            ok = t.faceTheir.load( a.pictures, name );
        }
        Image & cliff = t.cliff;
        for ( int i = 0; ok && i < t.fight.stones; ++i ) {
            const Obstacle & o = OBSTACLES[t.fight.stone[i].kind];
            snprintf( name, sizeof name, "%s.%s", o.name, o.whole ? "pcx" : "def" );
            if ( o.whole )
                ok = cliff.load( a.pictures, name, true );
            else
                ok = ( t.stones[i] = spriteLoad( a.sprites, name ) ) != nullptr;
        }
        for ( int i = 0; ok && i < t.fight.count; ++i ) {
            const int who = t.fight.f[i].who;
            snprintf( name, sizeof name, "%s.def", CREATURE_DEF[who] );
            ok = ( t.actor[i].s = spriteLoad( a.sprites, name ) ) != nullptr;
            if ( ok && NATURES[who].missile != 255 ) {
                snprintf( name, sizeof name, "%s.def", MISSILES[NATURES[who].missile] );
                ok = ( t.shots[i] = spriteLoad( a.sprites, name ) ) != nullptr;
            }
            alive();
        }
        if ( ok && siege.fort ) {
            const auto one = [&]( Sprite *& to, const char * def ) { ok = ok && ( to = get( def ) ) != nullptr; };
            one( t.boom, "sgexpl" );
            one( t.dust, "csgrck" );
            if ( siege.fort > 1 ) {
                for ( Actor & o : t.tower )
                    one( o.s, CREATURE_DEF[walls.shooter] );
                if ( NATURES[walls.shooter].missile != 255 )
                    one( t.arrow, MISSILES[NATURES[walls.shooter].missile] );
            }
            if ( walls.mines && siege.fort > 1 )
                one( t.blast, "c09spf3" );
        }
        for ( int i = 0; ok && i < t.fight.count && !t.cross; ++i )
            if ( t.fight.f[i].who == TENT )
                ok = ( t.cross = get( "sp12_" ) ) != nullptr;
        static const uint8_t face[BUTTONS] = { 3, 1, 2, 4, 5, 6, 7, 11, 12 };
        for ( int i = 0; ok && i < BUTTONS; ++i ) {
            snprintf( name, sizeof name, "icm%03d.def", face[i] );
            ok = ( t.buttons[i] = spriteLoad( a.sprites, name ) ) != nullptr;
        }
        /* some of the files have a zero more in their names */
        const auto figure = [&]( Actor & o, const int type ) {
            const bool odd = type == 10 || ( type >= 12 && type <= 15 );
            snprintf( name, sizeof name, odd ? "ch0%d.def" : "ch%02d.def", type );
            return ( o.s = spriteLoad( a.sprites, name ) ) != nullptr;
        };
        ok = ok && figure( t.hero, h.type ) && ( !what.hero || ( figure( t.rival, what.hero->type ) && ( t.flagTheir = spriteLoad( a.sprites, "cmflagr.def" ) ) ) );
        ok = ok && ( t.okay = spriteLoad( a.sprites, "iok6432.def" ) ) && ( t.small = spriteLoad( a.sprites, "cprsmall.def" ) )
             && ( t.large = spriteLoad( a.sprites, "twcrport.def" ) ) && ( t.flag = spriteLoad( a.sprites, "cmflagl.def" ) ) && spriteLoad( a.sprites, "crcombat.def" )
             && ( t.wand = spriteLoad( a.sprites, "crspell.def" ) ) && swapSync();
        /* the plate is grey in the file, violet in the game */
        constexpr int GREYS[5] = { 100, 130, 160, 192, 224 };
        if ( ok ) {
            inksCount();
            ofPlayer( a.pictures, *t.flag, t.me ? h.owner : world().player );
            if ( what.hero )
                ofPlayer( a.pictures, *t.flagTheir, what.hero->owner );
            bool lights = t.fight.side[0].book || t.fight.side[1].book;
            for ( int i = 0; i < t.fight.count; ++i )
                lights |= t.fight.f[i].casts != 0;
            if ( lights ) /* the spells' lights: fire, ice, lightning, life */
                for ( const uint8_t( &c )[3] : LIGHTS )
                    for ( int k = 1; k < 5; ++k )
                        paletteCount( c[0] * k / 4, c[1] * k / 4, c[2] * k / 4, 1500 );
            for ( const int v : GREYS )
                paletteCount( v * 6 / 10, v * 2 / 10, v, 3000 );
        }
        if ( paletteCounting() )
            paletteEnd( ok );
        if ( ok ) {
            inksFind();
            spritesRemap();
            lastError = nullptr;
            for ( Image * i : { &t.back, &t.result, &t.bar, &t.plate, &t.face, &t.faceTheir, &cliff } )
                i->remap();
            for ( Image & i : t.piece )
                i.remap();
            for ( auto & two : t.worn )
                for ( Image & i : two )
                    i.remap();
            ok = !lastError && t.back.px;
        }
        if ( !ok ) {
            const char * const why = lastError;
            cliff.drop();
            battleClose();
            lastError = why ? why : "a picture of the battle is missing";
            return false;
        }
        for ( int i = 0; i < t.plate.w * t.plate.h; ++i ) {
            const uint8_t * const c = palette[t.plate.px[i]];
            if ( std::abs( c[0] - c[2] ) < 24 )
                t.plate.px[i] = paletteNearest( c[0] * 6 / 10, c[1] * 2 / 10, c[2] );
        }
        plateLike( t.good, 40, 210, 60 );
        plateLike( t.ill, 225, 60, 40 );
        cacheGive( 2048 * 1024 );
        if ( cliff.px )
            for ( int i = 0; i < t.fight.stones; ++i )
                if ( const Obstacle & o = OBSTACLES[t.fight.stone[i].kind]; o.whole )
                    cliff.draw( { t.back.px, t.back.w, 0, 0, t.back.w, t.back.h }, o.w, o.h );
        cliff.drop();
        bake();
        readMoves( a.pictures, 0 );
        for ( int i = 0; i < t.fight.count; ++i ) {
            Actor & o = t.actor[i];
            o.left = t.fight.f[i].side == 1;
            o.bare = t.fight.machine( i );
            o.rest = 2000 + 700 * i;
            hold( o );
            o.ms = 97 * i;
            put( i, t.fight.f[i].at );
            o.is.many = t.fight.f[i].was;
            settle( o );
        }
        for ( Actor * const o : { &t.hero, &t.rival } )
            if ( o->s ) {
                o->left = o == &t.rival;
                o->is.x = o->left ? RIVAL_X : HERO_X;
                o->is.y = HERO_Y;
                o->rest = o->left ? 6500 : 4000;
                play( *o, 0, 100, false );
                settle( *o );
            }
        for ( int p = 0; p < PARTS && siege.fort; ++p )
            t.wall[p] = t.fight.wallFull( p );
        if ( siege.fort ) {
            for ( int k = 0; k < 3; ++k ) {
                Actor & o = t.tower[k];
                o.left = true;
                o.rest = 3000 + 900 * k;
                o.is.x = walls.at[SHOOTER + k][0];
                o.is.y = walls.at[SHOOTER + k][1];
                hold( o );
                if ( o.s )
                    settle( o );
            }
        }
        else
        {
            bool any = false;
            for ( int e = 0; e < t.fight.tells; ++e )
                any |= t.fight.tell[e].what == TOLD_KNACK || t.fight.tell[e].what == TOLD_LEECH || t.fight.tell[e].what == TOLD_FEAR;
            if ( !any )
                t.fight.tells = 0; /* the first round needs no words */
        }
        dress( t.fight.count );
        say( "%s against %s", t.left, t.right );
        sceneCover( drawBattle );
        return true;
    }

    void battleClose()
    {
        if ( !t.open )
            return;
        sceneCover( t.cover );
        soundStopAll();
        spellDrop();
        for ( Image * i : { &t.back, &t.result, &t.bar, &t.plate, &t.good, &t.ill, &t.face, &t.faceTheir } )
            i->drop();
        for ( Image & i : t.piece )
            i.drop();
        for ( auto & two : t.worn )
            for ( Image & i : two )
                i.drop();
        cacheSize( 0 );
        spritesRelease( t.mark );
        if ( t.palette ) {
            paletteBack( t.palette );
            inksFind();
        }
        const uint32_t bytes = t.cache;
        t.open = false;
        cacheGive( bytes );
    }

    void battleStep( const uint32_t real )
    {
        if ( !t.open || t.quick )
            return;
        const uint32_t ms = t.automatic ? real * 2 : real;
        const int flag = static_cast<int>( t.clock / 120 );
        t.clock += real;
        if ( static_cast<int>( t.clock / 120 ) != flag ) {
            touch( FLAG_X, FLAG_Y, t.flag->fullW, t.flag->fullH );
            if ( t.rival.s )
                touch( FLAG_THEIR, FLAG_Y, t.flagTheir->fullW, t.flagTheir->fullH );
        }
        if ( t.clock / 100 != ( t.clock - real ) / 100 )
            touchSpots();
        for ( int i = -2; i < t.fight.count; ++i ) {
            Actor & a = i == -2 ? t.hero : i == -1 ? t.rival : t.actor[i];
            a.ms += ms;
            if ( i >= 0 && t.fight.ill( i, STONE_GAZE ) && a.group == HOLDING ) /* a stone does not breathe */
                a.ms -= ms;
            const bool rests = i < 0 ? a.s && !a.once : a.group == HOLDING && !t.fight.ill( i, STONE_GAZE );
            if ( !rests || a.dead || a.hidden || t.over )
                continue;
            a.rest = a.rest > ms ? a.rest - ms : 0;
            if ( !a.rest ) {
                t.luck = t.luck * 1664525 + 1013904223;
                a.rest = 5000 + ( t.luck >> 8 ) % 12000;
                if ( groupOf( a, FIDGET ) )
                    play( a, FIDGET, 110 );
            }
        }
        for ( Actor * const a : { &t.tower[0], &t.tower[1], &t.tower[2] } )
            a->ms += t.fight.siege.fort ? ms : 0;
        t.at += ms;
        while ( t.event < t.fight.tells ) {
            if ( !show( t.fight.tell[t.event] ) )
                break;
            ++t.event;
            t.begun = false;
        }
        const bool quiet = t.event >= t.fight.tells;
        if ( quiet && t.fight.winner >= 0 && !t.over ) {
            t.pause += real;
            if ( t.pause > 700 )
                finish();
        }
        const bool aims = t.fight.aiming();
        if ( t.both && quiet && t.fight.winner < 0 && ( aims || t.fight.now >= 0 ) )
            sits( aims ? 0 : t.fight.team( t.fight.now ) );
        bool idle = quiet && !t.automatic && ( ( aims && !t.me ) || ( t.fight.now >= 0 && t.fight.team( t.fight.now ) == t.me && t.fight.led( t.fight.now ) && !t.fight.under( t.fight.now, BERSERK ) ) );
        if ( quiet && ( aims || t.fight.now >= 0 ) && !idle ) {
            t.pause += real;
            if ( t.pause > 120 ) {
                const int now = t.fight.now, by = aims ? 0 : t.fight.team( now );
                if ( by != t.me && !aims && hopeless( t.fight, by ) ) {
                    tellAnew();
                    t.fight.flee( by );
                }
                else if ( !aims && !t.fight.arranging && t.thought[by] != t.fight.round && t.fight.led( now ) && t.fight.side[by].hero && t.fight.side[by].book && !t.fight.cast[by] ) {
                    if ( !t.ponders )
                        ponderBegin( t.fight, true );
                    Cast c;
                    t.ponders = !ponder( t.fight, nowUs() + PONDER_US, c );
                    if ( !t.ponders ) {
                        t.thought[by] = t.fight.round;
                        if ( c.id )
                            castNow( c.id, c.hex, c.to );
                    }
                }
                else
                    order( t.fight.think() );
                idle = false;
            }
        }
        if ( idle != t.idle ) {
            t.idle = idle;
            for ( int i = 0; i < t.fight.count && idle; ++i ) /* where the plates have room now */
                if ( t.fight.f[i].many )
                    put( i, t.fight.f[i].at );
            touch( 0, 0, GAME_W, GAME_H );
        }
        aim();
        for ( int i = 0; i < t.fight.count; ++i ) {
            Actor & a = t.actor[i];
            a.is.mood = static_cast<uint8_t>( moodOf( i ) );
            a.is.flag = a.dead ? 0 : t.idle && i == t.fight.now ? inkYellow : t.idle && i == t.aim.about ? PAL_WHITE : 0;
            settle( a );
        }
        for ( Actor * const o : { &t.hero, &t.rival } ) {
            if ( !o->s )
                continue;
            if ( o->once ) {
                const Group * const g = o->s->find( o->group );
                if ( !g || o->ms / o->each >= g->count )
                    play( *o, 0, 100, false );
            }
            settle( *o );
        }
        for ( int k = 0; k < 3; ++k )
            if ( t.tower[k].s && t.wall[TOWER_UPPER + k] )
                settle( t.tower[k] );
        gateLook();
    }

    void battleMouse( const int x, const int y, const bool click, const bool held )
    {
        t.mouseX = x;
        t.mouseY = y;
        int under = -1;
        if ( t.over )
            under = x >= OKAY_X && x < OKAY_X + t.okay->fullW && y >= OKAY_Y && y < OKAY_Y + t.okay->fullH ? static_cast<int>( BUTTONS ) : -1;
        else
            for ( int i = 0; i < BUTTONS; ++i )
                if ( shown( i ) && x >= BUTTON_X[i] && x < BUTTON_X[i] + BUTTON_W[i] && y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H )
                    under = i;
        const auto look = [] {
            if ( t.armed == BUTTONS )
                touch( OKAY_X, OKAY_Y, t.okay->fullW, t.okay->fullH );
            else if ( t.armed >= 0 )
                touch( BUTTON_X[t.armed], BUTTON_Y, BUTTON_W[t.armed], BUTTON_H );
        };
        const int was = t.over_;
        t.over_ = under;
        if ( under != was )
            look();
        aim();
        if ( click && under >= 0 ) {
            t.armed = under;
            buttonSound();
            look();
        }
        else if ( click && t.spell && battleWaits() ) {
            if ( t.aim.act && t.fight.wants( t.spell ) == WANTS_TWO && t.first == NO_HEX ) {
                t.first = t.aim.order.to;
                touch( 0, 0, GAME_W, GAME_H );
            }
            else if ( t.aim.act )
                castNow( t.spell, t.first != NO_HEX ? t.first : t.aim.order.to, t.first != NO_HEX ? static_cast<int>( t.aim.order.to ) : static_cast<int>( NO_HEX ) );
        }
        else if ( click && t.aim.act && battleWaits() )
            order( t.aim.order );
        else if ( click && t.aim.about >= 0 && !t.over && battleWaits() )
            about( t.aim.about );
        if ( t.armed >= 0 && !held && !click ) {
            const int done = under == t.armed ? t.armed : -1;
            look();
            t.armed = -1;
            static const char keys[BUTTONS + 2] = { 0, 's', 'r', 'a', 'c', 'w', 'd', 'n', '\r', '\r', 0 };
            if ( done >= 0 )
                battleKey( keys[done] );
        }
    }

    void battleKey( const char k )
    {
        if ( t.over ) {
            t.read |= k == '\r' || k == 27;
            return;
        }
        if ( t.fight.arranging && battleWaits() && ( k == '\r' || k == 'n' ) ) {
            if ( k == '\r' )
                return order( { DO_START, 0, 0 } );
            const Fight & f = t.fight; /* the next one of his */
            for ( int i = ( f.now + 1 ) % f.count;; i = ( i + 1 ) % f.count )
                if ( i == f.now || ( f.f[i].side == f.f[f.now].side && !f.machine( i ) ) )
                    return order( { DO_PICK, 0, f.f[i].at } );
        }
        if ( k == 27 || ( k == 'c' && t.spell ) || k == 'a' ) {
            spellEnd();
            if ( k != 'a' )
                return;
        }
        if ( k == 'f' && battleWaits() )
            t.fists = !t.fists;
        if ( k == 'c' && battleWaits() && !t.fight.aiming() && !t.fight.arranging ) {
            const FightSide & s = t.fight.side[t.me];
            t.wantsBook = s.book && !t.fight.cast[t.me];
            if ( !t.wantsBook ) {
                snprintf( t.title, sizeof t.title, "%s", t.me ? t.right : t.left );
                snprintf( t.says, sizeof t.says, s.book ? "The hero has cast a spell in this round already." : "This hero has no book of magic." );
                t.told = true;
            }
        }
        if ( k == 'a' ) {
            t.automatic = !t.automatic;
            t.pause = 0;
            touch( 0, FIELD_H, GAME_W, GAME_H - FIELD_H );
        }
        else if ( k == 'r' && t.fight.winner < 0 && ( !t.fight.canFlee( t.me ) || !t.own ) ) {
            snprintf( t.title, sizeof t.title, "%s", t.me ? t.right : t.left );
            snprintf( t.says, sizeof t.says, t.fight.canFlee() ? "There is no way out of the town." : "The Shackles of War let nobody leave this battle." );
            t.told = true;
        }
        else if ( k == 'r' && t.fight.winner < 0 ) {
            snprintf( t.ask, sizeof t.ask, "Are you sure you want to retreat? The army is lost, and %s waits in the taverns.", t.me ? t.right : t.left );
            t.asks = true;
            t.sells = false;
        }
        else if ( k == 's' && t.fight.winner < 0 && maySell() ) {
            Force left[ARMY];
            survivors( t.me, left );
            t.ransom = worldRansom( *t.own, left );
            constexpr int which[2] = { 33, 30 }; /* his offer; "you don't have enough gold" */
            static char line[2][160];
            worldLine( t.a->pictures, which, 2, line[0], sizeof line[0] );
            int n = 0;
            for ( const char * p = line[0]; *p && n < static_cast<int>( sizeof t.ask ) - 40; ++p )
                if ( *p == '%' && p[1] )
                    n += *++p == 'd' ? snprintf( t.ask + n, sizeof t.ask - n, "%d", t.ransom ) : snprintf( t.ask + n, sizeof t.ask - n, "%.32s", t.me ? t.left : t.right );
                else
                    t.ask[n++] = *p;
            t.ask[n] = 0;
            if ( worldGold( t.own->owner ) < t.ransom ) {
                snprintf( t.title, sizeof t.title, "%s", t.me ? t.right : t.left );
                snprintf( t.says, sizeof t.says, "%s\n\n%s", t.ask, line[1] );
                t.told = true;
            }
            else
                t.asks = t.sells = true;
        }
        else if ( ( k == 'w' || k == 'd' ) && battleWaits() && !t.fight.aiming() && !t.fight.arranging && !( k == 'w' && ( t.fight.f[t.fight.now].waited || t.fight.machine( t.fight.now ) ) ) ) {
            spellEnd();
            order( { k == 'w' ? DO_WAIT : DO_DEFEND, 0, 0 } );
        }
    }

    bool battleAsks( const char *& title, const char *& text )
    {
        const bool asks = t.asks;
        t.asks = false;
        title = t.sells ? "Surrender" : "Retreat";
        text = t.ask;
        return asks;
    }

    void battleAnswer( const bool yes )
    {
        if ( !yes || t.fight.winner >= 0 )
            return;
        if ( t.shot.on )
            touchShot();
        t.shot.on = false;
        t.fight.tells = t.event = 0;
        t.begun = false;
        spellDrop();
        spellEnd();
        t.fight.flee( t.me, t.sells );
        t.pause = 700;
    }

    bool battleSays( const char *& title, const char *& text )
    {
        const bool told = t.told;
        t.told = false;
        title = t.title;
        text = t.says;
        return told;
    }

    int battlePointer( int & x, int & y )
    {
        static const uint8_t spot[20][2] = { { 12, 12 }, { 10, 14 }, { 14, 14 }, { 12, 12 }, { 12, 12 }, { 8, 12 }, { 0, 0 },   { 21, 0 },  { 31, 5 },  { 21, 21 },
                                             { 0, 21 },  { 0, 5 },   { 0, 0 },   { 6, 0 },   { 6, 31 },  { 14, 0 }, { 12, 12 }, { 12, 12 }, { 12, 12 }, { 14, 20 } };
        if ( t.aim.frame >= SPELL_POINTER ) {
            x = t.wand->fullW / 2;
            y = t.wand->fullH / 2;
            return t.aim.frame;
        }
        const int f = t.aim.frame % 20;
        x = spot[f][0];
        y = spot[f][1];
        return f;
    }

    bool battleDone( Outcome & how, Outcome & theirHow, Force * mine, Force * theirs, int & experience )
    {
        if ( !t.over || !t.read )
            return false;
        survivors( t.me, mine );
        survivors( !t.me, theirs );
        if ( t.fight.winner == t.me ) { /* all who won were risen for the battle only: one of them stays */
            bool any = false;
            for ( int i = 0; i < ARMY; ++i )
                any |= mine[i].who != NOBODY;
            for ( int i = 0; i < t.fight.count && !any; ++i )
                if ( const Fighter & f = t.fight.f[i]; f.many && f.side == t.me && !f.guest ) {
                    mine[f.slot] = { f.who, 1 };
                    any = true;
                }
        }
        if ( t.raised.many ) { /* to the others of their kind, or into an empty place; else the better ones get fewer */
            Force * to = nullptr;
            for ( int i = ARMY; i--; )
                if ( mine[i].who == t.raised.who || ( mine[i].who == NOBODY && !( to && to->who == t.raised.who ) ) )
                    to = &mine[i];
            int many = t.raised.many;
            for ( int i = 0; i < ARMY && !to; ++i )
                if ( mine[i].who == t.raised.who + 1 ) {
                    to = &mine[i];
                    many = many * 2 / 3;
                }
            if ( to )
                *to = { static_cast<uint16_t>( to->who == NOBODY ? t.raised.who : to->who ), static_cast<uint16_t>( std::min( ( to->who == NOBODY ? 0 : to->many ) + many, 65535 ) ) };
        }
        how = t.fight.sold ? BATTLE_SOLD : t.fight.fled ? BATTLE_FLED : BATTLE_LOST;
        theirHow = t.fight.winner == t.me ? how : BATTLE_WON;
        if ( t.fight.winner == t.me )
            how = BATTLE_WON;
        experience = t.experience;
        return true;
    }

    bool battleBook()
    {
        const bool wants = t.wantsBook;
        t.wantsBook = false;
        return wants;
    }

    void battleCast( const int id )
    {
        if ( !battleWaits() || t.fight.cannot( id ) )
            return;
        spellEnd();
        if ( t.fight.wants( id ) == WANTS_NOTHING )
            return castNow( id, NO_HEX, NO_HEX );
        t.spell = id;
        touch( 0, 0, GAME_W, GAME_H );
    }

    int battleLearnt( const uint8_t *& spells )
    {
        spells = t.learnt;
        return t.spells;
    }
    int battleMana( const bool theirs )
    {
        return t.fight.side[t.me ^ theirs].mana;
    }

    int battleSide()
    {
        return t.me;
    }

    int battleMachines()
    {
        int n = 0;
        for ( int i = 0; i < t.fight.count; ++i )
            if ( const Fighter & f = t.fight.f[i]; f.side == t.me && f.many && f.who > CATAPULT )
                n |= machineBit( f.who );
        return n;
    }

    bool battleTip( const int x, const int y, Tip & to )
    {
        const Fight & f = t.fight;
        if ( t.over ) /* the results */
            return false;
        for ( int i = 0; i < BUTTONS; ++i )
            if ( shown( i ) && x >= BUTTON_X[i] && x < BUTTON_X[i] + BUTTON_W[i] && y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H ) {
                static const uint16_t lines[BUTTONS] = { 381, 379, 380, 382, 385, 386, 387, 0, 389 };
                if ( i == NEXT )
                    tipText( to, "Next", "Chooses the next one of your troops to be placed." );
                else
                    tipHelp( to, *t.a, lines[i] );
                return true;
            }
        if ( y >= FIELD_H )
            return tipHelp( to, *t.a, 383 );
        const int hex = hexAt( x, y ), i = hex < 0 ? -1 : f.at( hex );
        if ( i < 0 ) {
            const Hero * const h = y >= 150 || ( x >= 62 && x < GAME_W - 62 ) ? nullptr : ( x < 62 ) == ( t.me == 0 ) ? t.own : t.foe;
            if ( h )
                tipHero( to, *h );
            return h;
        }
        const Fighter & o = f.f[i];
        tipBeast( to, o.who, o.many, nullptr, nullptr );
        int foe = 0;
        while ( foe + 1 < f.count && f.f[foe].side == o.side )
            ++foe;
        f.dicesOf( i, to.low, to.high );
        to.attack = f.strength( i, foe, f.canShoot( i ) );
        to.defense = f.guard( i );
        to.shots = o.shots;
        to.health = f.full( i );
        to.left = o.hp;
        to.speed = f.speed( i );
        to.morale = f.spirits( i );
        to.luck = f.chance( i );
        int n = snprintf( to.text, sizeof to.text, "%u of %u%s%s", o.many, o.was, o.defends ? ", defends" : "", o.waited && !o.acted ? ", waits" : "" );
        for ( int k = 0; k < ILLS; ++k )
            if ( o.ill[k] && to.spells < 3 )
                to.spell[to.spells++] = { static_cast<uint8_t>( STONE_GAZE + k ), o.ill[k] };
        for ( int k = 0; k < CHARMS; ++k )
            if ( o.turns[k] ) {
                if ( to.spells < 3 )
                    to.spell[to.spells++] = { static_cast<uint8_t>( SHIELD + k ), o.turns[k] };
                else if ( n < 60 ) /* there is no more room for pictures */
                    n += snprintf( to.text + n, sizeof to.text - n, ", %s", worldSpell( SHIELD + k ).name );
            }
        if ( o.rays && to.spells < 3 )
            to.spell[to.spells++] = { DISRUPTING_RAY, 255 };
        return true;
    }
}
