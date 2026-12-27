/*
 * pico-heroes - see stall.h. The windows' pictures are the game's; places of things on them follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "stall.h"

#include "cues.h"
#include "doll.h"
#include "panel.h"
#include "split.h"
#include "towns.h"
#include "words.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int THUMB = 16, SLOTS = 4, ALTAR_ARTS = 22;
        enum Line /* of the game's general texts */
        {
            OFFER,
            TRADING_POST,
            UNITS,
            UNIT,
            THANKS,
            HELLO,
            SAME,
            FOR_TRADE,
            OFFER_ART,
            OFFER_CREATURE,
            OWN,
            CREATURES_OF,
            BETTER_ALREADY,
            NO_MONEY,
            ALL_BETTER,
            NO_MONEY_ALL,
            BETTER,
            FREE,
            BETTER_ALL,
            NEXT_LEVEL,
            ON_ALTAR,
            GIVE_ARTS,
            MOVE_ARTS,
            ALTAR_NAME,
            HOW_TO,
            CLERK,
            KNOWN,
            CANNOT,
            FULL,
            COSTS,
            TUITION_IS,
            PURCHASE,
            LEAVE_GUARDS,
            MAKE_ROOM,
            NO_BOAT,
            HOLDING,
            TRANSFORMER,
            MOVE_THERE,
            BECOME,
            ARTS_OF,
            OFFER_RELIC,
            CAN_GIVE,
            MORE_GIFTS,
            HOW_TO_GIVE,
            PLAYERS,
            LINES
        };
        constexpr int CELLS[LINES] = { 158, 160, 161, 162, 163, 164, 165, 169, 268, 270, 271, 273, 314, 315, 316, 317,
                                       319, 345, 433, 476, 477, 478, 479, 480, 481, 604, 605, 606, 607, 608, 609, 610, 710, 36, 330,
                                       486, 487, 488, 489, 272, 269, 166, 167, 168, 170 };
        enum Act : uint8_t
        {
            NO_ACT,
            OKAY,
            DEAL,
            MOST,
            LESS,
            MORE,
            ALL,
            SWEEP,
            SWITCH, /* the altar's other side */
            GUILD,
            HALF, /* a garrison's */
            SELLS, /* the merchants' other side */
            GIVES, /* the market's */
            RAISE /* + 0..6: a stack at the fort, 7: all */
        };
        struct Button
        {
            uint8_t act;
            Sprite * s;
            int16_t x, y;
            uint8_t first;
            bool works;
        };

        struct State
        {
            bool open, done, inside, dragging, arts; /* arts: the altar takes them now */
            const Archives * a;
            Stall is;
            int mark, x, y, mx, my;
            uint32_t cache;
            Image back, card[2], bar[3], face[2];
            Sprite *goods, *large, *things, *skills, *small, *raise[3], *whole[3], *creature[SLOTS], *house;
            Sprite *okay, *deal, *most, *slider, *all, *pack, *to[2], *no, *guild;
            int give, want, many; /* chosen: to the left, to the right, how much; -1 */
            int put[ARMY];        /* on the altar */
            uint16_t art[ALTAR_ARTS];
            uint8_t course[4];
            uint8_t armed;
            Under before; /* what the window lies over */
            uint32_t sails; /* the boat's picture now */
            bool dealt, says, half, thieves;
            Doll doll;
            char line[LINES][240];
            char status[96], rumor[400];
            Ask asked;
        };
        State t H3_COLD;

        Hero & hero()
        {
            return const_cast<Hero &>( world().hero() );
        }
        bool creatures() /* he gives them */
        {
            return t.is.kind == STALL_FREELANCE || ( t.is.kind == STALL_ALTAR && !t.arts );
        }
        const Force * stacks()
        {
            return t.is.kind == STALL_BONES ? worldStacks() : hero().army;
        }
        bool market()
        {
            return t.is.kind <= STALL_ALTAR || t.is.kind == STALL_RELICS || t.is.kind == STALL_GIVE;
        }
        bool posts() /* resources, for others or for somebody */
        {
            return t.is.kind == STALL_POST || t.is.kind == STALL_GIVE;
        }
        int markets()
        {
            return t.is.town < 0 ? STALL_MARKETS : worldMarkets();
        }
        int others()
        {
            uint8_t to[8];
            return worldOthers( to );
        }
        int other( const int i ) /* the player in this cell */
        {
            uint8_t to[8];
            return i >= 0 && i < worldOthers( to ) ? to[i] : 0;
        }
        bool slides()
        {
            return posts() || creatures() || t.is.kind == STALL_DWELLING;
        }

        void touchWindow()
        {
            if ( t.is.kind == STALL_ALTAR || t.is.kind == STALL_GARRISON )
                touch( 606, 385, 194, 190 ); /* the hero, beside it: his skills, his army */
            touch( t.x, t.y, t.back.w + 8, t.back.h + 8 );
        }
        void status( const char * s )
        {
            if ( !strcmp( s, t.status ) )
                return;
            snprintf( t.status, sizeof t.status, "%s", s );
            touch( t.x + 8, t.y + t.back.h - 27, t.back.w - 16, 22 );
        }
        void tell( const char * text )
        {
            memset( &t.asked, 0, sizeof t.asked );
            snprintf( t.asked.text, sizeof t.asked.text, "%s", text );
            t.says = true;
        }
        void tell( const int line, const std::initializer_list<Word> with = {} )
        {
            char s[400];
            said( s, sizeof s, line, with );
            tell( s );
        }

        /* the game's text with %d and %s in it, by turns: no format for printf, it comes from a file */
        void fill( char * to, const uint32_t size, const char * text, const char * const * with, int count )
        {
            uint32_t k = 0;
            for ( ; *text && k + 1 < size; ++text )
                if ( text[0] == '%' && ( text[1] == 'd' || text[1] == 's' ) ) {
                    for ( const char * p = count-- > 0 ? *with++ : ""; *p && k + 1 < size; )
                        to[k++] = *p++;
                    ++text;
                }
                else
                    to[k++] = *text;
            to[k] = 0;
        }

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y ) /* in the window */
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, t.x + x, t.y + y );
        }
        /* a line whose middle is there */
        void say( const Band & b, const int x, const int y, const char * s, const uint8_t colour = PAL_WHITE, const Letters l = SMALL )
        {
            textMiddle( b, t.x + x, t.y + y - textHeight( l ) / 2, s, colour, l );
        }
        void number( const Band & b, const int x, const int y, const int n )
        {
            char s[16];
            snprintf( s, sizeof s, "%d", n );
            say( b, x, y, s );
        }
        void speech( const Band & b, const int x, const int y, const int w, const int h, const char * s, const uint8_t colour = PAL_WHITE )
        {
            textBox( b, t.x + x, t.y + y, w, h, s, colour );
        }
        void ring( const Band & b, const int x, const int y, const int w, const int h )
        {
            for ( int i = 1; i < 3; ++i )
                frameDraw( b, t.x + x - i, t.y + y - i, w + 2 * i, h + 2 * i, inkYellow );
        }

        /* ---- the cells: side 0 what he gives, 1 what he gets ---- */
        struct Cell
        {
            int x, y, w, h;
        };
        int cells( const int side )
        {
            if ( t.is.kind == STALL_ALTAR && t.arts )
                return side ? ALTAR_ARTS : 0;
            if ( t.is.kind == STALL_BONES )
                return ARMY;
            if ( t.is.kind == STALL_RELICS && !side )
                return 0;
            if ( t.is.kind == STALL_GIVE && side )
                return others();
            if ( market() )
                return 7;
            if ( t.is.kind == STALL_GARRISON )
                return side ? 0 : 2 * ARMY;
            if ( t.is.kind == STALL_UNIVERSITY )
                return side || t.want >= 0 ? 0 : 4;
            if ( t.is.kind == STALL_DWELLING ) {
                int n = 0, many;
                while ( !side && n < SLOTS && worldDwelling( t.is.thing, n, many ) < CREATURES )
                    ++n;
                return n;
            }
            return side ? 0 : t.is.kind == STALL_FORT ? int( ARMY ) : OFFERS;
        }
        Cell cell( const int side, const int i )
        {
            const int last = i == 6 ? 7 : i; /* the seventh in the middle of its row */
            switch ( t.is.kind ) {
            case STALL_BONES:
                return { ( side ? 334 : 45 ) + last % 3 * 83, 109 + last / 3 * 98, 59, 64 };
            case STALL_UNIVERSITY:
                return { 54 + 104 * i, 234, 44, 44 };
            case STALL_GARRISON:
                return { 92 + 62 * ( i % ARMY ), 127 + 96 * ( i / ARMY ), 58, 64 };
            case STALL_FORT:
                return { 108 + 76 * i, 60, 58, 64 };
            case STALL_TAVERN:
                return { 72 + 90 * i, 299, 58, 64 };
            case STALL_DWELLING:
                return { ( t.back.w - 120 * cells( 0 ) + 18 ) / 2 + 120 * i, 64, 102, 132 };
            case STALL_ALTAR:
                if ( t.arts )
                    return { 315 + ( i < 20 ? i % 5 * 54 : 81 + 54 * ( i - 20 ) ), 53 + ( i < 20 ? i / 5 * 70 : 280 ), 44, 44 };
                return { ( side ? 334 : 45 ) + last % 3 * 83, 110 + last / 3 * 98, 59, 64 };
            case STALL_GIVE:
                if ( side )
                    return { 333 + last % 3 * 83, 84 + last / 3 * 118, 58, 64 };
                return { 40 + last % 3 * 83, 183 + last / 3 * 79, 69, 66 };
            case STALL_FREELANCE:
                if ( !side )
                    return { 45 + last % 3 * 83, 123 + last / 3 * 98, 59, 64 };
                [[fallthrough]];
            default:
                return { ( side ? 327 : 39 ) + last % 3 * 83, 182 + last / 3 * 79, 69, 66 };
            }
        }
        int cellAt( int & side )
        {
            for ( side = 0; side < 2; ++side )
                for ( int i = 0; i < cells( side ); ++i ) {
                    const Cell c = cell( side, i );
                    if ( t.mx >= t.x + c.x && t.my >= t.y + c.y && t.mx < t.x + c.x + c.w && t.my < t.y + c.y + c.h )
                        return i;
                }
            return -1;
        }

        const Force & stands( const int i ) /* in a garrison's cell, or in the hero's under it */
        {
            static const Force none = { NOBODY, 0 };
            const Force * const post = i < ARMY ? worldPost( t.is.thing ) : hero().army;
            return post ? post[i % ARMY] : none;
        }

        int dweller( const int slot, int & many )
        {
            return worldDwelling( t.is.thing, slot, many );
        }

        /* ---- the slider ---- */
        bool rate( int & gives, int & gets )
        {
            gives = gets = 0;
            if ( t.give < 0 || t.want < 0 )
                return false;
            if ( t.is.kind == STALL_GIVE ) {
                gives = gets = 1;
                return true;
            }
            if ( t.is.kind == STALL_RELICS )
                return worldRelicRate( artAt( hero(), t.give ), t.want, gives, gets );
            if ( t.is.kind == STALL_BLACK ) {
                gets = 1;
                const int art = worldWare( t.is.thing, t.want );
                gives = art ? worldWarePrice( art, t.give ) : 0;
                return art;
            }
            return t.is.kind == STALL_FREELANCE ? worldHireling( hero().army[t.give].who, t.want, gives, gets ) : t.is.kind == STALL_POST && marketRate( markets(), t.give, t.want, gives, gets );
        }
        /* all of the others go already: one of these must stay */
        int spare( const int i )
        {
            const Hero & h = hero();
            int others = 0;
            for ( int k = 0; k < ARMY; ++k )
                others += k == i || h.army[k].who == NOBODY ? 0 : h.army[k].many - t.put[k];
            return h.army[i].who == NOBODY ? 0 : h.army[i].many - !others;
        }
        int most()
        {
            int gives, gets;
            switch ( t.is.kind ) {
            case STALL_ALTAR:
                return t.arts || t.give < 0 ? 0 : spare( t.give );
            case STALL_FREELANCE:
                return rate( gives, gets ) ? spare( t.give ) / gives : 0;
            case STALL_POST:
            case STALL_GIVE:
                return rate( gives, gets ) ? world().have[t.give] / gives : 0;
            case STALL_DWELLING: {
                int n;
                const int who = dweller( t.give, n );
                if ( who >= CREATURES )
                    return 0;
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( const int c = worldCreature( who ).cost[r] )
                        n = std::min( n, world().have[r] / c );
                return n;
            }
            default:
                return 0;
            }
        }
        struct Track
        {
            int x, y, w;
        };
        Track track()
        {
            return t.is.kind == STALL_DWELLING ? Track{ 173, 279, 140 } : t.is.kind == STALL_ALTAR ? Track{ 231, 481, 137 } : Track{ posts() ? 230 : 232, 489, 137 };
        }
        void setMany( const int n )
        {
            const int now = std::max( 0, std::min( n, most() ) );
            if ( now == t.many )
                return;
            t.many = now;
            if ( t.is.kind == STALL_DWELLING )
                touch( t.x + 60, t.y + 215, 365, 135 );
            else
                touch( t.x + 14, t.y + 415, t.back.w - 28, 145 );
            if ( t.is.kind == STALL_ALTAR ) {
                t.put[t.give] = now;
                const Cell c = cell( 1, t.give );
                touch( t.x + c.x - 8, t.y + c.y, c.w + 16, c.h + 24 );
            }
        }
        void drawSlider( const Band & b )
        {
            const Track k = track();
            const int all = most();
            put( b, t.slider, 4, k.x + 16 + ( all ? static_cast<int>( static_cast<int64_t>( k.w - 32 - THUMB ) * t.many / all ) : 0 ), k.y );
        }

        /* ---- the altar ---- */
        int offered()
        {
            int sum = 0;
            if ( t.arts )
                for ( const uint16_t a : t.art )
                    sum += a ? worldRelic( a ) : 0;
            else
                for ( int i = 0; i < ARMY; ++i )
                    sum += hero().army[i].who == NOBODY ? 0 : t.put[i] * worldOffering( hero().army[i].who );
            return worldLearnt( hero(), sum );
        }
        void giveBack()
        {
            for ( uint16_t & a : t.art )
                if ( a && artGive( hero(), a ) )
                    a = 0;
        }
        bool lay( const int place, int at = -1 ) /* an artifact of his onto the altar */
        {
            const uint16_t a = artAt( hero(), place );
            for ( int i = 0; i < ALTAR_ARTS && at < 0; ++i )
                if ( !t.art[i] )
                    at = i;
            if ( !a || a & ART_LOCK || at < 0 || t.art[at] || !worldRelic( a ) )
                return false;
            t.art[at] = artTake( hero(), place );
            return true;
        }
        void layAll( const bool worn )
        {
            for ( int p = 0; worn && p < WORN; ++p )
                lay( p );
            for ( int p = hero().packed; p-- > 0; )
                lay( PACK_PLACE + p );
            t.doll.first = 0;
        }

        /* ---- the fort ---- */
        enum Raise
        {
            NOTHING_THERE,
            NEVER_BETTER,
            NO_GOLD,
            CAN_RAISE
        };
        bool affords( const int * sum )
        {
            for ( int r = 0; r < RESOURCES; ++r )
                if ( world().have[r] < sum[r] )
                    return false;
            return true;
        }
        Raise raising( const int i, int sum[RESOURCES] )
        {
            memset( sum, 0, RESOURCES * sizeof( int ) );
            if ( i == ARMY ) { /* all of them */
                bool some = false;
                for ( int k = 0; k < ARMY; ++k ) {
                    int one[RESOURCES];
                    some |= raising( k, one ) >= NO_GOLD;
                    for ( int r = 0; r < RESOURCES; ++r )
                        sum[r] += one[r];
                }
                return !some ? NEVER_BETTER : affords( sum ) ? CAN_RAISE : NO_GOLD;
            }
            const Force & f = hero().army[i];
            if ( f.who == NOBODY )
                return NOTHING_THERE;
            if ( worldBetter( f.who ) == NOBODY )
                return NEVER_BETTER;
            worldBetterCost( i, sum );
            return affords( sum ) ? CAN_RAISE : NO_GOLD;
        }
        void raise( const int i )
        {
            int sum[RESOURCES];
            const Raise st = raising( i, sum );
            if ( st == NOTHING_THERE )
                return;
            if ( st != CAN_RAISE ) {
                tell( t.line[i == ARMY ? ( st == NO_GOLD ? NO_MONEY_ALL : ALL_BETTER ) : st == NO_GOLD ? NO_MONEY : BETTER_ALREADY] );
                return;
            }
            for ( int k = 0; k < ARMY; ++k )
                if ( k == i || ( i == ARMY && raising( k, sum ) == CAN_RAISE ) )
                    worldImprove( k );
            touchAll();
        }

        /* ---- buttons ---- */
        int buttons( Button * to )
        {
            int n = 0;
            const auto add = [&]( const int act, Sprite * s, const int x, const int y, const bool works = true, const int first = 0 ) {
                if ( s )
                    to[n++] = { static_cast<uint8_t>( act ), s, static_cast<int16_t>( t.x + x ), static_cast<int16_t>( t.y + y ), static_cast<uint8_t>( first ), works };
            };
            const auto slider = [&]( const bool can ) {
                const Track k = track();
                add( LESS, t.slider, k.x, k.y, can );
                add( MORE, t.slider, k.x + k.w - 16, k.y, can, 2 );
            };
            int gives, gets;
            switch ( t.is.kind ) {
            case STALL_POST:
                if ( others() )
                    add( GIVES, t.to[0], 18, 520 );
                [[fallthrough]];
            case STALL_GIVE:
                if ( t.is.kind == STALL_GIVE )
                    add( GIVES, t.to[1], 516, 485 );
                [[fallthrough]];
            case STALL_FREELANCE:
                add( MOST, t.most, 228, 520, most() > 0 );
                add( DEAL, t.deal, 306, 520, t.many > 0 );
                slider( most() > 0 );
                break;
            case STALL_BLACK:
                add( DEAL, t.deal, 270, 520, rate( gives, gets ) && world().have[t.give] >= gives );
                if ( t.is.town >= 0 )
                    add( SELLS, t.to[0], 18, 520 );
                break;
            case STALL_RELICS:
                add( DEAL, t.deal, 270, 520, rate( gives, gets ) );
                add( SELLS, t.to[1], 18, 520 );
                break;
            case STALL_BONES: {
                bool any = false;
                for ( const int n : t.put )
                    any |= n != 0;
                add( ALL, t.pack, 146, 416 );
                add( DEAL, t.deal, 269, 416, any );
                add( OKAY, t.no, 392, 416 );
                return n;
            }
            case STALL_ALTAR:
                add( ALL, t.arts ? t.all : t.pack, 393, 520 );
                add( SWITCH, t.to[t.arts], 516, 421, !( t.arts ? worldGood( hero() ) : worldEvil( hero() ) ) );
                add( DEAL, t.deal, t.arts ? 269 : 306, 520, offered() > 0 );
                if ( t.arts )
                    add( SWEEP, t.no, 147, 520, hero().packed > 0 );
                else {
                    add( MOST, t.most, 228, 520, most() > 0 );
                    slider( most() > 0 );
                }
                break;
            case STALL_UNIVERSITY:
                if ( t.want >= 0 ) {
                    add( DEAL, t.deal, 148, 299, worldCourseState( t.want ) == COURSE_CAN );
                    add( OKAY, t.no, 252, 299 );
                }
                else
                    add( OKAY, t.okay, 200, 313 );
                return n;
            case STALL_FORT:
                for ( int i = 0; i <= ARMY; ++i ) {
                    int sum[RESOURCES];
                    const Raise st = raising( i, sum );
                    Sprite * const * const s = i == ARMY ? t.whole : t.raise;
                    add( RAISE + i, s[st == NEVER_BETTER ? 1 : st == CAN_RAISE ? 2 : 0], i == ARMY ? 30 : 107 + 76 * i, i == ARMY ? 231 : 171, st != NOTHING_THERE );
                }
                add( OKAY, t.okay, 294, 275 );
                return n;
            case STALL_DWELLING:
                add( MOST, t.most, 134, 313, most() > 0 );
                add( DEAL, t.deal, 212, 313, t.many > 0 );
                add( OKAY, t.no, 290, 313 );
                slider( most() > 0 );
                return n;
            case STALL_DOCK:
                add( DEAL, t.deal, 42, 312, worldDockState( -1, t.is.thing ) == DOCK_CAN );
                add( OKAY, t.no, 224, 312 );
                return n;
            case STALL_GARRISON:
                add( HALF, t.deal, 88, 314, true, t.half );
                add( OKAY, t.okay, 399, 314 );
                return n;
            case STALL_TAVERN:
                add( GUILD, t.guild, 22, 428 );
                add( DEAL, t.deal, 272, 355, worldInnState( t.give ) == HIRE_CAN );
                add( OKAY, t.no, 310, 428 );
                return n;
            case STALL_THIEVES: /* screens of their own */
            case STALL_PUZZLE:
                return n;
            }
            add( OKAY, t.okay, 516, 520 );
            return n;
        }
        constexpr int BUTTONS = 12;

        void drawButtons( const Band & b )
        {
            Button list[BUTTONS];
            for ( int i = 0, n = buttons( list ); i < n; ++i ) {
                const Button & k = list[i];
                const bool arrow = k.act == LESS || k.act == MORE;
                draw( b, *k.s, !k.works && !arrow ? std::min( 2, k.s->frames - 1 ) : k.first + ( t.armed == k.act && t.inside && k.first + 1 < k.s->frames ), k.x, k.y );
            }
        }

        /* a garrison: a stack, then where it goes */
        void pick( const int i )
        {
            touchWindow();
            const int from = t.give;
            t.give = -1;
            if ( from < 0 ) {
                if ( stands( i ).who != NOBODY )
                    t.give = i;
                return;
            }
            if ( from == i )
                return;
            const auto divides = [&] { return worldPostMay( t.is.thing, from, i ) && splitCells( worldPost( t.is.thing ), false, hero().army, true, from, i ); };
            if ( t.half ? !divides() : !worldPostMove( t.is.thing, from, i ) && !divides() )
                if ( !t.half ) {
                    char s[96];
                    said( s, sizeof s, "tcommand.txt", from < ARMY ? 35 : 5, 0, { from < ARMY ? worldCreature( stands( from ).who ).plural : "" } );
                    status( s );
                }
            t.half = false;
        }

        void choose( const int side, const int i )
        {
            int many;
            if ( t.is.kind == STALL_UNIVERSITY ) {
                if ( t.course[i] >= ABILITIES )
                    return;
                const CourseState st = worldCourseState( t.course[i] );
                if ( st == COURSE_KNOWN || st == COURSE_FULL )
                    tell( t.line[st == COURSE_KNOWN ? KNOWN : FULL] );
                else {
                    t.want = t.course[i];
                    Image other;
                    if ( other.load( t.a->pictures, "univers2.pcx" ) ) {
                        other.remap();
                        t.back.drop();
                        t.back = other;
                    }
                }
            }
            else if ( t.is.kind == STALL_TAVERN ) {
                if ( world().offered[i] )
                    t.give = i;
            }
            else if ( t.is.kind == STALL_ALTAR || ( !side && t.is.kind == STALL_FREELANCE ) ) {
                if ( hero().army[i].who == NOBODY )
                    return;
                t.give = i;
            }
            else if ( t.is.kind == STALL_BLACK && side && !worldWare( t.is.thing, i ) )
                return;
            else if ( t.is.kind == STALL_DWELLING && dweller( i, many ) >= CREATURES )
                return;
            else if ( t.is.kind == STALL_GARRISON ) {
                pick( i );
                return;
            }
            else if ( t.is.kind != STALL_FORT )
                ( side ? t.want : t.give ) = i;
            t.many = t.is.kind == STALL_ALTAR && !t.arts ? t.put[t.give] : 0;
            touchWindow();
        }

        void nobodyChosen()
        {
            t.give = t.want = -1;
            t.many = 0;
            t.dealt = true;
            memset( t.put, 0, sizeof t.put );
            touchAll(); /* the bar with the resources too */
        }

        bool ground( const char * name ) /* another one under the window */
        {
            const uint32_t cache = cacheLend( 1200 * 1024 ); /* the file, its picture, and the one that is seen */
            Image other;
            const bool ok = other.load( t.a->pictures, name );
            other.remap();
            if ( ok && other.px ) {
                t.back.drop();
                t.back = other;
            }
            cacheGive( cache );
            return ok && other.px;
        }

        void altarSide( const bool arts )
        {
            giveBack();
            dollDrop();
            if ( !ground( arts ? "altrart2.pcx" : "altarmon.pcx" ) )
                return;
            t.arts = arts;
            t.give = -1;
            t.many = 0;
            memset( t.put, 0, sizeof t.put );
            touchWindow();
        }

        void merchantSide() /* buying, or selling */
        {
            const bool sells = t.is.kind == STALL_BLACK;
            if ( !ground( sells ? "tpmrkass.pcx" : "tpmrkabs.pcx" ) )
                return;
            t.is.kind = sells ? STALL_RELICS : STALL_BLACK;
            t.doll.first = 0;
            t.dealt = false;
            t.give = t.want = -1;
            touchWindow();
        }

        void postSide() /* for others, or for somebody */
        {
            const bool gives = t.is.kind == STALL_POST;
            if ( !ground( gives ? "tpmrkpts.pcx" : "tpmrkres.pcx" ) )
                return;
            t.is.kind = gives ? STALL_GIVE : STALL_POST;
            t.dealt = false;
            t.give = t.want = -1;
            t.many = 0;
            touchWindow();
        }

        void deal()
        {
            switch ( t.is.kind ) {
            case STALL_DOCK:
                if ( worldDockBuild( -1, t.is.thing ) )
                    t.done = true;
                break;
            case STALL_POST:
                if ( worldDeal( t.give, t.want, t.many, markets() ) )
                    nobodyChosen();
                break;
            case STALL_GIVE:
                if ( worldGive( t.give, other( t.want ), t.many ) )
                    nobodyChosen();
                break;
            case STALL_BLACK:
                if ( worldWareBuy( t.is.thing, t.want, t.give ) )
                    nobodyChosen();
                else
                    tell( 327 );
                break;
            case STALL_FREELANCE:
                if ( worldHirelingSell( t.give, t.want, t.many ) )
                    nobodyChosen();
                break;
            case STALL_ALTAR:
                if ( t.arts ) {
                    uint16_t given[ALTAR_ARTS];
                    int n = 0;
                    for ( uint16_t & a : t.art )
                        if ( a ) {
                            given[n++] = a;
                            a = 0;
                        }
                    worldOfferArts( given, n );
                    nobodyChosen();
                }
                else if ( worldOfferArmy( t.put ) )
                    nobodyChosen();
                break;
            case STALL_UNIVERSITY:
                worldCourse( t.want );
                [[fallthrough]];
            default:
                t.done = t.is.kind != STALL_UNIVERSITY;
                break;
            case STALL_DWELLING: {
                if ( !worldDwellingHire( t.is.thing, t.give, t.many ) ) {
                    {
                        int many;
                        tell( 426, { worldCreature( dweller( t.give, many ) ).plural } );
                    }
                    break;
                }
                int left = 0;
                for ( int i = 0; i < cells( 0 ); ++i ) {
                    int many;
                    dweller( i, many );
                    left += many;
                }
                t.many = 0;
                t.done = !left;
                touchAll();
                break;
            }
            case STALL_RELICS:
                if ( worldRelicSell( t.give, t.want ) )
                    nobodyChosen();
                touchAll();
                break;
            case STALL_BONES:
                for ( int i = 0; i < ARMY; ++i )
                    if ( t.put[i] )
                        worldBonesMake( i );
                memset( t.put, 0, sizeof t.put );
                touchAll();
                break;
            case STALL_TAVERN:
                t.done = worldInnHire( t.give );
                touchAll();
                break;
            }
        }

        void out() /* of the window, or of the question in it */
        {
            if ( t.is.kind != STALL_UNIVERSITY || t.want < 0 ) {
                t.done = true;
                return;
            }
            Image other;
            if ( !other.load( t.a->pictures, "univers1.pcx" ) ) {
                t.done = true;
                return;
            }
            other.remap();
            t.back.drop();
            t.back = other;
            t.want = -1;
            touchAll();
        }

        void act( const int a )
        {
            if ( a >= RAISE ) {
                raise( a - RAISE );
                return;
            }
            switch ( a ) {
            case OKAY:
                out();
                break;
            case DEAL:
                deal();
                if ( t.is.kind == STALL_UNIVERSITY )
                    out();
                break;
            case MOST:
                setMany( most() );
                break;
            case LESS:
            case MORE:
                setMany( t.many + ( a == LESS ? -1 : 1 ) );
                break;
            case ALL:
                if ( t.is.kind == STALL_BONES )
                    for ( int i = 0; i < ARMY; ++i )
                        t.put[i] = stacks()[i].who == NOBODY ? 0 : stacks()[i].many;
                else if ( t.arts )
                    layAll( true );
                else {
                    for ( int i = 0; i < ARMY; ++i )
                        t.put[i] = hero().army[i].who == NOBODY ? 0 : hero().army[i].many;
                    for ( int i = 0; i < ARMY; ++i )
                        if ( t.put[i] ) { /* the first one leaves a creature */
                            --t.put[i];
                            break;
                        }
                    t.many = t.give < 0 ? 0 : t.put[t.give];
                }
                touchWindow();
                break;
            case SELLS:
                merchantSide();
                break;
            case GIVES:
                postSide();
                break;
            case HALF:
                t.half = !t.half;
                touchWindow();
                break;
            case SWEEP:
                layAll( false );
                touchWindow();
                break;
            case SWITCH:
                altarSide( !t.arts );
                break;
            case GUILD:
                t.thieves = true;
                break;
            default:
                break;
            }
        }

        /* ---- drawing ---- */
        void drawResources( const Band & b, const int side, int gives, int gets )
        {
            for ( int r = 0; r < RESOURCES; ++r ) {
                const Cell c = cell( side, r );
                put( b, t.goods, r, c.x + 19, c.y + 8 );
                char s[32] = "";
                if ( !side )
                    snprintf( s, sizeof s, "%d", world().have[r] );
                else if ( t.give >= 0 ) {
                    const bool can = t.is.kind == STALL_RELICS ? worldRelicRate( artAt( hero(), t.give ), r, gives, gets ) : t.is.kind == STALL_FREELANCE ? worldHireling( hero().army[t.give].who, r, gives, gets ) : marketRate( markets(), t.give, r, gives, gets );
                    if ( !can )
                        snprintf( s, sizeof s, "%.31s", t.line[SAME] );
                    else if ( gives == 1 )
                        snprintf( s, sizeof s, "%d", gets );
                    else
                        snprintf( s, sizeof s, "%d/%d", gets, gives );
                }
                say( b, c.x + 35, c.y + 55, s );
                if ( r == ( side ? t.want : t.give ) )
                    ring( b, c.x, c.y, c.w, c.h );
            }
        }
        void drawCreatures( const Band & b, const int side )
        {
            for ( int i = 0; i < ARMY; ++i ) {
                const Force & f = stacks()[i];
                const bool bones = t.is.kind == STALL_BONES;
                if ( f.who == NOBODY || ( side && !t.put[i] ) || ( bones && !side && t.put[i] ) )
                    continue;
                const Cell c = cell( side, i );
                put( b, t.large, f.who + 2, c.x, c.y );
                char s[32];
                if ( side && !bones )
                    snprintf( s, sizeof s, "%d exp", worldLearnt( hero(), t.put[i] * worldOffering( f.who ) ) );
                else
                    snprintf( s, sizeof s, "%u", f.many );
                say( b, c.x + 30, c.y + 77, s );
                if ( i == t.give )
                    ring( b, c.x, c.y, c.w - 1, c.h );
            }
        }

        void drawMarket( const Band & b )
        {
            const bool hires = t.is.kind == STALL_FREELANCE, black = t.is.kind == STALL_BLACK, sells = t.is.kind == STALL_RELICS;
            char s[400], what[2][40] = {}, n[2][16];
            int gives, gets;
            const bool offer = rate( gives, gets );
            say( b, 299, 27, t.is.kind == STALL_POST && t.is.town < 0 ? t.line[TRADING_POST] : t.is.name, inkYellow, BIG );
            if ( offer ) {
                snprintf( n[0], sizeof n[0], "%d", gets );
                snprintf( n[1], sizeof n[1], "%d", gives );
                const auto units = []( const int i ) { return t.line[i == 1 ? UNIT : UNITS]; };
                if ( black )
                    worldArt( static_cast<uint16_t>( worldWare( t.is.thing, t.want ) ), what[0], sizeof what[0] );
                else
                    worldResource( t.want, what[0], sizeof what[0] );
                if ( hires )
                    snprintf( what[1], sizeof what[1], "%s", gives == 1 ? worldCreature( hero().army[t.give].who ).name : worldCreature( hero().army[t.give].who ).plural );
                else if ( sells )
                    worldArt( artAt( hero(), t.give ), what[1], sizeof what[1] );
                else
                    worldResource( t.give, what[1], sizeof what[1] );
                const char * const full[] = { n[0], units( gets ), what[0], n[1], units( gives ), what[1] };
                const char * const brief[] = { n[0], units( gets ), what[0], n[1], what[1] };
                const char * const art[] = { what[0], n[1], units( gives ), what[1] };
                const char * const relic[] = { n[0], units( gets ), what[0], what[1] };
                fill( s, sizeof s, t.line[sells ? OFFER_RELIC : black ? OFFER_ART : hires ? OFFER_CREATURE : OFFER], sells ? relic : black ? art : hires ? brief : full, sells || black ? 4 : hires ? 5 : 6 );
            }
            else
                snprintf( s, sizeof s, "%s", t.line[t.dealt ? THANKS : HELLO] );
            speech( b, 316, 48, 256, 75, s );
            if ( hires ) {
                const char * const name = hero().name;
                fill( s, sizeof s, t.line[CREATURES_OF], &name, 1 );
                say( b, 155, 103, s );
                drawCreatures( b, 0 );
            }
            else if ( sells ) {
                const char * const name = hero().name;
                fill( s, sizeof s, t.line[ARTS_OF], &name, 1 );
                say( b, 155, 56, s );
                dollDraw( b, t.doll );
                if ( t.give >= 0 )
                    put( b, t.things, artNumber( artAt( hero(), t.give ) ), 135, 470 );
            }
            else {
                say( b, 156, 148, t.line[OWN] );
                drawResources( b, 0, 0, 0 );
            }
            say( b, 445, 148, t.line[FOR_TRADE] );
            if ( black )
                for ( int i = 0; i < WARES; ++i )
                    if ( const int art = worldWare( t.is.thing, i ) ) {
                        const Cell c = cell( 1, i );
                        put( b, t.things, art, c.x + 13, c.y );
                        if ( t.give >= 0 ) {
                            snprintf( s, sizeof s, "1/%d", worldWarePrice( art, t.give ) );
                            say( b, c.x + 35, c.y + 57, s );
                        }
                        if ( i == t.want )
                            ring( b, c.x, c.y, c.w, c.h );
                    }
            if ( !black )
                drawResources( b, 1, 0, 0 );
            if ( offer ) {
                const int times = black || sells ? 1 : t.many;
                if ( hires )
                    put( b, t.large, hero().army[t.give].who + 2, 128, 450 );
                else if ( !sells )
                    put( b, t.goods, t.give, 141, 457 );
                number( b, 157, hires || sells ? 526 : 504, times * gives );
                if ( black )
                    put( b, t.things, worldWare( t.is.thing, t.want ), 423, 449 );
                else
                    put( b, t.goods, t.want, 429, 457 );
                number( b, 445, 504, times * gets );
            }
            if ( !black && !sells )
                drawSlider( b );
        }

        void drawGive( const Band & b )
        {
            char s[400];
            say( b, 299, 27, t.is.town < 0 ? t.line[TRADING_POST] : t.is.name, inkYellow, BIG );
            const bool offer = t.give >= 0 && t.want >= 0;
            if ( offer ) {
                char what[40];
                worldResource( t.give, what, sizeof what );
                const char * const with[] = { what, worldColour( other( t.want ) ) };
                fill( s, sizeof s, t.line[CAN_GIVE], with, 2 );
            }
            else
                snprintf( s, sizeof s, "%s", t.line[t.dealt ? MORE_GIFTS : HOW_TO_GIVE] );
            speech( b, 29, 48, 256, 75, s );
            say( b, 157, 149, t.line[OWN] );
            say( b, 445, 57, t.line[PLAYERS] );
            drawResources( b, 0, 0, 0 );
            for ( int i = 0; i < others(); ++i ) {
                const Cell c = cell( 1, i );
                put( b, t.house, other( i ), c.x, c.y );
                say( b, c.x + 29, c.y + 76, worldColour( other( i ) ) );
                if ( i == t.want )
                    ring( b, c.x, c.y, c.w, c.h );
            }
            if ( offer ) {
                put( b, t.goods, t.give, 142, 458 );
                number( b, 158, 506, t.many );
                put( b, t.house, other( t.want ), 416, 451 );
                say( b, 445, 527, worldColour( other( t.want ) ) );
            }
            drawSlider( b );
        }

        void drawAltar( const Band & b )
        {
            const Hero & h = hero();
            speech( b, 15, 415, 125, 50, t.line[NEXT_LEVEL], inkYellow );
            speech( b, 15, 495, 125, 40, t.line[ON_ALTAR], inkYellow );
            number( b, 76, 477, std::max( 0, worldExperience( h.level + 1 ) - h.experience ) );
            number( b, 76, 545, offered() );
            if ( t.arts ) {
                say( b, 450, 32, t.line[GIVE_ARTS], inkYellow );
                say( b, 302, 424, t.line[MOVE_ARTS], inkYellow );
                for ( int i = 0; i < ALTAR_ARTS; ++i )
                    if ( t.art[i] ) {
                        const Cell c = cell( 1, i );
                        put( b, t.things, artNumber( t.art[i] ), c.x, c.y );
                        number( b, c.x + 21, c.y + 54, worldRelic( t.art[i] ) );
                    }
                dollDraw( b, t.doll );
                Sprite * things;
                if ( const int held = dollHeld( things ) ) {
                    put( b, t.things, held, 280, 442 );
                    number( b, 302, 502, worldRelic( held ) );
                }
                return;
            }
            char s[80];
            const char * const name = h.name;
            fill( s, sizeof s, t.line[CREATURES_OF], &name, 1 );
            say( b, 155, 30, s, inkYellow );
            say( b, 450, 30, t.line[ALTAR_NAME], inkYellow );
            speech( b, 320, 56, 256, 40, t.line[HOW_TO], inkYellow );
            drawCreatures( b, 0 );
            drawCreatures( b, 1 );
            if ( t.give >= 0 ) {
                put( b, t.large, h.army[t.give].who + 2, 149, 422 );
                number( b, 179, 502, t.many );
                if ( t.many ) {
                    put( b, t.large, h.army[t.give].who + 2, 395, 422 );
                    snprintf( s, sizeof s, "%d exp", worldLearnt( h, t.many * worldOffering( h.army[t.give].who ) ) );
                    say( b, 425, 502, s );
                }
            }
            drawSlider( b );
        }

        void drawBones( const Band & b )
        {
            say( b, 153, 29, t.line[HOLDING], inkYellow );
            say( b, 448, 29, t.line[TRANSFORMER], inkYellow );
            speech( b, 26, 60, 255, 36, t.line[MOVE_THERE], inkYellow );
            speech( b, 320, 60, 255, 36, t.line[BECOME], inkYellow );
            drawCreatures( b, 0 );
            drawCreatures( b, 1 );
        }
        void drawUniversity( const Band & b )
        {
            char s[400], name[40];
            if ( t.want >= 0 ) {
                char cost[8], basic[24];
                worldAbility( t.want, 1, s, sizeof s );
                /* "Basic Archery": its two words are two holes of the text */
                const char * const gap = strchr( s, ' ' );
                snprintf( basic, sizeof basic, "%.*s", gap ? static_cast<int>( gap - s ) : 0, s );
                snprintf( name, sizeof name, "%.39s", gap ? gap + 1 : s );
                snprintf( cost, sizeof cost, "%d", TUITION );
                const char * const with[] = { basic, name, cost };
                fill( s, sizeof s, t.line[TUITION_IS], with, 3 );
                speech( b, 24, 129, 413, 70, s );
                say( b, 230, 37, name );
                put( b, t.skills, t.want * 3 + 3, 211, 51 );
                say( b, 230, 107, basic );
                put( b, t.goods, GOLD, 210, 210 );
                say( b, 230, 267, cost );
                return;
            }
            say( b, 231, 26, t.is.name, inkYellow, MEDIUM );
            if ( t.is.town >= 0 )
                put( b, t.house, t.is.building, 232 - t.house->fullW / 2, 76 - t.house->fullH / 2 );
            else if ( t.house ) {
                const Frame & f = t.house->frame[0];
                draw( b, *t.house, 0, t.x + 232 - f.x - f.w / 2, t.y + 76 - f.y - f.h / 2 );
            }
            speech( b, 24, 129, 413, 70, t.line[CLERK] );
            for ( int i = 0; i < 4; ++i ) {
                const int what = t.course[i];
                if ( what >= ABILITIES )
                    continue;
                const Cell c = cell( 0, i );
                const CourseState st = worldCourseState( what );
                const Image & bar = t.bar[st == COURSE_KNOWN ? 0 : st == COURSE_FULL ? 2 : 1];
                bar.draw( b, t.x + c.x - 28, t.y + c.y - 22 );
                bar.draw( b, t.x + c.x - 28, t.y + c.y + 48 );
                put( b, t.skills, what * 3 + 3, c.x, c.y );
                worldAbility( what, 1, s, sizeof s );
                char * const gap = strchr( s, ' ' );
                if ( gap )
                    *gap = 0;
                say( b, c.x + 22, c.y - 13, gap ? gap + 1 : s );
                say( b, c.x + 22, c.y + 57, gap ? s : "" );
            }
        }

        void drawGarrison( const Band & b )
        {
            char s[96];
            const Thing & at = map().thing[t.is.thing];
            const Kind & k = map().kind[at.kind];
            const bool post = at.z != NOWHERE && at.owner == world().player && ( k.id == 33 || k.id == 219 || k.id == 53 || k.id == 220 );
            const Force * first = nullptr;
            for ( int i = ARMY; i-- > 0; )
                if ( stands( i ).who != NOBODY )
                    first = &stands( i );
            const char * const who = first ? worldCreature( first->who ).plural : "";
            fill( s, sizeof s, t.line[post ? LEAVE_GUARDS : MAKE_ROOM], &who, 1 );
            say( b, 275, 30, s, inkYellow, BIG );
            put( b, t.house, at.owner < 8 ? at.owner : world().player, 28, 124 );
            t.face[0].draw( b, t.x + 29, t.y + 222 );
            for ( int i = 0; i < 2 * ARMY; ++i ) {
                const Force & f = stands( i );
                const Cell c = cell( 0, i );
                if ( f.who != NOBODY ) {
                    put( b, t.large, f.who + 2, c.x, c.y );
                    snprintf( s, sizeof s, "%u", f.many );
                    textDraw( b, t.x + c.x + 57 - textWidth( s ), t.y + c.y + 64 - textHeight( SMALL ), s, PAL_WHITE );
                }
                if ( t.give == i )
                    put( b, t.large, 1, c.x, c.y );
            }
        }

        void drawFort( const Band & b )
        {
            say( b, 325, 32, t.is.name, inkYellow, BIG );
            t.face[0].draw( b, t.x + 30, t.y + 60 );
            char s[16];
            const auto right = [&]( const int x, const int y, const char * p ) { textDraw( b, t.x + x - textWidth( p ), t.y + y - textHeight( SMALL ), p, PAL_WHITE ); };
            int sum[RESOURCES];
            for ( int i = 0; i < ARMY; ++i ) {
                const Force & f = hero().army[i];
                if ( f.who == NOBODY )
                    continue;
                const Cell c = cell( 0, i );
                put( b, t.large, f.who + 2, c.x, c.y );
                snprintf( s, sizeof s, "%u", f.many );
                right( c.x + 57, c.y + 64, s );
                if ( raising( i, sum ) < NO_GOLD )
                    continue;
                int n = 0;
                for ( int r = RESOURCES; r-- > 0 && n < 2; )
                    if ( sum[r] ) { /* gold first */
                        put( b, t.small, r, 104 + 76 * i, 128 + 20 * n );
                        snprintf( s, sizeof s, "%d", sum[r] );
                        right( 168 + 76 * i, 144 + 20 * n++, s );
                    }
                if ( !n ) {
                    put( b, t.small, GOLD, 104 + 76 * i, 128 );
                    right( 168 + 76 * i, 144, t.line[FREE] );
                }
            }
            raising( ARMY, sum );
            for ( int r = 0; r < RESOURCES; ++r )
                if ( sum[r] ) {
                    put( b, t.small, r, 104 + 76 * r, 237 );
                    snprintf( s, sizeof s, "%d", sum[r] );
                    right( 166 + 76 * r, 253, s );
                }
        }

        void drawCost( const Band & b, const uint16_t * cost, const int times, const int x )
        {
            int n = 0, at = 0;
            for ( int r = 0; r < RESOURCES; ++r )
                n += cost[r] != 0;
            for ( int r = 0; r < RESOURCES; ++r )
                if ( cost[r] ) {
                    const int cx = x + 44 * at++ - ( n - 1 ) * 22;
                    put( b, t.goods, r, cx - 16, 244 );
                    number( b, cx, 285, cost[r] * times );
                }
        }
        void drawDwelling( const Band & b )
        {
            int there, who = dweller( t.give, there );
            char s[80];
            snprintf( s, sizeof s, "Recruit %s", worldCreature( who ).plural );
            say( b, 243, 28, s, inkYellow, BIG );
            for ( int i = 0; i < cells( 0 ); ++i ) {
                const Cell c = cell( 0, i );
                const Band in = b.cut( t.x + c.x + 1, t.y + c.y + 1, 100, 130 );
                if ( in.w && in.h && t.creature[i] ) {
                    t.card[t.is.kind != STALL_DWELLING].draw( in, t.x + c.x + 1, t.y + c.y + 1 );
                    const Group * g = t.creature[i]->find( 2 );
                    if ( !g || !g->count )
                        g = t.creature[i]->find( 0 );
                    if ( g && g->count ) {
                        const Frame & f = t.creature[i]->frame[g->first];
                        draw( in, *t.creature[i], g->first, t.x + c.x + 51 - f.x - f.w / 2, t.y + c.y + 1 - 155 );
                    }
                }
                frameDraw( b, t.x + c.x, t.y + c.y, c.w, c.h, i == t.give ? inkYellow : inkGold );
                if ( i == t.give )
                    frameDraw( b, t.x + c.x - 1, t.y + c.y - 1, c.w + 2, c.h + 2, inkYellow );
            }
            say( b, 113, 231, phrase( 347 ) );
            say( b, 371, 231, phrase( 467 ) );
            say( b, 205, 233, phrase( 466 ) );
            say( b, 280, 233, phrase( 17 ) );
            drawCost( b, worldCreature( who ).cost, 1, 113 );
            if ( t.many )
                drawCost( b, worldCreature( who ).cost, t.many, 371 );
            number( b, 205, 252, there - t.many );
            number( b, 280, 252, t.many );
            drawSlider( b );
        }

        void drawTavern( const Band & b )
        {
            /* the original plays a film here: the house, as it stands on the map */
            if ( const Band in = b.cut( t.x + 70, t.y + 56, 256, 120 ); in.w && in.h && t.house ) {
                const Frame & f = t.house->frame[0];
                draw( in, *t.house, 0, t.x + 198 - f.x - f.w / 2, t.y + 116 - f.y - f.h / 2 );
            }
            const World & w = world();
            say( b, 197, 28, t.is.name, inkYellow, BIG );
            speech( b, 32, 192, 330, 66, t.rumor );
            say( b, 145, 283, phrase( "jktext.txt", 38 ), inkYellow, MEDIUM );
            number( b, 320, 327, HERO_COST );
            for ( int i = 0; i < OFFERS; ++i ) {
                if ( !w.offered[i] )
                    continue;
                const Cell c = cell( 0, i );
                t.face[i].draw( b, t.x + c.x, t.y + c.y );
                if ( i != t.give )
                    continue;
                ring( b, c.x, c.y, c.w, c.h );
                const Hero & h = w.offer[i];
                char s[128];
                said( s, sizeof s, 216, { h.name, h.level, h.rank, worldArtsOf( h ) } );
                speech( b, 30, 374, 233, 32, s );
            }
            char s[96] = "";
            if ( const HireState is = worldInnState( t.give ); is == HIRE_POOR || is == HIRE_MANY )
                said( s, sizeof s, "tvrninfo.txt", is - HIRE_POOR, 0, { 8 } );
            say( b, 197, 488, s );
        }

        void drawDock( const Band & b )
        {
            const Group * const g = t.house ? t.house->find( 7 ) : nullptr;
            if ( const Band in = b.cut( t.x + 100, t.y + 69, t.card[0].w, t.card[0].h ); in.w && in.h ) {
                t.card[0].draw( in, t.x + 100, t.y + 69 );
                if ( g && g->count ) {
                    Look look;
                    look.flag = static_cast<uint8_t>( PAL_PLAYER + world().player );
                    draw( in, *t.house, g->first + t.sails % g->count, t.x + 100 + ( t.card[0].w - t.house->fullW ) / 2, t.y + 69 + ( t.card[0].h - t.house->fullH ) / 2, look );
                }
            }
            say( b, 164, 27, phrase( "jktext.txt", 13 ), inkYellow, BIG );
            say( b, 164, 220, phrase( "jktext.txt", 14 ), PAL_WHITE, MEDIUM );
            put( b, t.goods, GOLD, 100, 244 );
            put( b, t.goods, WOOD, 196, 244 );
            number( b, 118, 294, BOAT_GOLD );
            number( b, 212, 294, BOAT_WOOD );
            say( b, 164, t.back.h - 17, worldDockState( -1, t.is.thing ) == DOCK_POOR ? t.line[NO_BOAT] : "" );
        }

        void drawStall( const Band & b )
        {
            sceneUnder( b, t.before.draw );
            textCover( t.x, t.y, t.back.w + 8, t.back.h + 8 );
            t.back.draw( b, t.x, t.y );
            for ( const Band & c : { b.cut( t.x + t.back.w, t.y + 8, 8, t.back.h ), b.cut( t.x + 8, t.y + t.back.h, t.back.w - 8, 8 ) } ) /* its shadow */
                for ( int i = 0; c.w && i < c.h; ++i )
                    for ( int k = 0; k < c.w; ++k )
                        c.px[i * c.stride + k] = shade[1][c.px[i * c.stride + k]];
            switch ( t.is.kind ) {
            case STALL_ALTAR:
                drawAltar( b );
                break;
            case STALL_BONES:
                drawBones( b );
                break;
            case STALL_UNIVERSITY:
                drawUniversity( b );
                break;
            case STALL_FORT:
                drawFort( b );
                break;
            case STALL_DWELLING:
                drawDwelling( b );
                break;
            case STALL_TAVERN:
                drawTavern( b );
                break;
            case STALL_DOCK:
                drawDock( b );
                break;
            case STALL_GARRISON:
                drawGarrison( b );
                break;
            case STALL_GIVE:
                drawGive( b );
                break;
            default:
                drawMarket( b );
            }
            drawButtons( b );
            if ( t.status[0] )
                say( b, t.back.w / 2, t.back.h - 17, t.status );
        }

        void click()
        {
            if ( slides() ) {
                const Track k = track();
                t.dragging = most() > 0 && t.mx >= t.x + k.x + 16 && t.mx < t.x + k.x + k.w - 16 && t.my >= t.y + k.y && t.my < t.y + k.y + 17;
                if ( t.dragging )
                    return;
            }
            int side;
            const int i = cellAt( side );
            if ( t.is.kind == STALL_ALTAR && t.arts ) {
                if ( const int at = dollAt( t.doll, t.mx, t.my ); at >= 0 ) {
                    dollClick( &t.doll, 1, 0, at );
                    status( "" );
                    touchWindow();
                    return;
                }
                if ( i < 0 )
                    return;
                Sprite * things;
                if ( dollHeld( things ) ) {
                    const int from = dollFrom();
                    dollDrop();
                    if ( !lay( from, t.art[i] ? -1 : i ) )
                        tell( 483 );
                }
                else if ( t.art[i] && artGive( hero(), t.art[i] ) )
                    t.art[i] = 0;
                touchWindow();
                return;
            }
            if ( t.is.kind == STALL_RELICS )
                if ( const int at = dollAt( t.doll, t.mx, t.my ); at >= 0 ) {
                    if ( at == DOLL_LEFT || at == DOLL_RIGHT ) {
                        dollClick( &t.doll, 1, 0, at );
                        t.give = -1;
                    }
                    else if ( const uint16_t art = artAt( hero(), at ); art && !( art & ART_LOCK ) && worldRelic( art ) )
                        t.give = at;
                    else if ( art )
                        tell( 22 );
                    touchWindow();
                    return;
                }
            if ( i >= 0 && t.is.kind == STALL_BONES ) {
                const Force & f = stacks()[i];
                if ( f.who != NOBODY && !side && !t.put[i] && worldBones( f.who ) == f.who )
                    tell( f.many == 1 ? 491 : 492, { f.many == 1 ? worldCreature( f.who ).name : worldCreature( f.who ).plural } );
                else if ( f.who != NOBODY && side == ( t.put[i] != 0 ) )
                    t.put[i] = side ? 0 : f.many;
                touchWindow();
            }
            else if ( i >= 0 )
                choose( side, i );
        }

        void hover()
        {
            char s[96] = "", name[64];
            int side, many;
            const int i = cellAt( side );
            if ( t.is.kind == STALL_RELICS && i < 0 ) {
                if ( const int at = dollAt( t.doll, t.mx, t.my ); at >= 0 )
                    dollName( t.doll, at, s, sizeof s );
            }
            else if ( t.is.kind == STALL_BONES && i >= 0 ) {
                if ( const Force & f = stacks()[i]; f.who != NOBODY && side == ( t.put[i] != 0 ) )
                    snprintf( s, sizeof s, "%s", worldCreature( side ? worldBones( f.who ) : f.who ).plural );
            }
            else if ( t.is.kind == STALL_ALTAR && t.arts ) {
                if ( const int at = dollAt( t.doll, t.mx, t.my ); at >= 0 )
                    dollName( t.doll, at, s, sizeof s );
                else if ( i >= 0 && t.art[i] )
                    worldArt( t.art[i], s, sizeof s );
            }
            else if ( i >= 0 && ( t.is.kind == STALL_ALTAR || t.is.kind == STALL_FORT || ( t.is.kind == STALL_FREELANCE && !side ) ) ) {
                if ( const Force & f = hero().army[i]; f.who != NOBODY )
                    snprintf( s, sizeof s, "%s", worldCreature( f.who ).plural );
            }
            else if ( i >= 0 && t.is.kind == STALL_BLACK && side ) {
                if ( const int art = worldWare( t.is.thing, i ) )
                    worldArt( static_cast<uint16_t>( art ), s, sizeof s );
            }
            else if ( i >= 0 && t.is.kind == STALL_GIVE && side )
                snprintf( s, sizeof s, "%s", worldColour( other( i ) ) );
            else if ( i >= 0 && market() )
                worldResource( i, s, sizeof s );
            else if ( i >= 0 && t.is.kind == STALL_UNIVERSITY && t.course[i] < ABILITIES )
                worldAbility( t.course[i], 1, s, sizeof s );
            else if ( i >= 0 && t.is.kind == STALL_DWELLING && dweller( i, many ) < CREATURES )
                snprintf( s, sizeof s, "%s", worldCreature( dweller( i, many ) ).plural );
            else if ( i >= 0 && t.is.kind == STALL_GARRISON ) {
                if ( const Force & f = stands( i ); f.who != NOBODY )
                    snprintf( s, sizeof s, "%u %s", f.many, f.many == 1 ? worldCreature( f.who ).name : worldCreature( f.who ).plural );
            }
            else if ( t.is.kind == STALL_FORT ) {
                Button list[BUTTONS];
                for ( int k = 0, n = buttons( list ); k < n; ++k )
                    if ( list[k].act >= RAISE && t.mx >= list[k].x && t.my >= list[k].y && t.mx < list[k].x + list[k].s->fullW && t.my < list[k].y + list[k].s->fullH ) {
                        const int at = list[k].act - RAISE;
                        if ( at == ARMY )
                            snprintf( s, sizeof s, "%.95s", t.line[BETTER_ALL] );
                        else if ( const Force & f = hero().army[at]; f.who != NOBODY ) {
                            snprintf( name, sizeof name, "%s", worldCreature( f.who ).plural );
                            const char * const with = name;
                            fill( s, sizeof s, t.line[BETTER], &with, 1 );
                        }
                    }
            }
            if ( t.is.kind != STALL_TAVERN )
                status( s );
        }

        bool loadAll()
        {
            const Lod &pic = t.a->pictures, &spr = t.a->sprites;
            static const char * const backs[] = { "tpmrkres.pcx", "tpmrkabs.pcx", "tpmrkcrs.pcx", "altarmon.pcx", "univers1.pcx", "aphlftbk.pcx", "tprcrt.pcx", "tptavern.pcx", "garrison.pcx", "tpship.pcx", "tpmrkass.pcx", "sktrnbk.pcx", "tpmrkpts.pcx" };
            t.arts = t.is.kind == STALL_ALTAR && worldGood( hero() );
            if ( !t.back.load( pic, t.arts ? "altrart2.pcx" : backs[t.is.kind] ) )
                return false;
            bool ok = true;
            const auto sprite = [&]( Sprite *& to, const char * name ) { ok = ok && ( to = spriteLoad( spr, name ) ); };
            char name[24], icons[16] = "";
            if ( t.is.town >= 0 )
                snprintf( icons, sizeof icons, "%s.def", TOWNS[worldTown( t.is.town ).type].icons );
            if ( market() ) {
                sprite( t.goods, "resource.def" );
                sprite( t.okay, "iok6432.def" );
                sprite( t.deal, t.is.kind == STALL_ALTAR ? "altsacr.def" : "tpmrkb.def" );
            }
            if ( posts() ) {
                sprite( t.to[0], "tpmrkbu1.def" );
                sprite( t.to[1], "tpmrkbu5.def" );
                sprite( t.house, "crest58.def" );
            }
            if ( t.is.kind != STALL_BLACK && t.is.kind != STALL_RELICS && ( market() || t.is.kind == STALL_DWELLING ) ) {
                sprite( t.most, "ircbtns.def" );
                sprite( t.slider, "igpcrdiv.def" );
            }
            if ( t.is.kind == STALL_FREELANCE || t.is.kind == STALL_ALTAR || t.is.kind == STALL_FORT || t.is.kind == STALL_GARRISON || t.is.kind == STALL_BONES )
                sprite( t.large, "twcrport.def" );
            if ( t.is.kind == STALL_BLACK || t.is.kind == STALL_ALTAR || t.is.kind == STALL_RELICS )
                sprite( t.things, "artifact.def" );
            if ( t.is.town >= 0 && ( t.is.kind == STALL_BLACK || t.is.kind == STALL_RELICS ) ) {
                sprite( t.to[0], "tpmrkbu3.def" );
                sprite( t.to[1], "tpmrkbu2.def" );
                ok = ok && dollLoad( *t.a );
                t.doll = { world().now, t.x - 361, t.y + 46, 0 };
            }
            const auto face = [&]( const int i, const Hero & h ) {
                portraitName( h.portrait(), name, sizeof name, true );
                t.face[i].load( pic, name );
            };
            const Kind & k = map().kind[map().thing[t.is.thing].kind];
            switch ( t.is.kind ) {
            case STALL_BONES:
                sprite( t.pack, "altarmy.def" );
                sprite( t.deal, "altsacr.def" );
                sprite( t.no, "icancel.def" );
                break;
            case STALL_ALTAR:
                sprite( t.all, "altfill.def" );
                sprite( t.pack, "altarmy.def" );
                sprite( t.no, "altembk.def" );
                sprite( t.to[0], "altart.def" );
                sprite( t.to[1], "altsacc.def" );
                ok = ok && dollLoad( *t.a );
                t.doll = { world().now, t.x - 365, t.y - 11, 0 };
                break;
            case STALL_UNIVERSITY:
                worldCourses( t.is.thing, t.course );
                sprite( t.skills, "secskill.def" );
                sprite( t.goods, "resource.def" );
                sprite( t.okay, "iokay.def" );
                sprite( t.deal, "iby6432.def" );
                sprite( t.no, "icancel.def" );
                sprite( t.house, t.is.town < 0 ? k.def : icons );
                ok = ok && t.bar[0].load( pic, "univgold.pcx" ) && t.bar[1].load( pic, "univgren.pcx" ) && t.bar[2].load( pic, "univred.pcx" );
                break;
            case STALL_FORT:
                sprite( t.small, "smalres.def" );
                sprite( t.okay, "iokay.def" );
                for ( int i = 0; i < 3; ++i ) {
                    snprintf( name, sizeof name, "aphlf1%c.def", "ryg"[i] );
                    sprite( t.raise[i], name );
                    snprintf( name, sizeof name, "aphlf4%c.def", "ryg"[i] );
                    sprite( t.whole[i], name );
                }
                face( 0, hero() );
                break;
            case STALL_DWELLING: {
                sprite( t.goods, "resource.def" );
                sprite( t.deal, "iby6432.def" );
                sprite( t.no, "icn6432.def" );
                int many;
                const char * ground = "crbkgneu";
                for ( int i = 0; i < cells( 0 ); ++i ) {
                    const int who = dweller( i, many );
                    snprintf( name, sizeof name, "%s.def", CREATURE_DEF[who] );
                    sprite( t.creature[i], name );
                    ground = creatureGround( who );
                }
                snprintf( name, sizeof name, "%s.pcx", ground );
                ok = ok && t.card[0].load( pic, name );
                t.give = 0;
                for ( int i = cells( 0 ); i-- > 0; ) {
                    dweller( i, many );
                    if ( many )
                        t.give = i;
                }
                break;
            }
            case STALL_GARRISON:
                sprite( t.okay, "iok6432.def" );
                sprite( t.deal, "idv6432.def" );
                sprite( t.house, "crest58.def" );
                face( 0, hero() );
                break;
            case STALL_DOCK:
                sprite( t.goods, "resource.def" );
                sprite( t.deal, "ibuy30.def" );
                sprite( t.no, "icancel.def" );
                snprintf( name, sizeof name, "ab0%d_.def", 1 + worldDockBoat( -1 ) );
                sprite( t.house, name );
                ok = ok && t.card[0].load( pic, "tpshipbk.pcx" );
                break;
            case STALL_TAVERN:
                sprite( t.guild, "tptav02.def" );
                sprite( t.deal, "tptav01.def" );
                sprite( t.no, "icancel.def" );
                sprite( t.house, k.def );
                worldRumor( pic, t.rumor, sizeof t.rumor );
                for ( int i = 0; i < OFFERS; ++i )
                    if ( world().offered[i] )
                        face( i, world().offer[i] );
                t.give = world().offered[0] ? 0 : 1;
                break;
            default:
                break;
            }
            return ok;
        }
        Image * const images[] = { &t.back, &t.card[0], &t.card[1], &t.bar[0], &t.bar[1], &t.bar[2], &t.face[0], &t.face[1] };
    }

    void stallShut();
    static bool stallTry( const Archives & a, const Stall & s )
    {
        t = {};
        t.a = &a;
        t.is = s;
        t.give = t.want = -1;
        t.cache = cacheLend( 1024 * 1024 );
        t.mark = spritesMark();
        t.open = true;
        lastError = nullptr;
        static const int16_t sizes[][2] = { { 601, 593 }, { 601, 593 }, { 601, 593 }, { 601, 595 }, { 465, 388 }, { 652, 348 }, { 485, 395 }, { 395, 504 }, { 549, 396 }, { 328, 389 }, { 601, 593 }, { 600, 485 }, { 601, 593 } };
        t.x = ( GAME_W - sizes[s.kind][0] ) / 2;
        t.y = ( GAME_H - sizes[s.kind][1] ) / 2;
        worldLine( a.pictures, CELLS, LINES, t.line[0], sizeof t.line[0] );
        if ( !loadAll() || !swapSync() ) {
            const char * const why = lastError;
            stallShut();
            lastError = why ? why : "a picture of the place is missing";
            return false;
        }
        for ( Image * i : images )
            i->remap();
        if ( !t.back.px ) {
            stallShut();
            lastError = "no memory for the window of the place";
            return false;
        }
        cacheGive( t.cache );
        t.before = sceneOver( drawStall, t.x, t.y, t.back.w, t.back.h );
        touchWindow(); /* its shadow lies on the map, beyond it */
        return true;
    }

    bool stallOpen( const Archives & a, const Stall & s )
    {
        if ( s.kind == STALL_THIEVES || s.kind == STALL_PUZZLE ) {
            lastError = "this place has a screen of its own";
            return false;
        }
        const uint32_t cache = cacheSize();
        bool ok = stallTry( a, s );
        if ( !ok && cacheSize() ) {
            cacheSize( 0 ); /* a town leaves little: the cache of the pictures' pages waits */
            ok = stallTry( a, s );
            cacheGive( cache );
        }
        if ( !ok && s.town >= 0 )
            worldYardClose();
        return ok;
    }

    void stallClose()
    {
        const bool yard = t.open && t.is.town >= 0;
        stallShut();
        if ( yard )
            worldYardClose();
    }

    void stallShut() /* the building of a town stays chosen: it may be tried again */
    {
        if ( !t.open )
            return;
        if ( t.back.w )
            touchWindow();
        if ( t.is.kind == STALL_ALTAR ) {
            giveBack();
            dollStop();
        }
        else if ( t.is.kind == STALL_GARRISON )
            worldPostLeave();
        else if ( t.is.town >= 0 && ( t.is.kind == STALL_BLACK || t.is.kind == STALL_RELICS ) )
            dollStop();
        if ( t.before.there )
            sceneBack( t.before );
        else if ( t.is.town < 0 )
            sceneCover( nullptr );
        if ( t.is.town >= 0 )
            touchAll();
        for ( Image * i : images )
            i->drop();
        spritesRelease( t.mark );
        const uint32_t bytes = t.cache;
        t = {};
        cacheGive( bytes );
    }

    void stallMouse( const int x, const int y, const bool down, const bool held, const int wheel )
    {
        const bool moved = x != t.mx || y != t.my;
        t.mx = x;
        t.my = y;
        Button list[BUTTONS];
        const int n = buttons( list );
        const Button * at = nullptr;
        for ( int i = 0; i < n; ++i ) {
            const Button & k = list[i];
            const bool in = x >= k.x && y >= k.y && x < k.x + k.s->fullW && y < k.y + k.s->fullH;
            if ( in )
                at = &k;
            if ( k.act == t.armed ) {
                if ( in != t.inside || !held )
                    touch( k.x, k.y, k.s->fullW, k.s->fullH );
                t.inside = in;
            }
        }
        if ( down && at ) {
            if ( at->works ) {
                t.armed = at->act;
                buttonSound();
                t.inside = true;
                touch( at->x, at->y, at->s->fullW, at->s->fullH );
            }
        }
        else if ( down )
            click();
        else if ( !held && t.armed != NO_ACT ) {
            const int a = t.armed;
            t.armed = NO_ACT;
            if ( t.inside )
                act( a );
        }
        if ( t.dragging && slides() ) {
            const Track k = track();
            const int run = k.w - 32 - THUMB;
            const int64_t to = std::max( 0, std::min( run, x - t.x - k.x - 16 - THUMB / 2 ) );
            setMany( static_cast<int>( ( to * most() + run / 2 ) / run ) );
        }
        if ( const uint32_t now = static_cast<uint32_t>( nowUs() / 120000 ); t.is.kind == STALL_DOCK && now != t.sails ) {
            t.sails = now;
            touch( t.x + 100, t.y + 69, t.card[0].w, t.card[0].h );
        }
        if ( !held )
            t.dragging = false;
        if ( wheel && slides() )
            setMany( t.many + wheel );
        if ( moved && !held && !t.done )
            hover();
    }

    void stallKey( const char k )
    {
        if ( k == 27 || k == '\r' ) {
            if ( k == '\r' && ( t.is.kind == STALL_DWELLING ? t.many > 0 : t.is.kind == STALL_UNIVERSITY && t.want >= 0 ) )
                act( DEAL );
            else
                out();
        }
        else if ( slides() )
            setMany( t.many + ( k == 'l' ? -1 : 1 ) );
    }

    bool stallDone()
    {
        return t.done;
    }

    bool stallThieves()
    {
        const bool now = t.thieves;
        t.thieves = false;
        return now;
    }

    bool stallSays( Ask & to )
    {
        const bool now = t.says;
        t.says = false;
        if ( now )
            to = t.asked;
        return now;
    }

    bool stallTip( const int x, const int y, Tip & to )
    {
        t.mx = x;
        t.my = y;
        Button list[BUTTONS];
        for ( int k = 0, n = buttons( list ); k < n; ++k )
            if ( x >= list[k].x && y >= list[k].y && x < list[k].x + list[k].s->fullW && y < list[k].y + list[k].s->fullH ) {
                const uint8_t act = list[k].act;
                if ( t.is.kind == STALL_ALTAR ) {
                    const int line = act == OKAY ? 568 : act == DEAL ? ( t.arts ? 584 : 585 ) : act == MOST ? 578 : act == ALL ? ( t.arts ? 571 : 579 ) : act == SWEEP ? 570 : act == SWITCH ? ( t.arts ? 572 : 580 ) : -1;
                    return line >= 0 && tipHelp( to, *t.a, line );
                }
                if ( posts() ) {
                    const bool gives = t.is.kind == STALL_GIVE;
                    const int line = act == DEAL ? gives ? 603 : 595 : act == MOST ? gives ? 604 : 596 : act == GIVES ? gives ? 605 : 597 : act == OKAY ? gives ? 607 : 600 : -1;
                    char s[80] = "";
                    if ( line >= 0 )
                        worldCell( t.a->pictures, "help.txt", line, 0, s, sizeof s );
                    tipText( to, "", s );
                    return s[0];
                }
                return t.is.kind == STALL_UNIVERSITY && act == OKAY && tipHelp( to, *t.a, t.want >= 0 ? 631 : 632 );
            }
        const Hero & h = hero();
        int side, many;
        const int i = cellAt( side );
        const auto beast = [&]( const Force & f, const Hero * const leader ) {
            if ( f.who == NOBODY )
                return false;
            tipBeast( to, f.who, f.many, leader, nullptr );
            return true;
        };
        if ( t.is.kind == STALL_ALTAR && t.arts ) {
            if ( const int at = dollAt( t.doll, x, y ); at >= 0 )
                return dollTip( t.doll, at, to );
            if ( i >= 0 && t.art[i] )
                tipArt( to, t.art[i] );
            return i >= 0 && t.art[i];
        }
        if ( t.is.kind == STALL_RELICS )
            if ( const int at = dollAt( t.doll, x, y ); at >= 0 )
                return dollTip( t.doll, at, to );
        if ( i < 0 )
            return false;
        switch ( t.is.kind ) {
        case STALL_FREELANCE:
            if ( side )
                break;
            [[fallthrough]];
        case STALL_ALTAR:
        case STALL_FORT:
            return beast( h.army[i], &h );
        case STALL_BONES:
            if ( const Force & f = stacks()[i]; f.who != NOBODY && side == ( t.put[i] != 0 ) ) {
                tipBeast( to, side ? worldBones( f.who ) : f.who, f.many, nullptr, nullptr );
                return true;
            }
            return false;
        case STALL_GARRISON:
            return beast( stands( i ), i < ARMY ? nullptr : &h );
        case STALL_BLACK:
            if ( side ) {
                const int art = worldWare( t.is.thing, i );
                if ( art )
                    tipArt( to, static_cast<uint16_t>( art ) );
                return art;
            }
            break;
        case STALL_UNIVERSITY:
            if ( t.course[i] >= ABILITIES )
                return false;
            tipAble( to, t.course[i], 1 );
            return true;
        case STALL_DWELLING:
            if ( const int who = dweller( i, many ); who < CREATURES ) {
                tipBeast( to, who, 0, nullptr, nullptr );
                snprintf( to.text, sizeof to.text, "%s%d", phrase( 218 ), many );
                return true;
            }
            return false;
        case STALL_TAVERN:
            if ( !world().offered[i] )
                return false;
            tipHero( to, world().offer[i] );
            return true;
        default:
            break;
        }
        if ( !market() )
            return false;
        if ( t.is.kind == STALL_GIVE && side ) {
            snprintf( to.title, sizeof to.title, "%s", worldColour( other( i ) ) );
            return true;
        }
        worldResource( i, to.title, sizeof to.title );
        return true;
    }
}
