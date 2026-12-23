/*
 * pico-heroes3 - the game on the adventure map.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "world.h"

namespace h3
{
    namespace
    {
        const int DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
        constexpr uint32_t MS_A_TILE = 200;
        constexpr uint32_t FAR = 0xFFFFFFFF;

        /* the objects' classes of the map format */
        enum Id : uint8_t
        {
            ARTIFACT = 5,
            CAMPFIRE = 12,
            EVENT = 26,
            HERO = 34,
            MONOLITH = 45,
            MINE = 53,
            MONSTER = 54,
            ANY_ARTIFACT = 65,
            RELIC = 69,
            ANY_HERO = 70,
            ANY_MONSTER = 71,
            MONSTER_4 = 75,
            ANY_RESOURCE = 76,
            ANY_TOWN = 77,
            RESOURCE = 79,
            TOWN = 98,
            CHEST = 101,
            GATE = 103,
            MONSTER_5 = 162,
            MONSTER_7 = 164
        };

        enum Ground : uint8_t
        {
            BLOCKED = 1,
            VISIT = 2,   /* something to come to: a path ends here */
            BESIDE = 4,  /* ...and the hero stays on the tile before it */
            NO_TOP = 8,  /* not to be entered from above, nor left upwards */
            GUARDED = 16 /* a monster is near */
        };

        World w H3_COLD;
        Map * m;
        int difficulty = 1;
        bool plays;
        uint32_t seed;
        uint8_t * ground; /* a tile's Ground bits */
        uint32_t * reach; /* movement to come to a tile, days that end on the way included */
        uint8_t * cameBy; /* the direction of the step into it */
        uint64_t * heap;  /* reach << 32 | tile */
        constexpr int HEAP = 32768;
        int heapCount;
        struct Field /* what reach is counted for: from the hero, nearest first, as far as was asked yet */
        {
            bool good;
            uint8_t x, y, z;
            int points, most;
        } field;
        uint32_t changes; /* another number: what lies on the map, or the hero, is not as it was */

        struct Text
        {
            uint8_t * p;
            uint32_t n;
            void load( const Lod & lod, const char * name )
            {
                n = 0;
                p = lod.load( name, n );
            }
            void drop()
            {
                bigFree( p );
                p = nullptr;
                n = 0;
            }
            /* a cell of a line: cells end with tabs, lines with CR LF; a quoted cell may have line ends in it,
             * they become spaces */
            void cell( int line, int column, char * to, const uint32_t size ) const
            {
                uint32_t i = 0, k = 0;
                for ( bool quoted = false; i < n && ( line || column ); ++i ) {
                    if ( p[i] == '"' )
                        quoted = !quoted;
                    else if ( p[i] == '\n' && !quoted ) {
                        if ( !line )
                            break;
                        --line;
                    }
                    else if ( p[i] == '\t' && !quoted && !line )
                        --column;
                }
                const bool quoted = i < n && !line && !column && p[i] == '"';
                for ( i += quoted; i < n && k + 1 < size && !line && !column; ++i ) {
                    const uint8_t c = p[i];
                    if ( quoted && c == '"' && ( ++i >= n || p[i] != '"' ) )
                        break;
                    if ( !quoted && ( c == '\t' || c == '\r' || c == '\n' ) )
                        break;
                    if ( c == '\n' )
                        to[k++] = ' ';
                    else if ( c != '\r' )
                        to[k++] = static_cast<char>( c );
                }
                to[k] = 0;
            }
        };
        Text names, artifacts, resources, mines, common, special, dwellings;
        Creature * creature; /* CREATURES */
        uint16_t ( *cost )[BUILDINGS][RESOURCES]; /* by the town's type */
        Town * town;
        int towns, entered = -1;

        int random( const int n )
        {
            seed = seed * 1664525 + 1013904223;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        }

        __attribute__( ( format( printf, 1, 2 ) ) ) void tell( const char * fmt, ... )
        {
            va_list ap;
            va_start( ap, fmt );
            vsnprintf( w.message, sizeof w.message, fmt, ap );
            va_end( ap );
            w.messageMs = 5000;
        }

        inline int tileOf( const int x, const int y, const int z )
        {
            return ( z * m->size + y ) * m->size + x;
        }
        inline bool monster( const uint8_t id )
        {
            return id == MONSTER || ( id >= ANY_MONSTER && id <= MONSTER_4 ) || ( id >= MONSTER_5 && id <= MONSTER_7 );
        }

        /* the tile where a thing is entered; false: it cannot be */
        bool entrance( const Thing & t, int & x, int & y )
        {
            const Kind & k = m->kind[t.kind];
            for ( int r = 0; r < 6; ++r )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[r] >> c & 1 ) {
                        x = t.x - c;
                        y = t.y - r;
                        return x >= 0 && y >= 0;
                    }
            return false;
        }

        void makeGround()
        {
            const int area = m->size * m->size;
            field.good = false;
            for ( int i = 0; i < area * m->levels; ++i )
                ground[i] = m->tile[i].terrain >= 8 ? BLOCKED : 0; /* water and rock */
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const Kind & k = m->kind[t.kind];
                if ( t.z == NOWHERE || k.id == EVENT )
                    continue;
                for ( int r = 0; r < 6 && r <= t.y; ++r )
                    for ( int c = 0; c < 8 && c <= t.x; ++c ) {
                        if ( t.x - c >= m->size || t.y - r >= m->size )
                            continue;
                        uint8_t & g = ground[tileOf( t.x - c, t.y - r, t.z )];
                        if ( k.block[r] >> c & 1 )
                            g |= BLOCKED;
                        if ( k.visit[r] >> c & 1 )
                            g |= static_cast<uint8_t>( VISIT | ( k.type >= 2 && k.type <= 5 ? BESIDE : NO_TOP ) );
                    }
                int x, y;
                if ( monster( k.id ) && entrance( t, x, y ) )
                    for ( int d = 0; d < 8; ++d )
                        if ( x + DX[d] >= 0 && y + DY[d] >= 0 && x + DX[d] < m->size && y + DY[d] < m->size )
                            ground[tileOf( x + DX[d], y + DY[d], t.z )] |= GUARDED;
            }
            alive();
        }

        /* the thing one comes to at this tile: the last drawn is on top */
        int thingAt( const int x, const int y, const int z )
        {
            for ( int i = m->things - 1; i >= 0; --i ) {
                const Thing & t = m->thing[i];
                const int c = t.x - x, r = t.y - y;
                if ( t.z == z && c >= 0 && c < 8 && r >= 0 && r < 6 && m->kind[t.kind].visit[r] >> c & 1 && m->kind[t.kind].id != EVENT )
                    return i;
            }
            return -1;
        }

        void push( const uint32_t cost, const int tile )
        {
            if ( heapCount == HEAP )
                return;
            const uint64_t v = static_cast<uint64_t>( cost ) << 32 | static_cast<uint32_t>( tile );
            int i = heapCount++;
            while ( i && heap[( i - 1 ) / 2] > v ) {
                heap[i] = heap[( i - 1 ) / 2];
                i = ( i - 1 ) / 2;
            }
            heap[i] = v;
        }
        uint64_t pop()
        {
            const uint64_t top = heap[0], v = heap[--heapCount];
            int i = 0;
            for ( int k; ( k = 2 * i + 1 ) < heapCount; i = k ) {
                if ( k + 1 < heapCount && heap[k + 1] < heap[k] )
                    ++k;
                if ( heap[k] >= v )
                    break;
                heap[i] = heap[k];
            }
            heap[i] = v;
            return top;
        }

        /* a step's cost: the ground it starts on; a road counts when both tiles have one */
        int stepCost( const int from, const int to )
        {
            static const uint8_t terrain[10] = { 100, 150, 100, 150, 175, 125, 100, 100, 100, 100 };
            static const uint8_t road[4] = { 100, 75, 65, 50 };
            const Tile & a = m->tile[from];
            return a.road && m->tile[to].road ? road[a.road & 3] : terrain[a.terrain % 10];
        }

        /* the movement spent after this step; days that end before it are spent whole */
        uint32_t spend( const uint32_t before, const int straight, const bool diagonal )
        {
            const uint32_t most = static_cast<uint32_t>( w.hero.most ), left = most - before % most;
            const uint32_t cost = static_cast<uint32_t>( diagonal ? straight * 141421 / 100000 : straight );
            if ( cost <= left )
                return before + cost;
            if ( diagonal && static_cast<uint32_t>( straight ) <= left )
                return before + left;
            return ( before / most + 1 ) * most + cost;
        }

        /* may one go from a tile to its neighbour */
        bool open( const int from, const int to, const int dir )
        {
            const uint8_t g = ground[to];
            if ( ( g & ( BLOCKED | VISIT ) ) == BLOCKED )
                return false;
            const bool up = dir == 7 || dir <= 1, down = dir >= 3 && dir <= 5;
            return !( down && g & NO_TOP ) && !( up && ground[from] & NO_TOP );
        }

        void fieldBegin()
        {
            const Hero & h = w.hero;
            if ( field.good && field.x == h.x && field.y == h.y && field.z == h.z && field.points == h.points && field.most == h.most )
                return;
            field = { true, h.x, h.y, h.z, h.points, h.most };
            ++changes;
            memset( reach, 0xFF, m->size * m->size * sizeof( uint32_t ) );
            heapCount = 0;
            const int start = h.y * m->size + h.x;
            reach[start] = static_cast<uint32_t>( h.most - h.points );
            push( reach[start], start );
        }

        /* the tile's reach and the way to it are final, or it is out of reach (FAR) */
        bool settled( const int tile )
        {
            return !heapCount || ( reach[tile] != FAR && reach[tile] <= heap[0] >> 32 );
        }

        /* counts on until the tile is settled; false: not yet, after this many steps */
        bool fieldRun( const int target, int most )
        {
            const int level = field.z * m->size * m->size, start = field.y * m->size + field.x;
            for ( ; !settled( target ); --most ) {
                if ( most <= 0 )
                    return false;
                const uint64_t top = pop();
                const int at = static_cast<int>( top & 0xFFFFFFFF );
                if ( top >> 32 != reach[at] )
                    continue;
                if ( at != start && ground[level + at] & ( VISIT | GUARDED ) )
                    continue; /* one stops there */
                const int x = at % m->size, y = at / m->size;
                for ( int d = 0; d < 8; ++d ) {
                    const int nx = x + DX[d], ny = y + DY[d];
                    if ( nx < 0 || ny < 0 || nx >= m->size || ny >= m->size )
                        continue;
                    const int to = ny * m->size + nx;
                    if ( !open( level + at, level + to, d ) )
                        continue;
                    const uint32_t cost = spend( reach[at], stepCost( level + at, level + to ), d & 1 );
                    if ( cost < reach[to] ) {
                        reach[to] = cost;
                        cameBy[to] = static_cast<uint8_t>( d );
                        push( cost, to );
                    }
                }
            }
            return true;
        }

        inline int turnOf( const int tile )
        {
            return static_cast<int>( std::min<uint32_t>( ( reach[tile] - 1 ) / w.hero.most, 255 ) );
        }

        bool findPath( const int tx, const int ty )
        {
            Hero & h = w.hero;
            const int level = h.z * m->size * m->size;
            const int start = h.y * m->size + h.x, target = ty * m->size + tx;
            w.steps = w.at = 0;
            if ( start == target || ( ground[level + target] & ( BLOCKED | VISIT ) ) == BLOCKED )
                return false;
            fieldBegin();
            fieldRun( target, 1 << 30 );
            alive();
            if ( reach[target] == FAR )
                return false;
            int count = 0;
            for ( int at = target; at != start; at -= DY[cameBy[at]] * m->size + DX[cameBy[at]] )
                ++count;
            constexpr int MOST = sizeof w.path / sizeof w.path[0];
            w.steps = std::min( count, MOST ); /* a longer way: its beginning */
            for ( int at = target, i = count - 1; i >= 0; --i ) {
                const int d = cameBy[at];
                if ( i < MOST )
                    w.path[i] = { static_cast<uint8_t>( at % m->size ), static_cast<uint8_t>( at / m->size ), static_cast<uint8_t>( d ),
                                  static_cast<uint8_t>( turnOf( at ) ) };
                at -= DY[d] * m->size + DX[d];
            }
            return true;
        }

        void remove( const int i )
        {
            sceneThing( i );
            m->thing[i].z = NOWHERE;
            makeGround();
        }

        void scenePath()
        {
            for ( int i = w.at; i < w.steps; ++i )
                sceneTile( w.path[i].x, w.path[i].y );
        }

        void clearPath()
        {
            scenePath();
            w.steps = w.at = 0;
        }

        const char * nameOf( const Thing & t )
        {
            static char s[64];
            const Kind & k = m->kind[t.kind];
            s[0] = 0;
            if ( k.id == ARTIFACT )
                artifacts.cell( k.sub + 2, 0, s, sizeof s );
            else if ( k.id == RESOURCE )
                resources.cell( k.sub, 0, s, sizeof s );
            else if ( k.id == MINE )
                mines.cell( k.sub, 0, s, sizeof s );
            if ( !s[0] )
                names.cell( k.id, 0, s, sizeof s );
            return s;
        }

        void gain( const int what, const int n )
        {
            char s[24];
            resources.cell( what, 0, s, sizeof s );
            w.have[what] += n;
            tell( "+%d %s", n, s );
        }

        /* the other end of a gate: the nearest one of the other level; of a monolith: the next of its kind */
        void through( const int i )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            int best = -1, bestD = 1 << 30;
            for ( int n = 1; n < m->things; ++n ) {
                const int j = ( i + n ) % m->things;
                const Thing & o = m->thing[j];
                if ( o.z == NOWHERE || m->kind[o.kind].id != k.id || m->kind[o.kind].sub != k.sub )
                    continue;
                if ( k.id == MONOLITH ) {
                    best = j;
                    break;
                }
                const int d = ( o.x - t.x ) * ( o.x - t.x ) + ( o.y - t.y ) * ( o.y - t.y );
                if ( o.z != t.z && d < bestD ) {
                    bestD = d;
                    best = j;
                }
            }
            int x, y;
            if ( best >= 0 && entrance( m->thing[best], x, y ) ) {
                w.hero.x = static_cast<uint8_t>( x );
                w.hero.y = static_cast<uint8_t>( y );
                w.hero.z = m->thing[best].z;
            }
            else
                tell( "%s: it leads nowhere", nameOf( t ) );
        }

        /* a thing whose blocked part is here: the last drawn is on top */
        int bodyAt( const int x, const int y, const int z )
        {
            for ( int i = m->things - 1; i >= 0; --i ) {
                const Thing & t = m->thing[i];
                const int c = t.x - x, r = t.y - y;
                if ( t.z == z && c >= 0 && c < 8 && r >= 0 && r < 6 && m->kind[t.kind].block[r] >> c & 1 )
                    return i;
            }
            return -1;
        }

        int townOf( const int thing )
        {
            for ( int i = 0; i < towns; ++i )
                if ( town[i].thing == thing )
                    return i;
            return -1;
        }

        void noArmy( Force * a )
        {
            for ( int i = 0; i < ARMY; ++i )
                a[i] = { NOBODY, 0 };
        }

        /* out of a map: its random ones become the town's */
        void takeArmy( Force * to, const Force * from, const int type )
        {
            for ( int i = 0; i < ARMY; ++i ) {
                to[i] = from[i];
                if ( to[i].who != NOBODY && to[i].who >= ANY_CREATURE )
                    to[i].who = TOWNS[type].creature[( to[i].who - ANY_CREATURE ) / 2 % LEVELS][to[i].who & 1];
                if ( to[i].who >= CREATURES || !to[i].many )
                    to[i] = { NOBODY, 0 };
            }
        }

        /* by the slowest creature */
        int dayPoints()
        {
            static const uint16_t by[9] = { 1500, 1560, 1630, 1700, 1760, 1830, 1900, 1960, 2000 };
            int slowest = 11;
            for ( const Force & f : w.hero.army )
                if ( f.who < CREATURES )
                    slowest = std::min<int>( slowest, creature[f.who].speed );
            return by[std::max( slowest, 3 ) - 3];
        }

        /* the numbers of a line, from its first column on */
        const uint8_t * numbers( const uint8_t * p, const uint8_t * end, int * to, const int n )
        {
            for ( int i = 0; i < n; ++i ) {
                to[i] = 0;
                while ( p < end && *p != '\t' && *p != '\n' ) {
                    if ( *p >= '0' && *p <= '9' )
                        to[i] = to[i] * 10 + *p - '0';
                    ++p;
                }
                if ( p < end && *p == '\t' )
                    ++p;
            }
            return p;
        }

        bool readCreatures( const Lod & lod )
        {
            Text t = {};
            t.load( lod, "crtraits.txt" );
            creature = static_cast<Creature *>( bigAlloc( CREATURES * sizeof( Creature ) ) );
            if ( !t.p || !creature ) {
                t.drop();
                return false;
            }
            memset( creature, 0, CREATURES * sizeof( Creature ) );
            const uint8_t *p = t.p, *const end = t.p + t.n;
            const auto word = [&]( char * to, const size_t size ) {
                size_t k = 0;
                for ( ; p < end && *p != '\t' && *p != '\n'; ++p )
                    if ( k + 1 < size )
                        to[k++] = static_cast<char>( *p );
                to[k] = 0;
                if ( p < end && *p == '\t' )
                    ++p;
            };
            for ( int line = 0; p < end; ++line ) {
                /* the lines of each kind of creatures have three of titles between them */
                const int c = line < 2         ? -1
                              : line < 138     ? ( ( line - 2 ) % 17 < 14 ? ( line - 2 ) / 17 * 14 + ( line - 2 ) % 17 : -1 )
                              : line < 144     ? line - 138 + 112
                              : line < 147     ? -1
                              : line < 161     ? line - 147 + 118
                              : line < 164     ? -1
                              : line < 164 + 13 ? line - 164 + 132
                                               : -1;
                if ( c >= 0 && c < CREATURES ) {
                    Creature & to = creature[c];
                    int v[18];
                    word( to.name, sizeof to.name );
                    word( to.plural, sizeof to.plural );
                    p = numbers( p, end, v, 18 );
                    for ( int r = 0; r < RESOURCES; ++r )
                        to.cost[r] = static_cast<uint16_t>( v[r] );
                    uint16_t * const field[] = { &to.growth, &to.horde, &to.hp, &to.speed, &to.attack, &to.defense, &to.low, &to.high, &to.shots };
                    for ( int i = 0; i < 9; ++i )
                        *field[i] = static_cast<uint16_t>( v[9 + i] );
                }
                for ( bool quoted = false; p < end && ( *p != '\n' || quoted ); ++p )
                    if ( *p == '"' )
                        quoted = !quoted;
                ++p;
            }
            t.drop();
            alive();
            return true;
        }

        bool readCosts( const Lod & lod )
        {
            Text t = {};
            t.load( lod, "building.txt" );
            cost = static_cast<uint16_t( * )[BUILDINGS][RESOURCES]>( bigAlloc( TOWN_TYPES * sizeof *cost ) );
            if ( !t.p || !cost ) {
                t.drop();
                return false;
            }
            memset( cost, 0, TOWN_TYPES * sizeof *cost );
            const uint8_t *p = t.p, *const end = t.p + t.n;
            for ( int line = 0; p < end; ++line ) {
                int v[RESOURCES];
                p = numbers( p, end, v, RESOURCES );
                while ( p < end && *p != '\n' )
                    ++p;
                ++p;
                for ( int type = 0; type < TOWN_TYPES; ++type ) {
                    int id = -1;
                    if ( line >= 4 + 11 * type && line < 4 + 11 * type + 9 )
                        id = SPECIAL_1 + line - 4 - 11 * type;
                    else if ( line >= 104 && line <= 104 + BLACKSMITH )
                        id = line - 104;
                    else if ( line >= 125 + 16 * type && line < 125 + 16 * type + 14 )
                        id = DWELLING + line - 125 - 16 * type;
                    for ( int r = 0; r < RESOURCES && id >= 0; ++r )
                        cost[type][id][r] = static_cast<uint16_t>( v[r] );
                }
            }
            t.drop();
            alive();
            return true;
        }

        inline uint64_t bit( const int id )
        {
            return 1ULL << id;
        }

        /* what comes by itself with the others */
        void complete( Town & t )
        {
            for ( int i = 0; i < 3; ++i )
                if ( t.has & bit( TOWN_HALL + i ) && TOWNS[t.type].there & bit( HALL_EXTRA + i ) )
                    t.has |= bit( HALL_EXTRA + i );
            for ( int i = 0; i < 2; ++i ) {
                const int level = TOWNS[t.type].horde[i], id = i ? HORDE_2 : HORDE_1;
                if ( level < LEVELS && t.has & bit( id ) && t.has & bit( DWELLING_UP + level ) && TOWNS[t.type].there & bit( id + 1 ) )
                    t.has |= bit( id + 1 );
            }
        }

        /* the maps' list of what is built */
        uint64_t readBuilt( const uint8_t * bits, const TownFacts & f )
        {
            static const uint8_t plain[18] = { TOWN_HALL, CITY_HALL, CAPITOL, FORT, CITADEL, CASTLE, TAVERN, BLACKSMITH, MARKETPLACE,
                                               SILO, NOTHING, 0, 1, 2, 3, 4, SHIPYARD, GRAIL };
            const auto set = [bits]( const int n ) { return ( bits[n / 8] >> n % 8 & 1 ) != 0; };
            uint64_t has = 0;
            for ( int i = 0; i < 18; ++i )
                if ( set( i ) && plain[i] != NOTHING )
                    has |= bit( plain[i] );
            for ( int i = 0; i < 4; ++i )
                if ( f.special[i] && set( f.special[i] ) )
                    has |= bit( i ? SPECIAL_2 + i - 1 : SPECIAL_1 );
            for ( int l = 0; l < LEVELS; ++l ) {
                const int at = l < 5 ? 22 + 3 * l : 37 + 2 * ( l - 5 );
                if ( set( at ) || set( at + 1 ) )
                    has |= bit( DWELLING + l );
                if ( set( at + 1 ) )
                    has |= bit( DWELLING_UP + l );
                for ( int i = 0; i < 2 && l < 5; ++i )
                    if ( set( at + 2 ) && f.horde[i] == l )
                        has |= bit( i ? HORDE_2 : HORDE_1 );
            }
            /* a better one stands on what it replaced */
            for ( int id = BUILDINGS - 1; id >= 0; --id )
                for ( int k = id; has & bit( id ) && f.after[k] != NOTHING; k = f.after[k] )
                    has |= bit( f.after[k] );
            return has & f.there;
        }

        bool makeTowns( const Lod & lod )
        {
            int n = 0;
            for ( int i = 0; i < m->things; ++i )
                n += m->kind[m->thing[i].kind].id == TOWN;
            town = static_cast<Town *>( bigAlloc( ( n + 1 ) * sizeof( Town ) ) );
            if ( !town )
                return false;
            Text list = {};
            list.load( lod, "townname.txt" );
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const Kind & k = m->kind[t.kind];
                int x, y;
                if ( k.id != TOWN || t.z == NOWHERE || !entrance( t, x, y ) )
                    continue;
                Town & to = town[towns++];
                to = {};
                to.thing = static_cast<uint16_t>( i );
                to.type = static_cast<uint8_t>( k.sub % TOWN_TYPES );
                to.owner = t.owner;
                to.x = static_cast<uint8_t>( x );
                to.y = static_cast<uint8_t>( y );
                to.z = t.z;
                noArmy( to.guard );
                const TownFacts & f = TOWNS[to.type];
                const Extra * e = t.extra == NO_EXTRA ? nullptr : &m->extra[t.extra];
                if ( e && e->name[0] )
                    snprintf( to.name, sizeof to.name, "%s", e->name );
                else
                    for ( int tries = 0; tries < 30; ++tries ) {
                        list.cell( to.type * 16 + random( 16 ), 0, to.name, sizeof to.name );
                        bool taken = false;
                        for ( int j = 0; j < towns - 1; ++j )
                            taken = taken || !strcmp( town[j].name, to.name );
                        if ( !taken )
                            break;
                    }
                if ( e && e->custom )
                    to.has = readBuilt( e->bits, f );
                else
                    to.has = bit( TAVERN ) | bit( DWELLING ) | ( random( 2 ) ? bit( DWELLING + 1 ) : 0 ) | ( e && e->fort ? bit( FORT ) : 0 );
                to.has |= bit( VILLAGE_HALL );
                complete( to );
                if ( e && e->hasArmy )
                    takeArmy( to.guard, e->army, to.type );
                for ( int l = 0; l < LEVELS; ++l )
                    to.pool[l] = static_cast<uint16_t>( worldGrowth( to, l ) );
            }
            list.drop();
            alive();
            return true;
        }

        bool sameName( const char * a, const char * b )
        {
            for ( ;; ++a, ++b ) {
                while ( *a == ' ' )
                    ++a;
                while ( *b == ' ' )
                    ++b;
                if ( ( *a | 32 ) != ( *b | 32 ) )
                    return false;
                if ( !*a )
                    return true;
            }
        }

        /* the player's: its place and its class are known already */
        void makeHero( const Lod & lod, const Extra * e, const bool sure )
        {
            Hero & h = w.hero;
            if ( e && e->hero < 156 && ( e->hero < 144 || !sure ) ) {
                h.id = e->hero;
                if ( h.id < 144 )
                    h.type = static_cast<uint8_t>( h.id / 8 );
            }
            else
                h.id = static_cast<uint8_t>( h.type * 8 + random( 8 ) );
            Text list = {}, ranks = {};
            list.load( lod, "hotraits.txt" );
            ranks.load( lod, "hctraits.txt" );
            char s[32];
            if ( e && e->name[0] )
                snprintf( h.name, sizeof h.name, "%s", e->name );
            else
                list.cell( 2 + h.id, 0, h.name, sizeof h.name );
            ranks.cell( 2 + h.type, 0, h.rank, sizeof h.rank );
            for ( int i = 0; i < 4; ++i ) {
                ranks.cell( 2 + h.type, 2 + i, s, sizeof s );
                h.skill[i] = static_cast<uint8_t>( atoi( s ) );
            }
            h.mana = h.skill[3] * 10;
            noArmy( h.army );
            const int type = h.type / 2 % TOWN_TYPES;
            if ( e && e->hasArmy )
                takeArmy( h.army, e->army, type );
            else
                for ( int i = 0; i < 3; ++i ) {
                    list.cell( 2 + h.id, 2 + 3 * i, s, sizeof s );
                    const int high = atoi( s );
                    list.cell( 2 + h.id, 1 + 3 * i, s, sizeof s );
                    const int low = atoi( s );
                    list.cell( 2 + h.id, 3 + 3 * i, s, sizeof s );
                    if ( sameName( s, "Ballista" ) || sameName( s, "FirstAidTent" ) || sameName( s, "AmmoCart" ) || sameName( s, "Catapult" ) )
                        continue;
                    int who = TOWNS[type].creature[i][0];
                    for ( int c = 0; c < CREATURES; ++c )
                        if ( sameName( s, creature[c].name ) || sameName( s, creature[c].plural ) )
                            who = c;
                    h.army[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( std::max( 1, low + random( std::max( 1, high - low + 1 ) ) ) ) };
                }
            bool any = false;
            for ( const Force & f : h.army )
                any = any || f.many;
            if ( !any )
                h.army[0] = { TOWNS[type].creature[0][0], 10 };
            list.drop();
            ranks.drop();
        }

        void visit( const int x, const int y )
        {
            const int i = thingAt( x, y, w.hero.z );
            if ( i < 0 )
                return;
            Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            ++changes; /* an owner may */
            if ( monster( k.id ) ) {
                tell( "%s: there are no battles yet, they go away", nameOf( t ) );
                remove( i );
                return;
            }
            switch ( k.id ) {
            case RESOURCE: {
                const int what = std::min<int>( k.sub, GOLD );
                int n = t.amount;
                if ( !n )
                    n = what == GOLD ? 5 + random( 6 ) : what == WOOD || what == ORE ? 5 + random( 6 ) : 3 + random( 3 );
                gain( what, what == GOLD ? n * 100 : n );
                remove( i );
                break;
            }
            case CAMPFIRE: {
                const int n = 4 + random( 3 );
                w.have[GOLD] += n * 100;
                gain( random( GOLD ), n );
                remove( i );
                break;
            }
            case CHEST:
                gain( GOLD, 1000 + 500 * random( 3 ) );
                remove( i );
                break;
            case ARTIFACT:
                tell( "%s", nameOf( t ) );
                remove( i );
                break;
            case TOWN: {
                const int n = townOf( i );
                if ( n < 0 )
                    break;
                if ( town[n].owner != w.hero.owner ) {
                    sceneThing( i );
                    t.owner = town[n].owner = w.hero.owner;
                    noArmy( town[n].guard ); /* there are no battles yet */
                }
                entered = n;
                break;
            }
            case MINE:
                if ( t.owner != w.hero.owner ) {
                    sceneThing( i );
                    t.owner = w.hero.owner;
                }
                tell( "%s", nameOf( t ) );
                break;
            case GATE:
            case MONOLITH:
                through( i );
                break;
            default:
                tell( "%s: nothing happens yet", nameOf( t ) );
            }
        }

        /* a thing's kind out of the game's list of objects, by its class and subclass */
        struct Templates
        {
            Text list;
            bool find( const int id, const int sub, Kind & k ) const
            {
                const char * p = reinterpret_cast<const char *>( list.p );
                const char * const end = p + list.n;
                while ( p < end ) {
                    const char * stop = static_cast<const char *>( memchr( p, '\n', end - p ) );
                    if ( !stop )
                        stop = end;
                    char def[16], block[49], enter[49], where[10], editor[10], line[200];
                    const size_t n = std::min<size_t>( stop - p, sizeof line - 1 );
                    memcpy( line, p, n );
                    line[n] = 0;
                    p = stop + 1;
                    /* the class first: nearly all lines go by */
                    const char * numbers = line;
                    for ( int i = 0; i < 5 && numbers; ++i )
                        if ( ( numbers = strchr( numbers, ' ' ) ) )
                            ++numbers;
                    if ( !numbers || atoi( numbers ) != id )
                        continue;
                    int a, b, type, priority;
                    if ( sscanf( line, "%15s %48s %48s %9s %9s %d %d %d %d", def, block, enter, where, editor, &a, &b, &type, &priority ) != 9 || b != sub )
                        continue;
                    memset( &k, 0, sizeof k );
                    snprintf( k.def, sizeof k.def, "%.12s", def );
                    k.id = static_cast<uint8_t>( a );
                    k.sub = static_cast<uint8_t>( b );
                    k.type = static_cast<uint8_t>( type );
                    k.priority = static_cast<uint8_t>( priority );
                    for ( int i = 0; i < 48; ++i ) {
                        if ( block[i] == '0' )
                            k.block[i / 8] |= static_cast<uint8_t>( 1 << i % 8 );
                        if ( enter[i] == '1' )
                            k.visit[i / 8] |= static_cast<uint8_t>( 1 << i % 8 );
                    }
                    return true;
                }
                return false;
            }
        };

        /* a random class of the map: which one it is this time; false: not random, or not known */
        bool choose( const uint8_t id, int & real, int & sub )
        {
            if ( id == ANY_RESOURCE ) {
                real = RESOURCE;
                sub = random( RESOURCES );
                return true;
            }
            if ( id == ANY_TOWN ) {
                real = TOWN;
                sub = random( 8 );
                return true;
            }
            if ( monster( id ) && id != MONSTER ) {
                /* seven levels of two creatures in each of eight towns */
                const int level = id == ANY_MONSTER ? random( 7 ) : id <= MONSTER_4 ? id - ANY_MONSTER - 1 : id - MONSTER_5 + 4;
                real = MONSTER;
                sub = random( 8 ) * 14 + level * 2 + random( 2 );
                return true;
            }
            if ( id >= ANY_ARTIFACT && id <= RELIC ) {
                static const char letters[] = "TNJR";
                real = ARTIFACT;
                for ( int i = 0; i < 300; ++i ) {
                    sub = 7 + random( 120 );
                    char s[4];
                    artifacts.cell( sub + 2, 21, s, sizeof s );
                    if ( id == ANY_ARTIFACT ? s[0] && strchr( letters, s[0] ) : s[0] == letters[id - ANY_ARTIFACT - 1] )
                        return true;
                }
            }
            return false;
        }
    }

    const World & world()
    {
        return w;
    }

    bool worldPlays()
    {
        return plays;
    }

    void worldDrop()
    {
        bigFree( ground );
        bigFree( reach );
        bigFree( cameBy );
        bigFree( heap );
        ground = cameBy = nullptr;
        reach = nullptr;
        heap = nullptr;
        names.drop();
        artifacts.drop();
        resources.drop();
        mines.drop();
        common.drop();
        special.drop();
        dwellings.drop();
        bigFree( creature );
        bigFree( cost );
        bigFree( town );
        creature = nullptr;
        cost = nullptr;
        town = nullptr;
        towns = 0;
        entered = -1;
        plays = false;
        m = nullptr;
        memset( &w, 0, sizeof w );
    }

    void worldDifficulty( const int level )
    {
        difficulty = std::max( 0, std::min( level, 4 ) );
    }

    bool worldStart( Map & map, const Lod & lod, const uint32_t from )
    {
        worldDrop();
        m = &map;
        seed = from;
        names.load( lod, "objnames.txt" );
        artifacts.load( lod, "artraits.txt" );
        resources.load( lod, "restypes.txt" );
        mines.load( lod, "minename.txt" );
        common.load( lod, "bldgneut.txt" );
        special.load( lod, "bldgspec.txt" );
        dwellings.load( lod, "dwelling.txt" );

        Templates all = {};
        all.list.load( lod, "objects.txt" );
        for ( int i = 0; i < map.things; ++i ) {
            Thing & t = map.thing[i];
            const uint8_t priority = map.kind[t.kind].priority;
            int id = 0, sub = 0;
            Kind k;
            if ( !choose( map.kind[t.kind].id, id, sub ) )
                continue;
            int known = -1;
            for ( int n = map.kinds - 1; n >= 0 && known < 0; --n )
                if ( map.kind[n].id == id && map.kind[n].sub == sub )
                    known = n;
            if ( known < 0 && all.find( id, sub, k ) ) {
                k.priority = priority; /* the things are in order already */
                known = map.addKind( k );
            }
            if ( known >= 0 )
                t.kind = static_cast<uint16_t>( known );
            if ( !( i & 63 ) )
                alive();
        }
        all.list.drop();

        const int area = map.size * map.size;
        ground = static_cast<uint8_t *>( bigAlloc( area * map.levels ) );
        reach = static_cast<uint32_t *>( bigAlloc( area * sizeof( uint32_t ) ) );
        cameBy = static_cast<uint8_t *>( bigAlloc( area ) );
        heap = static_cast<uint64_t *>( bigAlloc( HEAP * sizeof( uint64_t ) ) );
        if ( !ground || !reach || !cameBy || !heap || !readCreatures( lod ) || !readCosts( lod ) || !makeTowns( lod ) ) {
            lastError = "no memory for the game";
            worldDrop();
            return false;
        }

        /* the first player a person may have: a hero of the map, or one at the gate of a town */
        Hero & h = w.hero;
        for ( int p = 0; p < 8 && !plays; ++p )
            for ( int pass = 0; pass < 2 && !plays && map.humans >> p & 1; ++pass )
                for ( int i = 0; i < map.things && !plays; ++i ) {
                    Thing & t = map.thing[i];
                    const Kind & k = map.kind[t.kind];
                    int x, y;
                    if ( t.owner != p || !( pass ? k.id == TOWN : k.id == HERO || k.id == ANY_HERO ) || !entrance( t, x, y ) )
                        continue;
                    h.x = static_cast<uint8_t>( x );
                    h.y = static_cast<uint8_t>( y );
                    h.z = t.z;
                    h.owner = static_cast<uint8_t>( p );
                    h.type = static_cast<uint8_t>( k.id == HERO && k.sub < 18 ? k.sub : k.id == TOWN && k.sub < 9 ? k.sub * 2 + random( 2 ) : random( 16 ) );
                    h.dir = pass ? 4 : 2;
                    makeHero( lod, t.extra == NO_EXTRA || pass ? nullptr : &map.extra[t.extra], k.id == HERO || pass );
                    if ( !pass )
                        t.z = NOWHERE; /* it is the player's own now, not the map's */
                    plays = true;
                }
        h.most = h.points = dayPoints();
        static const int start[5][RESOURCES] = {
            { 30, 15, 30, 15, 15, 15, 30000 }, { 20, 10, 20, 10, 10, 10, 20000 }, { 15, 7, 15, 7, 7, 7, 15000 }, { 10, 4, 10, 4, 4, 4, 10000 }, {} };
        memcpy( w.have, start[difficulty], sizeof w.have );
        makeGround();
        return plays;
    }

    void worldClick( const int x, const int y )
    {
        if ( !plays || x < 0 || y < 0 || x >= m->size || y >= m->size )
            return;
        if ( w.hero.walking ) {
            worldStop();
            return;
        }
        const int z = w.hero.z, i = thingAt( x, y, z ), body = i < 0 ? bodyAt( x, y, z ) : -1;
        if ( body >= 0 && m->kind[m->thing[body].kind].id == TOWN ) { /* its walls: one's own is looked into, to another one goes */
            const int n = townOf( body );
            if ( n >= 0 && town[n].owner == w.hero.owner )
                entered = n;
            else if ( n >= 0 )
                worldClick( town[n].x, town[n].y );
            return;
        }
        if ( x == w.hero.x && y == w.hero.y && i >= 0 && m->kind[m->thing[i].kind].id == TOWN ) {
            entered = townOf( i );
            return;
        }
        w.hero.sleeps = false;
        if ( w.steps > w.at && w.path[w.steps - 1].x == x && w.path[w.steps - 1].y == y ) {
            worldGo();
            return;
        }
        clearPath();
        findPath( x, y );
        scenePath();
    }

    Aim worldLook( const int x, const int y, const int z, int & turn )
    {
        static struct
        {
            uint32_t changes;
            int x, y, target;
            Aim look;
        } last = { 0, -1, 0, -1, AIM_NOTHING };
        turn = 0;
        if ( !plays || w.hero.walking || z != w.hero.z || x < 0 || y < 0 || x >= m->size || y >= m->size )
            return AIM_NOTHING;
        fieldBegin();
        if ( last.changes != changes || last.x != x || last.y != y ) { /* as worldClick() */
            last = { changes, x, y, -1, AIM_NOTHING }; /* target -1: no way to look for */
            int i = thingAt( x, y, z ), tx = x, ty = y;
            const int body = i < 0 ? bodyAt( x, y, z ) : -1;
            if ( body >= 0 && m->kind[m->thing[body].kind].id == TOWN && townOf( body ) >= 0 ) {
                const Town & t = town[townOf( body )];
                if ( t.owner == w.hero.owner )
                    return last.look = AIM_TOWN;
                i = body;
                tx = t.x;
                ty = t.y;
            }
            const uint8_t id = i < 0 ? 0 : m->kind[m->thing[i].kind].id;
            const int n = i < 0 ? -1 : townOf( i );
            if ( tx == w.hero.x && ty == w.hero.y )
                return last.look = n >= 0 ? AIM_TOWN : AIM_HERO;
            const uint8_t g = ground[tileOf( tx, ty, z )];
            if ( ( g & ( BLOCKED | VISIT ) ) == BLOCKED )
                return AIM_NOTHING;
            bool fight = ( i >= 0 && monster( id ) ) || g & GUARDED;
            if ( n >= 0 && town[n].owner != w.hero.owner )
                for ( const Force & f : town[n].guard )
                    fight |= f.who != NOBODY;
            last.look = fight ? AIM_ATTACK : g & VISIT ? AIM_VISIT : AIM_MOVE;
            last.target = ty * m->size + tx;
        }
        if ( last.target < 0 )
            return last.look;
        if ( !fieldRun( last.target, 200 ) )
            return AIM_LATER;
        if ( reach[last.target] == FAR )
            return AIM_NOTHING;
        turn = turnOf( last.target );
        return last.look;
    }

    void worldGo()
    {
        if ( plays && !w.hero.walking && w.at < w.steps ) {
            w.hero.walking = true;
            w.hero.done = 0;
        }
    }

    void worldStop()
    {
        if ( w.hero.walking && w.at < w.steps ) { /* at the end of this step */
            scenePath();
            w.steps = w.at + 1;
        }
    }

    void worldEndTurn()
    {
        if ( !plays || w.hero.walking )
            return;
        ++w.day;
        w.hero.most = dayPoints();
        w.hero.points = w.hero.most;
        w.hero.mana = std::max( w.hero.mana, std::min( w.hero.mana + 1, w.hero.skill[3] * 10 ) );
        int sum[RESOURCES];
        worldIncome( sum );
        for ( int r = 0; r < RESOURCES; ++r )
            w.have[r] += sum[r];
        for ( int i = 0; i < towns; ++i ) {
            Town & t = town[i];
            t.built = false;
            for ( int l = 0; l < LEVELS && w.day % 7 == 0; ++l )
                t.pool[l] = static_cast<uint16_t>( std::min( t.pool[l] + worldGrowth( t, l ), 9999 ) );
        }
        tell( w.day % 7 ? "Day %d" : "Day %d: a new week, creatures wait in the dwellings", w.day + 1 );
        if ( w.at < w.steps ) { /* the same way, its days counted anew */
            const Step last = w.path[w.steps - 1];
            clearPath();
            findPath( last.x, last.y );
            scenePath();
        }
    }

    void worldStep( const uint32_t ms )
    {
        w.messageMs = w.messageMs > ms ? w.messageMs - ms : 0;
        if ( !plays || !w.hero.walking )
            return;
        Hero & h = w.hero;
        static uint32_t part;
        if ( !h.done ) { /* a step begins: is there movement for it */
            const Step & s = w.path[w.at];
            const int from = tileOf( h.x, h.y, h.z ), to = tileOf( s.x, s.y, h.z );
            const int straight = stepCost( from, to ), cost = s.dir & 1 ? straight * 141421 / 100000 : straight;
            if ( straight > h.points || ( !( s.dir & 1 ) && cost > h.points ) ) {
                h.walking = false;
                tell( "No movement left today" );
                return;
            }
            h.points = std::max( 0, h.points - cost );
            h.dir = s.dir;
            part = 0;
            if ( ground[to] & BESIDE ) {
                h.walking = false;
                const int x = s.x, y = s.y;
                clearPath();
                visit( x, y );
                return;
            }
        }
        part += ms;
        h.done = static_cast<uint16_t>( std::min<uint32_t>( 32, std::max<uint32_t>( 1, part * 32 / MS_A_TILE ) ) );
        if ( h.done < 32 )
            return;
        const Step s = w.path[w.at++];
        sceneTile( s.x, s.y );
        h.x = s.x;
        h.y = s.y;
        h.done = 0;
        if ( w.at < w.steps )
            return; /* the next step takes over */
        h.walking = false;
        clearPath();
        const uint8_t g = ground[tileOf( h.x, h.y, h.z )];
        if ( g & VISIT )
            visit( h.x, h.y );
        if ( g & GUARDED )
            for ( int d = 0; d < 8; ++d ) {
                const int i = thingAt( h.x + DX[d], h.y + DY[d], h.z );
                if ( i >= 0 && monster( m->kind[m->thing[i].kind].id ) ) {
                    visit( h.x + DX[d], h.y + DY[d] );
                    break;
                }
            }
    }

    void worldName( const int x, const int y, const int z, char * to, const uint32_t size )
    {
        const int i = m && x >= 0 && y >= 0 && x < m->size && y < m->size && z < m->levels ? thingAt( x, y, z ) : -1;
        const int n = i < 0 ? -1 : townOf( i );
        snprintf( to, size, "%s", n >= 0 ? town[n].name : i < 0 ? "" : nameOf( m->thing[i] ) );
    }

    /* ---- towns ---- */

    int worldTowns()
    {
        return towns;
    }

    const Town & worldTown( const int i )
    {
        return town[i];
    }

    int worldEntered()
    {
        const int i = entered;
        entered = -1;
        return i;
    }

    void worldEnter( const int i )
    {
        entered = i;
    }

    bool worldVisiting( const Town & t )
    {
        return plays && w.hero.x == t.x && w.hero.y == t.y && w.hero.z == t.z && w.hero.owner == t.owner;
    }

    uint64_t worldMissing( const Town & t, const int id )
    {
        const TownFacts & f = TOWNS[t.type];
        return ( f.needs[id] | ( f.after[id] != NOTHING ? bit( f.after[id] ) : 0 ) ) & ~t.has;
    }

    const uint16_t * worldCost( const Town & t, const int id )
    {
        return cost[t.type][id];
    }

    BuildState worldBuildState( const Town & t, const int id )
    {
        if ( t.has & bit( id ) )
            return BUILT;
        if ( !( TOWNS[t.type].there & bit( id ) ) || id == GRAIL || id == SHIP )
            return NEVER;
        if ( id == CAPITOL ) /* one a player */
            for ( int i = 0; i < towns; ++i )
                if ( town[i].owner == t.owner && town[i].has & bit( CAPITOL ) )
                    return NEVER;
        if ( id == SHIPYARD ) {
            bool water = false;
            for ( int x = t.x - 2; x <= t.x + 2 && !water; ++x )
                for ( int y = t.y + 1; y <= t.y + 2 && !water; ++y )
                    water = x >= 0 && x < m->size && y < m->size && m->at( x, y, t.z ).terrain == 8;
            if ( !water )
                return NEVER;
        }
        if ( worldMissing( t, id ) )
            return NEEDS;
        if ( t.built )
            return TODAY;
        for ( int r = 0; r < RESOURCES; ++r )
            if ( w.have[r] < cost[t.type][id][r] )
                return POOR;
        return CAN;
    }

    void worldBuilding( const Town & t, const int id, char * name, const uint32_t size, char * about, const uint32_t aboutSize )
    {
        const Text * list = &common;
        int line = id;
        if ( id >= DWELLING ) {
            list = &dwellings;
            line = 14 * t.type + id - DWELLING;
        }
        else if ( id == SILO || ( id >= SPECIAL_1 && id <= GRAIL ) ) {
            list = &special;
            line = 11 * t.type + ( id == SILO ? 10 : id == GRAIL ? 9 : id - SPECIAL_1 );
        }
        else if ( id >= HALL_EXTRA )
            line = TOWN_HALL + id - HALL_EXTRA;
        list->cell( line, 0, name, size );
        if ( !about )
            return;
        if ( id == BLACKSMITH ) { /* "...provides your armies with %s." */
            static const char * const with[TOWN_TYPES] = { "Ballistas", "First Aid Tents", "Ammo Carts", "Ammo Carts", "First Aid Tents",
                                                           "Ballistas", "Ammo Carts", "First Aid Tents", "Ballistas" };
            snprintf( about, aboutSize, "The Blacksmith provides your armies with %s.", with[t.type] );
        }
        else
            list->cell( line, 1, about, aboutSize );
    }

    bool worldBuild( const int i, const int id )
    {
        Town & t = town[i];
        if ( worldBuildState( t, id ) != CAN )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w.have[r] -= cost[t.type][id][r];
        int before[LEVELS];
        for ( int l = 0; l < LEVELS; ++l )
            before[l] = worldGrowth( t, l );
        t.has |= bit( id );
        complete( t );
        t.built = true;
        if ( id >= DWELLING && id < DWELLING_UP ) /* the first ones come at once; for the rest one waits a week */
            t.pool[id - DWELLING] = static_cast<uint16_t>( t.pool[id - DWELLING] + worldGrowth( t, id - DWELLING ) - before[id - DWELLING] );
        return true;
    }

    const Creature & worldCreature( const int who )
    {
        return creature[who];
    }

    int worldGrowth( const Town & t, const int level )
    {
        if ( !( t.has & bit( DWELLING + level ) ) )
            return 0;
        const TownFacts & f = TOWNS[t.type];
        const Creature & c = creature[f.creature[level][0]];
        int n = c.growth;
        n += t.has & bit( CASTLE ) ? n : t.has & bit( CITADEL ) ? n / 2 : 0;
        for ( int i = 0; i < 2; ++i )
            if ( f.horde[i] == level && t.has & bit( i ? HORDE_2 : HORDE_1 ) )
                n += c.horde;
        return n;
    }

    /* a cell for this creature: where it is already, or an empty one */
    static Force * roomFor( Force * a, const int who )
    {
        for ( int i = 0; i < ARMY; ++i )
            if ( a[i].who == who )
                return &a[i];
        for ( int i = 0; i < ARMY; ++i )
            if ( a[i].who == NOBODY )
                return &a[i];
        return nullptr;
    }

    bool worldRecruit( const int i, const int level, const int who, const int many )
    {
        Town & t = town[i];
        const Creature & c = creature[who];
        if ( many <= 0 || many > t.pool[level] )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            if ( w.have[r] < c.cost[r] * many )
                return false;
        Force * to = roomFor( t.guard, who );
        if ( !to && worldVisiting( t ) )
            to = roomFor( w.hero.army, who );
        if ( !to )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w.have[r] -= c.cost[r] * many;
        t.pool[level] = static_cast<uint16_t>( t.pool[level] - many );
        *to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( ( to->who == NOBODY ? 0 : to->many ) + many ) };
        return true;
    }

    bool worldMove( const int i, const int from, const int to, const bool half )
    {
        Town & t = town[i];
        if ( from == to || ( ( from >= ARMY || to >= ARMY ) && !worldVisiting( t ) ) )
            return false;
        Force & a = from < ARMY ? t.guard[from] : w.hero.army[from - ARMY];
        Force & b = to < ARMY ? t.guard[to] : w.hero.army[to - ARMY];
        if ( a.who == NOBODY )
            return false;
        if ( half ) {
            if ( b.who != NOBODY || a.many < 2 )
                return false;
            b = { a.who, static_cast<uint16_t>( a.many / 2 ) };
            a.many = static_cast<uint16_t>( a.many - b.many );
            return true;
        }
        if ( a.who != b.who ) {
            int left = 0;
            for ( const Force & f : w.hero.army )
                left += f.who != NOBODY;
            if ( from >= ARMY && to < ARMY && b.who == NOBODY && left < 2 )
                return false; /* a hero is never without an army */
            std::swap( a, b );
            return true;
        }
        if ( from >= ARMY && to < ARMY ) {
            int left = 0;
            for ( const Force & f : w.hero.army )
                left += f.who != NOBODY;
            if ( left < 2 )
                return false;
        }
        b.many = static_cast<uint16_t>( std::min( a.many + b.many, 65535 ) );
        a = { NOBODY, 0 };
        return true;
    }

    int worldTownIncome( const Town & t )
    {
        return ( t.has & bit( CAPITOL ) ? 4000 : t.has & bit( CITY_HALL ) ? 2000 : t.has & bit( TOWN_HALL ) ? 1000 : 500 )
               + ( t.has & bit( GRAIL ) ? 5000 : 0 );
    }

    void worldIncome( int sum[RESOURCES] )
    {
        static const uint8_t bring[RESOURCES] = { 2, 1, 2, 1, 1, 1, 10 };
        memset( sum, 0, RESOURCES * sizeof( int ) );
        for ( int i = 0; i < m->things; ++i ) {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            if ( t.owner == w.hero.owner && t.z != NOWHERE && k.id == MINE && k.sub < RESOURCES )
                sum[k.sub] += k.sub == GOLD ? 1000 : bring[k.sub];
        }
        for ( int i = 0; i < towns; ++i ) {
            const Town & t = town[i];
            if ( t.owner != w.hero.owner )
                continue;
            sum[GOLD] += worldTownIncome( t );
            if ( t.has & bit( SILO ) ) {
                const int what = TOWNS[t.type].primary;
                ++sum[what ? what : static_cast<int>( WOOD )];
                sum[ORE] += !what;
            }
        }
    }

    void worldSleep( const bool yes )
    {
        w.hero.sleeps = yes;
    }

    const char * worldAbout()
    {
        return m && m->about ? m->about : "";
    }

    const char * worldMapName()
    {
        return m ? m->name : "";
    }
}
