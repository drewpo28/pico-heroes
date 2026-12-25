/*
 * pico-heroes - see maker.h. A template is a graph of zones; they are laid out as soft discs, get their tiles, a rim that nobody
 * passes but where they are joined, towns, mines, a net of free ways, treasures with guards, roads, and what is left gets obstacles.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "maker.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ground.h"
#include "towns.h"
#include "words.h"
#include "world.h"

namespace h3
{
    namespace
    {
        constexpr int ZONES = 64, LINKS = 96, FORMS = 1400, OBJECTS = 12000, SITES = 2 * 50 * 50;
        constexpr uint8_t SEA = 250, NO_ZONE = 255;
        enum Class : uint8_t
        {
            ART = 5,
            BOX = 6,
            GUARD = 9, /* at a border */
            TENT = 10,
            CAMPFIRE = 12,
            HOME = 17,
            FLOATS = 29,
            MONOLITH = 45,
            MINE = 53,
            BEAST = 54,
            OBELISK = 57,
            PRISON = 62,
            ANY_TREASURE = 66,
            ANY_RELIC = 69,
            ANY_GOODS = 76,
            GOODS = 79,
            SCHOLAR = 81,
            SEA_CHEST = 82,
            SEER = 83,
            SURVIVOR = 86,
            DOCK = 87,
            SHRINE = 88, /* ..90 */
            SCROLL = 93,
            TOWN = 98,
            CHEST = 101,
            GATE = 103,
            WITCH = 113,
            OBSTACLES = 116
        };
        enum Tier : uint8_t /* of a tile */
        {
            SOFT, /* anything may come here */
            HARD, /* must not be passed */
            FREE, /* the net of ways */
            FULL, /* a thing's */
            ITEM, /* where a thing is visited */
            WALL  /* an obstacle or rock */
        };
        struct Form /* of objects.txt */
        {
            char def[13];
            uint8_t block[6], visit[6]; /* as in Kind */
            uint16_t soils, homes;      /* bits: where it may be, where it looks at home */
            uint8_t id, sub, type, priority, area, depth; /* area: tiles it blocks; depth: its rows */
            int8_t vx; /* its visited tile: so many left of its place; -1: none */
            int8_t vy; /* and up */
            uint16_t kind; /* 1 + its number in the map's file */
        };
        struct Zone
        {
            uint8_t id, owner; /* owner: the template's 1..8; then a player's colour, 255 */
            bool human, computer;
            uint8_t size;
            uint8_t towns[2][4]; /* his own and nobody's: towns, castles at least; their density */
            bool alike;
            uint16_t types;
            uint8_t mines[7], moreMines[7];
            bool soilOfTown;
            uint8_t soils;
            uint8_t strength; /* 0 none, 1 weak.. 3 strong */
            bool beastsOfTown;
            uint16_t beasts;  /* bit 0: nobody's, then the towns' */
            struct
            {
                uint16_t low, high, many;
            } loot[3];
            /* and here */
            uint8_t level, town, soil;
            float x, y, r, push;
            int area;
            uint16_t heart; /* a tile of its net */
            uint8_t shore;  /* bits: the seas it has a dock and landings at */
        };
        struct Link
        {
            uint8_t a, b;
            uint16_t value;
            bool wide, border, done;
        };
        struct Plan
        {
            char name[32];
            int zones, links;
            Zone zone[ZONES];
            Link link[LINKS];
        };
        struct Object
        {
            uint16_t form;
            uint8_t x, y, z, owner;
            uint8_t what;  /* of a box or a seer's hut: what he gives */
            uint8_t more;
            uint16_t who;
            int many;
        };
        enum Gives : uint8_t
        {
            GIVES_EXPERIENCE,
            GIVES_GOLD,
            GIVES_ARMY,
            GIVES_LEVEL,  /* spells of a level */
            GIVES_SCHOOL, /* and of a school */
            GIVES_ALL
        };
        struct Loot
        {
            uint8_t id, sub, what, zone; /* zone: how many more in this one */
            uint16_t often, who;
            int value, many;
            int8_t limit; /* its place in left[], -1 */
        };
        struct Spoil
        {
            uint8_t id, sub;
            uint16_t value, often;
            uint8_t zone, map;
        };
        constexpr Spoil SPOILS[] = {
#include "spoils.inc"
        };
        constexpr int SPOILS_ = sizeof SPOILS / sizeof SPOILS[0], LOOTS = SPOILS_ + 160;

        struct Work
        {
            int size, levels, area, all;
            uint32_t seed;
            Wish wish;
            Plan plan, other;
            Form form[FORMS];
            int forms;
            Figures figures;
            /* of each tile */
            uint8_t *own, *kept, *tier, *near, *danger, *from;
            uint16_t *seen, *cost, *order;
            Tile * tile;
            uint16_t round;
            struct
            {
                uint16_t x, y; /* in quarters of a tile */
                uint8_t zone;
            } site[2][50 * 50];
            int zoneAt[ZONES + 2]; /* in order[] */
            Object * object;
            int objects, kinds, guards;
            Loot loot[LOOTS];
            int loots, boxes;
            uint8_t left[SPOILS_];
            uint8_t prison[20]; /* bits: the heroes that sit in one */
            uint8_t wanted[18]; /* and the artifacts that seers want */
            struct
            {
                uint16_t art;
                uint8_t zone;
            } asked[24];
            int askeds;
            int seas, open, turn; /* turn: which try it is */
            uint16_t node[ZONES][24]; /* where roads go */
            uint8_t nodes[ZONES];
            uint16_t * queue[2]; /* of the search */
            const char * wrong;
        };
        Work * w;

        /* ---- chance ---- */
        uint32_t next()
        {
            w->seed ^= w->seed << 13;
            w->seed ^= w->seed >> 17;
            w->seed ^= w->seed << 5;
            return w->seed;
        }
        int roll( const int n ) /* 0..n - 1 */
        {
            return n > 1 ? static_cast<int>( static_cast<uint64_t>( next() ) * static_cast<uint32_t>( n ) >> 32 ) : 0;
        }
        int between( const int a, const int b )
        {
            return a + roll( b - a + 1 );
        }
        float part()
        {
            return static_cast<float>( next() >> 8 ) / 16777216.f;
        }
        int oneOf( const uint32_t bits ) /* the number of one of them, -1 */
        {
            int k = bits ? roll( __builtin_popcount( bits ) ) : -1;
            for ( int i = 0; i < 32 && k >= 0; ++i )
                if ( bits >> i & 1 && !k-- )
                    return i;
            return -1;
        }

        template <class T, class F>
        void inOrder( T * const from, T * const to, const F less ) /* equal ones stay as they are; std::stable_sort() wants memory of the small heap */
        {
            for ( T * i = from; i < to; ++i ) {
                const T one = *i;
                T * k = i;
                for ( ; k > from && less( one, k[-1] ); --k )
                    *k = k[-1];
                *k = one;
            }
        }

        /* ---- the files ---- */
        struct Table /* cells end with tabs, a quoted one may have line ends in it */
        {
            const char *p, *end;
            bool row( char ( *const cell )[24], const int cells )
            {
                if ( p >= end )
                    return false;
                for ( int i = 0; i < cells; ++i )
                    cell[i][0] = 0;
                int i = 0, k = 0;
                for ( Quotes q( p, end - p ); p < end; ++p ) {
                    const bool quoted = q.in( *p );
                    if ( *p == '"' )
                        continue;
                    if ( *p == '\n' && !quoted )
                        break;
                    else if ( *p == '\t' && !quoted ) {
                        ++i;
                        k = 0;
                    }
                    else if ( *p != '\r' && i < cells && k < 23 ) {
                        const char c = *p == '\n' ? ' ' : *p;
                        if ( c != ' ' || ( k && cell[i][k - 1] != ' ' ) ) {
                            cell[i][k++] = c;
                            cell[i][k] = 0;
                        }
                    }
                }
                ++p;
                return true;
            }
        };

        bool readForms( const Lod & lod )
        {
            uint32_t n = 0;
            char * const text = reinterpret_cast<char *>( lod.load( "objects.txt", n ) );
            w->forms = 0;
            const char *p = text, *const end = text + n;
            const auto word = [&]( char * const to, const int size ) {
                int k = 0;
                while ( p < end && *p == ' ' )
                    ++p;
                for ( ; p < end && *p != ' ' && *p != '\r' && *p != '\n'; ++p )
                    if ( k + 1 < size )
                        to[k++] = *p;
                to[k] = 0;
                return k;
            };
            for ( int line = 0; text && p < end && w->forms < FORMS; ++line ) {
                Form & f = w->form[w->forms];
                memset( &f, 0, sizeof f );
                char s[52];
                bool ok = word( f.def, sizeof f.def ) > 4;
                f.vx = -1;
                for ( int part = 0; part < 2; ++part ) {
                    ok &= word( s, sizeof s ) == 48;
                    for ( int i = 0; ok && i < 48; ++i )
                        if ( s[i] == ( part ? '1' : '0' ) ) {
                            ( part ? f.visit : f.block )[i / 8] |= static_cast<uint8_t>( 1 << i % 8 );
                            if ( !part ) {
                                ++f.area;
                                f.depth = static_cast<uint8_t>( i / 8 + 1 );
                            }
                            else if ( f.vx < 0 ) {
                                f.vx = static_cast<int8_t>( i % 8 );
                                f.vy = static_cast<int8_t>( i / 8 );
                            }
                        }
                }
                uint16_t soils[2] = {};
                for ( uint16_t & to : soils ) {
                    ok &= word( s, sizeof s ) == 9;
                    for ( int i = 0; ok && i < 9; ++i )
                        to |= static_cast<uint16_t>( ( s[8 - i] == '1' ) << i );
                }
                f.soils = soils[0];
                f.homes = soils[1] ? soils[1] : soils[0];
                int v[4];
                for ( int & to : v )
                    to = word( s, sizeof s ) ? atoi( s ) : 0;
                f.id = static_cast<uint8_t>( v[0] );
                f.sub = static_cast<uint8_t>( v[1] );
                f.type = static_cast<uint8_t>( v[2] );
                f.priority = static_cast<uint8_t>( v[3] );
                while ( p < end && *p++ != '\n' )
                    ;
                w->forms += ok && f.id;
            }
            bigFree( text );
            return w->forms > 1000;
        }

        bool joined( const Plan & p )
        {
            bool in[ZONES] = { true };
            int n = 1;
            for ( bool more = true; more; ) {
                more = false;
                for ( int i = 0; i < p.links; ++i )
                    if ( const Link & l = p.link[i]; in[l.a] != in[l.b] ) {
                        in[l.a] = in[l.b] = more = true;
                        ++n;
                    }
            }
            return n == p.zones;
        }

        /* the template, by the size and the players; its zones and ways that are not for so many are gone */
        bool readPlan( const Lod & lod )
        {
            uint32_t n = 0;
            char * const text = reinterpret_cast<char *>( lod.load( "rmg.txt", n ) );
            char( *const cell )[24] = static_cast<char( * )[24]>( bigAlloc( 86 * 24 ) );
            if ( !text || !cell ) {
                bigFree( text );
                bigFree( cell );
                return false;
            }
            const int people = w->wish.players, total = people + w->wish.computers;
            const int units = ( w->size / 36 ) * ( w->size / 36 ) * w->levels;
            Table t = { text, text + n };
            Plan & p = w->other;
            int good = 0;
            bool sizes = false;
            const auto num = [&]( const int i ) { return static_cast<uint16_t>( std::max( 0, std::min( atoi( cell[i] ), 65535 ) ) ); };
            const auto has = [&]( const int i ) { return cell[i][0] != 0; };
            const auto done = [&] { /* a template is read */
                if ( !sizes || !p.zones )
                    return;
                int starts = 0, forPeople = 0;
                for ( int i = 0; i < p.zones; ++i ) {
                    starts += p.zone[i].human || p.zone[i].computer;
                    forPeople += p.zone[i].human;
                }
                if ( starts < total || forPeople < people || !joined( p ) )
                    return;
                if ( !roll( ++good ) )
                    w->plan = p;
            };
            for ( int i = 0; i < 3; ++i )
                t.row( cell, 86 );
            p.zones = p.links = 0;
            while ( t.row( cell, 86 ) ) {
                if ( has( 0 ) ) {
                    done();
                    memset( &p, 0, sizeof p );
                    snprintf( p.name, sizeof p.name, "%s", cell[0] );
                    sizes = units >= num( 1 ) && units <= num( 2 );
                }
                const auto wanted = [&]( const int i ) { return people >= num( i ) && people <= num( i + 1 ) && total >= num( i + 2 ) && total <= num( i + 3 ); };
                if ( has( 3 ) && sizes && wanted( 9 ) && p.zones < ZONES ) {
                    Zone & z = p.zone[p.zones++];
                    z.id = static_cast<uint8_t>( num( 3 ) );
                    z.human = has( 4 );
                    z.computer = has( 5 );
                    z.size = static_cast<uint8_t>( std::max<int>( 1, num( 8 ) ) );
                    z.owner = static_cast<uint8_t>( num( 13 ) );
                    for ( int i = 0; i < 8; ++i )
                        z.towns[i / 4][i % 4] = static_cast<uint8_t>( num( 14 + i ) );
                    z.alike = has( 22 );
                    for ( int i = 0; i < 9; ++i )
                        z.types |= static_cast<uint16_t>( has( 23 + i ) << i );
                    for ( int i = 0; i < 7; ++i ) {
                        z.mines[i] = static_cast<uint8_t>( num( 32 + i ) );
                        z.moreMines[i] = static_cast<uint8_t>( num( 39 + i ) );
                    }
                    z.soilOfTown = has( 46 );
                    for ( int i = 0; i < 8; ++i )
                        z.soils |= static_cast<uint8_t>( has( 47 + i ) << i );
                    z.strength = cell[55][0] == 'n' ? 0 : cell[55][0] == 'w' ? 1 : cell[55][0] == 's' ? 3 : 2;
                    z.beastsOfTown = has( 56 );
                    for ( int i = 0; i < 9; ++i )
                        z.beasts |= static_cast<uint16_t>( has( 57 + i ) << i );
                    for ( int i = 0; i < 3; ++i )
                        z.loot[i] = { num( 67 + 3 * i ), num( 68 + 3 * i ), num( 69 + 3 * i ) };
                }
                if ( has( 76 ) && sizes && wanted( 81 ) && p.links < LINKS ) {
                    /* the zones may stand below in the table: numbers now, places at the end */
                    p.link[p.links++] = { static_cast<uint8_t>( num( 76 ) ), static_cast<uint8_t>( num( 77 ) ), num( 78 ), has( 79 ), has( 80 ), false };
                }
                const char * ahead = t.p; /* the last line of this one: its links get their places */
                while ( ahead < t.end && *ahead == ' ' )
                    ++ahead;
                if ( ahead >= t.end || *ahead != '\t' ) {
                    int k = 0;
                    for ( int i = 0; i < p.links; ++i ) {
                        Link l = p.link[i];
                        int a = -1, b = -1;
                        for ( int z = 0; z < p.zones; ++z ) {
                            a = p.zone[z].id == l.a ? z : a;
                            b = p.zone[z].id == l.b ? z : b;
                        }
                        if ( a >= 0 && b >= 0 && a != b ) {
                            l.a = static_cast<uint8_t>( a );
                            l.b = static_cast<uint8_t>( b );
                            p.link[k++] = l;
                        }
                    }
                    p.links = k;
                }
            }
            done();
            bigFree( text );
            bigFree( cell );
            alive();
            return good > 0;
        }

        constexpr uint8_t SOIL_OF[9] = { GRASS, GRASS, SNOW, LAVA, DIRT, CAVE, ROUGH, SWAMP, GRASS };

        /* who plays where, the towns and the grounds, the levels */
        void people()
        {
            Plan & p = w->plan;
            const int people = w->wish.players, total = people + w->wish.computers;
            uint8_t at[ZONES];
            for ( int pass = 0, given = 0; pass < 2; ++pass ) { /* the persons' colours to zones for them, then the computer's */
                int n = 0;
                for ( int i = 0; i < p.zones; ++i ) {
                    Zone & z = p.zone[i];
                    if ( !pass )
                        z.town = 0; /* taken */
                    if ( !z.town && ( z.human || ( pass && z.computer ) ) )
                        at[n++] = static_cast<uint8_t>( i );
                }
                /* those that are met first in the template, so that it is as meant for so many */
                const int want = std::min( n, ( pass ? total : people ) - given );
                inOrder( at, at + n, [&]( const int a, const int b ) { return p.zone[a].owner < p.zone[b].owner; } );
                for ( int i = want - 1; i > 0; --i )
                    std::swap( at[i], at[roll( i + 1 )] );
                for ( int i = 0; i < want; ++i ) {
                    p.zone[at[i]].owner = static_cast<uint8_t>( given++ );
                    p.zone[at[i]].town = 1;
                }
            }
            float all = 0, low = 0;
            for ( int i = 0; i < p.zones; ++i ) {
                Zone & z = p.zone[i];
                if ( !z.town ) { /* nobody's: his towns are for all */
                    z.owner = 255;
                    for ( int k = 0; k < 4; ++k )
                        z.towns[1][k] = static_cast<uint8_t>( z.towns[1][k] + z.towns[0][k] );
                    memset( z.towns[0], 0, 4 );
                }
                const int own = z.owner < 8 ? w->wish.town[z.owner] : -1;
                const int kind = own >= 0 ? own : oneOf( z.types ? z.types : 511 );
                z.town = static_cast<uint8_t>( kind );
                all += z.size;
                z.level = 0;
            }
            if ( w->levels < 2 )
                return;
            for ( int i = 0; i < p.zones; ++i )
                at[i] = static_cast<uint8_t>( i );
            for ( int i = p.zones - 1; i > 0; --i )
                std::swap( at[i], at[roll( i + 1 )] );
            const auto deep = [&]( const Zone & z ) { /* the lowest go down first */
                const uint8_t only = 1 << CAVE | 1 << LAVA;
                return z.soils && !( z.soils & ~only ) && !z.soilOfTown ? 0 : z.owner == 255 ? 1 : z.town == 5 || z.town == 3 ? 2 : 3;
            };
            inOrder( at, at + p.zones, [&]( const int a, const int b ) { return deep( p.zone[a] ) < deep( p.zone[b] ); } );
            for ( int i = 0; i < p.zones - 1; ++i )
                if ( Zone & z = p.zone[at[i]]; low + z.size * .5f < all * .5f ) {
                    z.level = 1;
                    low += z.size;
                }
        }

        void soils()
        {
            for ( int i = 0; i < w->plan.zones; ++i ) {
                Zone & z = w->plan.zone[i];
                const bool towns = z.towns[0][0] || z.towns[0][1] || z.towns[1][0] || z.towns[1][1] || z.owner < 8;
                const uint8_t may = z.soils ? z.soils : 0xFF;
                const uint8_t low = 1 << CAVE | 1 << LAVA;
                int soil = z.soilOfTown && towns ? SOIL_OF[z.town] : -1;
                if ( z.level && ( soil < 0 || !( low >> soil & 1 ) ) )
                    soil = soil < 0 && may & low ? oneOf( may & low ) : +CAVE;
                else if ( !z.level && ( soil < 0 || soil == CAVE ) )
                    soil = soil < 0 && may & ~( 1 << CAVE ) ? oneOf( may & ~( 1 << CAVE ) ) : +DIRT;
                z.soil = static_cast<uint8_t>( soil );
            }
        }

        /* ---- where the zones lie ---- */
        float strain() /* how badly: 0 is good */
        {
            const Plan & p = w->plan;
            float bad = 0;
            const float n = static_cast<float>( w->size );
            for ( int i = 0; i < p.links; ++i ) {
                const Zone &a = p.zone[p.link[i].a], &b = p.zone[p.link[i].b];
                const float d = sqrtf( ( a.x - b.x ) * ( a.x - b.x ) + ( a.y - b.y ) * ( a.y - b.y ) );
                const float free = ( a.r + b.r ) * ( a.level == b.level ? 1.02f : .55f );
                if ( d > free )
                    bad += ( d - free ) / n * 4 + .3f;
            }
            for ( int i = 0; i < p.zones; ++i )
                for ( int k = 0; k < i; ++k )
                    if ( const Zone &a = p.zone[i], &b = p.zone[k]; a.level == b.level ) {
                        const float d = sqrtf( ( a.x - b.x ) * ( a.x - b.x ) + ( a.y - b.y ) * ( a.y - b.y ) );
                        if ( d < a.r + b.r )
                            bad += ( a.r + b.r - d ) / n;
                    }
            return bad;
        }
        void spread()
        {
            Plan & p = w->plan;
            const float n = static_cast<float>( w->size );
            float sum[2] = {};
            for ( int i = 0; i < p.zones; ++i )
                sum[p.zone[i].level] += p.zone[i].size;
            for ( int i = 0; i < p.zones; ++i ) {
                Zone & z = p.zone[i];
                z.r = sqrtf( z.size / sum[z.level] / 3.1416f ) * n;
                z.push = 1;
                z.x = part() * n;
                z.y = part() * n;
            }
            constexpr int STEPS = 160;
            for ( int step = 0; step < STEPS; ++step ) {
                const float heat = 1.f - static_cast<float>( step ) / STEPS, hard = .15f + .55f * ( 1 - heat );
                float dx[ZONES] = {}, dy[ZONES] = {};
                for ( int i = 0; i < p.zones; ++i )
                    for ( int k = 0; k < i; ++k ) {
                        const Zone &a = p.zone[i], &b = p.zone[k];
                        if ( a.level != b.level )
                            continue;
                        const float x = a.x - b.x + .01f, y = a.y - b.y, d = sqrtf( x * x + y * y ), over = a.r + b.r - d;
                        if ( over <= 0 )
                            continue;
                        const float f = over * hard / d;
                        dx[i] += x * f, dy[i] += y * f;
                        dx[k] -= x * f, dy[k] -= y * f;
                    }
                for ( int i = 0; i < p.links; ++i ) {
                    const Link & l = p.link[i];
                    const Zone &a = p.zone[l.a], &b = p.zone[l.b];
                    const float x = b.x - a.x, y = b.y - a.y, d = sqrtf( x * x + y * y ), far = d - ( a.r + b.r ) * ( a.level == b.level ? .95f : .3f );
                    if ( far <= 0 )
                        continue;
                    const float f = far * .25f / d;
                    dx[l.a] += x * f, dy[l.a] += y * f;
                    dx[l.b] -= x * f, dy[l.b] -= y * f;
                }
                for ( int i = 0; i < p.zones; ++i ) {
                    Zone & z = p.zone[i];
                    const float edge = std::min( z.r * .85f, n * .5f );
                    z.x = std::max( edge, std::min( z.x + dx[i] + ( part() - .5f ) * heat * n * .06f, n - edge ) );
                    z.y = std::max( edge, std::min( z.y + dy[i] + ( part() - .5f ) * heat * n * .06f, n - edge ) );
                }
            }
        }

        inline int tileOf( const int x, const int y, const int z )
        {
            return z * w->area + y * w->size + x;
        }
        inline bool inside( const int x, const int y )
        {
            return x >= 0 && y >= 0 && x < w->size && y < w->size;
        }

        /* pieces of a zone that are not its biggest go to their neighbours */
        void whole( const int zone )
        {
            const int z = w->plan.zone[zone].level * w->area;
            uint16_t * const line = w->queue[0];
            int best = 0, bestAt = -1;
            for ( int turn = 0; turn < 2; ++turn ) {
                ++w->round;
                for ( int s = z; s < z + w->area; ++s ) {
                    if ( w->own[s] != zone || w->seen[s] == w->round )
                        continue;
                    int n = 0;
                    line[n++] = static_cast<uint16_t>( s );
                    w->seen[s] = w->round;
                    int other = NO_ZONE;
                    for ( int i = 0; i < n; ++i ) {
                        const int x = ( line[i] - z ) % w->size, y = ( line[i] - z ) / w->size;
                        for ( int d = 0; d < 4; ++d ) {
                            const int cx = x + ( d == 0 ) - ( d == 1 ), cy = y + ( d == 2 ) - ( d == 3 );
                            if ( !inside( cx, cy ) )
                                continue;
                            const int c = z + cy * w->size + cx;
                            if ( w->own[c] != zone )
                                other = w->own[c];
                            else if ( w->seen[c] != w->round ) {
                                w->seen[c] = w->round;
                                line[n++] = static_cast<uint16_t>( c );
                            }
                        }
                    }
                    if ( !turn && n > best ) {
                        best = n;
                        bestAt = s;
                    }
                    if ( turn && s != bestAt )
                        for ( int i = 0; i < n; ++i )
                            w->own[line[i]] = static_cast<uint8_t>( other );
                }
            }
        }

        /* the tiles of the zones as they lie; how many links of one level do not touch */
        int divide()
        {
            Plan & p = w->plan;
            const int n = w->size, step = n < 100 ? 3 : 4, across = ( n + step - 1 ) / step;
            const float want = static_cast<float>( w->area );
            float sum[2] = {};
            for ( int i = 0; i < p.zones; ++i )
                sum[p.zone[i].level] += p.zone[i].size;
            for ( int z = 0; z < w->levels; ++z ) {
                for ( int i = 0; i < across * across; ++i ) {
                    auto & s = w->site[z][i];
                    s.x = static_cast<uint16_t>( i % across * step * 4 + roll( step * 4 ) );
                    s.y = static_cast<uint16_t>( i / across * step * 4 + roll( step * 4 ) );
                }
                for ( int turn = 0; turn < 12; ++turn ) { /* till each has its share */
                    int got[ZONES] = {};
                    for ( int i = 0; i < across * across; ++i ) {
                        auto & s = w->site[z][i];
                        float best = 1e9f;
                        for ( int k = 0; k < p.zones; ++k ) {
                            const Zone & q = p.zone[k];
                            if ( q.level != z )
                                continue;
                            const float x = s.x * .25f - q.x, y = s.y * .25f - q.y;
                            const float d = ( x * x + y * y ) - q.r * q.r * q.push;
                            if ( d < best ) {
                                best = d;
                                s.zone = static_cast<uint8_t>( k );
                            }
                        }
                        ++got[s.zone];
                    }
                    for ( int k = 0; k < p.zones; ++k )
                        if ( Zone & q = p.zone[k]; q.level == z )
                            q.push += ( p.zone[k].size / sum[z] * want - static_cast<float>( got[k] * step * step ) ) / want * 4.f * std::min( 1.f, n * n * .08f / ( q.r * q.r ) );
                }
                for ( int y = 0; y < n; ++y )
                    for ( int x = 0; x < n; ++x ) {
                        int best = 1 << 30;
                        uint8_t zone = 0;
                        for ( int v = std::max( 0, y / step - 2 ); v <= std::min( across - 1, y / step + 2 ); ++v )
                            for ( int u = std::max( 0, x / step - 2 ); u <= std::min( across - 1, x / step + 2 ); ++u ) {
                                const auto & s = w->site[z][v * across + u];
                                const int dx = s.x - x * 4 - 2, dy = s.y - y * 4 - 2, d = dx * dx + dy * dy;
                                if ( d < best ) {
                                    best = d;
                                    zone = s.zone;
                                }
                            }
                        w->own[tileOf( x, y, z )] = zone;
                    }
            }
            for ( int i = 0; i < p.zones; ++i )
                whole( i );
            alive();
            int bad = 0;
            for ( int i = 0; i < p.links; ++i ) {
                const Link & l = p.link[i];
                const Zone &a = p.zone[l.a], &b = p.zone[l.b];
                int touch = 0;
                for ( int y = 0; y < n - 1; ++y )
                    for ( int x = 0; x < n - 1; ++x ) {
                        const int t = tileOf( x, y, a.level );
                        const auto are = [&]( const int c, const int d ) { return ( c == l.a && d == l.b ) || ( c == l.b && d == l.a ); };
                        if ( a.level == b.level )
                            touch += are( w->own[t], w->own[t + 1] ) + are( w->own[t], w->own[t + n] );
                        else
                            touch += are( w->own[tileOf( x, y, 0 )], w->own[tileOf( x, y, 1 )] );
                    }
                bad += touch < ( a.level == b.level ? 7 : 60 );
            }
            return bad;
        }

        bool linked( const int a, const int b )
        {
            for ( int i = 0; i < w->plan.links; ++i )
                if ( const Link & l = w->plan.link[i]; ( l.a == a && l.b == b ) || ( l.a == b && l.b == a ) )
                    return true;
            return false;
        }

        /* the sea between the zones, by how much is wanted of it */
        void flood()
        {
            const int water = w->wish.water, n = w->size;
            if ( water <= 0 )
                return;
            uint8_t wide[2][20]; /* how wide it is here and there */
            for ( auto & line : wide )
                for ( uint8_t & i : line )
                    i = static_cast<uint8_t>( w->turn > 6 ? 1 : n < 72 || w->turn > 3 ? between( 1, 2 ) : water == 2 ? between( 2, 3 + ( n > 72 ) ) : between( 1, 3 ) ); /* less where it does not go */
            memcpy( w->kept, w->own, w->area );
            for ( int y = 0; y < n; ++y )
                for ( int x = 0; x < n; ++x ) {
                    const int mine = w->kept[y * n + x];
                    const int far = ( wide[0][x / 8] + wide[1][y / 8] ) / 2;
                    bool wet = false;
                    for ( int v = -far; v <= far && !wet; ++v )
                        for ( int u = -far; u <= far && !wet; ++u ) {
                            if ( u * u + v * v > far * far + 1 )
                                continue;
                            const int o = inside( x + u, y + v ) ? w->kept[( y + v ) * n + x + u] : +SEA;
                            wet = o != mine && ( water == 2 || o == SEA || !linked( mine, o ) );
                        }
                    if ( wet )
                        w->own[y * n + x] = SEA;
                }
            for ( int i = 0; i < w->plan.zones; ++i )
                if ( !w->plan.zone[i].level )
                    whole( i );
        }

        void touch( const int x, const int y, const int z ) /* the ground changed here: what is around is to be looked at again */
        {
            for ( int i = 0; i < 25; ++i )
                if ( const int cx = x + i % 5 - 2, cy = y + i / 5 - 2; inside( cx, cy ) )
                    w->kept[tileOf( cx, cy, z )] = 1;
        }

        int sore( const Tile * const level, const int x, const int y ) /* how many tiles have no picture around here */
        {
            int n = 0;
            for ( int i = 0; i < 25; ++i )
                if ( const int cx = x + i % 5 - 2, cy = y + i / 5 - 2; inside( cx, cy ) )
                    n += !groundHolds( level, w->size, cx, cy );
            return n;
        }
        /* one tile here or beside gets another ground, so that there are fewer of those; the sea stays as it is */
        bool heal( Tile * const level, const int x, const int y, const int z )
        {
            const int n = w->size;
            Tile & me = level[y * n + x];
            const uint8_t was = me.terrain;
            if ( was == WATERS )
                return false;
            const int before = sore( level, x, y );
            int best = 0, bx = 0, by = 0;
            uint8_t to = 0;
            uint16_t tried = static_cast<uint16_t>( 1 << was | 1 << WATERS );
            for ( int i = 0; i < 9; ++i ) {
                const int cx = x + i % 3 - 1, cy = y + i / 3 - 1;
                if ( !inside( cx, cy ) || i == 4 )
                    continue;
                Tile & its = level[cy * n + cx];
                const uint8_t other = its.terrain;
                if ( other == was || other == WATERS )
                    continue;
                if ( !( tried >> other & 1 ) ) {
                    tried = static_cast<uint16_t>( tried | 1 << other );
                    me.terrain = other;
                    if ( const int gain = before - sore( level, x, y ); gain > best )
                        best = gain, bx = x, by = y, to = other;
                    me.terrain = was;
                }
                const int here = sore( level, cx, cy );
                its.terrain = was;
                if ( const int gain = here - sore( level, cx, cy ); gain > best )
                    best = gain, bx = cx, by = cy, to = was;
                its.terrain = other;
            }
            if ( !best )
                return false;
            level[by * n + bx].terrain = to;
            touch( bx, by, z );
            return true;
        }

        /* each tile gets the ground of its zone, and no ground is so thin that there is no picture for it */
        void paint()
        {
            const int n = w->size;
            for ( int i = 0; i < w->all; ++i ) {
                Tile & t = w->tile[i];
                memset( &t, 0, sizeof t );
                t.terrain = w->own[i] == SEA ? +WATERS : w->plan.zone[w->own[i]].soil;
            }
            memset( w->kept, 1, w->all );
            for ( int z = 0; z < w->levels; ++z ) {
                Tile * const level = w->tile + z * w->area;
                bool more = true;
                for ( int turn = 0; turn < 200 && more; ++turn ) {
                    more = false;
                    for ( int t = z * w->area; t < ( z + 1 ) * w->area; ++t ) {
                        const int x = t % w->area % n, y = t % w->area / n;
                        if ( !w->kept[t] )
                            continue;
                        w->kept[t] = 0;
                        if ( groundHolds( level, n, x, y ) )
                            continue;
                        if ( turn < 20 && heal( level, x, y, z ) ) {
                            w->kept[t] = more = true;
                            continue;
                        }
                        /* as the most of its neighbours, land rather than water; if that goes on, dirt, that lies beside the most, and then sand, beside all */
                        uint8_t many[10] = {};
                        const uint8_t was = level[y * n + x].terrain;
                        for ( int i = 0; i < 9; ++i )
                            if ( const int cx = x + i % 3 - 1, cy = y + i / 3 - 1; inside( cx, cy ) )
                                many[level[cy * n + cx].terrain] = static_cast<uint8_t>( many[level[cy * n + cx].terrain] + ( i % 2 ? 3 : 2 ) );
                        many[was] = 0;
                        many[WATERS] = turn < 4 ? static_cast<uint8_t>( many[WATERS] / 2 ) : 0;
                        uint8_t to = static_cast<uint8_t>( turn > 24 ? +SAND : turn > 1 && was != DIRT ? +DIRT : std::max_element( many, many + 10 ) - many );
                        if ( !many[to] && to != DIRT )
                            to = SAND;
                        level[y * n + x].terrain = to;
                        more = true;
                        touch( x, y, z );
                        uint8_t & own = w->own[t];
                        if ( to == WATERS )
                            own = SEA;
                        else if ( own == SEA )
                            for ( int i = 0; i < 9; ++i )
                                if ( const int cx = x + i % 3 - 1, cy = y + i / 3 - 1; inside( cx, cy ) && w->own[tileOf( cx, cy, z )] != SEA )
                                    own = w->own[tileOf( cx, cy, z )];
                    }
                }
                alive();
            }
        }

        /* the rims, and each zone's tiles together in order[] */
        void rims()
        {
            Plan & p = w->plan;
            const int n = w->size;
            memset( w->tier, SOFT, w->all );
            memset( w->near, 255, w->all );
            memset( w->danger, 0, w->all );
            int count[256] = {};
            for ( int i = 0; i < w->all; ++i ) {
                const int x = i % w->area % n, y = i % w->area / n, z = i / w->area, mine = w->own[i];
                ++count[mine];
                for ( int k = 0; k < 9; ++k )
                    if ( const int cx = x + k % 3 - 1, cy = y + k / 3 - 1; inside( cx, cy ) ) {
                        const int its = w->own[tileOf( cx, cy, z )];
                        if ( its != mine && mine != SEA && its != SEA )
                            w->tier[i] = HARD;
                    }
            }
            w->zoneAt[0] = 0;
            for ( int i = 0; i <= p.zones; ++i ) /* the sea is the last */
                w->zoneAt[i + 1] = w->zoneAt[i] + count[i < p.zones ? i : +SEA];
            int at[ZONES + 1];
            memcpy( at, w->zoneAt, ( p.zones + 1 ) * sizeof( int ) );
            for ( int i = 0; i < w->all; ++i )
                w->order[at[w->own[i] == SEA ? p.zones : w->own[i]]++] = static_cast<uint16_t>( i );
            for ( int i = 0; i < p.zones; ++i ) {
                Zone & z = p.zone[i];
                int64_t x = 0, y = 0;
                z.area = count[i];
                for ( int k = w->zoneAt[i]; k < w->zoneAt[i + 1]; ++k ) {
                    x += w->order[k] % w->area % n;
                    y += w->order[k] % w->area / n;
                }
                z.x = static_cast<float>( x ) / static_cast<float>( std::max( 1, z.area ) );
                z.y = static_cast<float>( y ) / static_cast<float>( std::max( 1, z.area ) );
                z.heart = 0xFFFF;
            }
        }

        /* ---- things ---- */
        int formOf( const int id, const int sub, const int soil ) /* one that looks right there, -1 */
        {
            int n = 0, best = -1;
            for ( int turn = 0; turn < 1 + ( soil != WATERS ) && best < 0; ++turn ) /* what is not at home on water nobody visits there */
                for ( int i = 0; i < w->forms; ++i )
                    if ( const Form & f = w->form[i]; f.id == id && ( sub < 0 || f.sub == sub ) && f.soils >> soil & 1 && ( turn || f.homes >> soil & 1 ) && !roll( ++n ) )
                        best = i;
            return best;
        }
        inline bool picked( const int id ) /* it goes when it is visited, from any side */
        {
            return ( id >= 65 && id <= ANY_RELIC ) || id == ART || id == BOX || id == CAMPFIRE || id == ANY_GOODS || id == GOODS || id == SCROLL || id == CHEST || id == FLOATS || id == SEA_CHEST || id == SURVIVOR || id == SCHOLAR;
        }

        struct Undo
        {
            uint16_t at;
            uint8_t was;
        } undo[96];
        int undos;
        void set( const int t, const uint8_t tier )
        {
            if ( undos < 96 )
                undo[undos++] = { static_cast<uint16_t>( t ), w->tier[t] };
            w->tier[t] = tier;
        }
        void back()
        {
            while ( undos )
                --undos, w->tier[undo[undos].at] = undo[undos].was;
        }

        bool fits( const Form & f, const int zone, const int x, const int y, const int z )
        {
            for ( int v = 0; v < 6; ++v )
                for ( int bits = f.block[v] | f.visit[v], u = 0; bits >> u; ++u )
                    if ( bits >> u & 1 ) {
                        if ( !inside( x - u, y - v ) )
                            return false;
                        const int t = tileOf( x - u, y - v, z );
                        if ( w->own[t] != zone || w->tier[t] != SOFT || w->danger[t] || !( f.soils >> w->tile[t].terrain & 1 ) )
                            return false;
                    }
            return true;
        }
        void lay( const Form & f, const int x, const int y, const int z )
        {
            for ( int v = 0; v < 6; ++v )
                for ( int bits = f.block[v] | f.visit[v], u = 0; bits >> u; ++u )
                    if ( bits >> u & 1 )
                        set( tileOf( x - u, y - v, z ), f.visit[v] >> u & 1 ? ITEM : FULL );
        }
        Object * put( const int form, const int x, const int y, const int z )
        {
            if ( w->objects >= OBJECTS )
                return nullptr;
            Object & o = w->object[w->objects++];
            memset( &o, 0, sizeof o );
            o.form = static_cast<uint16_t>( form );
            o.x = static_cast<uint8_t>( x );
            o.y = static_cast<uint8_t>( y );
            o.z = static_cast<uint8_t>( z );
            o.owner = 255;
            return &o;
        }
        void mark( const int x, const int y, const int z ) /* a thing is here: how near is it to the others */
        {
            constexpr int FAR = 14;
            for ( int v = std::max( 0, y - FAR ); v <= std::min( w->size - 1, y + FAR ); ++v )
                for ( int u = std::max( 0, x - FAR ); u <= std::min( w->size - 1, x + FAR ); ++u ) {
                    const int d = ( u - x ) * ( u - x ) + ( v - y ) * ( v - y );
                    uint8_t & to = w->near[tileOf( u, v, z )];
                    to = static_cast<uint8_t>( std::min<int>( to, std::min( d, 254 ) ) );
                }
        }

        /* A way inside a zone from a tile to the net, over soft tiles; they become free. straight: no corners cut, for roads: over what is free
         * already rather than new. false: there is none */
        bool way( const int start, const int zone, const uint8_t goal, const bool straight, const bool make, int target = -1 )
        {
            constexpr int RING = 64;
            static uint16_t head[RING] H3_COLD;
            uint16_t * const next_ = w->queue[1];
            const int n = w->size, z = start / w->area;
            for ( uint16_t & h : head )
                h = 0xFFFF;
            ++w->round;
            uint16_t * const done = w->queue[0]; /* the round it was closed in */
            w->seen[start] = w->round;
            w->cost[start] = 0;
            done[start] = 0;
            next_[start] = 0xFFFF;
            head[0] = static_cast<uint16_t>( start );
            int found = -1;
            for ( int c = 0, empty = 0; empty < RING && found < 0; ++c ) {
                uint16_t & h = head[c % RING];
                if ( h == 0xFFFF ) {
                    ++empty;
                    continue;
                }
                empty = 0;
                while ( h != 0xFFFF && found < 0 ) {
                    const int t = h;
                    h = next_[t];
                    if ( w->cost[t] != c || done[t] == w->round )
                        continue;
                    done[t] = w->round;
                    if ( t != start && ( target >= 0 ? t == target : goal == FREE ? w->tier[t] == FREE : w->tile[t].road != 0 ) ) {
                        found = t;
                        break;
                    }
                    const int x = t % w->area % n, y = t % w->area / n;
                    for ( int d = 0; d < 9; d += straight ? 2 : 1 ) {
                        const int k = straight ? d + 1 : d;
                        if ( k == 4 || k > 8 )
                            continue;
                        const int cx = x + k % 3 - 1, cy = y + k / 3 - 1;
                        if ( !inside( cx, cy ) )
                            continue;
                        const int to = tileOf( cx, cy, z );
                        if ( w->own[to] != zone || ( w->tier[to] != SOFT && w->tier[to] != FREE ) )
                            continue;
                        const int step = straight ? ( w->tier[to] == FREE ? 3 : 6 ) + ( w->danger[to] ? 40 : 0 )
                                                  : ( w->tier[to] == FREE ? 2 : 4 + static_cast<int>( ( to * 2654435761u + w->round ) >> 30 ) ) + ( w->danger[to] ? 50 : 0 );
                        const int all = c + step;
                        if ( w->seen[to] == w->round && ( done[to] == w->round || w->cost[to] <= all ) )
                            continue;
                        if ( w->seen[to] == w->round && w->cost[to] % RING == all % RING )
                            continue;
                        if ( w->seen[to] == w->round ) { /* it is in another list: taken out of it */
                            uint16_t * at = &head[w->cost[to] % RING];
                            while ( *at != 0xFFFF && *at != to )
                                at = &next_[*at];
                            if ( *at == to )
                                *at = next_[to];
                        }
                        w->seen[to] = w->round;
                        w->cost[to] = static_cast<uint16_t>( all );
                        w->from[to] = static_cast<uint8_t>( k );
                        done[to] = 0;
                        next_[to] = head[all % RING];
                        head[all % RING] = static_cast<uint16_t>( to );
                    }
                }
            }
            if ( found < 0 )
                return false;
            if ( make )
                for ( int t = found; t != start; ) {
                    const int k = w->from[t];
                    if ( w->tier[t] == SOFT )
                        w->tier[t] = FREE;
                    if ( straight && !w->tile[t].road )
                        w->tile[t].road = goal;
                    t -= ( k / 3 - 1 ) * n + k % 3 - 1;
                }
            if ( make && w->tier[start] == SOFT )
                w->tier[start] = FREE;
            return true;
        }

        /* the net has this tile too; the first one begins it */
        bool join( const int t, const int zone )
        {
            Zone & z = w->plan.zone[zone];
            if ( z.heart == 0xFFFF ) {
                z.heart = static_cast<uint16_t>( t );
                w->tier[t] = FREE;
                return true;
            }
            if ( w->tier[t] == FREE )
                return true;
            return way( t, zone, FREE, false, true );
        }

        /* ---- guards ---- */
        bool beastFor( const int zone, const int strength, int & who, int & many )
        {
            const Zone & z = w->plan.zone[zone];
            uint16_t may = z.beastsOfTown ? static_cast<uint16_t>( 2 << z.town ) : z.beasts ? z.beasts : 0x3FF;
            for ( int turn = 0; turn < 2; ++turn ) {
                int n = 0;
                who = -1;
                for ( int i = 0; i < CREATURES; ++i ) {
                    const int value = w->figures.value[i];
                    if ( !value || i == 122 || i == 124 || i == 126 || i == 128 )
                        continue;
                    int town = i < 112 ? i / 14 + 1 : 0;
                    for ( const auto & l : TOWNS[8].creature )
                        town = l[0] == i || l[1] == i ? 9 : town;
                    if ( !( may >> town & 1 ) )
                        continue;
                    if ( value * ( w->figures.few[i] + w->figures.lots[i] ) / 2 < strength && strength / 100 < value && !roll( ++n ) )
                        who = i;
                }
                if ( who >= 0 ) {
                    many = strength / w->figures.value[who];
                    if ( many >= 4 )
                        many = many * between( 75, 125 ) / 100;
                    return many > 0;
                }
                may = 0x3FF;
            }
            who = 132; /* azure dragons */
            many = std::max( 1, strength / std::max( 1, w->figures.value[who] ) );
            return true;
        }
        /* how strong for something worth so much; 0: nobody. rel: the zone's strength, 0..2 */
        int strengthFor( const int value, const int rel )
        {
            static const int16_t from[5] = { 2500, 1500, 1000, 500, 0 }, more[5] = { 7500, 7500, 7500, 5000, 5000 };
            static const uint8_t one[5] = { 50, 75, 100, 150, 150 }, two[5] = { 50, 75, 100, 100, 150 };
            const int i = std::max( 0, std::min( rel + w->wish.strength, 4 ) );
            const int s = std::max( 0, value - from[i] ) * one[i] / 100 + std::max( 0, value - more[i] ) * two[i] / 100;
            return s < 2000 ? 0 : s;
        }
        bool sentry( const int x, const int y, const int z, const int zone, const int strength, const int temper )
        {
            int who, many;
            if ( !strength || !beastFor( zone, strength, who, many ) )
                return false;
            const int form = formOf( BEAST, who, w->tile[tileOf( x, y, z )].terrain );
            Object * const o = form < 0 ? nullptr : put( form, x, y, z );
            if ( !o )
                return false;
            o->many = std::min( many, 4000 );
            o->more = static_cast<uint8_t>( temper );
            ++w->guards;
            for ( int v = -1; v < 2; ++v )
                for ( int u = -1; u < 2; ++u )
                    if ( inside( x + u, y + v ) )
                        w->danger[tileOf( x + u, y + v, z )] = 1;
            return true;
        }

        /* ---- a place for a thing with what lies beside it ---- */
        struct Pile
        {
            Loot item[6];
            int items;
            int form[6];  /* found out here */
            int strength; /* of its guard, 0: none */
            int temper;
            uint8_t owner;
            uint8_t border; /* a border guard of that colour + 1 stands there instead */
            int x, y, z, ex, ey; /* where the first one came, and its door */
        };
        Object * give( const Loot & l, const int form, const int x, const int y, const int z )
        {
            Object * const o = put( form, x, y, z );
            if ( o ) {
                o->what = l.what;
                o->who = l.who;
                o->many = l.many;
            }
            return o;
        }

        /* the visited tile of the first one is x, y; dir: where the guard stands of it. commit: it is done, else only tried */
        bool pileAt( Pile & p, const int zone, const int x, const int y, const int z, const int dir )
        {
            static const int8_t to[4][2] = { { 0, 1 }, { 1, 0 }, { -1, 0 }, { 0, -1 } };
            const Form & main = w->form[p.form[0]];
            const bool shut = p.strength || p.border;
            const int dx = to[dir][0], dy = to[dir][1], gx = x + dx, gy = y + dy, bx = x + main.vx, by = y + main.vy;
            const int sx = shut ? gx + dx : gx, sy = shut ? gy + dy : gy;
            if ( !inside( sx, sy ) || !inside( gx, gy ) || !fits( main, zone, bx, by, z ) )
                return false;
            const int g = tileOf( gx, gy, z ), s = tileOf( sx, sy, z );
            if ( w->own[g] != zone || w->own[s] != zone || w->tier[s] == HARD || w->tier[g] > FREE || w->tier[s] > FREE || w->tier[g] == HARD || w->danger[g] )
                return false;
            if ( shut )
                for ( int i = 0; i < 9; ++i )
                    if ( const int cx = gx + i % 3 - 1, cy = gy + i / 3 - 1; inside( cx, cy ) && w->tier[tileOf( cx, cy, z )] == FREE )
                        return false;
            if ( zone == SEA && !picked( main.id ) ) /* a boat gets around it */
                for ( int i = 0; i < 48; ++i )
                    for ( int k = 0; k < 9 && main.block[i / 8] >> i % 8 & 1; ++k )
                        if ( const int cx = bx - i % 8 + k % 3 - 1, cy = by - i / 8 + k / 3 - 1; !inside( cx, cy ) || w->own[tileOf( cx, cy, z )] != SEA || w->tier[tileOf( cx, cy, z )] != SOFT )
                            return false;
            undos = 0;
            lay( main, bx, by, z );
            /* the others beside the guard, or beside the door: not in front of it */
            int cell[4], cells = 0;
            for ( int i = 0; i < 9 && p.items > 1; ++i ) {
                const int u = i % 3 - 1, v = i / 3 - 1;
                if ( ( !u && !v ) || u * dx + v * dy > 0 || !inside( gx + u, gy + v ) )
                    continue;
                const int t = tileOf( gx + u, gy + v, z );
                if ( w->own[t] == zone && w->tier[t] == SOFT && !w->danger[t] && cells < 4 )
                    cell[cells++] = t;
            }
            if ( cells < p.items - 1 )
                return back(), false;
            for ( int i = cells - 1; i > 0; --i )
                std::swap( cell[i], cell[roll( i + 1 )] );
            for ( int i = 1; i < p.items; ++i ) {
                const Form & f = w->form[p.form[i]];
                if ( !( f.soils >> w->tile[cell[i - 1]].terrain & 1 ) )
                    return back(), false;
                set( cell[i - 1], ITEM );
            }
            if ( shut ) { /* nobody comes to it but by the guard */
                const int n = undos;
                for ( int i = 0; i < n; ++i ) {
                    if ( w->tier[undo[i].at] != ITEM )
                        continue;
                    const int tx = undo[i].at % w->area % w->size, ty = undo[i].at % w->area / w->size;
                    for ( int k = 0; k < 9; ++k ) {
                        const int cx = tx + k % 3 - 1, cy = ty + k / 3 - 1;
                        if ( !inside( cx, cy ) || ( p.border ? cx == gx && cy == gy : abs( cx - gx ) < 2 && abs( cy - gy ) < 2 && ( cx - gx ) * dx + ( cy - gy ) * dy >= 0 ) ) /* monsters watch the tiles beside them, a border guard his own */
                            continue;
                        const int t = tileOf( cx, cy, z );
                        if ( w->tier[t] == FREE )
                            return back(), false;
                        if ( w->tier[t] == SOFT && w->own[t] == zone )
                            set( t, HARD );
                    }
                }
                set( g, FULL );
            }
            if ( zone != SEA ) {
                Zone & q = w->plan.zone[zone];
                const bool first = q.heart == 0xFFFF;
                if ( first )
                    q.heart = static_cast<uint16_t>( s );
                else if ( w->tier[s] != FREE && !way( s, zone, FREE, false, true ) )
                    return back(), false;
                w->tier[s] = FREE;
            }
            else if ( w->tier[s] != SOFT )
                return back(), false;
            /* it is here */
            p.x = x, p.y = y, p.z = z, p.ex = sx, p.ey = sy;
            mark( x, y, z );
            if ( Object * const o = give( p.item[0], p.form[0], bx, by, z ) )
                o->owner = p.owner;
            for ( int i = 1; i < p.items; ++i )
                give( p.item[i], p.form[i], cell[i - 1] % w->area % w->size, cell[i - 1] % w->area / w->size, z );
            if ( p.border ) {
                const int form = formOf( GUARD, p.border - 1, w->tile[g].terrain );
                if ( form < 0 )
                    w->wrong = "a border guard that is not there";
                else
                    put( form, gx, gy, z );
            }
            else if ( p.strength && !sentry( gx, gy, z, zone, p.strength, p.temper ) )
                w->wrong = "a guard that is not there";
            undos = 0;
            return true;
        }

        bool looks( Pile & p, const int soil )
        {
            for ( int i = 0; i < p.items; ++i )
                if ( ( p.form[i] = formOf( p.item[i].id, p.item[i].sub, soil ) ) < 0 || w->form[p.form[i]].vx < 0 )
                    return false;
            return p.items > 0;
        }

        /* the best of some places: far from others (least: at least so, squared), or near to a point */
        bool place( Pile & p, const int zone, const int tries, const int least, const int px = -1, const int py = -1 )
        {
            const int row = zone == SEA ? w->plan.zones : zone, from = w->zoneAt[row], many = w->zoneAt[row + 1] - from;
            const int soil = zone == SEA ? +WATERS : w->plan.zone[zone].soil;
            if ( !many || !looks( p, soil ) )
                return false;
            const bool turns = picked( p.item[0].id );
            struct
            {
                int score, at;
            } best[12];
            int n = 0;
            const Form & f = w->form[p.form[0]];
            for ( int i = 0; i < tries; ++i ) {
                const int t = w->order[from + ( tries >= many ? i : roll( many ) )];
                if ( i >= many )
                    break;
                if ( w->tier[t] != SOFT || w->near[t] < least )
                    continue;
                const int x = t % w->area % w->size, y = t % w->area / w->size;
                if ( !fits( f, zone, x + f.vx, y + f.vy, t / w->area ) )
                    continue;
                const int score = px >= 0 ? 100000 - ( x - px ) * ( x - px ) - ( y - py ) * ( y - py ) : w->near[t] * 4 + roll( 8 );
                if ( n == 12 && best[11].score >= score )
                    continue;
                int k = n < 12 ? n++ : 11;
                for ( ; k > 0 && best[k - 1].score < score; --k )
                    best[k] = best[k - 1];
                best[k] = { score, t };
            }
            for ( int i = 0; i < n; ++i ) {
                const int t = best[i].at, x = t % w->area % w->size, y = t % w->area / w->size;
                const int first = turns ? roll( 4 ) : 0;
                for ( int d = 0; d < ( turns ? 4 : 1 ); ++d )
                    if ( pileAt( p, zone, x, y, t / w->area, ( first + d ) & 3 ) )
                        return true;
            }
            return false;
        }
        bool placeOne( const int id, const int sub, const int zone, const int strength, const int tries, const int least, const int px, const int py, Pile & p, const int owner = 255, const int border = 0 )
        {
            memset( &p, 0, sizeof p );
            p.item[0].id = static_cast<uint8_t>( id );
            p.item[0].sub = static_cast<uint8_t>( sub );
            p.items = 1;
            p.strength = strength;
            p.temper = 3;
            p.owner = static_cast<uint8_t>( owner );
            p.border = static_cast<uint8_t>( border );
            return place( p, zone, tries, least, px, py );
        }
        void node( const int zone, const int x, const int y, const int z )
        {
            if ( w->nodes[zone] < 24 )
                w->node[zone][w->nodes[zone]++] = static_cast<uint16_t>( tileOf( x, y, z ) );
        }

        /* ---- towns ---- */
        void towns( const int zone )
        {
            Zone & z = w->plan.zone[zone];
            int want[2][2];
            for ( int k = 0; k < 2; ++k )
                for ( int i = 0; i < 2; ++i ) { /* more of them where there is much room */
                    const int more = z.towns[k][2 + i] * z.area;
                    want[k][i] = z.towns[k][i] + std::min( more / 4000 + ( roll( 4000 ) < more % 4000 ), 2 );
                }
            if ( z.owner < 8 && !want[0][1] ) {
                want[0][1] = 1;
                want[0][0] = std::max( 0, want[0][0] - 1 );
            }
            bool first = true;
            for ( int k = 0; k < 2; ++k )
                for ( int i = 1; i >= 0; --i )
                    for ( int n = 0; n < want[k][i]; ++n ) {
                        const int type = first || z.alike || !z.types ? z.town : oneOf( z.types );
                        Pile p;
                        const bool main = first;
                        const bool ok = main ? placeOne( TOWN, type, zone, 0, 100000, 0, static_cast<int>( z.x ), static_cast<int>( z.y ), p, k ? 255 : z.owner )
                                             : placeOne( TOWN, type, zone, 0, 100000, 40, -1, -1, p, k ? 255 : z.owner );
                        if ( !ok ) {
                            if ( !k && main )
                                w->wrong = "no room for a player's town";
                            continue;
                        }
                        w->object[w->objects - 1].many = i; /* with a fort */
                        if ( main )
                            w->object[w->objects - 1].what = 1; /* the main one */
                        first = false;
                        for ( int d = -1; d < 2; ++d ) /* its square */
                            if ( const int t = tileOf( p.ex + d, p.ey, p.z ); inside( p.ex + d, p.ey ) && w->own[t] == zone && w->tier[t] == SOFT )
                                w->tier[t] = FREE;
                        node( zone, p.ex, p.ey, p.z );
                    }
            if ( first && z.heart == 0xFFFF ) { /* no town: its net begins in the middle */
                int best = 1 << 30, at = -1;
                for ( int i = w->zoneAt[zone]; i < w->zoneAt[zone + 1]; ++i ) {
                    const int t = w->order[i], x = t % w->area % w->size - static_cast<int>( z.x ), y = t % w->area / w->size - static_cast<int>( z.y );
                    if ( w->tier[t] == SOFT && x * x + y * y < best ) {
                        best = x * x + y * y;
                        at = t;
                    }
                }
                if ( at < 0 )
                    w->wrong = "a zone without room";
                else
                    join( at, zone );
            }
        }

        /* ---- the ways between the zones ---- */
        int tent( Link & l ) /* where a border guard is to stand: his tent is with the first one. His colour + 1; 0: there is none */
        {
            const int sub = roll( 8 );
            Pile p;
            if ( l.border && !placeOne( TENT, sub, l.a, strengthFor( std::max<int>( l.value, 3000 ), 1 ), 400, 30, -1, -1, p ) ) {
                l.border = false;
                l.value = std::max<uint16_t>( l.value, 5000 ); /* somebody else then */
            }
            return l.border ? sub + 1 : 0;
        }
        bool gap( Link & l ) /* through the rims of two neighbours */
        {
            const Zone & a = w->plan.zone[l.a];
            const int n = w->size, z = a.level;
            const auto soft = [&]( const int t, const int zone ) { return w->own[t] == zone && ( w->tier[t] == SOFT || w->tier[t] == FREE ) && !w->danger[t]; };
            const auto rim = [&]( const int t, const int zone ) { return w->own[t] == zone && w->tier[t] == HARD; };
            struct Way
            {
                int in, a, b, out;
            };
            const auto wayAt = [&]( const int x, const int y, const int d, Way & to ) {
                const int dx = ( d == 0 ) - ( d == 1 ), dy = ( d == 2 ) - ( d == 3 );
                if ( !inside( x - dx, y - dy ) || !inside( x + 2 * dx, y + 2 * dy ) )
                    return false;
                to = { tileOf( x - dx, y - dy, z ), tileOf( x, y, z ), tileOf( x + dx, y + dy, z ), tileOf( x + 2 * dx, y + 2 * dy, z ) };
                if ( !soft( to.in, l.a ) || !rim( to.a, l.a ) || !rim( to.b, l.b ) || !soft( to.out, l.b ) )
                    return false;
                /* nothing opens beside it */
                for ( int s = -1; s < 2; s += 2 )
                    for ( int k = 0; k < 2; ++k ) {
                        const int cx = x + k * dx + s * dy, cy = y + k * dy + s * dx;
                        if ( inside( cx, cy ) && w->tier[tileOf( cx, cy, z )] != HARD )
                            return false;
                    }
                return true;
            };
            for ( int turn = 0; turn < 3; ++turn ) {
                Way best = {}, is;
                int score = -1, bx = 0, by = 0, bd = 0;
                for ( int i = w->zoneAt[l.a]; i < w->zoneAt[l.a + 1]; ++i ) {
                    const int t = w->order[i], x = t % w->area % n, y = t % w->area / n;
                    if ( w->tier[t] != HARD )
                        continue;
                    for ( int d = 0; d < 4; ++d )
                        if ( wayAt( x, y, d, is ) )
                            if ( const int s = std::min<int>( w->near[t], 100 ) * 2 + roll( 150 ); s > score ) {
                                score = s;
                                best = is;
                                bx = x, by = y, bd = d;
                            }
                }
                if ( score < 0 )
                    return false;
                if ( !join( best.in, l.a ) )
                    continue;
                if ( !join( best.out, l.b ) )
                    continue;
                const int dx = ( bd == 0 ) - ( bd == 1 ), dy = ( bd == 2 ) - ( bd == 3 );
                w->tier[best.a] = w->tier[best.b] = FREE;
                mark( bx, by, z );
                const int colour = tent( l ), form = colour ? formOf( GUARD, colour - 1, w->tile[best.a].terrain ) : -1;
                if ( form >= 0 ) {
                    put( form, bx, by, z );
                    w->tier[best.a] = ITEM;
                }
                else if ( const int s = strengthFor( l.value, 1 ); s && !sentry( bx, by, z, l.a, s, 3 ) )
                    w->wrong = "a guard that is not there";
                w->tile[best.a].road = w->tile[best.b].road = 0;
                node( l.a, bx - dx, by - dy, z );
                node( l.b, bx + 2 * dx, by + 2 * dy, z );
                if ( w->nodes[l.a] && w->nodes[l.b] ) { /* the road goes on over the rims */
                    w->tile[best.a].road = w->tile[best.b].road = 3;
                }
                for ( int side = -1; side < 2 && l.wide; side += 2 )
                    for ( int i = 1; i < 5; ++i ) { /* lane by lane, each beside the one before */
                        const int off = i * side, cx = bx + off * dy, cy = by + off * dx;
                        if ( !inside( cx - dx, cy - dy ) || !inside( cx + 2 * dx, cy + 2 * dy ) )
                            break;
                        const int q[4] = { tileOf( cx - dx, cy - dy, z ), tileOf( cx, cy, z ), tileOf( cx + dx, cy + dy, z ), tileOf( cx + 2 * dx, cy + 2 * dy, z ) };
                        if ( !soft( q[0], l.a ) || !rim( q[1], l.a ) || !rim( q[2], l.b ) || !soft( q[3], l.b ) )
                            break;
                        for ( const int t : q )
                            w->tier[t] = FREE;
                    }
                return true;
            }
            return false;
        }

        bool stairs( Link & l ) /* one above the other: a gate at the same place on both levels */
        {
            const bool down = w->plan.zone[l.a].level == 0;
            const int up = down ? l.a : l.b, low = down ? l.b : l.a;
            const int f[2] = { formOf( GATE, 0, w->plan.zone[up].soil ), formOf( GATE, 0, w->plan.zone[low].soil ) };
            if ( f[0] < 0 || f[1] < 0 )
                return false;
            const int border = tent( l ), strength = strengthFor( l.value, 1 );
            struct
            {
                int score, at;
            } best[10];
            int n = 0;
            const Form & form = w->form[f[0]];
            for ( int i = w->zoneAt[up]; i < w->zoneAt[up + 1]; ++i ) {
                const int t = w->order[i];
                if ( w->own[t + w->area] != low || w->tier[t] != SOFT || w->tier[t + w->area] != SOFT )
                    continue;
                const int x = t % w->size, y = t / w->size;
                if ( !fits( form, up, x + form.vx, y + form.vy, 0 ) || !fits( w->form[f[1]], low, x + form.vx, y + form.vy, 1 ) )
                    continue;
                const int score = std::min( w->near[t], w->near[t + w->area] ) + roll( 60 );
                if ( n == 10 && best[9].score >= score )
                    continue;
                int k = n < 10 ? n++ : 9;
                for ( ; k > 0 && best[k - 1].score < score; --k )
                    best[k] = best[k - 1];
                best[k] = { score, t };
            }
            for ( int i = 0; i < n; ++i ) {
                const int x = best[i].at % w->size, y = best[i].at / w->size;
                Pile p[2];
                memset( p, 0, sizeof p );
                bool ok = true;
                const int objects = w->objects;
                for ( int k = 0; k < 2 && ok; ++k ) {
                    p[k].item[0].id = GATE;
                    p[k].items = 1;
                    p[k].form[0] = f[k];
                    p[k].owner = 255;
                    p[k].strength = k ? 0 : strength;
                    p[k].border = static_cast<uint8_t>( k ? 0 : border );
                    p[k].temper = 3;
                    ok = pileAt( p[k], k ? low : up, x, y, k, 0 );
                }
                if ( ok ) {
                    node( up, p[0].ex, p[0].ey, 0 );
                    node( low, p[1].ex, p[1].ey, 1 );
                    return true;
                }
                w->guards -= !border && w->objects > objects + 1;
                w->objects = objects; /* the upper one was there already: it goes, its place stays closed */
            }
            return false;
        }

        bool stones( Link & l, int & used ) /* two monoliths */
        {
            if ( used >= 8 )
                return false;
            const int border = tent( l ), strength = strengthFor( l.value, 1 );
            Pile p;
            for ( int k = 0; k < 2; ++k ) {
                const int zone = k ? l.b : l.a;
                bool ok = false;
                for ( int least = 60; least >= 0 && !ok; least -= 20 )
                    ok = placeOne( MONOLITH, used, zone, k ? 0 : strength, 3000, least, -1, -1, p, 255, k ? 0 : border );
                if ( !ok ) {
                    if ( k )
                        w->wrong = "half of a monolith";
                    return false;
                }
                node( zone, p.ex, p.ey, p.z );
            }
            ++used;
            return true;
        }

        /* the pieces of the sea, the biggest eight: their numbers in kept[], 255 is a puddle */
        void seas()
        {
            memset( w->kept, 255, w->all );
            w->seas = 0;
            const int from = w->zoneAt[w->plan.zones], to = w->zoneAt[w->plan.zones + 1];
            uint16_t * const line = w->queue[0];
            for ( int least = 1500; least >= 60; least /= 5 ) {
                ++w->round;
                for ( int i = from; i < to && w->seas < 8; ++i ) {
                    if ( w->seen[w->order[i]] == w->round || w->kept[w->order[i]] != 255 )
                        continue;
                    int n = 0;
                    line[n++] = w->order[i];
                    w->seen[w->order[i]] = w->round;
                    for ( int k = 0; k < n; ++k )
                        for ( int d = 0; d < 4; ++d )
                            if ( const int cx = line[k] % w->size + ( d == 0 ) - ( d == 1 ), cy = line[k] / w->size + ( d == 2 ) - ( d == 3 ); inside( cx, cy ) )
                                if ( const int c = cy * w->size + cx; w->own[c] == SEA && w->seen[c] != w->round ) {
                                    w->seen[c] = w->round;
                                    line[n++] = static_cast<uint16_t>( c );
                                }
                    if ( n < least )
                        continue;
                    for ( int k = 0; k < n; ++k )
                        w->kept[line[k]] = static_cast<uint8_t>( w->seas );
                    ++w->seas;
                }
            }
        }

        /* a dock at the coast of this sea and a place to land; a boat does the rest */
        bool harbour( const int zone, const int sea, const int value )
        {
            Zone & z = w->plan.zone[zone];
            if ( z.shore >> sea & 1 )
                return true;
            const int form = formOf( DOCK, 0, z.soil );
            if ( form < 0 || z.level )
                return false;
            const Form & f = w->form[form];
            const int from = w->zoneAt[zone], many = w->zoneAt[zone + 1] - from;
            const auto wet = [&]( const int x, const int y ) { return inside( x, y ) && w->kept[tileOf( x, y, 0 )] == sea && w->tier[tileOf( x, y, 0 )] == SOFT; };
            /* a place to land is there first: nobody is to be shut in */
            const auto lands = [&]( const int t ) {
                const int x = t % w->size, y = t / w->size;
                return ( w->tier[t] == SOFT || w->tier[t] == FREE ) && !w->danger[t] && ( wet( x + 1, y ) || wet( x - 1, y ) || wet( x, y + 1 ) || wet( x, y - 1 ) );
            };
            bool built = false;
            for ( int i = 0, first = roll( many ); i < many && !built; ++i ) {
                const int t = w->order[from + ( first + i ) % many], x = t % w->size, y = t / w->size;
                if ( w->tier[t] != SOFT || !( wet( x - 2, y ) || wet( x + 2, y ) ) || !fits( f, zone, x + f.vx, y + f.vy, 0 ) )
                    continue;
                Pile p;
                memset( &p, 0, sizeof p );
                p.item[0].id = DOCK;
                p.items = 1;
                p.form[0] = form;
                p.owner = 255;
                p.strength = strengthFor( value, 1 );
                p.temper = 3;
                if ( pileAt( p, zone, x, y, 0, 0 ) ) {
                    built = true;
                    node( zone, p.ex, p.ey, 0 );
                }
            }
            int landings = 0;
            for ( int i = 0, first = roll( many ); i < many && landings < 3 && built; ++i ) {
                const int t = w->order[from + ( first + i ) % many];
                if ( lands( t ) && join( t, zone ) ) {
                    ++landings;
                    i += many / 4;
                }
            }
            if ( landings )
                z.shore = static_cast<uint8_t>( z.shore | 1 << sea );
            return landings > 0;
        }
        bool ferry( const Link & l )
        {
            const Plan & p = w->plan;
            for ( int s = 0; s < w->seas; ++s ) {
                bool coast[2] = {};
                for ( int k = 0; k < 2; ++k )
                    for ( int i = w->zoneAt[k ? l.b : l.a]; i < w->zoneAt[( k ? l.b : l.a ) + 1] && !coast[k]; ++i )
                        if ( const int t = w->order[i], x = t % w->size; !p.zone[l.a].level && !p.zone[l.b].level )
                            coast[k] = ( x + 1 < w->size && w->kept[t + 1] == s ) || ( x && w->kept[t - 1] == s );
                if ( coast[0] && coast[1] && harbour( l.a, s, l.value ) && harbour( l.b, s, l.value ) )
                    return true;
            }
            return false;
        }
        /* a sea that nobody gets to has nothing */
        void shores()
        {
            const Plan & p = w->plan;
            uint8_t has = 0;
            for ( int i = 0; i < p.zones; ++i )
                has |= p.zone[i].shore;
            for ( int s = 0; s < w->seas; ++s )
                for ( int i = 0, first = roll( p.zones ); i < p.zones && !( has >> s & 1 ); ++i )
                    if ( const int zone = ( first + i ) % p.zones; !p.zone[zone].level && harbour( zone, s, 3000 ) )
                        has |= static_cast<uint8_t>( 1 << s );
            for ( int i = w->zoneAt[p.zones]; i < w->zoneAt[p.zones + 1]; ++i )
                if ( const int t = w->order[i]; w->kept[t] == 255 || !( has >> w->kept[t] & 1 ) )
                    w->tier[t] = HARD;
        }

        void links()
        {
            Plan & p = w->plan;
            int used = 0;
            for ( int pass = 0; pass < 2; ++pass ) /* the narrow ones first */
                for ( int i = 0; i < p.links; ++i ) {
                    Link & l = p.link[i];
                    if ( l.done || ( !pass && l.wide ) )
                        continue;
                    const Zone &a = p.zone[l.a], &b = p.zone[l.b];
                    l.done = a.level == b.level ? gap( l ) : stairs( l );
                    if ( !l.done && w->wish.water && !a.level && !b.level )
                        l.done = ferry( l );
                    if ( !l.done )
                        l.done = stones( l, used );
                    alive();
                }
            /* players that nobody stands between, by the template's own will */
            uint8_t set[ZONES];
            for ( int i = 0; i < p.zones; ++i )
                set[i] = static_cast<uint8_t>( i );
            for ( int i = 0; i < p.links; ++i )
                if ( const Link & l = p.link[i]; l.done && !l.border && !strengthFor( l.value, 1 ) )
                    for ( int k = 0, was = set[l.a], is = set[l.b]; k < p.zones; ++k )
                        set[k] = static_cast<uint8_t>( set[k] == was ? is : set[k] );
            w->open = 0;
            for ( int i = 0; i < p.zones; ++i )
                for ( int k = 0; k < i; ++k )
                    w->open += p.zone[i].owner < 8 && p.zone[k].owner < 8 && set[i] == set[k];
            /* what is not joined at all is a map that is not to be played */
            bool in[ZONES] = { true };
            int n = 1;
            for ( bool more = true; more; ) {
                more = false;
                for ( int i = 0; i < p.links; ++i )
                    if ( const Link & l = p.link[i]; l.done && in[l.a] != in[l.b] ) {
                        in[l.a] = in[l.b] = more = true;
                        ++n;
                    }
            }
            if ( n < p.zones )
                w->wrong = "zones that nothing joins";
        }

        /* ---- mines ---- */
        void mines( const int zone )
        {
            Zone & z = w->plan.zone[zone];
            static const uint16_t worth[7] = { 1500, 3500, 1500, 3500, 3500, 3500, 7000 };
            uint8_t want[7];
            for ( int i = 0; i < 7; ++i ) {
                const int more = z.moreMines[i] * z.area;
                want[i] = static_cast<uint8_t>( z.mines[i] + std::min( more / 1200 + ( roll( 1200 ) < more % 1200 ), 3 ) );
            }
            const int hx = z.heart % w->area % w->size, hy = z.heart % w->area / w->size;
            for ( int turn = 0; turn < 8; ++turn )
                for ( int k = 0; k < 7; ++k ) {
                    static const uint8_t order[7] = { 0, 2, 1, 3, 4, 5, 6 };
                    const int i = order[k];
                    if ( want[i] <= turn )
                        continue;
                    Pile p;
                    memset( &p, 0, sizeof p );
                    p.item[0].id = MINE;
                    p.item[0].sub = static_cast<uint8_t>( i );
                    p.items = 1 + ( z.strength ? roll( 3 ) : 0 );
                    for ( int n = 1; n < p.items; ++n ) {
                        p.item[n].id = GOODS;
                        p.item[n].sub = static_cast<uint8_t>( i );
                    }
                    p.owner = 255;
                    p.temper = 2;
                    p.strength = z.strength ? strengthFor( worth[i], z.strength - 1 ) : 0;
                    const bool close = !turn && ( i == 0 || i == 2 ) && z.owner < 8;
                    bool ok = false;
                    for ( int least = close ? 25 : 70; least >= 9 && !ok; least -= 15 ) {
                        ok = close ? place( p, zone, 100000, least, hx, hy ) : place( p, zone, 500, least );
                        if ( least < 40 )
                            p.items = 1;
                    }
                    if ( ok )
                        node( zone, p.ex, p.ey, p.z );
                    else if ( close && w->turn < 9 )
                        w->wrong = "no room for a player's first mines";
                }
        }

        /* no soft tile is far from the net */
        void net( const int zone )
        {
            const int from = w->zoneAt[zone], to = w->zoneAt[zone + 1], far = w->plan.zone[zone].strength ? 6 : 5;
            uint16_t * const line = w->queue[0];
            for ( int turn = 0; turn < 300; ++turn ) {
                ++w->round;
                int n = 0;
                for ( int i = from; i < to; ++i )
                    if ( w->tier[w->order[i]] == FREE ) {
                        w->seen[w->order[i]] = w->round;
                        w->cost[w->order[i]] = 0;
                        line[n++] = w->order[i];
                    }
                int count = 0, at = -1;
                for ( int i = 0; i < n; ++i ) {
                    const int t = line[i], x = t % w->area % w->size, y = t % w->area / w->size, z = t / w->area;
                    if ( w->cost[t] >= far && !w->danger[t] && !roll( ++count ) )
                        at = t;
                    for ( int k = 0; k < 9; ++k )
                        if ( const int cx = x + k % 3 - 1, cy = y + k / 3 - 1; inside( cx, cy ) )
                            if ( const int c = tileOf( cx, cy, z ); w->own[c] == zone && w->tier[c] == SOFT && w->seen[c] != w->round ) {
                                w->seen[c] = w->round;
                                w->cost[c] = static_cast<uint16_t>( w->cost[t] + 1 );
                                line[n++] = static_cast<uint16_t>( c );
                            }
                }
                if ( at < 0 || !way( at, zone, FREE, false, true ) )
                    return;
            }
        }

        void roads( const int zone )
        {
            const int n = w->nodes[zone];
            for ( int i = 0; i < n; ++i ) {
                const int t = w->node[zone][i];
                if ( w->tile[t].road )
                    continue;
                const bool big = i < 1 || w->plan.zone[zone].owner < 8 || i % 2;
                if ( !i || !way( t, zone, big ? 3 : 1, true, true ) )
                    w->tile[t].road = 3;
                w->tile[t].road = big ? 3 : 1;
            }
        }

        /* ---- treasures ---- */
        void lootOf( const int zone )
        {
            const bool sea = zone == SEA;
            const Zone & z = w->plan.zone[sea ? 0 : zone];
            const int soil = sea ? +WATERS : z.soil;
            w->loots = 0;
            const auto add = [&]( const int id, const int sub, const int value, const int often, const int most, const int what = 0, const int who = 0, const int many = 0, const int limit = -1 ) {
                if ( w->loots >= LOOTS || value <= 0 )
                    return;
                bool there = false;
                for ( int i = 0; i < w->forms && !there; ++i )
                    there = w->form[i].id == id && w->form[i].sub == sub && ( sea ? w->form[i].soils & w->form[i].homes : w->form[i].soils ) >> soil & 1;
                if ( there )
                    w->loot[w->loots++] = { static_cast<uint8_t>( id ), static_cast<uint8_t>( sub ), static_cast<uint8_t>( what ), static_cast<uint8_t>( most ), static_cast<uint16_t>( often ), static_cast<uint16_t>( who ), value, many, static_cast<int8_t>( limit ) };
            };
            for ( int i = 0; i < SPOILS_; ++i ) {
                const Spoil & s = SPOILS[i];
                if ( !s.map || w->left[i] )
                    add( s.id, s.sub, s.value, s.often, s.zone ? s.zone : 255, 0, 0, 0, s.map ? i : -1 );
            }
            inOrder( w->loot, w->loot + w->loots, []( const Loot & a, const Loot & b ) { return a.value < b.value; } );
            if ( sea )
                return;
            int same = 0;
            for ( int i = 0; i < w->plan.zones; ++i )
                same += w->plan.zone[i].town == z.town;
            /* the homes of those who are at home here */
            for ( int sub = 0; sub < 80; ++sub ) {
                const int who = w->figures.home[sub];
                bool native = false;
                for ( const auto & l : TOWNS[z.town].creature )
                    native |= l[0] == who;
                if ( native && sub != 7 && sub != 13 && sub != 16 && sub != 47 )
                    add( HOME, sub, static_cast<int>( w->figures.value[who] * w->figures.growth[who] * ( 1 + static_cast<float>( same ) / static_cast<float>( w->plan.zones ) + static_cast<float>( same ) * .5f ) ), 40, 2 );
            }
            for ( int i = 1; i < 5; ++i ) {
                add( BOX, 0, i * 5000, 5, 255, GIVES_GOLD, 0, i * 5000 );
                add( BOX, 0, i * 6000, 20, 255, GIVES_EXPERIENCE, 0, i * 5000 );
            }
            static const uint16_t tier[7] = { 5000, 7000, 9000, 12000, 16000, 21000, 27000 };
            for ( int i = 0; i < 14; ++i ) {
                const int who = TOWNS[z.town].creature[i / 2][i % 2], value = w->figures.value[who];
                int many = value ? tier[i / 2] / value : 0;
                many = many > 50 ? ( many + 5 ) / 10 * 10 : many > 12 ? ( many + 2 ) / 5 * 5 : many > 5 ? ( many + 1 ) / 2 * 2 : many;
                if ( many )
                    add( BOX, 0, static_cast<int>( value * many * ( 1 + static_cast<float>( same ) / static_cast<float>( w->plan.zones ) ) ), 3, 255, GIVES_ARMY, who, many );
            }
            for ( int i = 1; i <= 5; ++i )
                add( BOX, 0, ( i + 1 ) * 2500, 2, 255, GIVES_LEVEL, i, 12 );
            for ( int i = 0; i < 4; ++i )
                add( BOX, 0, 15000, 2, 255, GIVES_SCHOOL, i, 15 );
            add( BOX, 0, 30000, 2, 255, GIVES_ALL, 0, 60 );
            static const uint16_t cell[5] = { 2500, 5000, 10000, 20000, 30000 }, scroll[5] = { 500, 2000, 3000, 4000, 5000 };
            static const int32_t served[5] = { 0, 5000, 15000, 90000, 500000 };
            for ( int i = 0; i < 5; ++i ) {
                add( PRISON, 0, cell[i], 30, 1, 0, 0, served[i] );
                add( SCROLL, 0, scroll[i], 30, 255, 0, i + 1 );
            }
            inOrder( w->loot, w->loot + w->loots, []( const Loot & a, const Loot & b ) { return a.value < b.value; } );
        }

        bool settle( Loot & l ) /* what is left to chance in it */
        {
            if ( l.id == SCROLL ) {
                int n = 0, what = -1;
                for ( int i = 0; i < 70; ++i )
                    if ( w->figures.level[i] == l.who && !roll( ++n ) )
                        what = i;
                l.many = what;
                return what >= 0;
            }
            if ( l.id == PRISON ) {
                int n = 0, who = -1;
                for ( int i = 0; i < 144; ++i ) /* not those of the campaigns */
                    if ( !( w->prison[i / 8] >> i % 8 & 1 ) && !memchr( w->wish.hero, i, 8 ) && !roll( ++n ) )
                        who = i;
                if ( who < 0 )
                    return false;
                l.who = static_cast<uint16_t>( who );
                w->prison[who / 8] |= static_cast<uint8_t>( 1 << who % 8 );
            }
            return true;
        }

        void treasures( const int zone )
        {
            const bool sea = zone == SEA;
            const int row = sea ? w->plan.zones : zone, size = w->zoneAt[row + 1] - w->zoneAt[row];
            struct
            {
                int low, high, many;
            } tier[3] = { { 4000, 12000, 1 }, { 1000, 4000, 3 }, { 100, 1000, 6 } }; /* the sea's */
            const Zone & z = w->plan.zone[sea ? 0 : zone];
            if ( !sea )
                for ( int i = 0; i < 3; ++i )
                    tier[i] = { z.loot[i].low, z.loot[i].high, z.loot[i].many };
            std::sort( tier, tier + 3, []( const auto & a, const auto & b ) { return a.high > b.high; } );
            static const uint16_t guarded[5] = { 6500, 4167, 3000, 1833, 1333 };
            const int rel = std::max( 0, z.strength - 1 ), safe = guarded[std::max( 0, std::min( rel + w->wish.strength, 4 ) )];
            lootOf( zone );
            int dense = 0;
            for ( const auto & t : tier ) {
                dense += t.many;
                const int count = size * t.many / 400;
                const int least = dense ? std::max( 1, static_cast<int>( sqrtf( static_cast<float>( std::min( t.low, 30000 ) ) / 10.f / static_cast<float>( dense ) ) ) ) : 0; /* squared, as near[] is */
                for ( int i = 0; i < count; ++i ) {
                    Pile p;
                    memset( &p, 0, sizeof p );
                    int chosen[6];
                    const int most = between( t.low, t.high );
                    int value = 0;
                    bool big = false;
                    while ( p.items < 5 && value <= most - 100 ) {
                        const int room = most - value;
                        int sum = 0, at = -1;
                        for ( int k = 0; k < w->loots && w->loot[k].value <= room; ++k ) {
                            const Loot & l = w->loot[k];
                            if ( l.value * 4 < room || !l.zone || ( l.limit >= 0 && !w->left[l.limit] ) || ( !picked( l.id ) && ( big || ( sea && p.items ) ) ) )
                                continue;
                            sum += l.often;
                            if ( roll( sum ) < l.often )
                                at = k;
                        }
                        if ( at < 0 )
                            break;
                        Loot & l = w->loot[at];
                        --l.zone;
                        if ( l.limit >= 0 )
                            --w->left[l.limit];
                        value += l.value;
                        int k = p.items++;
                        if ( !picked( l.id ) ) { /* the big one is the first */
                            for ( ; k > 0; --k ) {
                                p.item[k] = p.item[k - 1];
                                chosen[k] = chosen[k - 1];
                            }
                            big = true;
                        }
                        p.item[k] = l;
                        chosen[k] = at;
                        if ( value >= t.low && roll( 2 ) )
                            break;
                    }
                    bool ok = p.items > 0;
                    for ( int k = 0; k < p.items; ++k )
                        ok &= settle( p.item[k] );
                    p.owner = 255;
                    p.temper = between( 1, 3 );
                    p.strength = !sea && z.strength && value > safe ? strengthFor( value, rel ) : 0;
                    if ( !ok || !place( p, zone, 160, least ) )
                        for ( int k = 0; k < p.items; ++k ) {
                            ++w->loot[chosen[k]].zone;
                            if ( const int limit = w->loot[chosen[k]].limit; limit >= 0 )
                                ++w->left[limit];
                            if ( p.item[k].id == PRISON )
                                w->prison[p.item[k].who / 8] &= static_cast<uint8_t>( ~( 1 << p.item[k].who % 8 ) );
                        }
                }
                alive();
            }
        }

        /* a seer wants an artifact that lies in another zone with a guard */
        void seers()
        {
            static const uint16_t worth[4] = { 2000, 5333, 8666, 12000 }, gives[4] = { 5000, 10000, 15000, 20000 };
            const Plan & p = w->plan;
            for ( int i = 0; i < p.zones && w->askeds < 16; ++i ) {
                if ( p.zones < 3 || roll( 5 ) > 1 )
                    continue;
                const int other = ( i + 1 + roll( p.zones - 1 ) ) % p.zones, k = roll( 4 );
                int art = 0, n = 0;
                for ( int a = 7; a < 127; ++a )
                    if ( !( w->wanted[a / 8] >> a % 8 & 1 ) && formOf( ART, a, DIRT ) >= 0 && !roll( ++n ) )
                        art = a;
                Pile q;
                if ( !art || !placeOne( ART, art, other, strengthFor( worth[k], 1 ), 400, 12, -1, -1, q ) )
                    continue;
                w->wanted[art / 8] |= static_cast<uint8_t>( 1 << art % 8 );
                if ( placeOne( SEER, roll( 3 ), i, 0, 400, 16, -1, -1, q ) ) {
                    Object & o = w->object[w->objects - 1];
                    o.who = static_cast<uint16_t>( art );
                    o.what = roll( 2 ) ? GIVES_GOLD : GIVES_EXPERIENCE;
                    o.many = gives[k];
                    ++w->askeds;
                }
            }
        }

        /* ---- what is left ---- */
        void obstacles()
        {
            const int n = w->size;
            /* some of the soft tiles stay open: a smooth noise */
            uint8_t noise[2][20][20];
            for ( auto & level : noise )
                for ( auto & line : level )
                    for ( uint8_t & i : line )
                        i = static_cast<uint8_t>( roll( 256 ) );
            for ( int i = 0; i < w->all; ++i ) {
                if ( w->tier[i] != SOFT || w->own[i] == SEA )
                    continue;
                const int x = i % w->area % n, y = i % w->area / n, z = i / w->area;
                bool beside = false;
                for ( int k = 0; k < 9; ++k )
                    if ( const int cx = x + k % 3 - 1, cy = y + k / 3 - 1; inside( cx, cy ) )
                        beside |= w->tier[tileOf( cx, cy, z )] == FREE;
                const int fx = x % 8, fy = y % 8, gx = x / 8, gy = y / 8;
                const auto & l = noise[z];
                const int v = ( ( l[gy][gx] * ( 8 - fx ) + l[gy][gx + 1] * fx ) * ( 8 - fy ) + ( l[gy + 1][gx] * ( 8 - fx ) + l[gy + 1][gx + 1] * fx ) * fy ) / 64;
                w->near[i] = v > ( z ? 165 : 130 ) - ( beside ? 45 : 0 ) ? 1 : 0;
            }
            for ( int i = 0; i < w->all; ++i )
                if ( w->own[i] == SEA )
                    w->near[i] = 1;
                else if ( w->tier[i] == SOFT )
                    w->tier[i] = w->near[i] ? +FREE : +HARD;
            alive();
            /* the rock below */
            if ( w->levels > 1 ) {
                Tile * const level = w->tile + w->area;
                uint8_t * const tier = w->tier + w->area;
                for ( int i = 0; i < w->area; ++i )
                    if ( w->near[w->area + i] = level[i].terrain; tier[i] == HARD )
                        level[i].terrain = ROCK;
                memset( w->kept + w->area, 1, w->area );
                for ( bool more = true; more; ) {
                    more = false;
                    for ( int i = 0; i < w->area; ++i ) {
                        if ( !w->kept[w->area + i] )
                            continue;
                        w->kept[w->area + i] = 0;
                        if ( groundHolds( level, n, i % n, i / n ) )
                            continue;
                        /* it, or the rock around it, is ground again */
                        bool changed = false;
                        for ( int far = level[i].terrain == ROCK ? 0 : 1; far < 3 && !changed; ++far )
                            for ( int v = -far; v <= far; ++v )
                                for ( int u = -far; u <= far; ++u )
                                    if ( const int cx = i % n + u, cy = i / n + v; inside( cx, cy ) && level[cy * n + cx].terrain == ROCK ) {
                                        level[cy * n + cx].terrain = w->near[w->area + cy * n + cx]; /* as it was */
                                        touch( cx, cy, 1 );
                                        changed = true;
                                    }
                        more |= changed;
                    }
                    alive();
                }
                for ( int i = 0; i < w->area; ++i )
                    if ( level[i].terrain == ROCK )
                        tier[i] = WALL;
            }
            /* a choice of obstacles for each ground, so that not every picture of the game is on the map */
            constexpr int EACH = 30;
            static uint16_t choice[ROCK][EACH] H3_COLD;
            int choices[ROCK] = {};
            for ( int soil = 0; soil < ROCK; ++soil ) {
                static const uint8_t from[4] = { 7, 4, 2, 1 }, most[4] = { 7, 8, 8, 7 };
                for ( int part = 0; part < 4; ++part ) {
                    int n = 0, at = choices[soil];
                    for ( int i = 0; i < w->forms; ++i ) {
                        const Form & f = w->form[i];
                        if ( f.id < OBSTACLES || f.vx >= 0 || f.type || !( f.soils & f.homes ) || !( f.homes >> soil & 1 ) || f.area < from[part] || ( part && f.area >= from[part - 1] ) || ( f.id >= 212 && f.id <= 221 ) )
                            continue;
                        ++n;
                        if ( n <= most[part] )
                            choice[soil][choices[soil]++] = static_cast<uint16_t>( i );
                        else if ( const int k = roll( n ); k < most[part] )
                            choice[soil][at + k] = static_cast<uint16_t>( i );
                    }
                }
                inOrder( choice[soil], choice[soil] + choices[soil], []( const int a, const int b ) { return w->form[a].area > w->form[b].area; } );
            }
            /* the big ones first */
            uint16_t * const line = w->queue[0];
            for ( int part = 0; part < 4; ++part ) {
                static const uint8_t from[4] = { 7, 4, 2, 1 };
                int many = 0;
                for ( int i = 0; i < w->all; ++i )
                    if ( w->tier[i] == HARD )
                        line[many++] = static_cast<uint16_t>( i );
                for ( int i = many - 1; i > 0; --i )
                    std::swap( line[i], line[roll( i + 1 )] );
                for ( int i = 0; i < many; ++i ) {
                    if ( w->tier[line[i]] != HARD )
                        continue;
                    const int t = line[i], x = t % w->area % n, y = t % w->area / n, z = t / w->area, soil = w->tile[t].terrain;
                    if ( soil >= ROCK || !choices[soil] )
                        continue;
                    const int first = roll( choices[soil] );
                    bool done = false;
                    for ( int c = 0; c < choices[soil] && !done; ++c ) {
                        const int id = choice[soil][( first + c ) % choices[soil]];
                        const Form & f = w->form[id];
                        if ( f.area < from[part] || ( part && f.area >= from[part - 1] ) )
                            continue;
                        int skip = part < 3 ? roll( f.area ) : 0; /* which of its tiles is here */
                        for ( int k = 0; k < 48 && !done; ++k ) {
                            if ( !( f.block[k / 8] >> k % 8 & 1 ) || skip-- )
                                continue;
                            const int ox = x + k % 8, oy = y + k / 8;
                            bool ok = inside( ox, oy );
                            for ( int q = 0; q < 48 && ok; ++q )
                                if ( f.block[q / 8] >> q % 8 & 1 ) {
                                    ok = inside( ox - q % 8, oy - q / 8 );
                                    if ( ok )
                                        if ( const int o = tileOf( ox - q % 8, oy - q / 8, z ); w->tier[o] != HARD || w->tile[o].terrain != soil )
                                            ok = false;
                                }
                            if ( !ok )
                                break;
                            for ( int q = 0; q < 48; ++q )
                                if ( f.block[q / 8] >> q % 8 & 1 )
                                    w->tier[tileOf( ox - q % 8, oy - q / 8, z )] = WALL;
                            put( id, ox, oy, z );
                            done = true;
                        }
                    }
                }
                alive();
            }
            for ( int i = 0; i < w->all; ++i )
                if ( w->tier[i] == HARD )
                    w->wrong = "a tile that no obstacle closes";
        }

        /* ---- the file ---- */
        struct Writer
        {
            SavePut put;
            uint8_t part[1024];
            uint32_t n, all;
            bool bad;
            void flush()
            {
                bad |= n && !put( part, n );
                n = 0;
            }
            void u8( const uint32_t v )
            {
                part[n++] = static_cast<uint8_t>( v );
                ++all;
                if ( n == sizeof part )
                    flush();
            }
            void u16( const uint32_t v )
            {
                u8( v );
                u8( v >> 8 );
            }
            void u32( const uint32_t v )
            {
                u16( v );
                u16( v >> 16 );
            }
            void zero( int k )
            {
                while ( k-- > 0 )
                    u8( 0 );
            }
            void string( const char * s )
            {
                u32( static_cast<uint32_t>( strlen( s ) ) );
                while ( *s )
                    u8( static_cast<uint8_t>( *s++ ) );
            }
        };

        uint8_t turned( const uint8_t v )
        {
            uint8_t r = 0;
            for ( int i = 0; i < 8; ++i )
                r |= static_cast<uint8_t>( ( v >> i & 1 ) << ( 7 - i ) );
            return r;
        }

        void spells( Writer & f, const Object & o ) /* of a box: at most so many, any of them */
        {
            uint8_t list[70];
            int n = 0;
            for ( int i = 0; i < 70; ++i )
                if ( const int level = w->figures.level[i]; level && ( o.what == GIVES_ALL || ( o.what == GIVES_LEVEL ? level == o.who : w->figures.schools[i] >> o.who & 1 ) ) )
                    list[n++] = static_cast<uint8_t>( i );
            for ( int i = n - 1; i > 0; --i )
                std::swap( list[i], list[roll( i + 1 )] );
            n = std::min( n, o.many );
            f.u8( static_cast<uint32_t>( n ) );
            for ( int i = 0; i < n; ++i )
                f.u8( list[i] );
        }

        void body( Writer & f, const Object & o, const int number )
        {
            const Form & form = w->form[o.form];
            switch ( form.id ) {
            case ART:
            case 65:
            case ANY_TREASURE:
            case 67:
            case 68:
            case ANY_RELIC:
                f.u8( 0 );
                break;
            case SCROLL:
                f.u8( 0 );
                f.u32( static_cast<uint32_t>( o.many ) );
                break;
            case ANY_GOODS:
            case GOODS:
                f.u8( 0 );
                f.u32( 0 );
                f.zero( 4 );
                break;
            case BOX:
                f.u8( 0 );
                f.u32( o.what == GIVES_EXPERIENCE ? o.many : 0 );
                f.u32( 0 );
                f.zero( 2 );
                for ( int i = 0; i < 7; ++i )
                    f.u32( i == 6 && o.what == GIVES_GOLD ? o.many : 0 );
                f.zero( 4 + 1 + 1 );
                if ( o.what >= GIVES_LEVEL )
                    spells( f, o );
                else
                    f.u8( 0 );
                f.u8( o.what == GIVES_ARMY );
                if ( o.what == GIVES_ARMY ) {
                    f.u16( o.who );
                    f.u16( static_cast<uint32_t>( o.many ) );
                }
                f.zero( 8 );
                break;
            case BEAST:
                f.u32( static_cast<uint32_t>( number + 1 ) );
                f.u16( static_cast<uint32_t>( o.many ) );
                f.u8( o.more );
                f.zero( 3 + 2 );
                break;
            case PRISON:
                f.u32( static_cast<uint32_t>( number + 1 ) );
                f.u8( 255 );
                f.u8( o.who );
                f.u8( 0 );
                f.u8( o.many > 0 );
                if ( o.many > 0 )
                    f.u32( static_cast<uint32_t>( o.many ) );
                f.zero( 3 + 1 + 1 );
                f.u8( 255 );
                f.u8( 0 );
                f.u8( 255 );
                f.zero( 2 + 16 );
                break;
            case SEER:
                f.u8( BRING_ARTS );
                f.u8( 1 );
                f.u16( o.who );
                f.u32( 0xFFFFFFFF );
                f.zero( 12 );
                f.u8( o.what == GIVES_GOLD ? 5 : 1 );
                if ( o.what == GIVES_GOLD )
                    f.u8( 6 );
                f.u32( static_cast<uint32_t>( o.many ) );
                f.zero( 2 );
                break;
            case SCHOLAR:
                f.u8( 255 );
                f.zero( 7 );
                break;
            case WITCH:
                f.u32( 0x0FFFFFFF & ~( 1u << LEADERSHIP | 1u << NECROMANCY ) );
                break;
            case SHRINE:
            case SHRINE + 1:
            case SHRINE + 2:
                f.u8( 255 );
                f.zero( 3 );
                break;
            case HOME:
            case MINE:
            case DOCK:
                f.u32( 255 );
                break;
            case TOWN:
                f.u32( static_cast<uint32_t>( number + 1 ) );
                f.u8( o.owner );
                f.zero( 4 );
                f.u8( static_cast<uint32_t>( o.many ) );
                f.zero( 9 + 9 + 4 );
                f.u8( 255 );
                f.zero( 3 );
                break;
            default:
                break;
            }
        }

        void teams( uint8_t to[8] )
        {
            const Wish & a = w->wish;
            memset( to, 0, 8 );
            const int total = a.players + a.computers;
            uint8_t who[8];
            int next_ = 0;
            for ( int part = 0; part < 2; ++part ) {
                const int from = part ? a.players : 0, n = part ? a.computers : a.players, many = part ? a.computerTeams : a.teams;
                for ( int i = 0; i < n; ++i )
                    who[i] = static_cast<uint8_t>( from + i );
                for ( int i = n - 1; i > 0; --i )
                    std::swap( who[i], who[roll( i + 1 )] );
                for ( int i = 0; i < n; ++i )
                    to[who[i]] = static_cast<uint8_t>( many > 1 || ( many == 1 && part ) ? next_ + i % many : next_ + i );
                next_ += many > 1 || ( many == 1 && part ) ? std::min( many, n ) : n;
            }
            for ( int i = total; i < 8; ++i )
                to[i] = static_cast<uint8_t>( next_++ );
        }

        bool write( const SavePut put, Made & made )
        {
            static Writer f H3_COLD;
            f.put = put;
            f.n = f.all = 0;
            f.bad = false;
            const Wish & a = w->wish;
            const int total = a.players + a.computers;
            f.u32( 0x1C );
            f.u8( 1 );
            f.u32( static_cast<uint32_t>( w->size ) );
            f.u8( w->levels > 1 );
            char text[320];
            snprintf( text, sizeof text, "Random: %s", w->plan.name );
            f.string( text );
            static const char * const water[3] = { "none", "normal", "islands" }, * const strong[3] = { "weak", "normal", "strong" };
            snprintf( text, sizeof text,
                      "Map created by the Random Map Generator.\r\nTemplate was %s, random seed was %lu, size %d, levels %d, humans %d, computers %d, water %s, monsters %s.",
                      w->plan.name, static_cast<unsigned long>( a.seed ), w->size, w->levels, a.players, a.computers, water[a.water], strong[a.strength] );
            f.string( text );
            f.u8( 1 );
            f.u8( 0 );
            for ( int i = 0; i < 8; ++i ) {
                const Object * main = nullptr;
                for ( int k = 0; k < w->objects && !main && i < total; ++k )
                    if ( const Object & o = w->object[k]; o.owner == i && o.what == 1 && w->form[o.form].id == TOWN )
                        main = &o;
                f.u8( i < a.players );
                f.u8( i < total );
                if ( i >= total ) {
                    f.zero( 13 );
                    continue;
                }
                f.u8( 0 );
                f.u8( 0 );
                f.u16( main ? 1u << w->form[main->form].sub : 511 );
                f.u8( 0 );
                f.u8( main != nullptr );
                if ( main ) {
                    const Form & k = w->form[main->form];
                    f.u8( 1 );
                    f.u8( k.sub );
                    f.u8( static_cast<uint32_t>( main->x - k.vx ) );
                    f.u8( static_cast<uint32_t>( main->y - k.vy ) );
                    f.u8( main->z );
                }
                else
                    w->wrong = "a player without a town";
                f.u8( 0 );
                f.u8( 255 );
                f.u8( 0 );
                f.u32( 0 );
            }
            f.u8( 255 );
            f.u8( 255 );
            uint8_t team[8];
            teams( team );
            f.u8( 8 );
            for ( const uint8_t t : team )
                f.u8( t );
            for ( int i = 0; i < 20; ++i )
                f.u8( ( i < 18 ? 0xFF : 0 ) & ~w->prison[i] );
            f.u32( 0 );
            f.u8( 0 );
            f.zero( 31 );
            for ( int i = 0; i < 18; ++i )
                f.u8( w->wanted[i] );
            f.zero( 9 + 4 + 4 + 156 );
            for ( int i = 0; i < w->all; ++i )
                for ( uint32_t k = 0; k < sizeof( Tile ); ++k )
                    f.u8( reinterpret_cast<const uint8_t *>( &w->tile[i] )[k] );
            w->kinds = 0;
            for ( int i = 0; i < w->objects; ++i )
                if ( Form & k = w->form[w->object[i].form]; !k.kind )
                    k.kind = static_cast<uint16_t>( ++w->kinds );
            f.u32( static_cast<uint32_t>( w->kinds ) );
            for ( int n = 1; n <= w->kinds; ++n )
                for ( int i = 0; i < w->forms; ++i )
                    if ( const Form & k = w->form[i]; k.kind == n ) {
                        f.string( k.def );
                        for ( int v = 5; v >= 0; --v )
                            f.u8( static_cast<uint8_t>( ~turned( k.block[v] ) ) );
                        for ( int v = 5; v >= 0; --v )
                            f.u8( turned( k.visit[v] ) );
                        f.u16( k.soils );
                        f.u16( k.homes );
                        f.u32( k.id );
                        f.u32( k.sub );
                        f.u8( k.type );
                        f.u8( k.priority );
                        f.zero( 16 );
                        break;
                    }
            f.u32( static_cast<uint32_t>( w->objects ) );
            for ( int i = 0; i < w->objects; ++i ) {
                const Object & o = w->object[i];
                f.u8( o.x );
                f.u8( o.y );
                f.u8( o.z );
                f.u32( w->form[o.form].kind - 1u );
                f.zero( 5 );
                body( f, o, i );
            }
            f.u32( 0 );
            f.zero( 124 );
            f.flush();
            made.bytes = static_cast<int>( f.all );
            return !f.bad;
        }

        void drop()
        {
            if ( !w )
                return;
            for ( void * const p : { static_cast<void *>( w->own ), static_cast<void *>( w->seen ), static_cast<void *>( w->tile ), static_cast<void *>( w->object ) } )
                bigFree( p );
            bigFree( w );
            w = nullptr;
        }

        void make()
        {
            Plan & p = w->plan;
            w->objects = w->guards = w->askeds = 0;
            w->round = 0;
            w->wrong = nullptr;
            memset( w->seen, 0, w->all * sizeof *w->seen );
            memset( w->nodes, 0, sizeof w->nodes );
            memset( w->prison, 0, sizeof w->prison );
            memset( w->wanted, 0, sizeof w->wanted );
            for ( int i = 0; i < SPOILS_; ++i )
                w->left[i] = SPOILS[i].id == OBELISK ? static_cast<uint8_t>( between( 4, 4 + w->all / 1500 ) ) : SPOILS[i].map;
            for ( int i = 0; i < p.links; ++i )
                p.link[i].done = false;
            for ( int i = 0; i < p.zones; ++i ) {
                p.zone[i].shore = 0;
                p.zone[i].heart = 0xFFFF;
            }
            /* some layouts, the best of them */
            static float best[ZONES][2] H3_COLD;
            float least = 1e9f;
            for ( int turn = 0; turn < 24; ++turn ) {
                spread();
                if ( const float s = strain(); s < least ) {
                    least = s;
                    for ( int i = 0; i < p.zones; ++i ) {
                        best[i][0] = p.zone[i].x;
                        best[i][1] = p.zone[i].y;
                    }
                }
                alive();
            }
            for ( int i = 0; i < p.zones; ++i ) {
                p.zone[i].x = best[i][0];
                p.zone[i].y = best[i][1];
            }
            divide();
            flood();
            paint();
            rims();
            seas();
            for ( int i = 0; i < p.zones && !w->wrong; ++i )
                towns( i );
            if ( !w->wrong )
                links();
            if ( !w->wrong )
                shores();
            for ( int i = 0; i < p.zones && !w->wrong; ++i ) {
                mines( i );
                alive();
            }
            if ( w->wrong )
                return;
            for ( int i = 0; i < p.zones; ++i ) {
                net( i );
                roads( i );
                alive();
            }
            seers();
            for ( int i = 0; i < p.zones; ++i )
                treasures( i );
            if ( w->zoneAt[p.zones + 1] > w->zoneAt[p.zones] )
                treasures( SEA );
            obstacles();
        }
    }

    void Wish::settle()
    {
        uint32_t s = seed ? seed : 1;
        seed = s;
        const auto any = [&s]( const int from, const int to ) {
            s = s * 1103515245u + 12345u;
            return static_cast<int8_t>( from + static_cast<int>( s >> 16 ) % ( to - from + 1 ) );
        };
        any( 0, 1 );
        size = std::max<int8_t>( 0, std::min<int8_t>( size, 3 ) );
        if ( players < 0 )
            players = any( computers > 0 ? 1 : 2, 8 - std::max<int>( 0, computers ) );
        if ( computers < 0 )
            computers = any( players < 2, 8 - players );
        players = std::max<int8_t>( 1, std::min<int8_t>( players, 8 ) );
        computers = std::max<int8_t>( players < 2, std::min<int8_t>( computers, static_cast<int8_t>( 8 - players ) ) );
        if ( teams < 0 )
            teams = any( 0, players - 1 );
        teams = std::min<int8_t>( teams, static_cast<int8_t>( players - 1 ) );
        if ( computerTeams < 0 )
            computerTeams = any( 0, std::max( 0, computers - 1 ) );
        computerTeams = std::min<int8_t>( computerTeams, static_cast<int8_t>( std::max( 0, computers - 1 ) ) );
        if ( !computers && teams == 1 ) /* somebody is to be fought */
            teams = 0;
        if ( water < 0 )
            water = any( 0, 2 );
        if ( strength < 0 )
            strength = any( 0, 2 );
    }

    void mapSeatsOf( const Wish & a, Seats & to )
    {
        memset( &to, 0, sizeof to );
        memset( to.heroes, 255, 18 );
        for ( int i = 0; i < a.players + a.computers; ++i ) {
            Seat & s = to.of[i];
            s.human = i < a.players;
            s.computer = s.anyTown = s.mainTown = s.newHero = true;
            s.towns = 511;
            s.hero = 255;
        }
    }

    bool mapMake( const Lod & pictures, const Wish & wish, const SavePut put, Made & made )
    {
        drop();
        memset( &made, 0, sizeof made );
        w = static_cast<Work *>( bigAlloc( sizeof( Work ) ) );
        lastError = "no memory to make a map";
        if ( !w )
            return false;
        memset( static_cast<void *>( w ), 0, sizeof *w );
        w->wish = wish;
        w->size = 36 * ( wish.size + 1 );
        w->levels = wish.under ? 2 : 1;
        w->area = w->size * w->size;
        w->all = w->area * w->levels;
        const uint32_t n = static_cast<uint32_t>( w->all );
        w->own = static_cast<uint8_t *>( bigAlloc( n * 6 ) );
        w->seen = static_cast<uint16_t *>( bigAlloc( n * 2 * 5 ) );
        w->tile = static_cast<Tile *>( bigAlloc( n * sizeof( Tile ) ) );
        w->object = static_cast<Object *>( bigAlloc( OBJECTS * sizeof( Object ) ) );
        if ( !w->own || !w->seen || !w->tile || !w->object ) {
            drop();
            return false;
        }
        w->kept = w->own + n;
        w->tier = w->kept + n;
        w->near = w->tier + n;
        w->danger = w->near + n;
        w->from = w->danger + n;
        w->cost = w->seen + n;
        w->order = w->cost + n;
        w->queue[0] = w->order + n;
        w->queue[1] = w->queue[0] + n;
        w->seed = wish.seed * 2654435761u ^ 0x9E3779B9u;
        w->seed = w->seed ? w->seed : 1;
        bool ok = readForms( pictures ) && worldFigures( pictures, w->figures );
        lastError = "the files for random maps cannot be read";
        for ( int turn = 0; ok && turn < 24; ++turn ) {
            w->turn = turn;
            ok = readPlan( pictures );
            if ( !ok ) {
                lastError = "Could not create a random map that fits current choices.";
                break;
            }
            people();
            soils();
            make();
            made.tries = turn + 1;
            if ( !w->wrong )
                break;
        }
        if ( ok && w->wrong ) {
            made.wrong = w->wrong;
            lastError = "Could not create a random map that fits current choices.";
            ok = false;
        }
        if ( ok ) {
            for ( int z = 0; z < w->levels; ++z )
                groundDraw( w->tile + z * w->area, w->size, w->seed );
            lastError = "the map cannot be written";
            ok = write( put, made );
            snprintf( made.pattern, sizeof made.pattern, "%s", w->plan.name );
            made.zones = w->plan.zones;
            made.things = w->objects;
            made.kinds = w->kinds;
            made.guards = w->guards;
            made.wrong = w->wrong;
            made.open = w->open;
        }
        drop();
        return ok;
    }
}
