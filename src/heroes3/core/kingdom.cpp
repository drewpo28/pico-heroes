/*
 * pico-heroes - see kingdom.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "kingdom.h"

#include "cues.h"
#include "doll.h"
#include "hero.h"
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
        constexpr int ROWS = 4, ROW_X = 23, ROW_Y = 25, ROW_W = 701, ROW_H = 116, FOOT = ROWS * ROW_H; /* a row; the part below them */
        constexpr int BAR_X = 4, BAR_Y = 4, BAR_H = 483, END = 16;
        constexpr int HELD_X = 740, HELD_Y = 44, HELD_STEP = 57, HELD_ROWS = ( FOOT - 64 ) / HELD_STEP;
        constexpr int ICON = 32, STEP = 36, ART = 44, ART_STEP = 48, WORNS = 9, PACKED = 8, MOST_TOWNS = 48, MOST_HELD = 64;

        enum Act : int8_t
        {
            NO_ACT = -1,
            SEE_HEROES,
            SEE_TOWNS,
            LEAVE,
            TOP,
            UP,
            DOWN,
            BOTTOM,
            ACTS
        };
        constexpr int16_t BUTTON[ACTS][4] = { { 748, 28 + FOOT, 48, 32 }, { 748, 64 + FOOT, 48, 32 }, { 748, 99 + FOOT, 48, 32 }, { 733, 4, 61, 18 },
                                              { 733, 24, 61, 18 },        { 733, FOOT - 18, 61, 18 }, { 733, FOOT + 2, 61, 18 } };
        enum What : uint8_t /* in a row, or below them */
        {
            NOTHING_HERE,
            /* a hero's */
            FACE,
            SKILL,
            WISE, /* a secondary skill */
            MASTERY,
            PRACTICE,
            MAGIC,
            CHEER,
            FORTUNE,
            SHEET, /* which of his artifacts are seen */
            PLACE,
            PACK_LEFT,
            PACK_RIGHT,
            /* a town's */
            PICTURE,
            HALL,
            WALLS,
            TAXES,
            KEEPER,
            GUEST,
            GROWS,
            WAITS,
            /* of either */
            CELL,
            /* not of a row */
            MINES,
            HELD,
            GOLD_A_DAY
        };
        struct Pick
        {
            What what = NOTHING_HERE;
            int8_t row = -1, i = 0;
            bool operator==( const Pick & o ) const
            {
                return what == o.what && row == o.row && i == o.i;
            }
        };
        const int8_t MISC[WORNS] = { 9, 10, 11, 12, 18, 13, 14, 15, 17 }; /* places on him; the last four are machines and the book */

        struct Kept /* till another game */
        {
            bool towns;
            int first[2], held;
        };
        Kept kept H3_COLD;

        struct State
        {
            bool open, done, inside, slides;
            void * palette;
            int mark;
            uint32_t cache;
            Image back, bar, status, face[MOST_HEROES];
            Sprite *slot, *title, *heroes, *castles, *sheet, *arrows, *thumb, *mines, *flags, *town, *hall, *fort, *army, *primary, *ables, *special, *morale, *luck, *left, *right, *arts;
            const Archives * a;
            KingdomTo to;
            int number;
            int hero[MOST_HEROES], heroCount, own[MOST_TOWNS], townCount;
            uint8_t seen[MOST_HEROES], pack[MOST_HEROES]; /* by the hero's number: which sheet, the first of the pack */
            int mine[RESOURCES], income;
            Holding held[MOST_HELD];
            int heldCount;
            int from, fromRow; /* the chosen cell and its row in the list, -1 */
            Act armed;
            Pick under;
            char line[80], hint[120];
            char head[8][32], grows[24], waits[24];
            bool told;
            Tip tip;
        };
        State t H3_COLD;

        int count()
        {
            return kept.towns ? t.townCount : t.heroCount;
        }
        int & first()
        {
            return kept.first[kept.towns];
        }
        const Hero & heroOf( const int row )
        {
            return world().list[t.hero[first() + row]];
        }
        const Town & townOf( const int row )
        {
            return worldTown( t.own[first() + row] );
        }
        bool isRow( const int row )
        {
            return first() + row < count();
        }
        int guestOf( const Town & o )
        {
            return worldVisitor( o );
        }
        const Force * cellOf( const int row, const int i ) /* nullptr: there is none */
        {
            if ( !kept.towns )
                return heroOf( row ).army + i;
            if ( i < ARMY )
                return worldGuard( townOf( row ) ) + i;
            const int guest = guestOf( townOf( row ) );
            return guest < 0 ? nullptr : world().list[guest].army + i - ARMY;
        }
        void cellAt( const int i, int & x, int & y )
        {
            if ( !kept.towns ) {
                x = 6 + STEP * i;
                y = 78;
                return;
            }
            const int k = i % ARMY;
            x = 313 + 232 * ( i / ARMY ) + STEP * k - ( k >= 4 ? 126 : 0 );
            y = 3 + ( k >= 4 ? 37 : 0 );
        }
        int placeOf( const int hero, const int i ) /* of the sheet that is seen */
        {
            return t.seen[hero] == 0 ? i : t.seen[hero] == 1 ? MISC[i] : PACK_PLACE + t.pack[hero] + i;
        }
        int dweller( const Town & o, const int level ) /* who is hired there now, NOBODY */
        {
            const bool better = o.has >> ( DWELLING_UP + level ) & 1;
            return better || o.has >> ( DWELLING + level ) & 1 ? TOWNS[o.type].creature[level][better] : NOBODY;
        }

        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, x, y );
        }
        void number( const Band & b, const int right, const int y, const int n, const char * form = "%d" )
        {
            char s[16];
            snprintf( s, sizeof s, form, n );
            textDraw( b, right - textWidth( s ), y, s, PAL_WHITE );
        }
        void under( const Band & b, const int x, const int y, const int n ) /* in the middle of an icon's lower edge */
        {
            char s[16];
            if ( n < 1000000 )
                snprintf( s, sizeof s, "%d", n );
            else
                snprintf( s, sizeof s, "%dk", n / 1000 );
            textMiddle( b, x + ICON / 2, y + 21, s, PAL_WHITE );
        }

        void drawArmy( const Band & b, const int row, const int x, const int y )
        {
            for ( int i = 0; i < ( kept.towns ? 2 * ARMY : ARMY ); ++i ) {
                const Force * const f = cellOf( row, i );
                if ( !f || f->who == NOBODY )
                    continue;
                int u, v;
                cellAt( i, u, v );
                put( b, t.army, f->who + 2, x + u, y + v );
                if ( t.fromRow == first() + row && t.from == i )
                    put( b, t.army, 1, x + u, y + v );
                number( b, x + u + ICON, y + v + 20, f->many );
            }
        }

        void drawHero( const Band & b, const int row, const int x, const int y )
        {
            const int who = t.hero[first() + row], sheet = t.seen[who];
            const Hero & h = world().list[who];
            char s[48];
            put( b, t.slot, sheet == 2 ? 5 : 4, x, y );
            t.face[who].draw( b, x + 5, y + 6 );
            snprintf( s, sizeof s, "%s, %s", h.name, h.rank );
            textDraw( b, x + 73, y + 7, s, PAL_WHITE );
            for ( int i = 0; i < 4; ++i ) {
                put( b, t.primary, i, x + 78 + STEP * i, y + 26 );
                snprintf( s, sizeof s, "%d", h.value( i ) );
                textMiddle( b, x + 78 + STEP * i + ICON / 2, y + 58, s, PAL_WHITE );
            }
            put( b, t.luck, 3 + heroLuck( h ), x + 222, y + 29 );
            put( b, t.morale, 3 + heroMorale( h ), x + 222, y + 53 );
            put( b, t.primary, 5, x + 280, y + 5 );
            snprintf( s, sizeof s, "%d/%d", h.mana, worldManaMost( h ) );
            textMiddle( b, x + 296, y + 26, s, PAL_WHITE );
            put( b, t.primary, 4, x + 330, y + 5 );
            under( b, x + 330, y + 5, h.experience );
            put( b, t.special, h.id, x + 375, y + 5 );
            for ( int i = 0; i < ABLE; ++i )
                if ( h.able[i].level )
                    put( b, t.ables, h.able[i].what * 3 + 2 + h.able[i].level, x + 410 + STEP * i, y + 5 );
            textMiddle( b, x + 320, y + 48, t.head[2], PAL_WHITE );
            for ( int i = 0; i < 3; ++i ) {
                put( b, t.sheet, i == sheet ? 1 : 0, x + 364 + 112 * i, y + 46 );
                textMiddle( b, x + 418 + 112 * i, y + 47, t.head[5 + i], inkYellow );
            }
            const int cells = sheet == 2 ? PACKED : WORNS, left = sheet == 2 ? 294 : 269;
            const int held = dollFrom() < 0 ? 0 : [] { Sprite * things; return dollHeld( things ); }();
            for ( int i = 0; i < cells; ++i ) {
                const int place = placeOf( who, i ), u = x + left + ART_STEP * i, v = y + 66;
                if ( sheet == 1 && i >= 5 ) { /* the machines and the book are his own */
                    static const uint8_t frame[4] = { 4, 5, 6, 0 };
                    static const uint16_t machine[3] = { BALLISTA, CART, TENT };
                    if ( i == 8 ? h.book : h.machines & machineBit( machine[i - 5] ) )
                        put( b, t.arts, frame[i - 5], u, v );
                    continue;
                }
                const uint16_t art = place < WORN ? h.worn[place] : artAt( h, place );
                if ( art && !dollHolds( who, place ) )
                    put( b, t.arts, art & ART_LOCK ? 145 : artNumber( art ), u, v );
                if ( held && place < WORN && artPlaces( held ) >> place & 1 && !( art & ART_LOCK ) )
                    frameDraw( b, u, v, ART, ART, inkYellow );
            }
            if ( sheet == 2 ) {
                put( b, t.left, t.pack[who] ? 0 : 2, x + 269, y + 66 );
                put( b, t.right, t.pack[who] + PACKED <= h.packed ? 0 : 2, x + 675, y + 66 );
            }
            drawArmy( b, row, x, y );
        }

        void drawTown( const Band & b, const int row, const int x, const int y )
        {
            const Town & o = townOf( row );
            char s[32];
            put( b, t.slot, 6, x, y );
            put( b, t.town, townFrame( o ), x + 5, y + 6 );
            textDraw( b, x + 74, y + 8, o.name, PAL_WHITE );
            put( b, t.hall, hallLevel( o ), x + 69, y + 31 );
            put( b, t.fort, fortLevel( o ), x + 111, y + 31 );
            snprintf( s, sizeof s, "%d", worldTownIncome( o ) );
            textMiddle( b, x + 187, y + 53, s, PAL_WHITE );
            const int stands[2] = { worldKeeper( o ), guestOf( o ) };
            for ( int i = 0; i < 2; ++i )
                if ( stands[i] >= 0 )
                    t.face[stands[i]].draw( b, x + 244 + 231 * i, y + 6 );
            drawArmy( b, row, x, y );
            textLines( b, x + 4, y + 80, 48, 32, t.grows, inkYellow, SMALL, 0 );
            textLines( b, x + 351, y + 80, 56, 32, t.waits, inkYellow, SMALL, 0 );
            for ( int level = 0; level < LEVELS; ++level ) {
                const int who = dweller( o, level );
                if ( who == NOBODY )
                    continue;
                put( b, t.army, who + 2, x + 56 + 37 * level, y + 78 );
                number( b, x + 88 + 37 * level, y + 98, worldGrowth( o, level ), "+%d" );
                put( b, t.army, who + 2, x + 409 + 37 * level, y + 78 );
                number( b, x + 441 + 37 * level, y + 98, o.pool[level] );
            }
        }

        int thumb() /* from the bar's top */
        {
            return END + ( count() > ROWS ? ( BAR_H - 3 * END ) * first() / ( count() - ROWS ) : 0 );
        }

        void drawKingdom( const Band & b )
        {
            t.back.draw( b, 0, 0 );
            put( b, t.title, 0, 20, 4 );
            const auto head = [&]( const int x, const char * s ) { textMiddle( b, x, 14 - textHeight( MEDIUM ) / 2, s, PAL_WHITE, MEDIUM ); };
            if ( kept.towns ) {
                head( 150, t.head[3] );
                head( 379, t.head[4] );
                head( 612, t.line );
            }
            else {
                head( 154, t.head[0] );
                head( 504, t.head[1] );
            }
            put( b, t.thumb, 0, BAR_X, BAR_Y );
            put( b, t.thumb, 2, BAR_X, BAR_Y + BAR_H - END );
            if ( count() > ROWS )
                put( b, t.thumb, 4, BAR_X, BAR_Y + thumb() );
            for ( int row = 0; row < ROWS; ++row ) {
                const int x = ROW_X, y = ROW_Y + ROW_H * row;
                if ( y >= b.y + b.h || y + ROW_H <= b.y )
                    continue;
                if ( !isRow( row ) )
                    put( b, t.slot, ( first() + row + 2 ) % 4, x, y );
                else if ( kept.towns )
                    drawTown( b, row, x, y );
                else
                    drawHero( b, row, x, y );
            }
            for ( int i = 0; i < ACTS; ++i ) {
                const bool down = t.armed == i && t.inside;
                const int16_t * const at = BUTTON[i];
                if ( i <= SEE_TOWNS )
                    put( b, i ? t.castles : t.heroes, ( i == SEE_TOWNS ) == kept.towns ? 2 : down, at[0], at[1] );
                else if ( i == LEAVE )
                    put( b, t.heroes, 3 + down, at[0], at[1] );
                else {
                    static const uint8_t frame[4] = { 0, 4, 6, 2 };
                    put( b, t.arrows, frame[i - TOP] + down, at[0], at[1] );
                }
            }
            for ( int i = 0; i < HELD_ROWS && kept.held + i < t.heldCount; ++i ) {
                const Holding & o = t.held[kept.held + i];
                put( b, t.flags, o.picture, HELD_X, HELD_Y + HELD_STEP * i );
                number( b, HELD_X + 48, HELD_Y + HELD_STEP * i + 36, o.count );
            }
            char s[16];
            for ( int i = 0; i < RESOURCES; ++i ) {
                put( b, t.mines, i, 20 + 80 * i, 31 + FOOT );
                snprintf( s, sizeof s, "%d", t.mine[i] );
                textMiddle( b, 54 + 80 * i, 31 + FOOT + 38, s, PAL_WHITE );
            }
            snprintf( s, sizeof s, "%d", t.income );
            textMiddle( b, 648, FOOT + 70, s, PAL_WHITE );
            t.status.draw( b, 10, 555 );
            textMiddle( b, 375, 557, t.hint, PAL_WHITE );
            t.bar.draw( b, 7, 575 );
            resourcesDraw( b, 36, 76, 559, 180 );
        }

        void touchRow( const int row ) /* in the list; it may be out of sight */
        {
            touch( ROW_X, ROW_Y + ROW_H * ( row - first() ), ROW_W, ROW_H );
        }
        void touchRows()
        {
            touch( BAR_X, BAR_Y, ROW_X + ROW_W - BAR_X, BAR_H );
        }
        void hint( const char * s )
        {
            if ( !strcmp( s, t.hint ) )
                return;
            snprintf( t.hint, sizeof t.hint, "%s", s );
            touch( 10, 555, 730, 19 );
        }

        Pick spotAt( const int x, const int y )
        {
            const auto in = []( const int u, const int v, const int l, const int r, const int w, const int h ) { return u >= l && v >= r && u < l + w && v < r + h; };
            Pick s;
            const auto is = [&]( const What what, const int i ) {
                s.what = what;
                s.i = static_cast<int8_t>( i );
                return s;
            };
            for ( int i = 0; i < HELD_ROWS && kept.held + i < t.heldCount; ++i )
                if ( in( x, y, HELD_X, HELD_Y + HELD_STEP * i, 50, 50 ) )
                    return is( HELD, i );
            for ( int i = 0; i < RESOURCES; ++i )
                if ( in( x, y, 20 + 80 * i, 31 + FOOT, 68, 50 ) )
                    return is( MINES, i );
            if ( in( x, y, 580, 31 + FOOT, 136, 58 ) )
                return is( GOLD_A_DAY, 0 );
            const int row = y < ROW_Y ? ROWS : ( y - ROW_Y ) / ROW_H, u = x - ROW_X, v = ( y - ROW_Y ) % ROW_H;
            if ( row >= ROWS || !isRow( row ) || u < 0 || u >= ROW_W )
                return s;
            s.row = static_cast<int8_t>( row );
            for ( int i = 0; i < ( kept.towns ? 2 * ARMY : ARMY ); ++i ) {
                int l, r;
                cellAt( i, l, r );
                if ( in( u, v, l, r, ICON, ICON ) && cellOf( row, i ) )
                    return is( CELL, i );
            }
            if ( kept.towns ) {
                if ( in( u, v, 5, 6, 58, 64 ) )
                    return is( PICTURE, 0 );
                if ( in( u, v, 69, 31, 38, 38 ) )
                    return is( HALL, 0 );
                if ( in( u, v, 111, 31, 38, 38 ) )
                    return is( WALLS, 0 );
                if ( in( u, v, 153, 31, 65, 38 ) )
                    return is( TAXES, 0 );
                if ( in( u, v, 244, 6, 58, 64 ) && worldKeeper( townOf( row ) ) >= 0 )
                    return is( KEEPER, 0 );
                if ( in( u, v, 475, 6, 58, 64 ) && guestOf( townOf( row ) ) >= 0 )
                    return is( GUEST, 0 );
                for ( int i = 0; i < LEVELS; ++i )
                    if ( dweller( townOf( row ), i ) != NOBODY ) {
                        if ( in( u, v, 56 + 37 * i, 78, ICON, ICON ) )
                            return is( GROWS, i );
                        if ( in( u, v, 409 + 37 * i, 78, ICON, ICON ) )
                            return is( WAITS, i );
                    }
                return is( NOTHING_HERE, 0 );
            }
            const Hero & h = heroOf( row );
            const int who = t.hero[first() + row];
            if ( in( u, v, 5, 6, 58, 64 ) )
                return is( FACE, 0 );
            for ( int i = 0; i < 4; ++i )
                if ( in( u, v, 78 + STEP * i, 26, ICON, 45 ) )
                    return is( SKILL, i );
            for ( int i = 0; i < ABLE; ++i )
                if ( h.able[i].level && in( u, v, 410 + STEP * i, 5, ICON, ICON ) )
                    return is( WISE, i );
            if ( in( u, v, 375, 5, ICON, ICON ) )
                return is( MASTERY, 0 );
            if ( in( u, v, 325, 5, 46, ICON ) )
                return is( PRACTICE, 0 );
            if ( in( u, v, 272, 5, 50, ICON ) )
                return is( MAGIC, 0 );
            if ( in( u, v, 221, 53, 34, 22 ) )
                return is( CHEER, 0 );
            if ( in( u, v, 221, 28, 34, 22 ) )
                return is( FORTUNE, 0 );
            for ( int i = 0; i < 3; ++i )
                if ( in( u, v, 364 + 112 * i, 46, 108, 16 ) )
                    return is( SHEET, i );
            const bool packs = t.seen[who] == 2;
            if ( packs && in( u, v, 269, 66, 22, 46 ) )
                return is( PACK_LEFT, 0 );
            if ( packs && in( u, v, 675, 66, 22, 46 ) )
                return is( PACK_RIGHT, 0 );
            for ( int i = 0; i < ( packs ? PACKED : WORNS ); ++i )
                if ( in( u, v, ( packs ? 294 : 269 ) + ART_STEP * i, 66, ART, ART ) )
                    return is( PLACE, i );
            return is( NOTHING_HERE, 0 );
        }

        void roll( const int to )
        {
            const int now = std::max( 0, std::min( to, count() - ROWS ) );
            if ( now != first() )
                touchRows();
            first() = now;
        }
        void rollHeld( const int to )
        {
            const int now = std::max( 0, std::min( to, t.heldCount - HELD_ROWS ) );
            if ( now != kept.held )
                touch( HELD_X - 6, HELD_Y, 62, HELD_ROWS * HELD_STEP );
            kept.held = now;
        }

        void clickCell( const Pick & s )
        {
            const int row = first() + s.row, from = t.from, was = t.fromRow;
            if ( was >= 0 )
                touchRow( was );
            touchRow( row );
            t.from = t.fromRow = -1;
            if ( from < 0 || was != row ) {
                if ( cellOf( s.row, s.i )->who != NOBODY ) {
                    t.from = s.i;
                    t.fromRow = row;
                }
                return;
            }
            const int town = kept.towns ? t.own[row] : -1;
            const int hero = !kept.towns ? t.hero[row] : s.i < ARMY ? worldKeeper( worldTown( town ) ) : guestOf( worldTown( town ) );
            if ( from == s.i )
                return troopAsk( *cellOf( s.row, s.i ), hero, kept.towns ? town : worldTownOf( hero ) );
            const auto divides = [&] {
                if ( !kept.towns )
                    return splitCells( world().list[hero].army, true, nullptr, false, from, s.i );
                const int guest = guestOf( worldTown( town ) );
                return splitCells( worldGuard( worldTown( town ) ), worldKeeper( worldTown( town ) ) >= 0, guest < 0 ? nullptr : world().list[guest].army, true, from, s.i );
            };
            if ( !( kept.towns ? worldMove( town, from, s.i ) : worldTrade( hero, hero, from, s.i ) ) && !divides() )
            {
                char s[96];
                said( s, sizeof s, "tcommand.txt", 5, 0 );
                hint( s );
            }
            touchRows(); /* his morale; or he is in more than one row */
        }

        void leave( const KingdomTo to, const int number )
        {
            t.to = to;
            t.number = number;
            t.done = true;
        }

        void clickSpot( const Pick & s )
        {
            const int row = first() + s.row, who = kept.towns || s.row < 0 ? -1 : t.hero[row];
            switch ( s.what ) {
            case CELL:
                return clickCell( s );
            case FACE:
                return leave( KINGDOM_HERO, who );
            case KEEPER:
                return leave( KINGDOM_HERO, worldKeeper( worldTown( t.own[row] ) ) );
            case GUEST:
                return leave( KINGDOM_HERO, guestOf( worldTown( t.own[row] ) ) );
            case PICTURE:
            case HALL:
            case WALLS:
            case TAXES:
            case WAITS:
                return leave( KINGDOM_TOWN, t.own[row] );
            case SHEET:
                buttonSound();
                t.seen[who] = static_cast<uint8_t>( s.i );
                return touchRow( row );
            case PACK_LEFT:
            case PACK_RIGHT: {
                const int to = t.pack[who] + ( s.what == PACK_LEFT ? -1 : 1 );
                if ( to >= 0 && to + PACKED <= world().list[who].packed + 1 )
                    t.pack[who] = static_cast<uint8_t>( to );
                buttonSound();
                return touchRow( row );
            }
            case PLACE: {
                if ( t.seen[who] == 1 && s.i >= 5 )
                    break;
                Doll d = { who, -2000, 0, 0 };
                dollClick( &d, 1, 0, placeOf( who, s.i ) );
                for ( int i = 0; i < t.heroCount; ++i ) {
                    const int k = t.hero[i];
                    t.pack[k] = static_cast<uint8_t>( std::max( 0, std::min<int>( t.pack[k], world().list[k].packed + 1 - PACKED ) ) );
                }
                return touchRows();
            }
            default:
                break;
            }
            /* the rest only tells of itself */
            t.tip = Tip();
            if ( ( t.under.what == WISE || t.under.what == MASTERY ) && kingdomTip( -1, -1, t.tip ) )
                t.told = true;
        }

        void nameOf( const Pick & s, char * to, const uint32_t size )
        {
            to[0] = 0;
            const Hero * const h = kept.towns || s.row < 0 ? nullptr : &heroOf( s.row );
            const int who = h ? t.hero[first() + s.row] : -1;
            switch ( s.what ) {
            case FACE:
                snprintf( to, size, "%s, ", h->name );
                saidMore( to, size, 343, { h->level, h->rank } );
                break;
            case SKILL:
                snprintf( to, size, "%s: %d", phrase( "jktext.txt", 1 + s.i ), h->value( s.i ) );
                break;
            case WISE:
                worldAbility( h->able[s.i].what, h->able[s.i].level, to, size );
                break;
            case MASTERY: {
                char is[64];
                worldCell( t.a->pictures, "herospec.txt", 2 + h->id, 0, is, sizeof is );
                snprintf( to, size, "%s: %s", phrase( "jktext.txt", 5 ), is );
                break;
            }
            case PRACTICE:
                snprintf( to, size, "%s: %d", phrase( "jktext.txt", 6 ), h->experience );
                break;
            case MAGIC:
                snprintf( to, size, "%s: %d/%d", phrase( "jktext.txt", 7 ), h->mana, worldManaMost( *h ) );
                break;
            case CHEER:
                snprintf( to, size, "%s: %+d", phrase( 385 ), heroMorale( *h ) );
                break;
            case FORTUNE:
                snprintf( to, size, "%s: %+d", phrase( 386 ), heroLuck( *h ) );
                break;
            case SHEET:
                worldCell( t.a->pictures, "overview.txt", 13 + s.i, 0, to, size );
                break;
            case PLACE:
                if ( t.seen[who] == 1 && s.i >= 5 ) {
                    static const uint16_t machine[3] = { BALLISTA, CART, TENT };
                    if ( s.i == 8 ? h->book : h->machines & machineBit( machine[s.i - 5] ) )
                        snprintf( to, size, "%s", s.i == 8 ? phrase( "artraits.txt", 2 ) : worldCreature( machine[s.i - 5] ).name );
                }
                else
                    dollName( { who, 0, 0, 0 }, placeOf( who, s.i ), to, size );
                break;
            case PICTURE:
                snprintf( to, size, "%s", townOf( s.row ).name );
                break;
            case HALL: {
                static const uint8_t hall[4] = { VILLAGE_HALL, TOWN_HALL, CITY_HALL, CAPITOL };
                worldBuilding( townOf( s.row ), hall[hallLevel( townOf( s.row ) )], to, size );
                break;
            }
            case WALLS:
                if ( const int level = fortLevel( townOf( s.row ) ); level < 3 )
                    worldBuilding( townOf( s.row ), FORT + level, to, size );
                break;
            case TAXES:
                snprintf( to, size, "%d gold a day", worldTownIncome( townOf( s.row ) ) );
                break;
            case KEEPER:
            case GUEST: {
                const Hero & o = world().list[s.what == KEEPER ? worldKeeper( townOf( s.row ) ) : guestOf( townOf( s.row ) )];
                snprintf( to, size, "%s, level %u %s", o.name, o.level, o.rank );
                break;
            }
            case GROWS:
            case WAITS: {
                const Creature & c = worldCreature( dweller( townOf( s.row ), s.i ) );
                if ( s.what == GROWS )
                    said( to, size, 590, { c.name, worldGrowth( townOf( s.row ), s.i ) } );
                else
                    snprintf( to, size, "%s: %u wait to be hired", c.plural, townOf( s.row ).pool[s.i] );
                break;
            }
            case CELL:
                if ( const Force & f = *cellOf( s.row, s.i ); f.who != NOBODY )
                    snprintf( to, size, "%u %s", f.many, f.many == 1 ? worldCreature( f.who ).name : worldCreature( f.who ).plural );
                break;
            case MINES: {
                char is[32];
                worldCell( t.a->pictures, "minename.txt", s.i, 0, is, sizeof is );
                snprintf( to, size, "%s: %d", is, t.mine[s.i] );
                break;
            }
            case HELD:
                worldHoldingName( t.held[kept.held + s.i], to, size );
                break;
            case GOLD_A_DAY: {
                static const int line = 256;
                worldLine( t.a->pictures, &line, 1, to, size );
                break;
            }
            default:
                break;
            }
        }

        void gather()
        {
            t.heroCount = t.townCount = 0;
            for ( int i = 0; i < world().heroes; ++i )
                t.hero[t.heroCount++] = i;
            for ( int i = 0; i < worldTowns() && t.townCount < MOST_TOWNS; ++i )
                if ( worldTown( i ).owner == world().player )
                    t.own[t.townCount++] = i;
            t.heldCount = worldHoldings( t.mine, t.held, MOST_HELD );
            int sum[RESOURCES];
            worldIncome( sum );
            t.income = sum[GOLD];
        }
    }

    void kingdomForget()
    {
        kept = {};
    }

    bool kingdomOpen( const Archives & a )
    {
        t = State();
        t.a = &a;
        t.cache = cacheLend( 1536 * 1024 );
        t.palette = paletteKeep();
        if ( !t.palette ) {
            cacheGive( t.cache );
            lastError = "no memory for the overview";
            return false;
        }
        t.mark = spritesMark();
        t.open = true;
        t.from = t.fromRow = -1;
        t.armed = NO_ACT;
        lastError = nullptr;
        gather();
        bool ok = paletteBegin(); /* the sprites first: one that is new to the swap file takes much for a moment */
        const struct
        {
            Sprite ** to;
            const char * name;
        } list[] = { { &t.slot, "ovslot.def" },    { &t.title, "ovtitle.def" },  { &t.heroes, "ovbutn1.def" }, { &t.castles, "ovbutn6.def" }, { &t.sheet, "ovbutn3.def" },
                     { &t.arrows, "ovbutn4.def" }, { &t.thumb, "ovbutn2.def" },  { &t.mines, "ovmines.def" },  { &t.flags, "flagport.def" },  { &t.town, "itpt.def" },
                     { &t.hall, "itmtl.def" },     { &t.fort, "itmcl.def" },     { &t.army, "cprsmall.def" },  { &t.primary, "pskil32.def" }, { &t.ables, "secsk32.def" },
                     { &t.special, "un32.def" },   { &t.morale, "imrl30.def" },  { &t.luck, "ilck30.def" },    { &t.left, "hsbtns3.def" },    { &t.right, "hsbtns5.def" } };
        for ( const auto & l : list )
            ok = ok && ( *l.to = spriteLoad( a.sprites, l.name ) );
        ok = ok && dollLoad( a ) && ( t.arts = spriteLoad( a.sprites, "artifact.def" ) ) && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
        ok = ok && t.back.load( a.pictures, "ovcast.pcx" ) && t.bar.load( a.pictures, "kresbar.pcx" ) && t.status.load( a.pictures, "kstatbar.pcx" );
        for ( int i = 0; i < t.heroCount && ok; ++i ) {
            char name[16];
            portraitName( world().list[t.hero[i]].portrait(), name, sizeof name, true );
            t.face[t.hero[i]].load( a.pictures, name );
        }
        if ( ok )
            inksCount();
        if ( paletteCounting() )
            paletteEnd( true );
        if ( !ok ) {
            const char * const why = lastError;
            kingdomClose();
            lastError = why ? why : "a picture of the overview is missing";
            return false;
        }
        inksFind();
        spritesRemap();
        for ( Image * i : { &t.back, &t.bar, &t.status } )
            i->remap();
        for ( Image & i : t.face )
            i.remap();
        cacheGive( 512 * 1024 );
        static const int texts[5][1] = { { 260 }, { 262 }, { 263 }, { 266 }, { 267 } };
        for ( int i = 0; i < 5; ++i )
            worldCell( a.pictures, "overview.txt", i, 0, t.head[i], sizeof t.head[i] );
        worldCell( a.pictures, "overview.txt", 5, 0, t.line, sizeof t.line );
        for ( int i = 0; i < 3; ++i )
            worldLine( a.pictures, texts[i], 1, t.head[5 + i], sizeof t.head[0] );
        worldLine( a.pictures, texts[3], 1, t.grows, sizeof t.grows );
        worldLine( a.pictures, texts[4], 1, t.waits, sizeof t.waits );
        kept.first[0] = std::max( 0, std::min( kept.first[0], t.heroCount - ROWS ) );
        kept.first[1] = std::max( 0, std::min( kept.first[1], t.townCount - ROWS ) );
        kept.held = std::max( 0, std::min( kept.held, t.heldCount - HELD_ROWS ) );
        sceneCover( drawKingdom );
        return true;
    }

    void kingdomClose()
    {
        if ( !t.open )
            return;
        dollStop();
        sceneCover( nullptr );
        for ( Image * i : { &t.back, &t.bar, &t.status } )
            i->drop();
        for ( Image & i : t.face )
            i.drop();
        spritesRelease( t.mark );
        paletteBack( t.palette );
        inksFind();
        const uint32_t bytes = t.cache;
        t = State();
        cacheGive( bytes );
    }

    void kingdomMove( const int by )
    {
        roll( first() + by );
    }

    void kingdomTab( const int towns )
    {
        const bool to = towns < 0 ? !kept.towns : towns != 0;
        if ( to == kept.towns )
            return;
        kept.towns = to;
        t.from = t.fromRow = -1;
        dollDrop();
        touchAll();
    }

    void kingdomEnd()
    {
        t.done = true;
    }

    bool kingdomDone( KingdomTo & to, int & number )
    {
        to = t.to;
        number = t.number;
        return t.done;
    }

    bool kingdomSays( Ask & to )
    {
        const bool told = t.told;
        t.told = false;
        if ( !told )
            return false;
        memset( &to, 0, sizeof to );
        const Pick & s = t.under;
        if ( s.what == WISE && !kept.towns ) {
            const Able & a = heroOf( s.row ).able[s.i];
            askShow( to, ASK_ABLE, a.what * 3 + 2 + a.level, t.tip.title );
            snprintf( to.text, sizeof to.text, "%s", t.tip.text );
        }
        else
            snprintf( to.text, sizeof to.text, t.tip.title[0] ? "{%s}%s%s" : "%s%s%s", t.tip.title, t.tip.text[0] && t.tip.title[0] ? "\n\n" : "", t.tip.text );
        return true;
    }

    void kingdomMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        int button = NO_ACT;
        for ( int i = 0; i < ACTS; ++i )
            if ( x >= BUTTON[i][0] && y >= BUTTON[i][1] && x < BUTTON[i][0] + BUTTON[i][2] && y < BUTTON[i][1] + BUTTON[i][3] )
                button = i;
        const Pick s = spotAt( x, y );
        if ( !( s == t.under ) ) {
            t.under = s;
            char name[sizeof t.hint];
            nameOf( s, name, sizeof name );
            hint( name );
        }
        if ( wheel && x >= 730 )
            rollHeld( kept.held - wheel );
        else if ( wheel )
            roll( first() - wheel );
        const auto look = [] { touch( BUTTON[t.armed][0], BUTTON[t.armed][1], BUTTON[t.armed][2], BUTTON[t.armed][3] ); };
        const bool bar = x >= BAR_X && x < BAR_X + END && y >= BAR_Y && y < BAR_Y + BAR_H;
        if ( click && button >= 0 && ( button > SEE_TOWNS || ( button == SEE_TOWNS ) != kept.towns ) ) {
            t.armed = static_cast<Act>( button );
            t.inside = true;
            buttonSound();
            look();
        }
        else if ( click && bar && y < BAR_Y + END )
            roll( first() - 1 );
        else if ( click && bar && y >= BAR_Y + BAR_H - END )
            roll( first() + 1 );
        else if ( click && bar )
            t.slides = true;
        else if ( click )
            clickSpot( s );
        else if ( t.armed != NO_ACT ) {
            const bool in = button == t.armed;
            if ( in != t.inside || !held )
                look();
            t.inside = in;
            if ( !held ) {
                const Act what = in ? t.armed : NO_ACT;
                t.armed = NO_ACT;
                switch ( what ) {
                case SEE_HEROES:
                case SEE_TOWNS:
                    kingdomTab( what == SEE_TOWNS );
                    break;
                case LEAVE:
                    t.done = true;
                    break;
                case TOP:
                case UP:
                case DOWN:
                case BOTTOM:
                    rollHeld( what == TOP ? 0 : what == BOTTOM ? MOST_HELD : kept.held + ( what == UP ? -1 : 1 ) );
                    break;
                default:
                    break;
                }
            }
        }
        t.slides = t.slides && ( held || click );
        if ( t.slides && count() > ROWS )
            roll( ( ( y - BAR_Y - END - END / 2 ) * ( count() - ROWS ) + ( BAR_H - 3 * END ) / 2 ) / ( BAR_H - 3 * END ) );
    }

    bool kingdomTip( const int x, const int y, Tip & to ) /* x -1: what is under the pointer */
    {
        for ( int i = 0; i < LEAVE && x >= 0; ++i )
            if ( x >= BUTTON[i][0] && y >= BUTTON[i][1] && x < BUTTON[i][0] + BUTTON[i][2] && y < BUTTON[i][1] + BUTTON[i][3] ) {
                char s[200];
                worldCell( t.a->pictures, "overview.txt", 6 + i, 0, s, sizeof s );
                tipRead( to, s );
                return true;
            }
        const Pick s = x < 0 ? t.under : spotAt( x, y );
        const Hero * const h = kept.towns || s.row < 0 ? nullptr : &heroOf( s.row );
        const int who = h ? t.hero[first() + s.row] : -1;
        char name[120];
        nameOf( s, name, sizeof name );
        switch ( s.what ) {
        case NOTHING_HERE:
        case PACK_LEFT:
        case PACK_RIGHT:
            return false;
        case FACE:
            tipHero( to, *h );
            return true;
        case WISE:
            tipAble( to, h->able[s.i].what, h->able[s.i].level );
            return true;
        case MASTERY: {
            char title[64], text[240];
            worldCell( t.a->pictures, "herospec.txt", 2 + h->id, 1, title, sizeof title );
            worldCell( t.a->pictures, "herospec.txt", 2 + h->id, 2, text, sizeof text );
            tipText( to, title, text );
            return true;
        }
        case PLACE:
            if ( t.seen[who] == 1 && s.i >= 5 )
                break;
            return dollTip( { who, 0, 0, 0 }, placeOf( who, s.i ), to );
        case SHEET: {
            char text[200];
            worldCell( t.a->pictures, "overview.txt", 8 + s.i, 0, text, sizeof text );
            tipRead( to, text );
            return true;
        }
        case PICTURE:
        case HALL:
        case WALLS:
        case TAXES:
            tipTown( to, t.own[first() + s.row] );
            return true;
        case KEEPER:
        case GUEST:
            tipHero( to, world().list[s.what == KEEPER ? worldKeeper( townOf( s.row ) ) : guestOf( townOf( s.row ) )] );
            return true;
        case GROWS:
        case WAITS:
            tipBeast( to, dweller( townOf( s.row ), s.i ), 0, nullptr, nullptr );
            snprintf( to.text, sizeof to.text, "%s", name );
            return true;
        case CELL: {
            const Force & f = *cellOf( s.row, s.i );
            if ( f.who == NOBODY )
                return false;
            const int leads = h ? who : s.i < ARMY ? worldKeeper( townOf( s.row ) ) : guestOf( townOf( s.row ) );
            tipBeast( to, f.who, f.many, leads < 0 ? nullptr : &world().list[leads], cellOf( s.row, s.i / ARMY * ARMY ) );
            return true;
        }
        default:
            break;
        }
        if ( !name[0] )
            return false;
        tipText( to, "", name );
        return true;
    }
}
