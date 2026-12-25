/*
 * pico-heroes3 - see hero.h. Places of things on the screen follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "hero.h"

#include "cues.h"
#include "doll.h"
#include "fight.h"
#include "panel.h"
#include "split.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h3
{
    namespace
    {
        constexpr int X = 64, Y = 7, W = 672, H = 586;       /* the hero's screen */
        constexpr int LX = 207, LY = 65, LW = 385, LH = 470; /* the level's window */
        constexpr int ICON = 44, LIST_X = 609, LIST_Y = 87, LIST_STEP = 54;
        struct Box
        {
            int16_t x, y, w, h;
            bool has( const int px, const int py ) const
            {
                return px >= x && py >= y && px < x + w && py < y + h;
            }
        };
        constexpr Box EXIT = { X + 609, Y + 516, 52, 36 }, DISMISS = { X + 454, Y + 429, 52, 36 }, OKAY = { LX + 297, LY + 413, 64, 30 };
        constexpr Box ORDER[4] = { { X + 481, Y + 483, 54, 32 }, { X + 481, Y + 519, 54, 32 }, { X + 539, Y + 483, 54, 32 }, { X + 539, Y + 519, 54, 32 } };
        const char * const PRIMARY[4] = { "Attack", "Defense", "Power", "Knowledge" };

        enum Item /* what is under the pointer on the hero's screen */
        {
            NOTHING_HERE = -1,
            PRIMARY_0 = 0,
            SPECIALTY = 4,
            MORALE,
            LUCK_HERE,
            EXPERIENCE,
            POINTS,
            ABLE_0 = 16,
            STACK_0 = 32,
            MACHINE_0 = 40, /* from CATAPULT on, then the book */
            BOOK_HERE = 44,
            HERO_0 = 48,
            LEAVES = 64,
            GOES,
            LOOSE, /* the buttons under his army */
            TIGHT,
            ARRANGES,
            SPLITS,
            ART_0 = 100 /* + a place of the doll, or its arrows */
        };

        struct State
        {
            bool open, done, told, dismissed, inside;
            int mark, who, under, armed, count;
            int list[WANDERING];
            uint32_t cache;
            const Archives * a;
            Under before; /* what the window lies over: a new level may come in a town */
            Doll doll;
            bool wrong; /* it does not go there */
            Image back, face, small[WANDERING];
            Sprite *primary, *abilities, *special, *morale, *luck, *army, *things, *exit, *dismiss, *okay, *crest;
            char specialty[40], mastery[64], does[240];
            int from; /* the chosen stack, -1 */
            bool half;
            Sprite * order[4]; /* LOOSE and what follows */
            char title[64], says[700];
            /* the level's */
            Rise rise;
            int choice; /* -1: not yet */
            char gained[2][80], pick[160];
        };
        State t H3_COLD;

        const Hero & hero()
        {
            return world().list[t.who];
        }

        bool begin( const Archives & a )
        {
            t = {};
            t.a = &a;
            t.cache = cacheLend( 1280 * 1024 );
            t.mark = spritesMark();
            t.open = true;
            t.under = t.armed = t.choice = NOTHING_HERE;
            lastError = nullptr;
            return true;
        }
        void close()
        {
            if ( !t.open )
                return;
            if ( t.before.there )
                sceneBack( t.before );
            else
                sceneCover( nullptr );
            t.back.drop();
            t.face.drop();
            for ( Image & i : t.small )
                i.drop();
            const uint32_t bytes = t.cache;
            spritesRelease( t.mark );
            t = {};
            cacheGive( bytes );
        }
        bool ready( const bool ok, const Cover cover, const int x, const int y, const int w, const int h )
        {
            if ( !ok || !t.back.px ) {
                const char * const why = lastError;
                close();
                lastError = why ? why : "a picture of the hero is missing";
                return false;
            }
            cacheGive( t.cache );
            t.before = sceneOver( cover, x, y, w, h );
            return true;
        }
        void face( Image & to, const bool large, const int id )
        {
            char name[16];
            portraitName( id, name, sizeof name, large );
            to.drop();
            if ( to.load( t.a->pictures, name ) )
                to.remap();
        }
        void put( const Band & b, Sprite * s, const int frame, const int x, const int y )
        {
            if ( s && frame >= 0 && frame < s->frames )
                draw( b, *s, frame, x, y );
        }

        /* ---- the hero's screen ---- */
        Box ableBox( const int i )
        {
            return { static_cast<int16_t>( X + ( i & 1 ? 162 : 18 ) ), static_cast<int16_t>( Y + 276 + 48 * ( i / 2 ) ), 138, ICON };
        }

        /* in the doll's own cells; the frames are the artifacts' numbers */
        constexpr int16_t CELLS[5][3] = { { 545, 114, 3 }, { 499, 22, 4 }, { 545, 68, 6 }, { 545, 22, 5 }, { 545, 302, 0 } };
        bool worn( const int i )
        {
            return i == 0 || ( i == 4 ? hero().book : hero().machines >> ( i - 1 ) & 1 );
        }

        void readSpecialty()
        {
            /* a line for each hero after two of titles: in short, the title, what it does */
            char * const to[3] = { t.specialty, t.mastery, t.does };
            const uint32_t size[3] = { sizeof t.specialty, sizeof t.mastery, sizeof t.does };
            for ( int i = 0; i < 3; ++i )
                worldCell( t.a->pictures, "herospec.txt", 2 + hero().id, i, to[i], size[i] );
        }

        void showHero( const int who )
        {
            t.who = who;
            t.from = -1;
            t.half = false;
            t.doll = { who, X - 65, Y - 8, 0 };
            dollDrop();
            face( t.face, true, hero().portrait() );
            readSpecialty();
            touch( X, Y, W, H );
        }

        int itemAt( const int x, const int y )
        {
            const auto in = [&]( const int l, const int u, const int w, const int h ) { return x >= X + l && y >= Y + u && x < X + l + w && y < Y + u + h; };
            for ( int i = 0; i < 4; ++i )
                if ( in( 30 + 70 * i, 109, 46, 64 ) )
                    return PRIMARY_0 + i;
            if ( in( 18, 180, 138, ICON ) )
                return SPECIALTY;
            if ( in( 176, 180, 52, ICON ) )
                return MORALE;
            if ( in( 234, 180, 52, ICON ) )
                return LUCK_HERE;
            if ( in( 18, 228, 138, ICON ) )
                return EXPERIENCE;
            if ( in( 162, 228, 138, ICON ) )
                return POINTS;
            for ( int i = 0; i < ABLE; ++i )
                if ( hero().able[i].level && ableBox( i ).has( x, y ) )
                    return ABLE_0 + i;
            for ( int i = 0; i < ARMY; ++i )
                if ( ( hero().army[i].who != NOBODY || t.from >= 0 ) && in( 15 + 66 * i, 485, 58, 64 ) )
                    return STACK_0 + i;
            for ( int i = 0; i < 5; ++i )
                if ( worn( i ) && in( CELLS[i][0], CELLS[i][1], ICON, ICON ) )
                    return MACHINE_0 + i;
            for ( int i = 0; i < t.count; ++i )
                if ( in( LIST_X + 2, LIST_Y + LIST_STEP * i, 48, 32 ) )
                    return HERO_0 + i;
            if ( const int at = dollAt( t.doll, x, y ); at >= 0 )
                return ART_0 + at;
            for ( int i = 0; i < 4; ++i )
                if ( ORDER[i].has( x, y ) )
                    return LOOSE + i;
            return EXIT.has( x, y ) ? LEAVES : DISMISS.has( x, y ) ? GOES : NOTHING_HERE;
        }

        /* the line below, and the title of what is said */
        void hint( const int item, char * to, const uint32_t size )
        {
            const Hero & h = hero();
            to[0] = 0;
            if ( item >= ART_0 )
                dollName( t.doll, item - ART_0, to, size );
            else if ( item >= HERO_0 && item < HERO_0 + t.count )
                snprintf( to, size, "%s, %s", world().list[t.list[item - HERO_0]].name, world().list[t.list[item - HERO_0]].rank );
            else if ( item >= STACK_0 && item < STACK_0 + ARMY ) {
                const Force & f = h.army[item - STACK_0];
                const char * const name = f.who == NOBODY ? "" : f.many == 1 ? worldCreature( f.who ).name : worldCreature( f.who ).plural;
                if ( t.from < 0 )
                    snprintf( to, size, "%u %s", f.many, name );
                else {
                    const Force & o = h.army[t.from];
                    const char * const his = worldCreature( o.who ).plural;
                    if ( item - STACK_0 == t.from )
                        snprintf( to, size, "%u %s: about them", f.many, name );
                    else if ( f.who != NOBODY && f.who != o.who )
                        snprintf( to, size, "Exchange %s with %s", his, worldCreature( f.who ).plural );
                    else
                        snprintf( to, size, "%s %s", t.half ? "Split" : f.who == NOBODY ? "Move" : "Combine", his );
                }
            }
            else if ( item >= MACHINE_0 && item <= BOOK_HERE )
                snprintf( to, size, "%s", item == BOOK_HERE ? "Spell Book" : worldCreature( CATAPULT + item - MACHINE_0 ).name );
            else if ( item >= ABLE_0 && item < ABLE_0 + ABLE )
                worldAbility( h.able[item - ABLE_0].what, h.able[item - ABLE_0].level, to, size );
            else if ( item >= PRIMARY_0 && item < 4 )
                snprintf( to, size, "%s: %d", PRIMARY[item], h.value( item ) );
            else {
                static const char * const names[] = { "Specialty", "Morale", "Luck", "Experience", "Spell points" };
                const char * const s = item >= SPECIALTY && item <= POINTS ? names[item - SPECIALTY] : item == LEAVES ? "Back to the map" : item == GOES ? "Dismiss the hero" : item == LOOSE ? "Set army combat formation to 'Loose'"
                                       : item == TIGHT ? "Set army combat formation to 'Tight'" : item == ARRANGES ? h.plain ? "Enable Tactics formation" : "Disable Tactics formation" : item == SPLITS ? "Split a stack" : "";
                snprintf( to, size, "%s", s );
            }
        }

        void tellOf( const int item )
        {
            const Hero & h = hero();
            char * const s = t.says;
            constexpr size_t N = sizeof t.says;
            hint( item, t.title, sizeof t.title );
            if ( item >= ABLE_0 && item < ABLE_0 + ABLE ) {
                char name[40];
                if ( !worldAbility( h.able[item - ABLE_0].what, h.able[item - ABLE_0].level, name, sizeof name, s, N - 100 ) )
                    snprintf( s + strlen( s ), N - strlen( s ), "\n\nThis version has nothing yet for this skill to work on." );
            }
            else if ( item >= STACK_0 && item < STACK_0 + ARMY ) {
                const Creature & c = worldCreature( h.army[item - STACK_0].who );
                snprintf( s, N, "Attack %u (+%d), defense %u (+%d)\nDamage %u-%u, health %u, speed %u", c.attack, h.value( 0 ), c.defense, h.value( 1 ), c.low, c.high, c.hp, c.speed );
            }
            else if ( item >= MACHINE_0 && item <= BOOK_HERE ) {
                static const char * const what[5] = { "It breaks the walls of a town that is stormed. Every hero has one.", "It shoots at the enemy after the creatures of a round.",
                                                      "It heals one of the hero's stacks each round.", "As long as it stands the shooters' shots do not come to an end.",
                                                      "The hero's spells: C opens it on the map and in a battle." };
                int n = snprintf( s, N, "%s", what[item - MACHINE_0] );
                if ( const Creature & c = worldCreature( CATAPULT + std::min( item - MACHINE_0, 3 ) ); item != BOOK_HERE )
                    n += snprintf( s + n, N - n, "\n\nHealth %u, defense %u (+%d)", c.hp, c.defense, h.value( 1 ) );
                if ( const Creature & c = worldCreature( BALLISTA ); item == MACHINE_0 + 1 )
                    snprintf( s + n, N - n, "\nAttack %u (+%d), damage %u-%u, shots %u", c.attack, h.value( 0 ), c.low * ( h.value( 0 ) + 1 ), c.high * ( h.value( 0 ) + 1 ), c.shots );
            }
            else if ( item >= PRIMARY_0 && item < 4 ) {
                static const char * const what[4] = { "It is added to the attack of all of the hero's creatures.", "It is added to the defense of all of the hero's creatures.",
                                                      "The hero's spells are the stronger for it, and last longer.", "Each point of it gives ten spell points." };
                const int more = h.value( item ) - h.skill[item];
                snprintf( s, N, more ? "%s\n\n%u of the hero's own, %+d by artifacts." : "%s", what[item], h.skill[item], more );
            }
            else if ( item == SPECIALTY )
                snprintf( t.title, sizeof t.title, "%s", t.mastery ), snprintf( s, N, "%s", t.does );
            else if ( item >= LOOSE && item <= SPLITS ) {
                static const char * const what[4] = { "'Loose' spreads the troops across the hero's side of the battlefield at the beginning of a battle.",
                                                      "'Tight' groups the troops together on the hero's side of the battlefield at the beginning of a battle.",
                                                      "With it the troops can be arranged before a battle. The hero must have the skill of Tactics.",
                                                      "Choose a stack, then this, then the cell for a part of it: an empty one, or one with creatures of its kind." };
                snprintf( s, N, "%s", what[item - LOOSE] );
            }
            else if ( item == MORALE )
                snprintf( s, N, "%+d: %+d for the creatures and how they get on, %+d for leadership, %+d by artifacts, %+d by places", heroMorale( h ), armyMorale( h.army, h.gives( GOOD_COMPANY ) ), h.can( LEADERSHIP ),
                          h.gives( MORALE ), h.cheer );
            else if ( item == LUCK_HERE )
                snprintf( s, N, "%+d: %+d for the skill, %+d by artifacts, %+d by places", heroLuck( h ), h.can( LUCK ), h.gives( GOOD_LUCK ), h.fortune );
            else if ( item == EXPERIENCE ) {
                if ( h.level < MOST_LEVELS )
                    snprintf( s, N, "Level %u. The next level comes at %d experience: %d more.", h.level, worldExperience( h.level + 1 ), std::max( 0, worldExperience( h.level + 1 ) - h.experience ) );
                else
                    snprintf( s, N, "Level %u, the highest there is.", h.level );
            }
            else if ( item == POINTS )
                snprintf( s, N, "%d of %d. A day gives back %d, a night in a town with a guild of magic all of them.\nMovement: %d of %d today.", h.mana, worldManaMost( h ),
                          h.gives( ALL_MANA ) ? worldManaMost( h ) : 1 + h.more( MYSTICISM, h.can( MYSTICISM ) ) + h.gives( MANA ), h.points, h.most );
            else
                return;
            t.told = true;
        }

        void drawHero( const Band & b )
        {
            sceneUnder( b );
            textCover( X, Y, W, H );
            const Hero & h = hero();
            char s[96];
            t.back.draw( b, X, Y );
            put( b, t.crest, world().player, X + 606, Y + 8 );
            t.face.draw( b, X + 19, Y + 19 );
            textMiddle( b, X + 190, Y + 28, h.name, inkYellow, BIG );
            snprintf( s, sizeof s, "Level %u %s", h.level, h.rank );
            textMiddle( b, X + 190, Y + 57, s, PAL_WHITE, MEDIUM );
            for ( int i = 0; i < 4; ++i ) {
                textMiddle( b, X + 53 + 70 * i, Y + 92, PRIMARY[i], inkYellow );
                put( b, t.primary, i, X + 32 + 70 * i, Y + 111 );
                snprintf( s, sizeof s, "%d", h.value( i ) );
                textMiddle( b, X + 53 + 70 * i, Y + 158, s, PAL_WHITE );
            }
            put( b, t.special, h.id, X + 18, Y + 180 );
            textDraw( b, X + 69, Y + 183, "Specialty", inkYellow );
            textDraw( b, X + 69, Y + 203, t.specialty, PAL_WHITE );
            put( b, t.morale, 3 + heroMorale( h ), X + 181, Y + 182 );
            put( b, t.luck, 3 + heroLuck( h ), X + 239, Y + 182 );
            put( b, t.primary, 4, X + 19, Y + 229 );
            textDraw( b, X + 69, Y + 232, "Experience", inkYellow );
            snprintf( s, sizeof s, "%d", h.experience );
            textDraw( b, X + 69, Y + 251, s, PAL_WHITE );
            put( b, t.primary, 5, X + 162, Y + 229 );
            textDraw( b, X + 212, Y + 232, "Spell Points", inkYellow );
            snprintf( s, sizeof s, "%d/%d", h.mana, worldManaMost( h ) );
            textDraw( b, X + 212, Y + 251, s, PAL_WHITE );
            for ( int i = 0; i < ABLE; ++i ) {
                const Able & a = h.able[i];
                if ( !a.level )
                    continue;
                const Box o = ableBox( i );
                put( b, t.abilities, a.what * 3 + a.level + 2, o.x, o.y );
                char name[40];
                worldAbility( a.what, 0, name, sizeof name );
                static const char * const grades[3] = { "Basic", "Advanced", "Expert" };
                textDraw( b, o.x + 50, o.y + 4, grades[a.level - 1], PAL_WHITE );
                textDraw( b, o.x + 50, o.y + 24, name, PAL_WHITE );
            }
            for ( int i = 0; i < ARMY; ++i ) {
                const Force & f = h.army[i];
                if ( f.who == NOBODY )
                    continue;
                put( b, t.army, f.who + 2, X + 15 + 66 * i, Y + 485 );
                if ( i == t.from )
                    put( b, t.army, 1, X + 15 + 66 * i, Y + 485 );
                snprintf( s, sizeof s, "%u", f.many );
                textDraw( b, X + 15 + 66 * i + 56 - textWidth( s ), Y + 485 + 50, s, PAL_WHITE );
            }
            for ( int i = 0; i < 5; ++i )
                if ( worn( i ) )
                    put( b, t.things, CELLS[i][2], X + CELLS[i][0], Y + CELLS[i][1] );
            dollDraw( b, t.doll );
            for ( int i = 0; i < t.count; ++i ) {
                t.small[i].draw( b, X + LIST_X + 2, Y + LIST_Y + LIST_STEP * i );
                if ( t.list[i] == t.who )
                    frameDraw( b, X + LIST_X + 2, Y + LIST_Y + LIST_STEP * i, 48, 32, inkYellow );
            }
            const auto button = [&]( Sprite * const p, const Box & o, const int item, const bool off ) {
                put( b, p, off ? std::min( 2, p->frames - 1 ) : t.armed == item && t.inside, o.x, o.y );
            };
            button( t.exit, EXIT, LEAVES, false );
            button( t.dismiss, DISMISS, GOES, false );
            for ( int i = 0; i < 4; ++i ) {
                const int item = LOOSE + i;
                const bool chosen = item == LOOSE ? !h.tight : item == TIGHT ? h.tight : item == ARRANGES ? !h.plain : t.half, off = item == ARRANGES ? !h.can( TACTICS ) : item == SPLITS && t.from < 0;
                put( b, t.order[i], off ? 2 : t.armed == item && t.inside ? 1 : chosen ? 3 : 0, ORDER[i].x, ORDER[i].y );
            }
            textBox( b, X + 508, Y + 429, 80, 36, "Dismiss", PAL_WHITE );
            if ( t.wrong )
                snprintf( s, sizeof s, "It is not worn there" );
            else
                hint( t.under, s, sizeof s );
            textMiddle( b, X + 337, Y + 562, s, PAL_WHITE );
        }

        void clickStack( const int i )
        {
            const Force * const army = hero().army;
            const int from = t.from;
            touch( X + 7, Y + 480, 660, 104 );
            touch( X + 170, Y + 176, 120, 50 ); /* the morale, */
            touch( X + W, 0, GAME_W - X - W, GAME_H ); /* and the panel */
            if ( from < 0 ) {
                t.from = i;
                return;
            }
            t.from = -1;
            const bool half = t.half;
            t.half = false;
            if ( i == from )
                troopAsk( army[i], t.who, worldTownOf( t.who ) );
            else if ( !half || !splitCells( army, true, nullptr, false, from, i ) )
                worldTrade( t.who, t.who, from, i );
        }
        void order( const int item ) /* a button under his army */
        {
            const Hero & h = hero();
            if ( item == LOOSE || item == TIGHT )
                worldForm( t.who, item == TIGHT, h.plain );
            else if ( item == ARRANGES && h.can( TACTICS ) )
                worldForm( t.who, h.tight, !h.plain );
            else if ( item == SPLITS && t.from >= 0 )
                t.half = !t.half;
            touch( X + 475, Y + 480, 125, 104 );
        }

        /* ---- a new level ---- */
        int choiceX( const int i ) /* the middle of the icon */
        {
            return LX + ( t.rise.choices == 1 ? 192 : i ? 192 + 75 : 192 - 75 );
        }
        Box choiceBox( const int i )
        {
            return { static_cast<int16_t>( choiceX( i ) - 50 ), static_cast<int16_t>( LY + 316 ), 100, 84 };
        }
        void drawLevel( const Band & b )
        {
            sceneUnder( b, t.before.draw );
            textCover( LX, LY, LW, LH );
            const Hero & h = hero();
            char s[64];
            t.back.draw( b, LX, LY );
            textMiddle( b, LX + 192, LY + 26, t.gained[0], PAL_WHITE, MEDIUM );
            t.face.draw( b, LX + 170, LY + 66 );
            textMiddle( b, LX + 192, LY + 155, t.gained[1], PAL_WHITE, MEDIUM );
            put( b, t.primary, t.rise.primary, LX + 174, LY + 190 );
            snprintf( s, sizeof s, "%s +1 (%u)", PRIMARY[t.rise.primary], h.skill[t.rise.primary] );
            textMiddle( b, LX + 192, LY + 246, s, PAL_WHITE, MEDIUM );
            textBox( b, LX + 25, LY + 270, 335, 40, t.pick, PAL_WHITE );
            for ( int i = 0; i < t.rise.choices; ++i ) {
                const Able & a = t.rise.choice[i];
                const int x = choiceX( i ) - ICON / 2, y = LY + 320;
                put( b, t.abilities, a.what * 3 + a.level + 2, x, y );
                if ( i == t.choice ) {
                    frameDraw( b, x - 1, y - 1, ICON + 2, ICON + 2, inkYellow );
                    frameDraw( b, x - 2, y - 2, ICON + 4, ICON + 4, inkYellow );
                }
                worldAbility( a.what, a.level, s, sizeof s );
                char * const gap = strchr( s, ' ' ); /* "Basic", then the name */
                if ( gap )
                    *gap = 0;
                textMiddle( b, x + ICON / 2, y + ICON + 5, s, PAL_WHITE );
                textMiddle( b, x + ICON / 2, y + ICON + 19, gap ? gap + 1 : "", PAL_WHITE );
            }
            if ( t.rise.choices == 2 )
                textMiddle( b, LX + 192, LY + 336, "or", PAL_WHITE, MEDIUM );
            const bool off = t.rise.choices && t.choice < 0;
            put( b, t.okay, off ? std::min( 2, t.okay->frames - 1 ) : t.armed == LEAVES && t.inside, OKAY.x, OKAY.y );
        }
        void choose( const int i )
        {
            if ( i < 0 || i >= t.rise.choices || i == t.choice )
                return;
            t.choice = i;
            touch( LX + 20, LY + 310, LW - 40, 140 );
        }
    }

    int heroLuck( const Hero & h )
    {
        return std::max( -3, std::min( h.can( LUCK ) + h.gives( GOOD_LUCK ) + h.fortune, h.gives( NO_LUCK ) ? 0 : 3 ) );
    }

    int heroMorale( const Hero & h )
    {
        return std::max( -3, std::min( armyMorale( h.army, h.gives( GOOD_COMPANY ) ) + h.can( LEADERSHIP ) + h.gives( h3::MORALE ) + h.cheer, h.gives( NO_MORALE ) ? 0 : 3 ) );
    }

    bool heroOpen( const Archives & a, const int who )
    {
        begin( a );
        t.who = who;
        bool ok = t.back.load( a.pictures, "heroscr4.pcx" );
        const struct
        {
            Sprite ** to;
            const char * name;
        } list[] = { { &t.primary, "pskil42.def" }, { &t.abilities, "secskill.def" }, { &t.special, "un44.def" }, { &t.morale, "imrl42.def" }, { &t.luck, "ilck42.def" },
                     { &t.army, "twcrport.def" }, { &t.things, "artifact.def" }, { &t.exit, "hsbtns.def" }, { &t.dismiss, "hsbtns2.def" }, { &t.crest, "crest58.def" },
                     { &t.order[0], "hsbtns6.def" }, { &t.order[1], "hsbtns7.def" }, { &t.order[2], "hsbtns8.def" }, { &t.order[3], "hsbtns9.def" } };
        for ( const auto & l : list )
            ok = ok && ( *l.to = spriteLoad( a.sprites, l.name ) );
        ok = ok && dollLoad( a ) && swapSync();
        if ( ok ) {
            t.back.remap();
            t.count = worldWanderers( t.list );
            for ( int i = 0; i < t.count; ++i )
                face( t.small[i], false, world().list[t.list[i]].portrait() );
            showHero( who );
        }
        return ready( ok, drawHero, X, Y, W, H );
    }

    void heroClose()
    {
        dollStop();
        close();
    }

    void heroNext( const int by )
    {
        for ( int i = 0; i < t.count; ++i )
            if ( t.list[i] == t.who ) {
                showHero( t.list[( i + by + t.count ) % t.count] );
                return;
            }
    }

    int heroShown()
    {
        return t.who;
    }

    void heroMouse( const int x, const int y, const bool click, const bool held )
    {
        const int under = itemAt( x, y );
        const auto look = [] {
            const Box & o = t.armed == LEAVES ? EXIT : t.armed == GOES ? DISMISS : ORDER[t.armed - LOOSE];
            touch( o.x, o.y, o.w, o.h );
        };
        if ( click && under >= LEAVES && under <= SPLITS ) {
            t.armed = under;
            buttonSound();
            t.inside = true;
            look();
        }
        else if ( click && under >= ART_0 ) {
            t.wrong = !dollClick( &t.doll, 1, 0, under - ART_0 );
            touch( X, Y, W, H ); /* the numbers too, */
            touch( X + W, 0, GAME_W - X - W, GAME_H ); /* those on the panel as well */
        }
        else if ( click && under >= HERO_0 )
            showHero( t.list[under - HERO_0] );
        else if ( click && under >= STACK_0 && under < STACK_0 + ARMY )
            clickStack( under - STACK_0 );
        else if ( click )
            tellOf( under );
        else if ( t.armed >= 0 ) {
            const bool in = under == t.armed;
            if ( in != t.inside || !held )
                look();
            t.inside = in;
            if ( !held ) {
                if ( in && t.armed >= LOOSE )
                    order( t.armed );
                else if ( in )
                    ( t.armed == LEAVES ? t.done : t.dismissed ) = true;
                t.armed = NOTHING_HERE;
            }
        }
        if ( under != t.under )
            t.wrong = false;
        if ( under != t.under )
            touch( X + 7, Y + 558, 660, 24 );
        t.under = under;
    }

    bool heroDone()
    {
        return t.done;
    }

    bool heroDismissed()
    {
        const bool was = t.dismissed;
        t.dismissed = false;
        return was;
    }

    bool heroSays( const char *& title, const char *& text )
    {
        const bool told = t.told;
        t.told = false;
        title = t.title;
        text = t.says;
        return told;
    }

    bool levelOpen( const Archives & a, const Rise & r )
    {
        soundPlay( "NWHEROLV" );
        begin( a );
        t.who = r.hero;
        t.rise = r;
        bool ok = t.back.load( a.pictures, "lvlupbkg.pcx", true );
        ok = ok && ( t.primary = spriteLoad( a.sprites, "pskil42.def" ) ) && ( t.abilities = spriteLoad( a.sprites, "secskill.def" ) )
             && ( t.okay = spriteLoad( a.sprites, "iokay.def" ) ) && swapSync();
        if ( ok ) {
            t.back.remap();
            face( t.face, true, hero().portrait() );
            const Hero & h = hero();
            snprintf( t.gained[0], sizeof t.gained[0], "%s has gained a level.", h.name );
            snprintf( t.gained[1], sizeof t.gained[1], "%s is now a level %u %s.", h.name, r.level, h.rank );
            char one[2][40] = {};
            for ( int i = 0; i < r.choices; ++i )
                worldAbility( r.choice[i].what, r.choice[i].level, one[i], sizeof one[i] );
            if ( r.choices == 2 )
                snprintf( t.pick, sizeof t.pick, "%s may learn either %s or %s.", h.name, one[0], one[1] );
            else if ( r.choices )
                snprintf( t.pick, sizeof t.pick, "%s learns %s.", h.name, one[0] );
            if ( r.choices == 1 )
                t.choice = 0;
        }
        return ready( ok, drawLevel, LX, LY, LW, LH );
    }

    void levelClose()
    {
        close();
    }

    void levelMouse( const int x, const int y, const bool click, const bool held )
    {
        const bool on = OKAY.has( x, y ) && ( !t.rise.choices || t.choice >= 0 );
        const auto look = [] { touch( OKAY.x, OKAY.y, OKAY.w, OKAY.h ); };
        for ( int i = 0; i < t.rise.choices && click; ++i )
            if ( choiceBox( i ).has( x, y ) )
                choose( i );
        if ( click && on ) {
            t.armed = LEAVES;
            buttonSound();
            t.inside = true;
            look();
        }
        else if ( t.armed >= 0 ) {
            if ( on != t.inside || !held )
                look();
            t.inside = on;
            if ( !held ) {
                t.done |= on;
                t.armed = NOTHING_HERE;
            }
        }
    }

    void levelKey( const char k )
    {
        if ( k == '\r' )
            t.done |= !t.rise.choices || t.choice >= 0;
        else
            choose( k == 'r' ? t.rise.choices - 1 : 0 );
    }

    bool levelDone( int & choice )
    {
        choice = t.choice;
        return t.done;
    }

    bool heroTip( const int x, const int y, Tip & to )
    {
        const int item = itemAt( x, y );
        const Hero & h = hero();
        if ( item == NOTHING_HERE )
            return false;
        if ( item >= ART_0 )
            return dollTip( t.doll, item - ART_0, to );
        if ( item >= HERO_0 && item < HERO_0 + t.count )
            tipHero( to, world().list[t.list[item - HERO_0]] );
        else if ( item >= STACK_0 && item < STACK_0 + ARMY )
            tipBeast( to, h.army[item - STACK_0].who, h.army[item - STACK_0].many, &h, h.army );
        else if ( item >= ABLE_0 && item < ABLE_0 + ABLE )
            tipAble( to, h.able[item - ABLE_0].what, h.able[item - ABLE_0].level );
        else {
            t.says[0] = 0;
            tellOf( item );
            t.told = false;
            tipText( to, t.title, t.says );
        }
        return true;
    }

    bool levelTip( const int x, const int y, Tip & to )
    {
        for ( int i = 0; i < t.rise.choices; ++i )
            if ( choiceBox( i ).has( x, y ) ) {
                tipAble( to, t.rise.choice[i].what, t.rise.choice[i].level );
                return true;
            }
        if ( x < LX + 170 || y < LY + 66 || x >= LX + 228 || y >= LY + 130 )
            return false;
        tipHero( to, hero() );
        return true;
    }
}
