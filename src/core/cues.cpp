/*
 * pico-heroes3 - see cues.h. What sounds when is VCMI's way.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "cues.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "arts.h"
#include "scene.h"
#include "world.h"

namespace h3
{
    namespace
    {
#include "sounds.inc"
        constexpr const char * const ENDINGS[CREATURE_CUES] = { "ATTK", "DFND", "KILL", "MOVE", "SHOT", "WNCE", "EXT1", "EXT2" };
        /* by the map's terrains and by the towns' types */
        constexpr const char * const GROUND_TUNES[] = { "Dirt", "Sand", "Grass", "Snow", "Swamp", "Rough", "Underground", "Lava", "Water", "Underground" };
        constexpr const char * const TOWN_TUNES[] = { "CstleTown", "Rampart", "TowerTown", "InfernoTown", "necroTown", "Dungeon", "StrongHold", "FortressTown", "ElemTown" };
        constexpr int WET = 8, GROUNDS = 10, REACH = 3;
        constexpr int AROUND = 25;                                      /* %: they are behind everything else */
        constexpr uint8_t BY_DISTANCE[REACH + 1] = { 100, 90, 60, 30 }; /* % */
        constexpr uint32_t SETTLE_US = 700000;                          /* a tile of other ground on the way does not change the music */

        CueAt was = CUE_NOTHING;
        uint32_t intro;
        bool began, turned;
        uint32_t steps;
        char stepName[8];
        int ground = -1, nextGround = -1;
        uint64_t since, looked;
        int lookedAt = -1;

        const PlaceSound * place( const int id, const int sub )
        {
            for ( const PlaceSound & p : PLACE_SOUNDS )
                if ( p.what == id && ( p.kind == sub || p.kind < 0 ) ) /* the others come after those that are named */
                    return &p;
            return nullptr;
        }

        uint32_t chance( const uint32_t n )
        {
            static uint32_t seed = 7;
            seed = seed * 1664525 + 1013904223 + static_cast<uint32_t>( nowUs() );
            return ( seed >> 12 ) % n;
        }

        /* the hoofs of whoever walks where it is seen */
        void walk( const Hero * const h )
        {
            char name[sizeof stepName] = "";
            if ( h && h->walking && h->at < h->steps && h->path[h->at].x < map().size && h->path[h->at].y < map().size ) {
                const Tile &from = map().at( h->x, h->y, h->z ), &to = map().at( h->path[h->at].x, h->path[h->at].y, h->z );
                const int on = std::min<int>( to.terrain, GROUNDS - 1 );
                if ( !h->boat && ( h->fly || h->gives( FLYING ) ) )
                    strcpy( name, "HORSE10" );
                else
                    snprintf( name, sizeof name, "HORSE%d%d", on == WET || ( from.road && to.road ) ? 0 : 2, on );
            }
            if ( !strcmp( name, stepName ) )
                return;
            soundStop( steps );
            strcpy( stepName, name );
            steps = name[0] ? soundLoop( name ) : 0;
        }

        struct Heard
        {
            const char * name;
            int percent;
        };
        /* what stands around the tile */
        void listen( const int hx, const int hy, const int z )
        {
            Heard all[24];
            int n = 0;
            const auto add = [&]( const char * const name, const int far ) {
                if ( !name[0] || far > REACH )
                    return;
                const int percent = BY_DISTANCE[far] * AROUND / 100;
                for ( int i = 0; i < n; ++i )
                    if ( !strcasecmp( all[i].name, name ) ) {
                        all[i].percent = std::max( all[i].percent, percent );
                        return;
                    }
                if ( n < static_cast<int>( sizeof all / sizeof all[0] ) )
                    all[n++] = { name, percent };
            };
            const Map & m = map();
            for ( int i = 0; i < m.things; ++i ) {
                const Thing & t = m.thing[i];
                if ( t.z != z || t.x + REACH < hx || t.x - 7 - REACH > hx || t.y + REACH < hy || t.y - 5 - REACH > hy )
                    continue;
                const Kind & k = m.kind[t.kind];
                const char * const name = placeAround( k.id, k.sub );
                if ( !name[0] )
                    continue;
                int far = REACH + 1;
                for ( int r = 0; r < 6; ++r )
                    for ( int c = 0; c < 8; ++c )
                        if ( ( k.block[r] | k.visit[r] ) >> c & 1 )
                            far = std::min( far, std::max( std::abs( t.x - c - hx ), std::abs( t.y - r - hy ) ) );
                add( name, far );
            }
            const auto wet = [&]( const int x, const int y ) { return x >= 0 && y >= 0 && x < m.size && y < m.size && m.at( x, y, z ).terrain == WET; };
            int coast = REACH + 1;
            for ( int y = std::max( 0, hy - REACH ); y <= std::min( m.size - 1, hy + REACH ); ++y )
                for ( int x = std::max( 0, hx - REACH ); x <= std::min( m.size - 1, hx + REACH ); ++x ) {
                    const int far = std::max( std::abs( x - hx ), std::abs( y - hy ) );
                    if ( far >= coast || wet( x, y ) )
                        continue;
                    for ( int d = 0; d < 9; ++d )
                        if ( wet( x + d % 3 - 1, y + d / 3 - 1 ) ) {
                            coast = far;
                            break;
                        }
                }
            add( "LOOPOCEA", coast );
            /* the loudest */
            Around to[MOST_AROUND];
            int count = 0;
            for ( ; count < MOST_AROUND && count < n; ++count ) {
                int best = count;
                for ( int i = count + 1; i < n; ++i )
                    if ( all[i].percent > all[best].percent )
                        best = i;
                std::swap( all[count], all[best] );
                to[count] = { all[count].name, all[count].percent };
            }
            soundAround( to, count );
        }

        void onMap( const bool fresh )
        {
            const World & w = world();
            const uint64_t t = nowUs();
            if ( worldTurning() ) {
                if ( !turned || fresh ) {
                    char name[12];
                    snprintf( name, sizeof name, "AITheme%d", static_cast<int>( chance( 3 ) ) );
                    musicPlay( name, true, true );
                    soundAround( nullptr, 0 );
                }
                turned = true;
                walk( worldMover() );
                return;
            }
            if ( worldReplaying() )
                return walk( worldMover() );
            const Hero & h = w.hero();
            const bool there = worldPlays() && w.now < MOST_HEROES && h.z < map().levels && h.x < map().size && h.y < map().size;
            const int size = map().size, z = there ? h.z : viewZ();
            const int x = there ? h.x : std::clamp( ( viewX() + 297 ) / 32, 0, size - 1 ), y = there ? h.y : std::clamp( ( viewY() + 273 ) / 32, 0, size - 1 );
            const int here = std::min<int>( map().at( x, y, z ).terrain, GROUNDS - 1 );
            if ( here != nextGround ) {
                nextGround = here;
                since = t;
            }
            if ( fresh || turned || ( here != ground && ( !h.walking || t - since > SETTLE_US ) ) ) {
                ground = here;
                musicPlay( GROUND_TUNES[here], true, true );
            }
            const int at = ( z * size + y ) * size + x;
            if ( fresh || turned || at != lookedAt || t - looked > 1000000 ) {
                lookedAt = at;
                looked = t;
                listen( x, y, z );
            }
            turned = false;
            walk( there ? &h : nullptr );
        }
    }

    bool creatureSoundName( const int who, const CreatureSound what, char ( &to )[17] )
    {
        to[0] = 0;
        if ( who < 0 || who >= static_cast<int>( sizeof CREATURE_SOUNDS / sizeof CREATURE_SOUNDS[0] ) || !CREATURE_SOUNDS[who][0] )
            return false;
        if ( ( what == SOUND_START || what == SOUND_END ) && !memchr( RISES, who, sizeof RISES ) )
            return false;
        for ( const OddSound & o : ODD_SOUNDS )
            if ( o.creature == who && o.what == what ) {
                snprintf( to, sizeof to, "%s", o.name );
                return true;
            }
        snprintf( to, sizeof to, "%s%s", CREATURE_SOUNDS[who], ENDINGS[what] );
        return true;
    }

    uint32_t creatureSound( const int who, const CreatureSound what, const bool loop )
    {
        char name[17];
        return !creatureSoundName( who, what, name ) ? 0 : loop ? soundLoop( name ) : soundPlay( name );
    }

    const char * spellSoundName( const int spell )
    {
        return spell >= 0 && spell < static_cast<int>( sizeof SPELL_SOUNDS / sizeof SPELL_SOUNDS[0] ) ? SPELL_SOUNDS[spell] : "";
    }

    void spellSound( const int spell )
    {
        soundPlay( spellSoundName( spell ) );
    }

    const char * placeAround( const int id, const int sub )
    {
        const PlaceSound * const p = place( id, sub );
        return p ? p->around : "";
    }

    const char * placeVisit( const int id, const int sub )
    {
        const PlaceSound * const p = place( id, sub );
        return p ? p->visit : "";
    }

    void placeVisited( const int id, const int sub )
    {
        soundPlay( placeVisit( id, sub ) );
    }

    void placeGone( const int id, const int sub )
    {
        const PlaceSound * const p = place( id, sub );
        if ( p && p->gone == 1 )
            soundAny( "PICKUP", 1, 7 );
        else if ( p && p->gone == 2 )
            soundPlay( "KILLFADE" );
    }

    void buttonSound()
    {
        soundPlay( "BUTTON" );
    }

    void daySound( const int day )
    {
        soundPlay( day % 28 == 0 ? "NEWMONTH" : day % 7 == 0 ? "NEWWEEK" : "NEWDAY" );
    }

    void cuesStep( const CueAt at, const int town )
    {
        const bool fresh = at != was;
        was = at;
        if ( fresh ) {
            walk( nullptr );
            soundAround( nullptr, 0 );
        }
        switch ( at ) {
        case CUE_MAP:
            onMap( fresh );
            break;
        case CUE_TOWN:
            if ( town >= 0 && town < worldTowns() )
                musicPlay( TOWN_TUNES[std::min<int>( worldTown( town ).type, 8 )], true, true );
            break;
        case CUE_QUICK: /* its end sounds: cuesFought() */
            break;
        case CUE_BATTLE:
            if ( fresh ) {
                musicStop();
                intro = soundAny( "BATTLE", 0, 8 );
                began = false;
            }
            else if ( !began && !soundPlays( intro ) ) {
                began = true;
                char name[12];
                snprintf( name, sizeof name, "COMBAT0%d", 1 + static_cast<int>( chance( 4 ) ) );
                musicPlay( name );
            }
            break;
        default:
            break;
        }
    }

    void cuesFought( const char * const tune )
    {
        began = true;
        soundStop( intro );
        musicPlay( tune, false );
    }
}
