/*
 * pico-heroes - see h4.h: what sounds belong to the things of the map, to the places and to who walks on it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "h4.h"
#include "skills.h"
#include "sound.h"

namespace h4
{
    /* the kind of a thing, its sort and what comes after that: the longest of the three names that there is counts */
    void Map::voiced( const int model_, const Word & a, const Word & b, const Word & c )
    {
        if ( model_ < 0 || static_cast<uint32_t>( model_ ) != voices )
            return;
        const auto ends = []( const uint32_t h ) { return Store::hash( ".h4d", 4, h ); };
        Voice v{};
        const uint32_t kind = Store::hash( a.s, a.n, Store::hash( "sound.adv_object.", 17 ) ), sort = Store::hash( b.s, b.n, Store::hash( ".", 1, kind ) );
        v.name[2] = ends( kind );
        v.name[1] = b.n ? ends( sort ) : 0;
        v.name[0] = b.n && c.n ? ends( Store::hash( c.s, c.n, Store::hash( ".", 1, sort ) ) ) : 0;
        more( voice, voices, v ); /* without memory it is silent */
    }
    /* 0: it has none */
    uint32_t Map::voiceOf( const Thing & t )
    {
        if ( t.kind >= GONE || t.model >= voices )
            return 0;
        Voice & v = voice[t.model];
        if ( !v.known ) {
            uint32_t is = 0;
            for ( const uint32_t h : v.name )
                if ( !is && h && soundThere( h ) )
                    is = h;
            v.name[0] = is;
            v.known = true;
        }
        return v.name[0];
    }

    /* what is heard from where the chosen army stands. The original turns a sound down by a hundredth of a bel times ten thousand for
     * the square of the way to it, 144 being silence: beyond six cells there is next to nothing. The map is looked through a part at a time */
    int World::around( Around * const to, const int most )
    {
        static struct
        {
            Spot at;
            uint32_t next;
            int n, found;
            struct
            {
                uint32_t name;
                int far;
            } list[2][MOST_AROUND]; /* the last whole one; what was found so far */
        } a H3_COLD;
        constexpr int FAR = 36;
        if ( chosen < 0 || most < 1 )
            return 0;
        const Spot & at = _army[chosen].at;
        if ( !( at.row == a.at.row && at.column == a.at.column && at.level == a.at.level ) && ( a.next >= _map->things || !a.next ) ) {
            a.at = at;
            a.next = 0;
            a.found = 0;
        }
        for ( int i = 0; i < 400 && a.next < _map->things; ++i, ++a.next ) {
            const Thing & t = _map->thing[a.next];
            const int r = t.row - a.at.row, c = t.column - a.at.column, far = r * r + c * c;
            if ( t.level != a.at.level || t.kind >= GONE || far > FAR )
                continue;
            const uint32_t name = _map->voiceOf( t );
            if ( !name )
                continue;
            int k = 0;
            while ( k < a.found && a.list[1][k].name != name )
                ++k;
            if ( k < a.found && a.list[1][k].far <= far )
                continue;
            if ( k == a.found ) {
                if ( a.found == MOST_AROUND ) { /* the farthest goes */
                    k = 0;
                    for ( int j = 1; j < a.found; ++j )
                        if ( a.list[1][j].far > a.list[1][k].far )
                            k = j;
                    if ( a.list[1][k].far <= far )
                        continue;
                }
                else
                    ++a.found;
            }
            a.list[1][k] = { name, far };
        }
        if ( a.next >= _map->things ) {
            memcpy( a.list[0], a.list[1], sizeof a.list[0] );
            a.n = a.found;
        }
        const int n = a.n < most ? a.n : most;
        for ( int i = 0; i < n; ++i )
            to[i] = { a.list[0][i].name, static_cast<int>( 100 * powf( 10, -5.0f * static_cast<float>( a.list[0][i].far ) / 144 ) ) };
        return n;
    }

    /* the tune of a place's window; nullptr: none */
    const char * World::tuneOf( const int place ) const
    {
        static const struct
        {
            Is is;
            const char * tune;
        } TUNES[] = { { IS_OLD_MINE, "abandoned_mine" }, { IS_ARTIFACT, "treasure" },  { IS_ANY_ARTIFACT, "treasure" }, { IS_ANY_POTION, "treasure" }, { IS_CAMPFIRE, "treasure" },   { IS_FLOTSAM, "treasure" },
                      { IS_WAGON, "treasure" },          { IS_WINDMILL, "treasure" },  { IS_DWELLING, "recruit" },      { IS_ANY_DWELLING, "recruit" }, { IS_GEM, "power_up" },         { IS_BOOSTER, "power_up" },
                      { IS_FOUNTAIN, "mana" },           { IS_MANA, "mana" },          { IS_SPRING, "mana" },           { IS_LUCKY, "luck" },          { IS_TEMPLE, "morale" },        { IS_ANY_TEMPLE, "morale" },
                      { IS_ORACLE, "puzzle" },           { IS_SIGN, "sign" },          { IS_BOTTLE, "sign" },           { IS_TREE, "experience" },     { IS_SHRINE, "shrine" },        { IS_ANY_SHRINE, "shrine" },
                      { IS_SCHOOL, "university" },       { IS_ALTAR, "university" },   { IS_ANY_ALTAR, "university" },  { IS_SMITH, "marketplace" },   { IS_MARKET, "marketplace" },   { IS_SHELF, "marketplace" },
                      { IS_ANY_SHELF, "marketplace" },   { IS_TENT, "quest" },         { IS_GATE, "quest" },            { IS_GUARD, "quest" },         { IS_HUT, "quest" },            { IS_QUEST_GATE, "quest" },
                      { IS_QUEST_GUARD, "quest" },       { IS_PORTAL, "portal" },      { IS_ONE_WAY, "portal" },        { IS_YARD, "shipyard" },       { IS_FERRY, "shipyard" },       { IS_TOWER, "tower" },
                      { IS_MAPS, "tower" },              { IS_WINDOW, "tower" },       { IS_EYE, "tower" },             { IS_LAIR, "creature_bank" },  { IS_GARRISON, "military" },    { IS_REFUGE, "sanctuary" },
                      { IS_PRISON, "thieves_guild" },    { IS_INN, "tavern" },         { IS_DREAM, "university" },      { IS_TRAINING, "military" },   { IS_ARENA, "military" },       { IS_STONE, "university" } };
        const Place & p = _map->place[place];
        const Is is = KIND[p.kind].is;
        if ( is == IS_GAME )
            return "combat.start";
        if ( is == IS_TREASURE )
            return p.sort == Store::hash( "treasure_chest", 14 ) ? "dialogue.treasure_chest" : "dialogue.treasure";
        for ( const auto & t : TUNES )
            if ( t.is == is ) {
                static char name[40] H3_COLD;
                snprintf( name, sizeof name, "dialogue.%s", t.tune );
                return name;
            }
        return nullptr;
    }

    /* who leads it sounds like it does in battles */
    void World::strides( const bool goes )
    {
        static uint32_t number;
        static char name[48] H3_COLD;
        if ( !goes ) {
            if ( number )
                soundStop( number );
            else if ( name[0] )
                soundOf( name, "postwalk" );
            number = 0;
            name[0] = 0;
            return;
        }
        soundStop( number );
        const Army & a = _army[chosen];
        if ( a.empty() || ( me != eye && _fog.at( a.at.row, a.at.column, a.at.level ) != Fog::SEEN ) ) {
            number = 0;
            name[0] = 0;
            return;
        }
        if ( a.boat != 255 )
            snprintf( name, sizeof name, "hero ship" );
        else
            called( name, sizeof name, a.stack[leader( a )].what );
        number = soundOf( name, "walk", true );
        if ( !number )
            soundOf( name, "prewalk" );
    }
    int World::called( char * const to, const size_t room, const uint16_t what ) const
    {
        static const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        if ( !( what & HERO ) )
            return snprintf( to, room, "%s", creature( what ).word );
        const int is = what & ~HERO;
        const Hero & h = hero( is );
        return snprintf( to, room, "hero.%s_%s_%s", SCHOOL[schoolOf( is ) % TOWNS], casts( is ) ? "mage" : h.skill[skill::ARCHERY] ? "archer" : "fighter", h.man ? "male" : "female" );
    }

    /* what the view of the world has a sign for (atlas.cpp: ICON), as far as the person knows of it; the far ones first */
    int World::marks( Mark * const to, const int most ) const
    {
        constexpr uint8_t ARMIES_ = 7, RELICS = 8, DWELLS = 9, TOWN_ = 10, GATE_ = 11, PORTAL_ = 12, HEAP = 13;
        int n = 0;
        const auto add = [&]( const int x, const int y, const uint8_t level, const uint8_t icon, const bool flag, const uint8_t owner ) {
            if ( n < most )
                to[n++] = { static_cast<int16_t>( x ), static_cast<int16_t>( y ), level, icon, owner, flag };
        };
        for ( uint32_t i = 0, next = 0; i < _map->things; ++i ) {
            const Thing & t = _map->thing[i];
            while ( next < _map->places && _map->place[next].thing < i )
                ++next;
            const int place = next < _map->places && _map->place[next].thing == i ? static_cast<int>( next ) : -1;
            const bool town = t.kind == A_TOWN || t.kind == ANY_TOWN;
            const Head * const h = t.kind < GONE && ( town || place >= 0 ) ? _view->headOf( t ) : nullptr;
            if ( !h )
                continue;
            int icon = town ? TOWN_ : -1;
            bool flag = town;
            const uint8_t what = place < 0 ? 0 : _state[place].kind;
            switch ( place < 0 || town ? IS_NOTHING : KIND[_map->place[place].kind].is ) {
            case IS_PILE:
            case IS_ANY_PILE:
                icon = what < MATERIALS ? HEAP + what : -1;
                break;
            case IS_MINE:
            case IS_OLD_MINE:
            case IS_VEIN:
                icon = what < MATERIALS ? HEAP + what : -1;
                flag = true;
                break;
            case IS_ARTIFACT:
            case IS_ANY_ARTIFACT:
            case IS_ANY_POTION:
                icon = RELICS;
                break;
            case IS_DWELLING:
            case IS_ANY_DWELLING:
                icon = DWELLS;
                flag = true;
                break;
            case IS_PORTAL:
            case IS_ONE_WAY:
            case IS_EXIT:
                icon = PORTAL_;
                break;
            case IS_TUNNEL:
                icon = GATE_;
                break;
            default:
                break;
            }
            if ( icon >= 0 && _fog.best( t, h->rows, h->columns ) != Fog::DARK )
                add( _map->x( t.row, t.column ) + ( h->columns - h->rows ) * 16, _map->y( t.row, t.column ) - _view->highOf( t ) + ( h->rows + h->columns ) * 8, t.level, static_cast<uint8_t>( icon ), flag, t.owner );
        }
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & a = _army[i]; a.there && !a.empty() && _fog.at( a.at.row, a.at.column, a.at.level ) == Fog::SEEN && !unseen( i, eye ) ) {
                int x, y;
                point( a.at, x, y );
                add( x, y, a.at.level, ARMIES_, true, a.owner );
            }
        std::sort( to, to + n, []( const Mark & a, const Mark & b ) { return a.y != b.y ? a.y < b.y : a.x < b.x; } );
        return n;
    }
}
