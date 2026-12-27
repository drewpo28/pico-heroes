/*
 * pico-heroes - see h1.h: the campaign of each of the four lords: nine missions, or eight, for nobody storms his own home; how a mission's
 * map is made ready, and when it is won or lost.
 *
 * The words, the goals, who plays and how well are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and
 * wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h1
{
    const char * const LORDS[4] = { "Lord Ironfist", "Lord Slayer", "Queen Lamanda", "Lord Alamar" };
    namespace
    {
        constexpr uint8_t SIDE_OF[4] = { KNIGHT, BARBARIAN, SORCERESS, WARLOCK };   /* a lord's */
        constexpr uint8_t COLOUR_OF[ANY_SIDE] = { 2, 3, 1, 0 };                     /* a Side's: red, yellow, green, blue */
        constexpr int HOMES = 5;                                                    /* from this mission on it goes against each lord's own land; the last is another one */
        const Mission MISSION[MISSIONS] = {
            { "Gateway", 1, 36, 35,
              "You have established a foothold in the new land.  This small island is fiercely contested by three other factions, all vying to capture the strategic "
              "town - Gateway.  The town is located in the center of the island, and so dominates its surroundings that the other factions will surrender to the "
              "lord that captures it.  Beware the dragon guardian of Gateway!",
              "Gateway has fallen!  The other lords have abandoned their castles and fled.  They have alerted their homelands and now gather their forces.  Speed is "
              "of the essence." },
            { "The Archipelago", 2, -1, -1,
              "Your way to the mainland is blocked by the Archipelago of the Ancients, a series of four large islands, each held by a different lord.  The "
              "opposition must all be subdued, and they are better led this time.  Boats are a necessity - use them wisely!",
              "The Archipelago of the Ancients has been subdued and added to your domain.  On the horizon lies a vast, unexplored - and hostile - continent." },
            { "The Wounded Land", 2, -1, -1,
              "Chaos.  A maelstrom of combat plagues the land.  The people suffer, but will rally behind the wielder of the Eye of Goros, an artifact that can heal "
              "the wounded land.  It was buried and lost eons ago.  The first lord to uncover the Eye will unite the people and conquer the land - but it lies in a "
              "vast territory with only pieces of a puzzle to guide the way.",
              "The healing power of the Eye of Goros spreads throughout the land.  The population unites behind you and the other lords retreat.  The war for "
              "domination begins." },
            { "Free-for-All", 2, -1, -1,
              "With the founding of a homeland, the other lords now take you seriously.  All seek to dominate the central continent, and each is suspicious of the "
              "others.  The territory is huge, the opposition distant.  Resources are scarce and should be fiercely defended.  You must be the last lord left to "
              "claim victory.",
              "With your victory, the other lords have made their final retreat.  They must each in turn be fought one-on-one in their homelands, and their personal "
              "castles must be captured." },
            { "Castle Ironfist", 3, 13, 10,
              "The land of the knights, led by Lord Ironfist, is divided by the twisting Floodwater River.  Ironfist is counting on the river to protect him.  The "
              "only town suitable to boat-building lies upon the river far to the east.  To defeat Ironfist, you must capture his home castle in the far northwest.",
              "The knights are broken in battle!  You have conquered their homeland." },
            { "Castle Slayer", 3, 62, 20,
              "Far to the north, beyond the Trackless Desert, lies the Frozen Wastes.  It is the homeland of Lord Slayer and his barbarian followers.  Once the "
              "mountain pass has been breached by either side, barbarian raiders will stream south.  The desert may harbor unknown allies who can aid you.  Slayer's "
              "castle lies just northeast of the pass.",
              "The barbarian castle has been overthrown and their army scattered!" },
            { "Castle Lamanda", 3, 8, 8,
              "Warned of your approach, the sorceress Queen Lamanda worked on a dreadful magic and sank the approach to the only port.  You must find the teleport "
              "gate to assault the southwestern land and capture the port.  The only landfall is far to the northeast.  From there you must struggle through the "
              "forest maze to locate her castle in the extreme northwest.",
              "You have burst through the forest maze and destroyed Lamanda's castle." },
            { "Castle Alamar", 3, 66, 69,
              "The warlocks' castle lies shrouded in the smokey volcanic rift.  To reach Lord Alamar's home castle in the extreme southeast, you must wander through "
              "the Minotaur Maze.  The warlocks are overconfident and not expecting an attack, so sure are they that none can navigate the maze.  Gargoyles have "
              "been set to dissuade invaders from the true path.",
              "You have followed the gargoyles to the castle of Lord Alamar and have shattered the might of the warlocks." },
            { "King-of-the-Hill", 3, -1, -1,
              "Final victory lies within your grasp - but the defeated warlords have pooled their last resources and have banded together against you.  If you can "
              "bend the dragons to your will and force them to side with you, all the other warlords will submit and the land will be yours to rule.  Capture the "
              "Dragon Citadel on the central island and victory is yours!",
              "The dragons join your cause and the competing warlords capitulate.  You now rule a vast and united land as the one true King!" },
        };
    }
    const Mission & missionOf( const int id )
    {
        return MISSION[std::clamp( id, 1, MISSIONS ) - 1];
    }
    int missionAfter( const int lord, const int id )
    {
        const int next = id + 1 + ( id + 1 == HOMES + lord );
        return next > MISSIONS ? 0 : next;
    }
    int missionNumber( const int lord, const int id )
    {
        return id - ( id > HOMES + lord && lord >= 0 );
    }
    void Setup::campaign( const int who, const int id, const int day )
    {
        *this = {};
        mission = static_cast<uint8_t>( id );
        lord = static_cast<uint8_t>( who );
        since = static_cast<int16_t>( day );
        difficulty = 0;
        colour = COLOUR_OF[SIDE_OF[who]];
        for ( int i = 0; i < PLAYERS - 1; ++i )
            level[i] = i && id >= HOMES && id < MISSIONS ? static_cast<uint8_t>( NO_ONE ) : missionOf( id ).level;
    }

    /* who plays: seat: the colour of each number the author gives. Where he says nothing the four castles are the four lords' */
    void World::enlist( Map & m, uint8_t seat[PLAYERS] )
    {
        const int side = SIDE_OF[setup.lord % 4];
        bool taken[PLAYERS] = {};
        players = 0;
        const auto add = [&]( const int colour ) {
            if ( !taken[colour] )
                order[players++] = static_cast<uint8_t>( colour );
            taken[colour] = true;
        };
        add( COLOUR_OF[side] );
        std::fill( seat, seat + PLAYERS, order[0] );
        for ( int i = 0; i < m.towns; ++i ) {
            Town & t = m.town[i];
            const uint8_t * const p = m.deed( t );
            const int o = p ? static_cast<int8_t>( p[1] ) : -1;
            if ( setup.mission >= HOMES && setup.mission < MISSIONS ) {
                if ( !o ) { /* the first player's towns are of his own people */
                    t.side = static_cast<uint8_t>( side );
                    m.paint( t );
                }
                else if ( o > 0 && o < PLAYERS && t.start ) {
                    seat[o] = COLOUR_OF[t.side];
                    add( seat[o] );
                }
            }
            else if ( t.start ) {
                _townOwner[i] = static_cast<int8_t>( COLOUR_OF[t.side] );
                add( COLOUR_OF[t.side] );
            }
        }
        for ( int c = 0, n = players; c < PLAYERS; ++c )
            if ( !taken[c] )
                order[n++] = static_cast<uint8_t>( c );
        snprintf( m.name, sizeof m.name, "%s", missionOf( setup.mission ).title );
    }

    World::Outcome World::outcome() const
    {
        if ( !setup.mission )
            return GOES_ON;
        const Mission & g = missionOf( setup.mission );
        const auto who = [this]( const int owner ) { return owner == me ? WON : owner >= 0 ? LOST_IT : GOES_ON; };
        if ( !_kingdom[me].plays )
            return LOST_IT;
        if ( g.x >= 0 ) {
            for ( int i = 0; i < _map->towns; ++i )
                if ( _map->town[i].x == g.x && _map->town[i].y == g.y )
                    return setup.mission < HOMES || _townOwner[i] == me ? who( _townOwner[i] ) : GOES_ON;
            return GOES_ON;
        }
        if ( setup.mission == THE_EYE )
            return who( _finder );
        if ( setup.mission == THE_CITY ) {
            for ( int i = 0; i < _map->mines; ++i )
                if ( _map->mine[i].kind == THE_DRAGONS )
                    return who( _mineOwner[i] );
            return GOES_ON;
        }
        for ( int p = 0; p < PLAYERS; ++p )
            if ( p != me && _kingdom[p].plays )
                return GOES_ON;
        return WON;
    }
    /* what is said when it is lost */
    void World::lament()
    {
        const int town = setup.mission == 1 ? static_cast<int>( std::find_if( _map->town, _map->town + _map->towns, []( const Town & t ) { return t.x == missionOf( 1 ).x && t.y == missionOf( 1 ).y; } ) - _map->town ) : -1;
        char why[120] = "You have been defeated!";
        if ( !_kingdom[me].plays )
            ;
        else if ( setup.mission == 1 && town < _map->towns )
            snprintf( why, sizeof why, "The enemy has captured the town of %s!!", nameOf( _map->town[town] ) );
        else if ( setup.mission == THE_EYE )
            snprintf( why, sizeof why, "A great tragedy - the enemy has found the Eye of Goros!!!  The people abandon you, all is lost." );
        else if ( setup.mission == THE_CITY )
            snprintf( why, sizeof why, "The enemy has captured the dragon city!!" );
        tale.say( true, "%s\n\nWould you like to replay this scenario?", why );
    }
}
