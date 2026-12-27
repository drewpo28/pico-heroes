/*
 * pico-heroes - the game on the adventure map.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "world.h"

#include "campaign.h"
#include "cues.h"
#include "prefs.h"
#include "fight.h"
#include "save.h"
#include "zlib.h"
#include "words.h"
#undef FAR /* one of zlib's own */

namespace h3
{
    static Force * roomFor( Force * a, int who );
    static void walk( uint32_t ms, uint32_t tile );
    /* past.inc */
    static void pastDrop();
    static void pastBegin();
    static void pastTrod( const Hero & h );
    static void pastStep( uint32_t ms );
    static int pastStrangers( Stranger * to, int n );
    static const Hero * pastMover();

    namespace
    {
        void othersBegin();
        void othersStep( uint32_t ms );
        void morning();
        const int DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
        constexpr uint32_t FAR = 0xFFFFFFFF;

        /* the objects' classes of the map format */
        enum Id : uint8_t
        {
            ARTIFACT = 5,
            SCROLL = 93,
            ALTAR = 2,
            ARENA = 4,
            VESSEL = 8, /* a boat: it goes into a list of them */
            PANDORA = 6,
            BLACK_MARKET = 7,
            BORDER_GUARD = 9,
            KEYMASTER = 10,
            BUOY = 11,
            CAMPFIRE = 12,
            CARTOGRAPHER = 13,
            SWANS = 14,
            COVER = 15, /* of darkness */
            CREATURE_BANK = 16,  /* seven kinds of them, of creatures */
            DWELLING_1 = 17,
            DWELLING_4 = 20, /* of four kinds */
            CURSED_1 = 21, /* ground */
            CORPSE = 22,
            TOWER_OF_DEFENSE = 23,
            DERELICT = 24,
            UTOPIA = 25, /* the dragons' */
            EVENT = 26,
            EYE = 27, /* of the magi */
            FAERIES = 28,
            FLOTSAM = 29,
            FOUNTAIN_OF_FORTUNE = 30,
            FOUNTAIN_OF_YOUTH = 31,
            GARDEN = 32,
            GARRISON = 33,
            HERO = 34,
            PLACE_FOR_HERO = 214, /* who comes with a campaign */
            HILL_FORT = 35,
            BURIED = 36, /* the grail, where the map's author put it */
            HUT = 37,
            IDOL = 38,
            LEAN_TO = 39,
            LIBRARY = 41,
            LIGHTHOUSE = 42,
            MONOLITH_IN = 43,
            MONOLITH_OUT = 44,
            MONOLITH = 45,
            PLAINS_1 = 46, /* of magic */
            SCHOOL_OF_MAGIC = 47,
            SPRING = 48,
            WELL = 49,
            CAMP = 51,
            MERMAIDS = 52,
            MINE = 53,
            MONSTER = 54,
            MYSTICAL_GARDEN = 55,
            OASIS = 56,
            OBELISK = 57,
            OBSERVATORY = 58,
            BOTTLE = 59,
            PILLAR = 60, /* of fire */
            STAR_AXIS = 61,
            PRISON = 62,
            PYRAMID = 63,
            RALLY_FLAG = 64,
            ANY_ARTIFACT = 65,
            RELIC = 69,
            ANY_HERO = 70,
            ANY_MONSTER = 71,
            MONSTER_4 = 75,
            ANY_RESOURCE = 76,
            ANY_TOWN = 77,
            REFUGEES = 78,
            RESOURCE = 79,
            SANCTUARY = 80,
            WISE_MAN = 81,
            SEA_CHEST = 82,
            SEER = 83,
            CRYPT = 84,
            SHIPWRECK = 85,
            SURVIVOR = 86,
            DOCK = 87, /* where boats are built */
            SHRINE_1 = 88,
            SHRINE_3 = 90,
            SIGN = 91,
            SIRENS = 92,
            STABLES = 94,
            INN = 95,
            TEMPLE = 96,
            TOWN = 98,
            TRADING_POST = 99,
            LEARNING_STONE = 100,
            CHEST = 101,
            TREE = 102,
            DEN = 97, /* of thieves */
            GATE = 103,
            UNIVERSITY = 104,
            WAGON = 105,
            FACTORY = 106, /* of war machines */
            SCHOOL_OF_WAR = 107,
            TOMB = 108,
            WATER_WHEEL = 109,
            WATERING_HOLE = 110,
            WHIRLPOOL = 111,
            WINDMILL = 112,
            WITCH = 113,
            MONSTER_5 = 162,
            MONSTER_7 = 164,
            BORDER_GATE = 212,
            FREELANCERS = 213,
            QUEST_GUARD = 215,
            ANY_DWELLING = 216,
            DWELLING_OF_LEVEL = 217,
            DWELLING_OF_TOWN = 218,
            GARRISON_2 = 219,
            ABANDONED = 220, /* a mine */
            TRADING_POST_2 = 221,
            CLOVER = 222, /* those from here on lie on the ground: see lands */
            CURSED = 223,
            FOG = 224,
            WINDS = 225,
            FIERY = 226,
            HOLY = 227,
            LUCID = 228,
            CLOUDS = 229,
            PLAINS = 230,
            ROCKS = 231
        };

        enum Ground : uint16_t
        {
            BLOCKED = 1,
            VISIT = 2,   /* something to come to: a path ends here */
            BESIDE = 4,  /* ...and the hero stays on the tile before it */
            NO_TOP = 8,  /* not to be entered from above, nor left upwards */
            GUARDED = 16, /* a monster is near */
            WILD = 32,    /* it is here */
            OWN = 128,    /* to come to, and to go through */
            DARK = 64,    /* not seen yet: there is no way into it, and what is there is not known */
            WET = 256,    /* water */
            SHORED = 512, /* one comes to it from the shore, too */
            MOORED = 1024 /* a boat with nobody in it */
        };

        World person H3_COLD, other H3_COLD;
        World * w = &person; /* the one played for now: the person at the board, or a computer player in his turn */
        inline Hero & me()
        {
            return w->list[w->now];
        }
        inline bool someone() /* a hero is chosen */
        {
            return w->now < MOST_HEROES;
        }
        Map * m;
        int difficulty = 1;
        bool plays;
        uint32_t seed;
        uint16_t * ground; /* a tile's Ground bits */
        uint8_t * lands;   /* what the ground does there: a Field, WINDY */
        constexpr uint8_t WINDY = 128;
        WorldBoat boat[BOATS] H3_COLD;
        int boats;
        uint8_t * sights[8]; /* of each player who plays, a bit a tile: he knows it, for good */
        uint8_t * seen;   /* of the one played for now */
        uint32_t * reach; /* movement to come to a tile, days that end on the way included */
        uint8_t * cameBy; /* the direction of the step into it */
        uint64_t * heap;  /* reach << 32 | tile */
        constexpr int HEAP = 32768;
        int heapCount;
        struct Field /* what reach is counted for: from the hero, nearest first, as far as was asked yet */
        {
            bool good;
            uint8_t x, y, z;
            int points, most, path;
        } field;
        struct /* how he goes today, and from tomorrow on: % more for a tile, -1: he cannot */
        {
            int air[2], wade[2]; /* over everything; on the water */
            uint32_t home; /* a bit a ground that does not hinder him */
        } way;
        bool quickBoards; /* he boards and lands without losing the day */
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
            /* a cell of a line; the line ends in a quoted one become spaces */
            void cell( const int line, const int column, char * to, const uint32_t size, const bool ends = false ) const /* ends: they stay */
            {
                uint32_t k = 0;
                if ( size > 1 )
                    cellRead( p, n, line, column, [&]( const char c ) {
                        to[k++] = c == '\n' && !ends ? ' ' : c;
                        return k + 1 < size;
                    } );
                to[k] = 0;
            }
        };
        Text names, artifacts, resources, mines, common, special, dwellings, people, ranks, abilities, grades, homes, rareHomes, tents, banks, seers;
        Creature * creature; /* FIGHTING */
        Spell * spell;       /* SPELLS */
        uint16_t ( *cost )[BUILDINGS][RESOURCES]; /* by the town's type */
        Town * town;
        int towns, entered = -1, met = -1;
        Battle battle H3_COLD;
        int comeX, comeY; /* where he goes on after it */
        bool fights, arrived; /* a battle waits for the player; it is for the tile he came to, not for the one beside */
        int beaten; /* the hero's side was: slots of the tavern filled so far */
        uint32_t placeSeed; /* what the places on the map have is counted from it, the week and their number: never 0 */
        int ofMap; /* things: those of the map itself, then SPARE_THINGS for heroes, then the newcomers */
        uint32_t tavernSeed, spellSeed, herdSeed, riseSeed; /* their own, so that the rest does not depend on them */

        Rise rise;
        bool rising;
        struct Said /* what a place on the map wants to be answered, or only says */
        {
            bool tells, bare; /* bare: without a title */
            uint32_t text; /* the map's own, in Map::text; 0 */
            int art;       /* it was found: the game's artevent.txt says how; 0 */
            uint8_t kind;
            int thing, line, column, sum; /* thing: -1 none */
            const char * file; /* the text is there; nullptr: advevent.txt */
            char about[5][128]; /* for the %s and %d of the text, by turns */
            char after[128];   /* said after it, */
            int then;          /* and then this line of advevent.txt; 0 */
            const char * more; /* or this, on a line of its own; nullptr */
            int word;          /* the first %s is this line of the file; 0 */
            int days;          /* so many are left for it; 0: it is not said */
            Ask ask;
        };
        Said place H3_COLD; /* the last one; */
        constexpr int QUEUE = 8;
        Said queue[QUEUE] H3_COLD; /* what is said before it, and wants no answer */
        int queued;
        bool deaf; /* what was shown last is of the queue */
        struct
        {
            int what[2], many[2], count;
        } found; /* on the ground, not told yet */
        struct Been /* a hero learnt here all he can */
        {
            uint16_t thing;
            uint8_t hero; /* 255: the player, by any of them */
        };
        constexpr int BEEN = 2048;
        Been been[BEEN] H3_COLD;
        int beens;
        uint8_t artsOut[18]; /* bits: those that random things became */
        bool hasSea;
        /* ---- the computer players ---- */
        bool others = false; /* they play; else they only stand there */
        bool turning;        /* it is their turn, */
        int turn;            /* of this one */
        bool waits;          /* the person fights in it */
        struct
        {
            int have[RESOURCES];
            uint8_t keys; /* bits: the keymasters' tents he was in */
        } seat[8];
        /* their heroes as long as it is not their turn: all but the way. They stand on the map as things */
        constexpr uint32_t WAY = offsetof( Hero, path ), BEHIND = offsetof( Hero, steps );
        struct Kept
        {
            uint8_t player, spare; /* player 255: a free place */
            uint16_t thing;
            alignas( 4 ) uint8_t hero[WAY + sizeof( Hero ) - BEHIND];
        };
        constexpr int KEPT = 128;
        Kept kept[KEPT] H3_COLD;
        uint16_t standsAs[2][MOST_HEROES + 1]; /* the thing of each in person's and in other's list, NO_EXTRA */
        /* ---- several persons, see seats.inc ---- */
        Setup setup H3_COLD;
        struct Came /* what "random" in it turned out to be; as at first in it where nothing did */
        {
            uint8_t town[8], hero[8], bonus[8];
        } came H3_COLD;
        void cameNone()
        {
            memset( &came, ANYONE, sizeof came );
            memset( came.bonus, BONUS_ANY, sizeof came.bonus );
        }
        bool planned;              /* it says something */
        uint8_t starts = NO_PLAYER; /* who is at the board first */
        uint8_t persons;          /* bits: */
        uint8_t unheard;          /* those who do not know of the new day yet */
        uint8_t dayFirst;         /* the day begins with this player */
        uint8_t began;            /* bits: those who had something at the start */
        uint8_t lossOwner;        /* whose the town or hero of the map's defeat was then; 255 */
        uint8_t typeOf[8];        /* the kind of town each has */
        bool handed, leaves, duel, starting;
        bool vacant;                 /* nobody is in person */
        uint8_t boardOf = NO_PLAYER; /* who is to have the board back after a battle */
        struct Tavern
        {
            Hero offer[OFFERS];
            bool offered[OFFERS];
        };
        Tavern inns[8] H3_COLD; /* of those who are not at the board */
        inline const Hero & front( const Kept & k ) /* only what is before the way */
        {
            return *reinterpret_cast<const Hero *>( k.hero );
        }
        uint8_t cheated; /* a code was used in this game: cheats.inc */
        Ending wished;   /* by one of them */
        uint8_t grail[4]; /* where it is; 0: nowhere, 1 in the ground, 2 found */
        constexpr int HOLES = 64;
        uint8_t hole[HOLES][3];
        int holes;
        struct Post /* an army that is not as the map has it any more, or stands in what is the player's */
        {
            uint16_t thing;
            Force army[ARMY];
        };
        constexpr int POSTS = 320;
        Post post[POSTS] H3_COLD;
        int posts;
        Post spare; /* those who found no place in the hero's army, as long as their window is open; thing NO_EXTRA */
        char unknown[40]; /* what the game calls a tile not seen */
        /* ---- a campaign's scenario: march.inc ---- */
        char enough[80], sorceress[24]; /* he learns no more; what Gem is there */
        struct Veteran /* one who may go on */
        {
            uint8_t player, stage, awaited, spare; /* stage: he won it; awaited: another one wants him by name */
            alignas( 4 ) uint8_t hero[WAY + sizeof( Hero ) - BEHIND]; /* as in Kept */
        };
        constexpr int VETERANS = STAGES * WANDERING + 8, COMING = 32;
        constexpr uint8_t GEM = 27, YOG = 45;
        constexpr uint16_t THE_ALLIANCE = 129;
        Crusade crusade H3_COLD;
        Veteran veteran[VETERANS] H3_COLD;
        int veterans;
        bool marching;
        struct
        {
            uint16_t thing;
            uint8_t who; /* a veteran */
        } come[COMING];
        int coming;
        void marchPlaces();
        const Veteran * comesAt( int thing );
        void marchHero( Hero & h, const Veteran & v );
        bool replaced( int id );
        bool expected( int id );
        void marchGift();
        void marchLeft();
        /* ---- the end of the game ---- */
        Ending ended;
        uint16_t winThing, lossThing; /* the town, the hero, the monster of the map's own rules; NO_EXTRA */
        uint8_t lossHero; /* who that hero is, 255: he was not the player's */
        uint8_t rivals, outs; /* bits: the player's enemies at the start; the players who have nothing any more */
        bool lossHeld; /* the town was the player's, or an ally's */
        constexpr int WEEK_WITHOUT = 7;
        uint8_t bare[8]; /* a player's days without a town */
        struct
        {
            uint32_t changes;
            int day;
        } judged;

        int random( const int n )
        {
            seed = seed * 1664525 + 1013904223;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        }

        __attribute__( ( format( printf, 1, 2 ) ) ) void tell( const char * fmt, ... )
        {
            va_list ap;
            va_start( ap, fmt );
            vsnprintf( w->message, sizeof w->message, fmt, ap );
            va_end( ap );
            w->messageMs = 5000;
        }
        void castSaid( const int id ) /* the hero, a spell of the map */
        {
            said( w->message, sizeof w->message, 197, { me().name, worldSpell( id ).name } );
            w->messageMs = 5000;
        }

        inline int tileOf( const int x, const int y, const int z )
        {
            return ( z * m->size + y ) * m->size + x;
        }
        inline bool wet( const int x, const int y, const int z )
        {
            return m->at( x, y, z ).terrain == 8;
        }
        inline bool monster( const uint8_t id )
        {
            return id == MONSTER || ( id >= ANY_MONSTER && id <= MONSTER_4 ) || ( id >= MONSTER_5 && id <= MONSTER_7 );
        }

        inline bool hero( const uint8_t id ) /* on the map: not the player's own */
        {
            return id == HERO || id == ANY_HERO;
        }

        int gift[8][8][RESOURCES] H3_COLD; /* to a person, from this one: he does not know of it yet */

        inline int herd( const Thing & t )
        {
            return t.amount & ~SAME_AMOUNT;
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

        inline bool human( const int p )
        {
            return p < 8 && persons >> p & 1;
        }
        inline bool absent( const int p ) /* a person, but not the one at the board */
        {
            return human( p ) && p != person.player && ( w == &person || p != w->player );
        }
        inline bool several()
        {
            return __builtin_popcount( persons & ~outs ) > 1;
        }
        inline bool playing( const int p ) /* one of the others, still in the game */
        {
            return others && p != person.player && sights[p] && !( outs >> p & 1 );
        }
        inline uint8_t everyone() /* of the player's heroes, in Been */
        {
            return static_cast<uint8_t>( 240 + w->player );
        }
        /* another player's hero on this tile: his thing, -1 */
        int figureAt( const int x, const int y, const int z )
        {
            for ( const Kept & k : kept )
                if ( k.player < 8 && front( k ).x == x && front( k ).y == y && front( k ).z == z )
                    return k.thing;
            for ( int i = 0; w == &other && i < person.heroes; ++i )
                if ( person.list[i].x == x && person.list[i].y == y && person.list[i].z == z )
                    return standsAs[0][i];
            return -1;
        }
        /* the player's hero on this tile, but for one; -1 */
        int heroAt( const int x, const int y, const int z, const int but )
        {
            for ( int i = 0; i < w->heroes; ++i )
                if ( i != but && w->list[i].x == x && w->list[i].y == y && w->list[i].z == z )
                    return i;
            return -1;
        }

        int wanderers( int * to = nullptr ) /* his heroes on the map */
        {
            int n = 0;
            for ( int i = 0; i < w->heroes; ++i )
                if ( w->list[i].z != NOWHERE ) {
                    if ( to )
                        to[n] = i;
                    ++n;
                }
            return n;
        }

        int boatAt( const int x, const int y, const int z )
        {
            for ( int i = 0; i < boats; ++i )
                if ( boat[i].x == x && boat[i].y == y && boat[i].z == z )
                    return i;
            return -1;
        }
        inline int boatOf( const int type ) /* a town's */
        {
            static const uint8_t is[TOWN_TYPES] = { 1, 1, 1, 1, 0, 1, 1, 2, 0 };
            return is[type % TOWN_TYPES];
        }

        inline bool dark( const int tile )
        {
            return !( seen[tile / 8] >> tile % 8 & 1 );
        }

        /* who watches from a tile holds those beside it; from the water, only there */
        void watch( const int x, const int y, const int z )
        {
            ground[tileOf( x, y, z )] |= WILD;
            for ( int d = 0; d < 8; ++d )
                if ( x + DX[d] >= 0 && y + DY[d] >= 0 && x + DX[d] < m->size && y + DY[d] < m->size && wet( x + DX[d], y + DY[d], z ) == wet( x, y, z ) )
                    ground[tileOf( x + DX[d], y + DY[d], z )] |= GUARDED;
        }

        inline bool key( const Kind & k ) /* he may pass there */
        {
            return seat[w->player & 7].keys >> ( k.sub & 7 ) & 1;
        }
        inline bool barracks( const uint8_t id )
        {
            return id == GARRISON || id == GARRISON_2;
        }
        /* it is entered from above too; after VCMI */
        bool fromTop( const uint8_t id )
        {
            return barracks( id ) || id == WISE_MAN || id == CAMPFIRE || id == BORDER_GUARD || id == BORDER_GATE || id == QUEST_GUARD || id == CORPSE || id == WHIRLPOOL;
        }
        bool floats( const uint8_t id ) /* it is taken from the tile beside it */
        {
            return id == FLOTSAM || id == SEA_CHEST || id == SURVIVOR || id == BOTTLE || id == SHIPWRECK || id == BUOY;
        }

        void face( const Town & t );
        void makeGround()
        {
            for ( int i = 0; i < towns; ++i ) /* a saved game may be of the time when it stayed the map's */
                face( town[i] );
            const int area = m->size * m->size;
            field.good = false;
            for ( int i = 0; i < area * m->levels; ++i )
                ground[i] = static_cast<uint16_t>( ( m->tile[i].terrain == 9 ? BLOCKED : m->tile[i].terrain == 8 ? WET : 0 ) | ( dark( i ) ? DARK : 0 ) );
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const Kind & k = m->kind[t.kind];
                if ( t.z == NOWHERE || k.id == EVENT )
                    continue;
                const bool open = k.id == BORDER_GATE && key( k );
                const bool beside = ( k.type >= 2 && k.type <= 5 ) || k.id == PRISON || k.id == PANDORA || k.id == BORDER_GUARD || k.id == BORDER_GATE || k.id == QUEST_GUARD || floats( k.id );
                const int own = barracks( k.id ) && t.owner == w->player ? OWN : k.id == SHIPWRECK ? SHORED : 0;
                for ( int r = 0; r < 6 && r <= t.y; ++r )
                    for ( int c = 0; c < 8 && c <= t.x; ++c ) {
                        if ( t.x - c >= m->size || t.y - r >= m->size )
                            continue;
                        uint16_t & g = ground[tileOf( t.x - c, t.y - r, t.z )];
                        const bool enter = k.visit[r] >> c & 1;
                        if ( enter && open )
                            continue;
                        if ( k.block[r] >> c & 1 )
                            g |= BLOCKED;
                        if ( enter )
                            g |= static_cast<uint16_t>( VISIT | own | ( beside ? BESIDE : fromTop( k.id ) ? 0 : NO_TOP ) );
                    }
                int x, y;
                if ( monster( k.id ) && entrance( t, x, y ) && x < m->size && y < m->size && !dark( tileOf( x, y, t.z ) ) )
                    watch( x, y, t.z );
            }
            for ( int i = 0; i < w->heroes; ++i ) /* one comes to the others, too */
                if ( i != w->now && w->list[i].z != NOWHERE )
                    ground[tileOf( w->list[i].x, w->list[i].y, w->list[i].z )] |= static_cast<uint16_t>( VISIT | BESIDE | ( w->list[i].boat ? SHORED : 0 ) );
            for ( int i = 0; i < boats; ++i )
                ground[tileOf( boat[i].x, boat[i].y, boat[i].z )] |= VISIT | SHORED | MOORED;
            alive();
        }

        /* ---- what the player has seen ---- */
        struct Sight /* the new ones since sightBegin() */
        {
            int x0, y0, x1, y1, z, count;
            int row, from, to; /* those not told to the scene yet */
        } sight;
        void sightBegin( const int z )
        {
            sight = { m->size, m->size, -1, -1, z, 0, -1, 0, 0 };
        }
        void sightRow()
        {
            if ( sight.row >= 0 )
            {
                if ( w == &person )
                    sceneSeen( sight.row, sight.from, sight.to, sight.z );
            }
        }
        void see( const int x, const int y )
        {
            const int i = tileOf( x, y, sight.z );
            if ( !dark( i ) )
                return;
            seen[i / 8] |= static_cast<uint8_t>( 1 << i % 8 );
            ground[i] &= static_cast<uint16_t>( ~DARK );
            if ( y != sight.row ) { /* they come row by row */
                sightRow();
                sight.row = y;
                sight.from = x;
            }
            sight.to = x;
            sight.x0 = std::min( sight.x0, x );
            sight.y0 = std::min( sight.y0, y );
            sight.x1 = std::max( sight.x1, x );
            sight.y1 = std::max( sight.y1, y );
            ++sight.count;
        }
        /* those who watch there are known now, too */
        void sightEnd()
        {
            if ( !sight.count )
                return;
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.z == sight.z && t.x >= sight.x0 && t.y >= sight.y0 && t.x < sight.x1 + 8 && t.y < sight.y1 + 6 && monster( m->kind[t.kind].id )
                     && entrance( t, x, y ) && x < m->size && y < m->size && !dark( tileOf( x, y, t.z ) ) )
                    watch( x, y, t.z );
            }
            field.good = false;
            ++changes;
            sightRow();
        }
        void look( const int cx, const int cy, const int z, const int radius )
        {
            sightBegin( z );
            for ( int y = std::max( 0, cy - radius ); y <= std::min( m->size - 1, cy + radius ); ++y )
                for ( int x = std::max( 0, cx - radius ); x <= std::min( m->size - 1, cx + radius ); ++x )
                    if ( ( x - cx ) * ( x - cx ) + ( y - cy ) * ( y - cy ) <= radius * ( radius + 1 ) ) /* the distance, rounded */
                        see( x, y );
            sightEnd();
        }
        /* all of a level that may( terrain ) */
        template <class F>
        void lookAll( const int z, F may )
        {
            sightBegin( z );
            for ( int y = 0; y < m->size; ++y )
                for ( int x = 0; x < m->size; ++x )
                    if ( may( m->at( x, y, z ).terrain ) )
                        see( x, y );
            alive();
            sightEnd();
        }
        void lookHero( const Hero & h )
        {
            if ( h.z != NOWHERE )
                look( h.x, h.y, h.z, 5 + h.can( SCOUTING ) + h.gives( SIGHT ) );
        }
        /* from all that the player has */
        void lookAround()
        {
            for ( int i = 0; i < w->heroes; ++i )
                lookHero( w->list[i] );
            for ( int i = 0; i < towns; ++i ) {
                const Town & t = town[i];
                if ( t.owner != w->player )
                    continue;
                const bool tower = t.type == 2;
                for ( int z = 0; z < m->levels && tower && t.has >> GRAIL & 1; ++z ) /* the ship in the sky */
                    lookAll( z, []( int ) { return true; } );
                look( t.x, t.y, t.z, tower && t.has >> SPECIAL_2 & 1 ? 20 : 5 );
            }
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.owner == w->player && t.z != NOWHERE && m->kind[t.kind].id != TOWN && m->kind[t.kind].id != HERO && entrance( t, x, y ) )
                    look( x, y, t.z, 3 );
            }
        }

        /* the thing one comes to at this tile: the last drawn is on top */
        int thingAt( const int x, const int y, const int z )
        {
            if ( const int i = figureAt( x, y, z ); i >= 0 )
                return i;
            for ( int i = m->things - 1; i >= 0; --i ) {
                const Thing & t = m->thing[i];
                const int c = t.x - x, r = t.y - y;
                if ( t.z == z && c >= 0 && c < 8 && r >= 0 && r < 6 && m->kind[t.kind].visit[r] >> c & 1 && m->kind[t.kind].id != EVENT )
                    return i;
            }
            return -1;
        }

        /* ...or the one in front whose body is on the tile, a tree and a mountain, too: what is told about it */
        int shownAt( const int x, const int y, const int z )
        {
            int best = thingAt( x, y, z ), front = -1;
            for ( int i = best < 0 ? 0 : m->things; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const int c = t.x - x, r = t.y - y;
                if ( t.z == z && c >= 0 && c < 8 && r >= 0 && r < 6 && m->kind[t.kind].block[r] >> c & 1 && m->kind[t.kind].id != EVENT )
                    if ( const int is = m->kind[t.kind].priority ? 0 : 1 + t.y; is >= front ) { /* a lake is under all the others */
                        best = i;
                        front = is;
                    }
            }
            return best;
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

        /* by his artifacts, or a spell for today */
        /* the ground all of them come from; those who belong nowhere do not matter, and the nomads know the sand */
        uint32_t homeOf( const Force * army )
        {
            uint32_t all = 1u << 10 | 0xFF, sand = 0;
            bool any = false;
            for ( int i = 0; i < ARMY; ++i )
                if ( army[i].who < CREATURES && army[i].many ) {
                    const int g = creatureHome( army[i].who );
                    all &= g < 8 ? 1u << g : ~0u;
                    any |= g < 8;
                    sand |= army[i].who == NOMAD ? 2 : 0;
                }
            return ( any ? all : 0 ) | sand;
        }

        void ways()
        {
            const Hero & h = me();
            const int fly = h.gives( FLYING ) && !h.boat ? 0 : -1, wade = h.gives( WATER_WALKING ) && !h.boat ? 0 : -1;
            way.home = homeOf( h.army );
            way.air[1] = fly;
            way.wade[1] = wade;
            way.air[0] = fly < 0 && h.fly && !h.boat ? 20 * ( h.fly - 1 ) : fly;
            way.wade[0] = wade < 0 && h.wade && !h.boat ? 20 * ( h.wade - 1 ) : wade;
        }

        /* a tile he may only pass over, or by: the day cannot end there */
        inline bool hovers( const int tile )
        {
            const uint16_t g = ground[tile];
            return !me().boat && ( g & WET || ( g & ( BLOCKED | VISIT ) && !( g & OWN ) ) );
        }

        /* a step's cost: the ground it starts on; a road counts when both tiles have one */
        int stepCost( const int from, const int to, const int day = 0 )
        {
            if ( me().boat )
                return lands[from] & WINDY ? 66 : 100;
            static const uint8_t terrain[10] = { 100, 150, 100, 150, 175, 125, 100, 100, 100, 100 };
            static const uint8_t road[4] = { 100, 75, 65, 50 };
            const Tile & a = m->tile[from];
            const int n = a.road && m->tile[to].road ? road[a.road & 3] : way.home & 1u << a.terrain % 10 ? 100 : std::max( 100, terrain[a.terrain % 10] - 25 * me().can( PATHFINDING ) );
            const int air = way.air[std::min( day, 1 )], wade = way.wade[std::min( day, 1 )];
            return air >= 0 ? std::min( n, 100 + air ) : ground[to] & WET && wade > 0 ? n * ( 100 + wade ) / 100 : n;
        }

        /* may one go from a tile to its neighbour */
        bool open( const int from, const int to, const int dir, const int day = 0 )
        {
            const uint16_t g = ground[to], f = ground[from];
            if ( g & DARK )
                return false;
            const bool boat = me().boat;
            if ( boat && !( g & WET ) )
                return !( g & ( BLOCKED | VISIT ) ); /* ashore */
            if ( !boat && way.air[std::min( day, 1 )] >= 0 )
                return m->tile[to].terrain != 9;
            if ( ( g & ( BLOCKED | VISIT ) ) == BLOCKED )
                return false;
            if ( boat ) {
                if ( g & MOORED || ( dir & 1 && !( ground[from + DX[dir]] & WET && ground[from + DY[dir] * m->size] & WET ) ) )
                    return false; /* not over a corner of the land */
            }
            else if ( g & WET && !( g & SHORED && !( f & WET ) ) && ( way.wade[std::min( day, 1 )] < 0 || g & ( VISIT | GUARDED ) ) )
                return false;
            else if ( f & WET && g & BESIDE )
                return false; /* nothing is taken from the water */
            const bool up = dir == 7 || dir <= 1, down = dir >= 3 && dir <= 5;
            return !( down && g & NO_TOP ) && !( up && f & NO_TOP );
        }

        /* the movement spent after this step, FAR: there is no such step. Days that end before it are spent whole */
        uint32_t spend( const uint32_t before, const int from, const int to, const int dir, const bool hover )
        {
            const uint32_t most = static_cast<uint32_t>( me().most ), left = most - before % most, day = before / most;
            uint32_t sum = FAR;
            if ( hover && !( before % most ) )
                return FAR; /* the day ended over it */
            for ( uint32_t late = 0; late < ( hover ? 1u : 2u ) && sum == FAR; ++late ) {
                if ( !open( from, to, dir, static_cast<int>( day + late ) ) )
                    continue;
                const int straight = stepCost( from, to, static_cast<int>( day + late ) );
                const uint32_t cost = static_cast<uint32_t>( dir & 1 ? straight * 141421 / 100000 : straight );
                if ( late )
                    sum = ( day + 1 ) * most + cost;
                else if ( cost <= left )
                    sum = before + cost;
                else if ( dir & 1 && static_cast<uint32_t>( straight ) <= left )
                    sum = before + left;
            }
            if ( sum != FAR && !quickBoards && ( me().boat ? !( ground[to] & WET ) : ground[to] & MOORED && way.air[0] < 0 ) )
                sum = ( sum + most - 1 ) / most * most; /* into a boat and out of it: that is all for the day */
            return sum;
        }

        int footing( const Hero & h )
        {
            return h.can( PATHFINDING ) | static_cast<int>( homeOf( h.army ) << 2 );
        }
        void fieldBegin()
        {
            const Hero & h = me();
            if ( field.good && field.x == h.x && field.y == h.y && field.z == h.z && field.points == h.points && field.most == h.most && field.path == footing( h ) )
                return;
            field = { true, h.x, h.y, h.z, h.points, h.most, footing( h ) };
            ways();
            quickBoards = h.gives( QUICK_BOARDING ) != 0;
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
            return !heapCount || ( tile >= 0 && reach[tile] != FAR && reach[tile] <= heap[0] >> 32 );
        }

        /* counts on until the tile is settled; false: not yet, after this many steps */
        bool fieldRun( const int target, int & most )
        {
            const int level = field.z * m->size * m->size, start = field.y * m->size + field.x;
            for ( ; !settled( target ); --most ) {
                if ( most <= 0 )
                    return false;
                const uint64_t top = pop();
                const int at = static_cast<int>( top & 0xFFFFFFFF );
                if ( top >> 32 != reach[at] )
                    continue;
                const uint16_t g = ground[level + at];
                const bool flies = way.air[reach[at] >= static_cast<uint32_t>( me().most )] >= 0;
                if ( at != start && !flies && ( ( g & VISIT && !( g & OWN ) ) || ( me().boat && !( g & WET ) ) ) )
                    continue; /* one stops there */
                const bool held = at != start && !flies && g & GUARDED; /* and there, but for a step to those who watch */
                const bool hover = at != start && hovers( level + at );
                const int x = at % m->size, y = at / m->size;
                for ( int d = 0; d < 8; ++d ) {
                    const int nx = x + DX[d], ny = y + DY[d];
                    if ( nx < 0 || ny < 0 || nx >= m->size || ny >= m->size )
                        continue;
                    const int to = ny * m->size + nx;
                    if ( held && !( ground[level + to] & WILD ) )
                        continue;
                    const uint32_t cost = spend( reach[at], level + at, level + to, d, hover );
                    if ( cost < reach[to] ) {
                        reach[to] = cost;
                        cameBy[to] = static_cast<uint8_t>( d );
                        push( cost, to );
                    }
                }
            }
            return true;
        }

        /* can a way end there */
        bool goal( const int tile )
        {
            const uint16_t g = ground[tile];
            if ( g & DARK || ( g & ( BLOCKED | VISIT ) ) == BLOCKED )
                return false;
            return me().boat ? ( g & WET ? !( g & MOORED ) : !( g & VISIT ) ) : !( g & WET ) || g & SHORED;
        }

        /* the way's end: its cost, FAR: there is none; the last step. false: not known yet, after so many steps. Who flies
         * must come down before what is taken from the tile beside it */
        bool landing( const int target, uint32_t & cost, int & dir, int most )
        {
            const int level = field.z * m->size * m->size, start = field.y * m->size + field.x;
            if ( way.air[0] < 0 || !( ground[level + target] & ( BESIDE | MOORED ) ) ) {
                if ( !fieldRun( target, most ) )
                    return false;
                cost = reach[target];
                dir = cameBy[target];
                return true;
            }
            cost = FAR;
            dir = 0;
            const int x = target % m->size, y = target / m->size;
            for ( int d = 0; d < 8; ++d ) {
                const int fx = x - DX[d], fy = y - DY[d], from = fy * m->size + fx;
                if ( fx < 0 || fy < 0 || fx >= m->size || fy >= m->size || ( from != start && hovers( level + from ) ) || ground[level + from] & DARK )
                    continue;
                if ( !fieldRun( from, most ) )
                    return false;
                const uint32_t sum = reach[from] == FAR ? FAR : spend( reach[from], level + from, level + target, d, false );
                if ( sum < cost ) {
                    cost = sum;
                    dir = d;
                }
            }
            return true;
        }

        inline int turnOf( const uint32_t cost )
        {
            return static_cast<int>( std::min<uint32_t>( ( cost - 1 ) / me().most, 255 ) );
        }

        bool findPath( const int tx, const int ty )
        {
            Hero & h = me();
            const int level = h.z * m->size * m->size;
            const int start = h.y * m->size + h.x, target = ty * m->size + tx;
            me().steps = me().at = 0;
            if ( start == target || !goal( level + target ) )
                return false;
            fieldBegin();
            uint32_t cost;
            int last;
            landing( target, cost, last, 1 << 30 );
            alive();
            if ( cost == FAR )
                return false;
            int count = 0; /* only the last step is landing()'s: who flies may have passed over the target before it */
            for ( int at = target; at != start; ++count ) {
                const int d = count ? cameBy[at] : last;
                at -= DY[d] * m->size + DX[d];
            }
            constexpr int MOST = sizeof h.path / sizeof h.path[0];
            me().steps = std::min( count, MOST ); /* a longer way: its beginning */
            for ( int at = target, i = count - 1; i >= 0; --i ) {
                const int d = i + 1 < count ? cameBy[at] : last;
                if ( i < MOST )
                    me().path[i] = { static_cast<uint8_t>( at % m->size ), static_cast<uint8_t>( at / m->size ), static_cast<uint8_t>( d ),
                                  static_cast<uint8_t>( turnOf( i + 1 == count ? cost : reach[at] ) ) };
                at -= DY[d] * m->size + DX[d];
            }
            while ( count > MOST && me().steps > 1 && hovers( level + me().path[me().steps - 1].y * m->size + me().path[me().steps - 1].x ) )
                --me().steps;
            return true;
        }

        void remove( const int i )
        {
            if ( w == &person )
                placeGone( m->kind[m->thing[i].kind].id, m->kind[m->thing[i].kind].sub );
            sceneThing( i );
            m->thing[i].z = NOWHERE;
            makeGround();
        }

        void scenePath()
        {
            for ( int i = me().at; i < me().steps; ++i )
                sceneTile( me().path[i].x, me().path[i].y );
        }

        void clearPath()
        {
            scenePath();
            me().steps = me().at = 0;
        }

        void sameWay() /* its days counted anew */
        {
            if ( me().at >= me().steps )
                return;
            const Step last = me().path[me().steps - 1];
            clearPath();
            findPath( last.x, last.y );
            scenePath();
        }

        /* as many as one can tell from afar */
        const char * howMany( const int n, const bool inside ) /* inside a sentence */
        {
            static const uint16_t FROM[8] = { 5, 10, 20, 50, 100, 250, 500, 1000 };
            int i = 0;
            while ( i < 8 && n >= FROM[i] )
                ++i;
            return phrase( "arraytxt.txt", 175 + 3 * i + inside ); /* few, several, a pack, lots, a horde, a throng, a swarm, zounds, a legion */
        }

        Hero & rivalHero( int i );
        const char * nameOf( const Thing & t )
        {
            static char s[64];
            const Kind & k = m->kind[t.kind];
            s[0] = 0;
            if ( k.id == ARTIFACT )
                worldArt( k.sub, s, sizeof s );
            else if ( k.id == SCROLL )
                worldArt( static_cast<uint16_t>( ART_SCROLL + t.amount ), s, sizeof s );
            else if ( k.id == RESOURCE )
                resources.cell( k.sub, 0, s, sizeof s );
            else if ( k.id == DWELLING_1 )
                homes.cell( k.sub, 0, s, sizeof s );
            else if ( k.id == DWELLING_4 )
                rareHomes.cell( k.sub, 0, s, sizeof s );
            else if ( k.id == MINE || k.id == ABANDONED )
                mines.cell( std::min<int>( k.sub, 7 ), 0, s, sizeof s );
            else if ( k.id == CREATURE_BANK )
                banks.cell( 2 + 4 * k.sub, 0, s, sizeof s );
            else if ( k.id == KEYMASTER || k.id == BORDER_GUARD || k.id == BORDER_GATE ) {
                tents.cell( k.sub & 7, 0, s, sizeof s - 32 );
                strcat( s, " " );
                names.cell( k.id, 0, s + strlen( s ), 31 );
            }
            else if ( k.id == MONSTER && k.sub < CREATURES ) {
                snprintf( s, sizeof s, "%s %s", howMany( static_cast<int>( herd( t ) ), false ), creature[k.sub].plural );
            }
            else if ( hero( k.id ) ) {
                const Hero & h = rivalHero( static_cast<int>( &t - m->thing ) );
                snprintf( s, sizeof s, "%s, %s, level %d", h.name, h.rank, h.level );
            }
            if ( !s[0] )
                names.cell( k.id, 0, s, sizeof s );
            return s;
        }

        void gain( const int what, const int n )
        {
            char s[24];
            resources.cell( what, 0, s, sizeof s );
            w->have[what] += n;
            tell( "+%d %s", n, s );
        }

        void finds( const int what, const int n ) /* the same, and it is told in the corner */
        {
            gain( what, n );
            if ( w != &person || !prefs.corner )
                return;
            w->messageMs = 0;
            found.count %= 2;
            found.what[found.count] = what;
            found.many[found.count++] = n;
        }

        /* the other end of a gate for good: those above in their order, by rows, take each the nearest below that is still free; -1 */
        int gateOf( const int i )
        {
            constexpr int MOST = 128;
            int16_t gate[2][MOST];
            int n[2] = { 0, 0 };
            for ( int j = 0; j < m->things; ++j ) {
                const Thing & t = m->thing[j];
                if ( t.z < 2 && m->kind[t.kind].id == GATE && n[t.z] < MOST )
                    gate[t.z][n[t.z]++] = static_cast<int16_t>( j );
            }
            std::sort( gate[0], gate[0] + n[0], []( const int a, const int b ) {
                const Thing &p = m->thing[a], &q = m->thing[b];
                return p.y != q.y ? p.y < q.y : p.x < q.x;
            } );
            for ( int u = 0; u < n[0]; ++u ) {
                const Thing & t = m->thing[gate[0][u]];
                int best = -1, bestD = 1 << 30;
                for ( int l = 0; l < n[1]; ++l ) {
                    if ( gate[1][l] < 0 )
                        continue;
                    const Thing & o = m->thing[gate[1][l]];
                    const int d = ( o.x - t.x ) * ( o.x - t.x ) + ( o.y - t.y ) * ( o.y - t.y );
                    if ( d < bestD ) {
                        bestD = d;
                        best = l;
                    }
                }
                if ( best < 0 )
                    break;
                if ( gate[0][u] == i )
                    return gate[1][best];
                if ( gate[1][best] == i )
                    return gate[0][u];
                gate[1][best] = -1;
            }
            return -1;
        }

        void attack( int i, int x, int y, bool here );
        void says( int thing, int line, uint8_t kind = 0 );
        inline bool friendly( int owner );
        void scholars( Hero & a, Hero & b );
        /* through a gate to its other end, through a monolith to the next of its kind where nobody stands. When
         * somebody is at the only end he is not let in: an enemy there is fought, and through a gate his own two heroes meet (as in VCMI) */
        void through( const int i )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            int x, y, own = -1, stands = -1;
            const auto free = [&]( const int j ) {
                if ( !entrance( m->thing[j], x, y ) )
                    return false;
                const int z = m->thing[j].z, h = heroAt( x, y, z, w->now );
                int f = figureAt( x, y, z ), a, b;
                for ( int n = 0; n < m->things && f < 0 && h < 0; ++n ) /* one who has not moved since the beginning */
                    if ( const Thing & o = m->thing[n]; o.z == z && hero( m->kind[o.kind].id ) && entrance( o, a, b ) && a == x && b == y )
                        f = n;
                if ( h >= 0 )
                    own = h;
                else if ( f >= 0 )
                    stands = f;
                return h < 0 && f < 0;
            };
            int best = -1;
            if ( k.id == GATE ) {
                const int j = gateOf( i );
                if ( j < 0 ) {
                    says( i, 153 ); /* rubble */
                    return;
                }
                best = free( j ) ? j : -1;
            }
            else
                for ( int n = 1; n < m->things && best < 0; ++n ) {
                    const int j = ( i + n ) % m->things;
                    const Thing & o = m->thing[j];
                    if ( o.z != NOWHERE && m->kind[o.kind].id == ( k.id == MONOLITH_IN ? uint8_t( MONOLITH_OUT ) : k.id ) && m->kind[o.kind].sub == k.sub && free( j ) )
                        best = j;
                }
            if ( best >= 0 ) {
                me().x = static_cast<uint8_t>( x );
                me().y = static_cast<uint8_t>( y );
                me().z = m->thing[best].z;
                lookHero( me() );
            }
            else if ( stands >= 0 && w == &person && !friendly( m->thing[stands].owner ) )
                attack( stands, me().x, me().y, false );
            else if ( own >= 0 && k.id == GATE ) {
                met = own;
                scholars( me(), w->list[own] );
            }
            else if ( own >= 0 || stands >= 0 )
                tell( "%s stands at the other end", own >= 0 ? w->list[own].name : rivalHero( stands ).name );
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
        int dayPoints( const Hero & h )
        {
            static const uint16_t by[9] = { 1500, 1560, 1630, 1700, 1760, 1830, 1900, 1960, 2000 };
            int slowest = 11;
            for ( const Force & f : h.army )
                if ( f.who < CREATURES )
                    slowest = std::min<int>( slowest, creature[f.who].speed );
            if ( h.boat ) {
                static const uint8_t more[4] = { 0, 50, 100, 150 };
                int lights = 0;
                for ( int i = 0; i < m->things; ++i )
                    lights += m->thing[i].z != NOWHERE && m->thing[i].owner == w->player && m->kind[m->thing[i].kind].id == LIGHTHOUSE;
                for ( int i = 0; i < towns; ++i ) /* a Castle's own */
                    lights += town[i].owner == w->player && town[i].type == 0 && town[i].has >> SPECIAL_1 & 1;
                return 15 * ( 100 + h.more( NAVIGATION, more[h.can( NAVIGATION )] ) ) + h.gives( SEA ) + 500 * lights;
            }
            return by[std::max( slowest, 3 ) - 3] * ( 100 + h.more( LOGISTICS, 10 * h.can( LOGISTICS ) ) ) / 100 + h.gives( LAND ) + ( h.stables ? 400 : 0 );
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

        /* the lines of each kind of creatures in crtraits.txt have three of titles between them; -1: one of these */
        int creatureOf( const int line )
        {
            return line < 2          ? -1
                   : line < 138      ? ( ( line - 2 ) % 17 < 14 ? ( line - 2 ) / 17 * 14 + ( line - 2 ) % 17 : -1 )
                   : line < 144      ? line - 138 + 112
                   : line < 147      ? -1
                   : line < 161      ? line - 147 + 118
                   : line < 164      ? -1
                   : line < 164 + 13 ? line - 164 + 132
                   : line >= 180 && line < 180 + FIGHTING - CREATURES ? line - 180 + CREATURES
                                     : -1;
        }

        /* some translations have a third form of the names there, and all the numbers one column further */
        int nameForms( const Text & t )
        {
            char s[4];
            t.cell( 2, 2, s, sizeof s );
            return s[0] && ( s[0] < '0' || s[0] > '9' ) ? 3 : 2;
        }

        bool readCreatures( const Lod & lod )
        {
            Text t = {};
            t.load( lod, "crtraits.txt" );
            creature = static_cast<Creature *>( bigAlloc( FIGHTING * sizeof( Creature ) ) );
            if ( !t.p || !creature ) {
                t.drop();
                return false;
            }
            memset( creature, 0, FIGHTING * sizeof( Creature ) );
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
            const int forms = nameForms( t );
            for ( int line = 0; p < end; ++line ) {
                /* the lines of each kind of creatures have three of titles between them */
                const int c = creatureOf( line );
                if ( c >= 0 && c < FIGHTING ) {
                    Creature & to = creature[c];
                    int v[21];
                    word( to.name, sizeof to.name );
                    word( to.plural, sizeof to.plural );
                    if ( char third[4]; forms == 3 )
                        word( third, sizeof third );
                    p = numbers( p, end, v, 21 );
                    for ( int r = 0; r < RESOURCES; ++r )
                        to.cost[r] = static_cast<uint16_t>( v[r] );
                    uint16_t * const field[] = { &to.growth, &to.horde, &to.hp, &to.speed, &to.attack, &to.defense, &to.low, &to.high, &to.shots };
                    for ( int i = 0; i < 9; ++i )
                        *field[i] = static_cast<uint16_t>( v[9 + i] );
                    to.value = v[8];
                    to.few = static_cast<uint16_t>( v[19] ); /* 18: the spells they cast */
                    to.lots = static_cast<uint16_t>( v[20] );
                }
                for ( Quotes q( t.p, t.n ); p < end && ( q.in( static_cast<char>( *p ) ) || *p != '\n' ); ++p )
                    ;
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
                for ( Quotes q( t.p, t.n ); p < end && ( q.in( static_cast<char>( *p ) ) || *p != '\n' ); ++p )
                    ;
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

        /* the lines with a level: first those for the map, then those for battles; then what creatures do */
        bool readSpells( const Lod & lod )
        {
            Text t = {};
            t.load( lod, "sptraits.txt" );
            spell = static_cast<Spell *>( bigAlloc( ( SPELLS + BEASTLY ) * sizeof( Spell ) ) );
            if ( !t.p || !spell ) {
                t.drop();
                return false;
            }
            memset( spell, 0, ( SPELLS + BEASTLY ) * sizeof( Spell ) );
            int n = 0;
            for ( uint32_t i = 0; i < t.n && n < SPELLS + BEASTLY; ) {
                Spell s = {};
                char c[32];
                uint32_t k = 0;
                int column = 0;
                for ( Quotes q( t.p, t.n ); i < t.n; ++i ) {
                    const char ch = static_cast<char>( t.p[i] );
                    const bool quoted = q.in( ch );
                    if ( ch == '"' )
                        continue;
                    if ( quoted || ( ch != '\t' && ch != '\n' ) ) {
                        if ( k + 1 < sizeof c && ch != '\r' )
                            c[k++] = ch;
                    }
                    else {
                        c[k] = 0;
                        const int v = atoi( c );
                        if ( !column )
                            snprintf( s.name, sizeof s.name, "%.27s", c );
                        else if ( column == 1 )
                            snprintf( s.brief, sizeof s.brief, "%.23s", c );
                        else if ( column == 2 )
                            s.level = static_cast<uint8_t>( v );
                        else if ( column < 7 )
                            s.schools |= static_cast<uint8_t>( marked( c[strspn( c, " " )] ) << ( column - 3 ) );
                        else if ( column < 11 )
                            s.cost[column - 7] = static_cast<uint8_t>( v );
                        else if ( column == 11 )
                            s.power = static_cast<uint8_t>( v );
                        else if ( column < 16 )
                            s.effect[column - 12] = static_cast<uint16_t>( v );
                        else if ( column < 25 )
                            s.chance[column - 16] = static_cast<uint8_t>( v );
                        k = 0;
                        ++column;
                        if ( ch == '\n' )
                            break;
                    }
                }
                ++i;
                if ( n < SPELLS ? s.level < 1 || s.level > GUILD : !s.brief[0] )
                    continue;
                s.battle = n >= 10;
                spell[n++] = s;
            }
            t.drop();
            alive();
            return n == SPELLS + BEASTLY;
        }

        inline bool in( const uint8_t * bits, const int i )
        {
            return bits[i / 8] >> i % 8 & 1;
        }

        /* as VCMI does: first what the map wants, then by chance, each once */
        void stockGuild( Town & t, const Extra * e )
        {
            int n[GUILD] = {}, weight[SPELLS], sum = 0;
            memset( t.spells, 255, sizeof t.spells );
            const auto put = [&]( const int id ) {
                const int l = spell[id].level - 1;
                if ( n[l] < SCROLLS )
                    t.spells[l][n[l]++] = static_cast<uint8_t>( id );
            };
            for ( int i = 0; i < SPELLS; ++i ) {
                const bool must = e && in( e->spells, i );
                if ( must )
                    put( i );
                weight[i] = must || in( m->noSpells, i ) || ( e && in( e->never, i ) ) ? 0 : spell[i].chance[t.type];
                sum += weight[i];
            }
            std::swap( seed, spellSeed );
            while ( sum ) {
                int at = random( sum ), id = 0;
                while ( at >= weight[id] )
                    at -= weight[id++];
                put( id );
                sum -= weight[id];
                weight[id] = 0;
            }
            std::swap( seed, spellSeed );
        }

        /* those at the gate and in the garrison learn what the guild has */
        void teach()
        {
            for ( int i = 0; i < towns; ++i ) {
                const Town & t = town[i];
                const int level = t.owner == w->player ? worldGuild( t ) : 0;
                if ( !level )
                    continue;
                for ( const int who : { worldVisitor( t ), worldKeeper( t ) } )
                    for ( int id = 0; who >= 0 && w->list[who].book && t.type == 8 && t.has >> GRAIL & 1 && id < SPELLS; ++id ) /* the Aurora Borealis: every spell there is */
                        if ( spell[id].level <= std::min( level, 2 + w->list[who].can( WISDOM ) ) && !in( m->noSpells, id ) )
                            w->list[who].spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                for ( const int who : { worldVisitor( t ), worldKeeper( t ) } )
                    for ( int l = 0; who >= 0 && w->list[who].book && l < std::min( level, 2 + w->list[who].can( WISDOM ) ); ++l )
                        for ( int k = 0; k < worldScrolls( t, l ); ++k )
                            if ( const int id = t.spells[l][k]; id < SPELLS )
                                w->list[who].spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
            }
        }

        inline uint64_t bit( const int id )
        {
            return 1ULL << id;
        }

        /* a town's picture on the map tells whether it has a fort and a capitol; the map itself has only its editor's */
        void face( const Town & t )
        {
            static const char * const LOOK[3][TOWN_TYPES] = {
                { "avccast0", "avcramp0", "avctowr0", "avcinft0", "avcnecr0", "avcdung0", "avcstro0", "avcftrt0", "avchfor0" },
                { "avccasx0", "avcramx0", "avctowx0", "avcinfx0", "avcnecx0", "avcdunx0", "avcstrx0", "avcftrx0", "avchforx" },
                { "avccasz0", "avcramz0", "avctowz0", "avcinfz0", "avcnecz0", "avcdunz0", "avcstrz0", "avcforz0", "avchforz" }
            };
            const int have = m->thing[t.thing].kind;
            Kind want = m->kind[have];
            snprintf( want.def, sizeof want.def, "%s.def", LOOK[!( t.has & bit( FORT ) ) ? 0 : t.has & bit( CAPITOL ) ? 2 : 1][t.type] );
            if ( want.id != TOWN || !strcasecmp( want.def, m->kind[have].def ) )
                return;
            int kind = 0;
            while ( kind < m->kinds && !( m->kind[kind].id == TOWN && m->kind[kind].sub == want.sub && !strcasecmp( m->kind[kind].def, want.def )
                                          && !memcmp( m->kind[kind].block, want.block, sizeof want.block ) && !memcmp( m->kind[kind].visit, want.visit, sizeof want.visit ) ) )
                ++kind;
            want.sprite = nullptr;
            if ( kind == m->kinds && ( kind = m->addKind( want ) ) < 0 )
                return; /* no memory: it stays as it is */
            if ( plays )
                sceneThing( t.thing );
            m->thing[t.thing].kind = static_cast<uint16_t>( kind );
            if ( plays )
                sceneThing( t.thing );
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
            face( t );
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

        void join( Force * a, const int who, const int many )
        {
            Force * to = nullptr;
            for ( int i = ARMY; i-- && many > 0; )
                if ( a[i].who == NOBODY || a[i].who == who )
                    to = !to || a[i].who == who || to->who != who ? &a[i] : to;
            if ( to )
                *to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( std::min( ( to->who == who ? to->many : 0 ) + many, 9999 ) ) };
        }
        /* the towns of the other colours: nobody plays for them yet, so what is for hire there goes into the garrison by itself */
        void rivalGuard( Town & t )
        {
            for ( int l = 0; l < LEVELS; ++l ) {
                join( t.guard, TOWNS[t.type].creature[l][t.has >> ( DWELLING_UP + l ) & 1], t.pool[l] );
                t.pool[l] = 0;
            }
        }
        /* nobody's towns, once a week, as VCMI has it: some of one level, the later the higher */
        void neutralGuard( Town & t, const int week )
        {
            static const uint8_t most[LEVELS] = { 2, 5, 9, 14, 18, 21, 27 };
            if ( random( 100 ) >= ( t.has & bit( FORT ) ? 80 : 40 ) )
                return;
            int sum = 0, level = 0;
            for ( int i = 0; i < 3; ++i )
                sum += random( std::min( week, 9 ) + 1 );
            while ( sum > most[level] )
                ++level;
            const uint16_t * const kinds = TOWNS[t.type].creature[level];
            int who = kinds[0];
            for ( const Force & f : t.guard )
                if ( f.who == kinds[1] )
                    who = kinds[1];
            join( t.guard, who, creature[who].growth );
            t.pool[level] = static_cast<uint16_t>( std::max( 0, t.pool[level] - creature[who].growth ) );
            if ( who == kinds[0] && random( 100 ) < 5 )
                for ( Force & f : t.guard )
                    if ( f.who == who )
                        f.who = kinds[1];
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
                stockGuild( to, e );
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

        /* what a hero has learnt; the map may have a limit to it */
        int levelLimit()
        {
            return m->levelMost && m->levelMost < MOST_LEVELS ? m->levelMost : MOST_LEVELS;
        }
        void wiser( Hero & h, const int by )
        {
            const int64_t most = m->levelMost ? worldExperience( levelLimit() ) : 2000000000;
            if ( by > 0 && h.experience >= most && w == &person )
                tell( enough, h.name );
            h.experience = static_cast<int>( std::max<int64_t>( h.experience, std::min( int64_t( h.experience ) + by, most ) ) );
        }

        /* somewhere already: the player's, in the taverns, or the map has it for somebody */
        bool taken( const int id )
        {
            for ( int i = 0; i < w->heroes; ++i )
                if ( w->list[i].id == id )
                    return true;
            for ( int i = 0; i < OFFERS; ++i )
                if ( w->offered[i] && w->offer[i].id == id )
                    return true;
            for ( const Kept & k : kept )
                if ( k.player != 255 && front( k ).id == id )
                    return true;
            for ( int i = 0; w != &person && i < person.heroes; ++i )
                if ( person.list[i].id == id )
                    return true;
            for ( int i = 0; w != &person && i < OFFERS; ++i )
                if ( person.offered[i] && person.offer[i].id == id )
                    return true;
            for ( int p = 0; p < 8; ++p )
                for ( int i = 0; i < OFFERS && absent( p ); ++i )
                    if ( inns[p].offered[i] && inns[p].offer[i].id == id )
                        return true;
            for ( int p = 0; p < 8 && starting && planned; ++p ) /* he is to come yet */
                if ( setup.hero[p] == id )
                    return true;
            if ( expected( id ) )
                return true;
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const uint8_t kind = m->kind[t.kind].id;
                if ( ( kind == HERO || kind == ANY_HERO || kind == PRISON ) && t.z != NOWHERE && t.extra != NO_EXTRA && m->extra[t.extra].hero == id )
                    return true;
            }
            return false;
        }

        /* who it is, by the class known already */
        void whoIs( Hero & h, const Extra * e )
        {
            static const uint8_t special[12] = { 0, 15, 0, 5, 2, 12, 8, 10, 0, 10, 12, 6 }; /* the campaigns' heroes are of these classes */
            if ( e && e->hero < 156 && !replaced( e->hero ) ) {
                h.id = e->hero;
                h.type = h.id < 144 ? static_cast<uint8_t>( h.id / 8 ) : special[h.id - 144];
            }
            else
                for ( int first = random( 8 ), i = 0; i < 8; ++i ) {
                    h.id = static_cast<uint8_t>( h.type * 8 + ( first + i ) % 8 );
                    if ( !taken( h.id ) )
                        break;
                }
        }

        int levelOf( const int experience )
        {
            int n = 1;
            while ( n < MOST_LEVELS && worldExperience( n + 1 ) <= experience )
                ++n;
            return n;
        }

        void learn( Hero & h, const Able & a )
        {
            for ( Able & k : h.able )
                if ( !k.level || k.what == a.what ) {
                    k = a;
                    return;
                }
        }
        int ables( const Hero & h )
        {
            int n = 0;
            for ( const Able & a : h.able )
                n += a.level != 0;
            return n;
        }

        /* To the next level: a primary skill by the class' chances, and up to two secondary ones to choose from: a better
         * one of his, then a new one. Wisdom and the schools of magic do not stay away for long. As VCMI has it */
        void grow( Hero & h, Rise & to )
        {
            const auto share = [&]( const int column ) {
                char c[8];
                ranks.cell( 2 + h.type, column, c, sizeof c );
                return atoi( c );
            };
            std::swap( seed, riseSeed );
            to = {};
            to.level = ++h.level;
            int part[4], sum = 0;
            for ( int i = 0; i < 4; ++i )
                sum += part[i] = i > 1 && worldNoMagic( h ) ? 0 : share( ( h.level < 10 ? 6 : 10 ) + i );
            int at = random( std::max( sum, 1 ) );
            while ( to.primary < 3 && at >= part[to.primary] )
                at -= part[to.primary++];

            const bool mage = h.type & 1;
            constexpr uint32_t WISE = 1u << WISDOM, SCHOOLS = 1u << FIRE_MAGIC | 1u << AIR_MAGIC | 1u << WATER_MAGIC | 1u << EARTH_MAGIC;
            const bool wise = ++h.noWisdom >= ( mage ? 3 : 6 ), school = ++h.noSchool >= ( mage ? 3 : 4 );
            uint32_t own = 0, fresh = 0;
            int weight[ABILITIES];
            for ( int i = 0; i < ABILITIES; ++i ) {
                const int has = h.can( i );
                weight[i] = share( 14 + i );
                if ( has )
                    own |= static_cast<uint32_t>( has < 3 ) << i;
                else if ( weight[i] && !( m->noAble >> i & 1 ) )
                    fresh |= 1u << i;
            }
            if ( ables( h ) == ABLE )
                fresh = 0;
            const auto pick = [&]( uint32_t & from ) {
                if ( !from || to.choices == 2 )
                    return;
                const uint32_t few = wise && from & WISE ? from & WISE : school && from & SCHOOLS ? from & SCHOOLS : from;
                int all = 0, id = 0;
                for ( int i = 0; i < ABILITIES; ++i )
                    all += few >> i & 1 ? std::max( weight[i], 1 ) : 0;
                for ( int n = random( all );; ++id ) {
                    const int one = few >> id & 1 ? std::max( weight[id], 1 ) : 0;
                    if ( n < one )
                        break;
                    n -= one;
                }
                from &= ~( 1u << id );
                to.choice[to.choices++] = { static_cast<uint8_t>( id ), static_cast<uint8_t>( h.can( id ) + 1 ) };
            };
            pick( own );
            pick( fresh );
            pick( own );
            pick( fresh );
            for ( int i = 0; i < to.choices; ++i ) {
                if ( 1u << to.choice[i].what & WISE )
                    h.noWisdom = 0;
                if ( 1u << to.choice[i].what & SCHOOLS )
                    h.noSchool = 0;
            }
            std::swap( seed, riseSeed );
        }

        void usualArmy( Hero & h, const bool whole )
        {
            const int type = h.type / 2 % TOWN_TYPES;
            char s[32];
            for ( int i = 0; i < 3; ++i ) {
                people.cell( 2 + h.id, 2 + 3 * i, s, sizeof s );
                const int high = atoi( s );
                people.cell( 2 + h.id, 1 + 3 * i, s, sizeof s );
                const int low = atoi( s );
                people.cell( 2 + h.id, 3 + 3 * i, s, sizeof s );
                int engine = CATAPULT;
                while ( engine < FIGHTING && !sameName( s, creature[engine].name ) )
                    ++engine;
                if ( engine < FIGHTING ) {
                    if ( engine != CATAPULT && whole )
                        h.machines |= static_cast<uint8_t>( machineBit( engine ) );
                    continue;
                }
                int who = TOWNS[type].creature[i][0];
                for ( int c = 0; c < CREATURES; ++c )
                    if ( sameName( s, creature[c].name ) || sameName( s, creature[c].plural ) )
                        who = c;
                h.army[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( std::max( 1, low + random( std::max( 1, high - low + 1 ) ) ) ) };
            }
        }
        /* its name, skills and army; whole: all of the stacks one of its kind begins with */
        void makeHero( Hero & h, const Extra * e, const bool whole )
        {
            const Text & list = people;
            char s[32];
            if ( const Extra * const all = m->shapeOf( h.id ) ) { /* on this map he is so, wherever he comes from; what his thing says goes first */
                static Extra both H3_COLD;
                both = *all;
                if ( e ) {
                    both = *e;
                    if ( !e->name[0] )
                        memcpy( both.name, all->name, sizeof both.name );
                    if ( !e->face )
                        both.face = all->face;
                    if ( !e->experience )
                        both.experience = all->experience;
                    if ( !e->ownSkills && all->ownSkills ) {
                        both.ownSkills = true;
                        memcpy( both.able, all->able, sizeof both.able );
                    }
                    if ( !e->ownPrimary && all->ownPrimary ) {
                        both.ownPrimary = true;
                        memcpy( both.primary, all->primary, sizeof both.primary );
                    }
                    if ( !e->ownSpells && all->ownSpells ) {
                        both.ownSpells = true;
                        memcpy( both.spells, all->spells, sizeof both.spells );
                    }
                    if ( !e->ownArts && all->ownArts ) {
                        both.ownArts = true;
                        both.book = all->book;
                        both.machines = all->machines;
                        memcpy( both.worn, all->worn, sizeof both.worn );
                        memcpy( both.pack, all->pack, sizeof both.pack );
                    }
                }
                e = &both;
            }
            h.face = e && e->face && e->face != 1 + h.id ? e->face : 0;
            if ( e && e->name[0] )
                snprintf( h.name, sizeof h.name, "%s", e->name );
            else
                list.cell( 2 + h.id, 0, h.name, sizeof h.name );
            ranks.cell( 2 + h.type, 0, h.rank, sizeof h.rank );
            if ( h.id == GEM && marching && crusade.march.odd & GEM_WITCH )
                snprintf( h.rank, sizeof h.rank, "%s", sorceress );
            for ( int i = 0; i < 4; ++i ) {
                ranks.cell( 2 + h.type, 2 + i, s, sizeof s );
                h.skill[i] = static_cast<uint8_t>( atoi( s ) );
            }
            const HeroFacts & f = HEROES[h.id < 156 ? h.id : 0];
            const bool own = e && e->ownSkills;
            memset( h.able, 0, sizeof h.able );
            memcpy( h.able, own ? e->able : f.able, own ? sizeof e->able : sizeof f.able );
            if ( e && e->ownPrimary )
                memcpy( h.skill, e->primary, sizeof h.skill );
            h.level = 1;
            h.noWisdom = h.noSchool = 0;
            h.experience = e && e->experience ? e->experience : 40 + random( 50 );
            while ( h.level < levelOf( h.experience ) ) { /* what the map says of him holds for this level */
                Rise next;
                grow( h, next );
                if ( !( e && e->ownPrimary ) )
                    ++h.skill[next.primary];
                if ( next.choices && !own )
                    learn( h, next.choice[random( next.choices )] );
            }
            h.book = f.spell < SPELLS;
            memset( h.spells, 0, sizeof h.spells );
            if ( e && e->ownSpells ) {
                memcpy( h.spells, e->spells, sizeof h.spells );
                for ( const uint8_t b : h.spells )
                    h.book |= b != 0;
            }
            else if ( h.book )
                h.spells[f.spell / 8] = static_cast<uint8_t>( 1 << f.spell % 8 );
            noArmy( h.army );
            h.machines = e ? e->machines : 0;
            memset( h.worn, 0, sizeof h.worn );
            memset( h.pack, 0, sizeof h.pack );
            h.packed = 0;
            if ( e && e->ownArts ) {
                h.book = e->book || e->ownSpells;
                for ( int i = 0; i < WORN; ++i )
                    if ( e->worn[i] && !artWear( h, e->worn[i], i ) )
                        artGive( h, e->worn[i] );
                for ( const uint16_t a : e->pack )
                    if ( a && h.packed < PACK )
                        h.pack[h.packed++] = a;
            }
            h.mana = worldManaMost( h );
            const int type = h.type / 2 % TOWN_TYPES;
            if ( e && e->hasArmy )
                takeArmy( h.army, e->army, type );
            else
                usualArmy( h, whole );
            bool any = false;
            for ( const Force & f : h.army )
                any = any || f.many;
            if ( !any )
                h.army[0] = { TOWNS[type].creature[0][0], 10 };
            if ( !whole )
                for ( int i = 0; i < ARMY; ++i )
                    h.army[i] = { static_cast<uint16_t>( i ? NOBODY : h.army[0].who == NOBODY ? TOWNS[type].creature[0][0] : h.army[0].who ), static_cast<uint16_t>( !i ) };
            h.most = h.points = dayPoints( h );
        }

        /* wild creatures without a number get theirs, and there are more of them each week */
        void herds( const bool grow )
        {
            std::swap( seed, herdSeed );
            for ( int i = 0; i < m->things; ++i ) {
                Thing & t = m->thing[i];
                const Kind & k = m->kind[t.kind];
                if ( k.id != MONSTER || k.sub >= CREATURES || t.z == NOWHERE )
                    continue;
                int n = herd( t );
                if ( !n )
                    n = std::max( 1, creature[k.sub].few + random( std::max( 1, creature[k.sub].lots - creature[k.sub].few + 1 ) ) );
                else if ( grow && !( t.amount & SAME_AMOUNT ) && n < 4000 )
                    n = std::min( 4000, n + ( n * 10 + random( 100 ) ) / 100 );
                t.amount = static_cast<uint16_t>( n | ( t.amount & SAME_AMOUNT ) );
            }
            std::swap( seed, herdSeed );
        }

        bool guarded( const Force * a )
        {
            for ( int i = 0; i < ARMY; ++i )
                if ( a[i].who < CREATURES && a[i].many )
                    return true;
            return false;
        }

        Siege siegeOf( const Town & t )
        {
            const auto has = [&]( const int id ) { return t.has >> id & 1; };
            Siege s = { static_cast<uint8_t>( has( CASTLE ) ? 3 : has( CITADEL ) ? 2 : has( FORT ) ? 1 : 0 ), t.type, 0 };
            for ( int id = 0; id < BUILDINGS; ++id )
                s.built = static_cast<uint8_t>( s.built + ( has( id ) && TOWNS[t.type].after[id] == NOTHING ) );
            return s;
        }

        /* ---- places without a fight ---- */
        uint32_t mix( const uint32_t a, const uint32_t b )
        {
            uint32_t n = ( placeSeed ^ a * 0x9E3779B9u ) + b * 0x85EBCA6Bu;
            n = ( n ^ n >> 15 ) * 0x2C1B3C6Du;
            n = ( n ^ n >> 12 ) * 0x297A2D39u;
            return n ^ n >> 15;
        }

        /* the dwellings by their subclass */
        constexpr uint8_t HOMES[80] = { 106, 96, 74, 66, 68, 10, 14, 112, 12, 94, 54, 104, 16,  113, 52, 18, 114, 30,  36,  86,  98,  84,  44,  102, 26,  4,   72,
                                        46,  110, 42, 100, 34, 80, 76, 78, 8,  38, 48, 90, 88, 50, 82, 92, 28, 40, 22, 70, 115, 60,  108, 20,  24,  64,  62,
                                        56,  58,  0, 2,  6,  118, 120, 130, 132, 133, 134, 135, 136, 137, 24, 112, 113, 114, 115, 138, 139, 140, 141, 142, 143, 144 };
        constexpr uint8_t FOUR[2][4] = { { 112, 115, 114, 113 }, { 33, 32, 116, 117 } }; /* the conflux, the factory of golems */

        bool home( const uint8_t id )
        {
            return id == DWELLING_1 || id == DWELLING_4;
        }

        /* 1..7 */
        int rankOf( const int who )
        {
            static const uint8_t others[] = { 5, 6 }, last[] = { 7, 7, 7, 7, 6, 4, 1, 1, 2, 3, 3, 2, 5 };
            if ( who >= 132 )
                return last[std::min( who - 132, 12 )];
            if ( who == 116 || who == 117 )
                return others[who - 116];
            for ( int t = 0; t < TOWN_TYPES; ++t )
                for ( int l = 0; l < LEVELS; ++l )
                    if ( TOWNS[t].creature[l][0] == who || TOWNS[t].creature[l][1] == who )
                        return l + 1;
            return 1;
        }

        /* who may be hired there; NOBODY */
        int dweller( const int thing, const int slot )
        {
            const Kind & k = m->kind[m->thing[thing].kind];
            if ( k.id == DWELLING_4 )
                return slot < 4 && k.sub < 2 ? FOUR[k.sub][slot] : int( NOBODY );
            if ( slot )
                return NOBODY;
            if ( k.id == REFUGEES ) { /* others each week */
                int who = static_cast<int>( mix( thing, w->day / 7 ) % ( CREATURES - 4 ) );
                for ( const int none : { 122, 124, 126, 128 } )
                    who += who >= none;
                return who;
            }
            return k.sub < sizeof HOMES ? HOMES[k.sub] : int( NOBODY );
        }
        /* how many wait there: of four kinds in four bits each */
        int waiting( const Thing & t, const int slot )
        {
            return m->kind[t.kind].id == DWELLING_4 ? t.amount >> 4 * slot & 15 : t.amount;
        }
        void wait( Thing & t, const int slot, const int n )
        {
            if ( m->kind[t.kind].id == DWELLING_4 )
                t.amount = static_cast<uint16_t>( ( t.amount & ~( 15 << 4 * slot ) ) | std::min( n, 15 ) << 4 * slot );
            else
                t.amount = static_cast<uint16_t>( n );
        }

        /* the strong ones do not let others in; false: nobody is there */
        bool homeGuard( const int i, Force * to )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            noArmy( to );
            if ( t.owner == w->player )
                return false;
            if ( k.id == DWELLING_4 ) {
                to[0] = { static_cast<uint16_t>( k.sub ? 116 : 113 ), static_cast<uint16_t>( k.sub ? 9 : 12 ) };
                if ( k.sub )
                    to[1] = { 117, 6 };
                return true;
            }
            const int who = dweller( i, 0 );
            if ( who == NOBODY || rankOf( who ) < 5 )
                return false;
            to[0] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( 3 * creature[who].growth ) };
            return true;
        }

        /* ---- places with a fight ---- */
        /* What guards them and what they give, by how rich they are: three of ten are of the first kind, of the second and of
         * the third, one of the fourth. The game has the same numbers in
         * crbanks.txt; the nagas have sulfur there, gems are of the HD mod */
        constexpr struct
        {
            uint8_t who, many[4]; /* in each of five stacks */
            uint8_t join, joins[4];
            uint8_t what, gives[4], gold[4]; /* what: a Resource; gold: in hundreds */
        } BANKS[7] = { { 94, { 4, 6, 8, 10 }, 0, {}, RESOURCES, { 4, 6, 8, 10 }, {} }, /* of everything but gold */
                       { 16, { 10, 15, 20, 30 }, 0, {}, CRYSTAL, { 2, 3, 5, 10 }, { 25, 40, 50, 75 } },
                       { 4, { 10, 20, 30, 40 }, 12, { 1, 2, 3, 4 }, WOOD, {}, {} },
                       { 42, { 20, 30, 40, 60 }, 0, {}, MERCURY, { 2, 3, 4, 6 }, { 10, 15, 20, 30 } },
                       { 76, { 4, 6, 8, 10 }, 0, {}, SULFUR, { 5, 6, 8, 10 }, { 20, 30, 40, 50 } },
                       { 38, { 2, 3, 4, 6 }, 0, {}, SULFUR, { 8, 12, 16, 24 }, { 40, 60, 80, 120 } },
                       { 105, { 6, 9, 12, 18 }, 108, { 4, 6, 8, 12 }, WOOD, {}, {} } };
        constexpr uint8_t DEAD[4][5][2] = { { { 56, 10 }, { 58, 10 }, { 58, 10 }, { 56, 10 }, { 56, 10 } },
                                            { { 56, 13 }, { 58, 10 }, { 60, 5 }, { 58, 10 }, { 56, 12 } },
                                            { { 56, 20 }, { 58, 20 }, { 60, 10 }, { 62, 5 }, {} },
                                            { { 56, 20 }, { 58, 20 }, { 60, 10 }, { 62, 10 }, {} } };
        constexpr uint8_t DRAGONS_[4][4][2] = { { { 26, 8 }, { 82, 5 }, { 27, 2 }, { 83, 1 } },
                                                { { 26, 8 }, { 82, 6 }, { 27, 3 }, { 83, 2 } },
                                                { { 26, 8 }, { 82, 6 }, { 27, 4 }, { 83, 3 } },
                                                { { 26, 8 }, { 82, 7 }, { 27, 6 }, { 83, 5 } } };
        constexpr uint8_t WRECK[4] = { 2, 3, 5, 10 }, HULK[4] = { 4, 6, 8, 12 }; /* wights, water elementals: in each of five stacks */
        constexpr uint8_t GUARDIANS[3][2] = { { 116, 40 }, { 117, 10 }, { 117, 10 } }; /* the pyramid's */

        inline bool bank( const uint8_t id )
        {
            return id == CREATURE_BANK || id == UTOPIA || id == CRYPT || id == PYRAMID || id == SHIPWRECK || id == DERELICT;
        }
        inline bool abandoned( const Kind & k )
        {
            return k.id == ABANDONED || ( k.id == MINE && k.sub >= RESOURCES );
        }
        int richness( const int i )
        {
            const uint32_t n = mix( i, 7 ) % 100;
            return n < 30 ? 0 : n < 60 ? 1 : n < 90 ? 2 : 3;
        }
        void bankGuard( const int i, Force * to )
        {
            const Kind & k = m->kind[m->thing[i].kind];
            const int rich = richness( i );
            const auto stand = [&]( const uint8_t ( *from )[2], const int n ) {
                for ( int s = 0; s < n; ++s )
                    if ( from[s][1] )
                        to[s] = { from[s][0], from[s][1] };
            };
            if ( k.id == CRYPT )
                stand( DEAD[rich], 5 );
            else if ( k.id == UTOPIA )
                stand( DRAGONS_[rich], 4 );
            else if ( k.id == PYRAMID )
                stand( GUARDIANS, 3 );
            else if ( k.id == SHIPWRECK || k.id == DERELICT )
                for ( int s = 0; s < 5; ++s )
                    to[s] = { static_cast<uint16_t>( k.id == SHIPWRECK ? 60 : 115 ), k.id == SHIPWRECK ? WRECK[rich] : HULK[rich] };
            else {
                const auto & b = BANKS[k.sub % 7];
                for ( int s = 0; s < 5; ++s )
                    to[s] = { b.who, b.many[rich] };
                if ( const int better = worldBetter( b.who ); better != NOBODY && mix( i, 8 ) & 1 )
                    to[2].who = static_cast<uint16_t>( better );
            }
        }

        Post * postOf( const int thing )
        {
            for ( int i = 0; i < posts; ++i )
                if ( post[i].thing == thing )
                    return &post[i];
            return nullptr;
        }
        Post * postMake( const int thing )
        {
            Post * p = postOf( thing );
            if ( !p && posts < POSTS ) {
                p = &post[posts++];
                p->thing = static_cast<uint16_t>( thing );
                noArmy( p->army );
            }
            return p;
        }

        /* the enemies of this one forget what is around */
        void shroud( const int owner, const int cx, const int cy, const int z )
        {
            const int radius = 20;
            bool his = false;
            for ( int p = 0; p < 8; ++p ) {
                uint8_t * const known = p == person.player && w == &person ? seen : sights[p]; /* without others only the person's is there */
                if ( !known || p == owner || ( m->team[p] != 255 && m->team[p] == m->team[owner] ) )
                    continue;
                for ( int y = std::max( 0, cy - radius ); y <= std::min( m->size - 1, cy + radius ); ++y ) {
                    int from = m->size, to = -1;
                    for ( int x = std::max( 0, cx - radius ); x <= std::min( m->size - 1, cx + radius ); ++x )
                        if ( ( x - cx ) * ( x - cx ) + ( y - cy ) * ( y - cy ) <= radius * ( radius + 1 ) ) {
                            const int i = tileOf( x, y, z );
                            known[i / 8] &= static_cast<uint8_t>( ~( 1 << i % 8 ) );
                            from = std::min( from, x );
                            to = x;
                        }
                    if ( p == person.player && to >= 0 )
                        sceneSeen( y, from, to, z );
                }
                his |= p == person.player;
            }
            if ( his )
                makeGround();
        }

        inline bool friendly( const int owner ) /* the player's own, or an ally's */
        {
            return owner == w->player || ( owner < 8 && m->team[owner] != 255 && m->team[owner] == m->team[w->player] );
        }
        void packHero( uint8_t * const to, const Hero & h )
        {
            memcpy( to, &h, WAY );
            memcpy( to + WAY, &h.steps, sizeof( Hero ) - BEHIND );
        }
        void unpackHero( Hero & h, const uint8_t * const from )
        {
            memset( h.path, 0, sizeof h.path );
            memcpy( &h, from, WAY );
            memcpy( &h.steps, from + WAY, sizeof( Hero ) - BEHIND );
            h.steps = h.at = 0;
            h.walking = false;
            h.done = 0;
        }
        /* a person's hero keeps where he was going, not the way there: it is found anew, sameWay() */
        constexpr int GOES = 0x5741; /* in .at: .steps is the place */
        void pack( Kept & to, const Hero & h, const int owner )
        {
            packHero( to.hero, h );
            const bool goes = human( owner ) && h.z != NOWHERE && h.at < h.steps;
            const Step last = goes ? h.path[h.steps - 1] : Step{};
            const decltype( h.steps ) place = last.y << 8 | last.x;
            const decltype( h.at ) mark = goes ? GOES : 0;
            memcpy( to.hero + WAY, &place, sizeof place );
            memcpy( to.hero + WAY + offsetof( Hero, at ) - BEHIND, &mark, sizeof mark );
        }
        void unpack( Hero & h, const Kept & from )
        {
            unpackHero( h, from.hero );
            decltype( h.steps ) place;
            decltype( h.at ) mark;
            memcpy( &place, from.hero + WAY, sizeof place );
            memcpy( &mark, from.hero + WAY + offsetof( Hero, at ) - BEHIND, sizeof mark );
            if ( mark == GOES && ( place & 255 ) < m->size && place >> 8 >= 0 && place >> 8 < m->size ) {
                h.steps = 1;
                h.path[0] = { static_cast<uint8_t>( place & 255 ), static_cast<uint8_t>( place >> 8 & 255 ), UNFOUND, 0 };
            }
        }
        /* a hero's thing is where he is; his own one from the map, or one of those the map has to spare */
        void stand( uint16_t & thing, const Hero & h, const int owner )
        {
            if ( thing == NO_EXTRA )
                for ( int i = ofMap + SPARE_THINGS - 1; i >= ofMap && thing == NO_EXTRA; --i ) {
                    bool used = m->thing[i].z != NOWHERE;
                    for ( const Kept & k : kept )
                        used |= k.player < 8 && k.thing == i;
                    for ( const auto & list : standsAs )
                        for ( const uint16_t t : list )
                            used |= t == i;
                    if ( !used )
                        thing = static_cast<uint16_t>( i );
                }
            if ( thing == NO_EXTRA )
                return;
            Thing & t = m->thing[thing];
            t.owner = static_cast<uint8_t>( owner );
            t.amount = h.boat;
            t.z = NOWHERE;
            if ( h.z == NOWHERE )
                return;
            t.x = t.y = 8; /* how far its tile is from the corner */
            int x = 8, y = 8;
            entrance( t, x, y );
            t.x = static_cast<uint8_t>( h.x + 8 - x );
            t.y = static_cast<uint8_t>( h.y + 8 - y );
            t.z = h.z;
        }
        Kept * keep( const Hero & h, uint16_t thing, const int owner ) /* nullptr: there is no room */
        {
            for ( Kept & k : kept )
                if ( k.player == 255 ) {
                    pack( k, h, owner );
                    stand( thing, h, owner );
                    k.thing = thing;
                    k.player = static_cast<uint8_t>( owner );
                    return &k;
                }
            return nullptr;
        }
        bool crammed() /* there is no room for one more hero */
        {
            int left = 0;
            for ( const Kept & k : kept )
                left += k.player == 255;
            return w->heroes == MOST_HEROES || ( w == &other && w->heroes >= std::min<int>( left, WANDERING ) );
        }
        /* the hero chosen for a player before the game: one at the gate of his main town, or the first random one the map has for him */
        bool wishes( const int thing, const int owner ) /* this is the one */
        {
            const bool gate = m->seat[owner].newHero && m->seat[owner].mainTown;
            if ( gate != ( thing < 0 ) )
                return false;
            for ( int i = 0; i < thing; ++i )
                if ( m->thing[i].owner == owner && m->kind[m->thing[i].kind].id == ANY_HERO )
                    return false;
            return thing < 0 || m->kind[m->thing[thing].kind].id == ANY_HERO;
        }
        void whoComes( Hero & h, const Extra * const e, const int thing, const int owner )
        {
            const int id = planned && owner < 8 ? setup.hero[owner] : ANYONE;
            const bool his = planned && owner < 8 && wishes( thing, owner );
            if ( his && id < 156 && m->seat[owner].hero != id ) {
                h.id = static_cast<uint8_t>( id );
                h.type = static_cast<uint8_t>( id < 144 ? id / 8 : h.type );
            }
            else
                whoIs( h, e );
            if ( his && starting )
                came.hero[owner] = h.id;
        }
        /* another player's hero as the map has him: each time he is made the same */
        Hero rival H3_COLD;
        const Hero & rivalMade( const int i )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            const uint32_t kept[2] = { seed, riseSeed };
            seed = mix( i, 11 );
            riseSeed = mix( i, 12 );
            memset( &rival, 0, sizeof rival );
            rival.owner = t.owner;
            rival.town = NOWHERE;
            const Extra * const e = t.extra == NO_EXTRA ? nullptr : &m->extra[t.extra];
            rival.type = static_cast<uint8_t>( k.id == HERO && k.sub < 18 ? k.sub : typeOf[t.owner & 7] * 2 + random( 2 ) );
            if ( const Veteran * const v = comesAt( i ) )
                marchHero( rival, *v );
            else {
                whoComes( rival, e, i, t.owner );
                makeHero( rival, e, true );
            }
            if ( const Post * const p = postOf( i ) )
                memcpy( rival.army, p->army, sizeof rival.army );
            seed = kept[0];
            riseSeed = kept[1];
            return rival;
        }
        /* and as he is now. What is changed in him is to be put back by rivalKeep() */
        Hero & rivalHero( const int i )
        {
            for ( int k = 0; w == &other && k < person.heroes; ++k )
                if ( standsAs[0][k] == i )
                    return person.list[k];
            for ( const Kept & k : kept )
                if ( k.player < 8 && k.thing == i ) {
                    unpack( rival, k );
                    return rival;
                }
            rivalMade( i );
            return rival;
        }
        void rivalKeep( const int i )
        {
            for ( Kept & k : kept )
                if ( k.player < 8 && k.thing == i )
                    pack( k, rival, k.player );
        }

        /* who stands there and does not let the hero in; not wild creatures, not a town. false: nobody */
        bool guardsOf( const int i, Force * to )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            noArmy( to );
            if ( hero( k.id ) )
                memcpy( to, rivalHero( i ).army, sizeof rival.army );
            else if ( const Post * const p = postOf( i ) )
                memcpy( to, p->army, sizeof p->army );
            else if ( home( k.id ) )
                homeGuard( i, to );
            else if ( bank( k.id ) ) {
                if ( !t.amount )
                    bankGuard( i, to );
            }
            else if ( abandoned( k ) ) {
                if ( t.owner == 255 )
                    to[0] = { 70, static_cast<uint16_t>( 100 + mix( i, 7 ) % 100 ) };
            }
            else if ( t.extra != NO_EXTRA && m->extra[t.extra].hasArmy )
                takeArmy( to, m->extra[t.extra].army, t.kind % 8 );
            return guarded( to );
        }

        /* the player's own dwellings outside make more creatures come to his towns */
        uint8_t homesOf[CREATURES];
        void countHomes()
        {
            memset( homesOf, 0, sizeof homesOf );
            for ( int i = 0; i < m->things; ++i )
                if ( const Thing & t = m->thing[i]; t.owner == w->player && t.z != NOWHERE && home( m->kind[t.kind].id ) )
                    for ( int s = 0; s < 4; ++s )
                        if ( const int who = dweller( i, s ); who < CREATURES )
                            ++homesOf[who];
        }

        void enterHome( int i );
        uint8_t fieldAt( int x, int y, int z );
        int keeperOf( const int n ) /* the person's hero in the garrison, for the others who come; -1 */
        {
            for ( int i = 0; w == &other && town[n].owner == person.player && i < person.heroes; ++i )
                if ( person.list[i].town == n )
                    return i;
            return -1;
        }
        const Kept * keptKeeper( const int n ) /* the same of a person who is not at the board; nullptr */
        {
            for ( const Kept & k : kept )
                if ( k.player < 8 && k.player == town[n].owner && human( k.player ) && front( k ).town == n )
                    return &k;
            return nullptr;
        }
        void takeBoard( int p );
        void dropPerson();

        /* with wild creatures, or for a town; at: the tile it is about */
        void attack( const int i, const int x, const int y, const bool here )
        {
            const Thing & t = m->thing[i];
            if ( absent( t.owner ) && others ) { /* he comes to the board for it */
                if ( w == &person ) { /* and the one who attacks sits where the computer does */
                    memcpy( &other, &person, sizeof other );
                    memcpy( standsAs[1], standsAs[0], sizeof standsAs[1] );
                    duel = true;
                    w = &other;
                    dropPerson();
                }
                takeBoard( t.owner );
            }
            const Kind & k = m->kind[t.kind];
            const int n = townOf( i );
            memset( &battle, 0, sizeof battle );
            battle.thing = i;
            memcpy( battle.army[0], me().army, sizeof battle.army[0] );
            battle.left = &me();
            battle.mine = w == &other && t.owner == person.player;
            battle.both = duel;
            if ( n >= 0 ) {
                const int k = keeperOf( n );
                if ( k >= 0 )
                    battle.hero = &person.list[k];
                memcpy( battle.army[1], k < 0 ? town[n].guard : person.list[k].army, sizeof battle.army[1] );
                snprintf( battle.name, sizeof battle.name, "%s", town[n].name );
                battle.siege = siegeOf( town[n] );
                battle.home = static_cast<uint8_t>( n + 1 );
            }
            else {
                noArmy( battle.army[1] );
                if ( !monster( k.id ) ) {
                    guardsOf( i, battle.army[1] );
                    const bool named = home( k.id ) || bank( k.id ) || abandoned( k ) || barracks( k.id );
                    snprintf( battle.name, sizeof battle.name, "%s", named ? nameOf( t ) : "The guards" );
                    battle.around = bank( k.id ) && k.id != PYRAMID;
                    battle.hush = barracks( k.id ) && k.sub == 1;
                    if ( hero( k.id ) ) {
                        Hero & h = rivalHero( i );
                        for ( int g = 0; g < towns; ++g )
                            if ( town[g].x == h.x && town[g].y == h.y && town[g].z == h.z && town[g].owner == t.owner ) { /* behind its walls, and with its garrison */
                                for ( Force & f : town[g].guard )
                                    if ( Force * const to = f.who < CREATURES && keeperOf( g ) < 0 ? roomFor( h.army, f.who ) : nullptr ) {
                                        *to = { f.who, static_cast<uint16_t>( std::min( ( to->who == NOBODY ? 0 : to->many ) + f.many, 65535 ) ) };
                                        f = { NOBODY, 0 };
                                    }
                                rivalKeep( i );
                                memcpy( battle.army[1], h.army, sizeof h.army );
                                battle.siege = siegeOf( town[g] );
                                battle.home = static_cast<uint8_t>( g + 1 );
                            }
                        battle.hero = &h;
                        snprintf( battle.name, sizeof battle.name, "%s", h.name );
                    }
                }
                else if ( k.sub < CREATURES ) {
                    const double wild = double( creature[k.sub].value ) * herd( t );
                    fightSplit( k.sub, herd( t ), armyStrength( me().army ) / std::max( wild, 1.0 ), battle.army[1] );
                    snprintf( battle.name, sizeof battle.name, "%s", creature[k.sub].plural );
                }
            }
            battle.ground = abandoned( k ) ? 6 : m->at( x, y, me().z ).terrain;
            battle.field = abandoned( k ) ? uint8_t( FIELD_LAND ) : fieldAt( x, y, me().z );
            if ( battle.ground == 8 && hero( k.id ) )
                battle.field = FIELD_SHIPS;
            battle.seed = seed ^ ( static_cast<uint32_t>( y * 251 + x ) * 65599 + static_cast<uint32_t>( w->day ) );
            fights = true;
            arrived = here;
        }

        void offerGrail( int n );

        void capture( const int n )
        {
            sceneThing( town[n].thing );
            m->thing[town[n].thing].owner = town[n].owner = w->player;
            for ( int i = 0; i < towns; ++i ) /* one capitol a player: the town taken is left with its city hall */
                if ( i != n && town[i].owner == w->player && town[i].has & town[n].has & bit( CAPITOL ) ) {
                    town[n].has &= ~( bit( CAPITOL ) | bit( HALL_EXTRA + 2 ) );
                    face( town[n] );
                    break;
                }
            entered = n;
            teach();
            lookAround();
            offerGrail( n );
        }

        /* he is not the player's any more */
        void dismiss( const int i )
        {
            scenePath();
            const Hero & h = w->list[i];
            for ( int y = -2; y < 2 && h.z != NOWHERE; ++y )
                for ( int x = -2; x < 3; ++x )
                    sceneTile( h.x + x, h.y + y );
            memmove( w->list + i, w->list + i + 1, ( w->heroes - 1 - i ) * sizeof( Hero ) );
            uint16_t * const as = standsAs[w == &other];
            memmove( as + i, as + i + 1, ( MOST_HEROES - i ) * sizeof *as );
            as[MOST_HEROES] = NO_EXTRA;
            --w->heroes;
            met = -1;
            int list[WANDERING];
            w->now = MOST_HEROES;
            const int next = worldNext();
            w->now = next >= 0 ? next : wanderers( list ) ? list[0] : MOST_HEROES;
            makeGround();
            sameWay();
            ++changes;
        }

        /* onto the map; its place is known */
        int addHero( const Hero & h )
        {
            Hero & to = w->list[w->heroes];
            to = h;
            to.owner = w->player;
            to.town = NOWHERE;
            to.steps = to.at = 0;
            standsAs[w == &other][w->heroes] = NO_EXTRA;
            return w->heroes++;
        }

        int ownType() /* of a player without a hero: by his town */
        {
            for ( int i = 0; i < towns; ++i )
                if ( town[i].owner == w->player )
                    return town[i].type;
            return 0;
        }
        /* Who waits in the taverns. The week's first is of the player's own kind; the one that comes for one
         * that was hired has a single creature with him (as VCMI has it) */
        void offer( const int slot, const bool own, const bool whole )
        {
            std::swap( seed, tavernSeed );
            w->offered[slot] = false;
            const int kind = w->heroes ? w->list[0].type / 2 : ownType();
            static uint16_t weight[156] H3_COLD;
            int share[18], sum = 0;
            for ( int i = 0; i < 18; ++i ) {
                char t[8];
                ranks.cell( 2 + i, 42 + kind, t, sizeof t );
                share[i] = std::max( 1, atoi( t ) );
            }
            for ( int pass = own ? 0 : 1; pass < 2 && !sum; ++pass )
                for ( int i = 0; i < 144; ++i ) {
                    const bool may = m->heroes[i / 8] >> i % 8 & 1 && ( pass || i / 16 == kind ) && !taken( i );
                    weight[i] = static_cast<uint16_t>( may ? share[i / 8] : 0 );
                    sum += weight[i];
                }
            if ( sum ) {
                int at = random( sum ), id = 0;
                while ( at >= weight[id] )
                    at -= weight[id++];
                Hero & h = w->offer[slot];
                memset( &h, 0, sizeof h );
                h.id = static_cast<uint8_t>( id );
                h.type = static_cast<uint8_t>( id / 8 );
                makeHero( h, nullptr, whole );
                w->offered[slot] = true;
            }
            std::swap( seed, tavernSeed );
        }

        void newWeek()
        {
            for ( bool & i : w->offered )
                i = false;
            for ( Kept & k : kept ) /* and those who fled */
                if ( k.player == 8 + w->player && w == &other )
                    k.player = 255;
            for ( int i = 0; i < OFFERS; ++i )
                offer( i, !i, true );
        }

        void freePrisoner( const int i, const int x, const int y )
        {
            if ( wanderers() >= WANDERING || crammed() ) {
                says( i, 103 );
                return;
            }
            const Thing t = m->thing[i];
            const Extra * const e = t.extra == NO_EXTRA ? nullptr : &m->extra[t.extra];
            Hero h = {};
            h.type = static_cast<uint8_t>( m->kind[t.kind].sub % 18 );
            m->thing[i].z = NOWHERE; /* not taken by itself */
            whoIs( h, e );
            m->thing[i].z = t.z;
            makeHero( h, e, true );
            h.x = static_cast<uint8_t>( x );
            h.y = static_cast<uint8_t>( y );
            h.z = t.z;
            h.dir = 4;
            if ( wet( x, y, t.z ) )
                h.boat = static_cast<uint8_t>( 1 + boatOf( h.type / 2 ) );
            lookHero( w->list[addHero( h )] );
            says( i, 102 );
            remove( i );
        }

        /* two of them meet: who knows the art shows the other what he has in his book, and learns from him */
        void scholars( Hero & a, Hero & b )
        {
            const int most = std::max( a.can( SCHOLAR ), b.can( SCHOLAR ) );
            if ( !most || !a.book || !b.book )
                return;
            uint8_t fresh[2][sizeof a.spells] = {}; /* what a gets, and what b */
            for ( int id = 0; id < SPELLS; ++id )
                if ( in( a.spells, id ) != in( b.spells, id ) ) {
                    Hero & to = in( a.spells, id ) ? b : a;
                    if ( spell[id].level > std::min( most + 1, 2 + to.can( WISDOM ) ) )
                        continue;
                    to.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                    fresh[&to == &b][id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                }
            char s[sizeof w->message];
            size_t n = 0;
            for ( int k = 0; k < 2; ++k )
                for ( int id = 0, any = 0; id < SPELLS; ++id )
                    if ( in( fresh[k], id ) && n < sizeof s ) {
                        n += static_cast<size_t>( any++ ? snprintf( s + n, sizeof s - n, ", %s", spell[id].name )
                                                        : snprintf( s + n, sizeof s - n, "%s%s: %s", n ? "; " : "", ( k ? b : a ).name, spell[id].name ) );
                    }
            if ( n )
                tell( "%s", s );
        }

        /* a place on the map speaks: a line of the game's advevent.txt */
        void says( const int thing, const int line, const uint8_t kind )
        {
            if ( place.tells && !place.kind && queued < QUEUE ) /* not heard yet */
                queue[queued++] = place;
            memset( &place, 0, sizeof place );
            place.tells = true;
            place.thing = thing;
            place.line = line;
            place.kind = kind;
        }
        bool crowded;
        char * label() /* of the option added last */
        {
            static char none[sizeof place.ask.option[0]];
            return crowded || !place.ask.options ? none : place.ask.option[place.ask.options - 1];
        }
        void option( const AskSet set, const int frame, const char * fmt, const int n = 0 )
        {
            crowded = place.ask.options >= 7; /* the last is for the refusal */
            if ( crowded )
                return;
            place.ask.picture[place.ask.options] = { set, static_cast<uint8_t>( frame ) };
            snprintf( place.ask.option[place.ask.options++], sizeof place.ask.option[0], fmt, n );
        }

        void refusal()
        {
            place.ask.refusal = true;
            strcpy( place.ask.option[place.ask.options++], "Not now" );
        }

        void yesNo()
        {
            place.ask.plain = true;
            place.ask.options = 1;
            refusal();
        }

        bool watched( const int i ) /* creatures stand by it */
        {
            Force all[ARMY];
            return guardsOf( i, all );
        }

        bool find( const uint16_t art, const int thing )
        {
            if ( !artGive( me(), art ) ) {
                tell( "%s", phrase( 153 ) );
                return false;
            }
            says( thing, 0 );
            place.art = artNumber( art );
            place.ask.picture[0] = { ASK_ART, static_cast<uint8_t>( place.art ) };
            place.ask.options = 1;
            worldArt( art, place.ask.option[0], sizeof place.ask.option[0] );
            ++changes;
            return true;
        }

        /* what lies there is his: a resource, an artifact, a scroll */
        void collect( const int i, const bool fought )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            const uint32_t text = t.extra == NO_EXTRA || fought ? 0 : m->extra[t.extra].text;
            if ( k.id == RESOURCE ) {
                const int what = std::min<int>( k.sub, GOLD );
                int n = t.amount;
                if ( !n )
                    n = what == GOLD || what == WOOD || what == ORE ? 5 + random( 6 ) : 3 + random( 3 );
                found.count = 0;
                text ? gain( what, what == GOLD ? n * 100 : n ) : finds( what, what == GOLD ? n * 100 : n );
                if ( text ) {
                    says( i, 0 );
                    option( ASK_RESOURCE, what, "%d", what == GOLD ? n * 100 : n );
                }
            }
            else if ( !find( k.id == SCROLL ? static_cast<uint16_t>( ART_SCROLL + t.amount % SPELLS ) : k.sub, i ) )
                return;
            place.text = text;
            remove( i );
        }

        void learnt( const int thing, const bool all = false )
        {
            if ( beens < BEEN )
                been[beens++] = { static_cast<uint16_t>( thing ), all ? everyone() : me().id };
            ++changes;
        }

        /* what of the war machines a hero lacks and can pay for */
        void factory( const int i )
        {
            constexpr int LINE = 157;
            int lacks = 0;
            says( i, LINE, FACTORY );
            for ( int who = BALLISTA; who < FIGHTING; ++who ) {
                if ( me().machines & machineBit( who ) )
                    continue;
                ++lacks;
                if ( w->have[GOLD] < creature[who].cost[GOLD] )
                    continue;
                place.sum |= who << 8 * place.ask.options;
                option( ASK_ARMY, who + 2, "%d gold", creature[who].cost[GOLD] );
            }
            if ( place.ask.options )
                refusal();
            else {
                place.kind = 0;
                place.more = lacks ? phrase( 30 ) : "The hero has all of them already.";
            }
        }

        /* the places where a hero learns something, each once */
        void lesson( const int i )
        {
            Hero & h = me();
            Thing & t = m->thing[i];
            const uint8_t id = m->kind[t.kind].id;
            bool was = false;
            for ( int k = 0; k < beens; ++k )
                was |= been[k].thing == i && been[k].hero == h.id;
            const int gold = w->have[GOLD];
            switch ( id ) {
            case ARENA:
                says( i, was, was ? 0 : id );
                if ( !was ) {
                    option( ASK_SKILL, 0, "+2 Attack" );
                    option( ASK_SKILL, 1, "+2 Defense" );
                }
                break;
            case SCHOOL_OF_MAGIC:
            case SCHOOL_OF_WAR: {
                const bool magic = id == SCHOOL_OF_MAGIC, can = !was && gold >= 1000;
                says( i, ( magic ? 71 : 158 ) + ( was ? 1 : can ? 0 : 2 ), can ? id : 0 );
                if ( can ) {
                    option( ASK_SKILL, magic ? 2 : 0, magic ? "+1 Power" : "+1 Attack" );
                    option( ASK_SKILL, magic ? 3 : 1, magic ? "+1 Knowledge" : "+1 Defense" );
                    refusal();
                }
                break;
            }
            case TREE: {
                const int price = t.amount % 3; /* nothing, gold, gems */
                const bool can = !price || w->have[price == 1 ? GOLD : GEMS] >= ( price == 1 ? 2000 : 10 );
                says( i, was ? 147 : !price ? 148 : price == 1 ? ( can ? 149 : 150 ) : can ? 151 : 152, was || !can ? 0 : id );
                if ( !was && !price )
                    worldAnswer( 0 );
                else if ( !was && can ) {
                    option( ASK_RESOURCE, price == 1 ? GOLD : GEMS, price == 1 ? "2000 gold" : "10 gems" );
                    refusal();
                }
                break;
            }
            case LIBRARY:
                if ( !was && h.level + 2 * h.can( DIPLOMACY ) < 10 ) {
                    says( i, 68 );
                    break;
                }
                says( i, 66 + was );
                if ( !was )
                    for ( uint8_t & s : h.skill )
                        s = static_cast<uint8_t>( std::min( s + 2, 99 ) );
                break;
            case WITCH: {
                if ( !t.amount ) {
                    says( i, 190 );
                    break;
                }
                const int what = t.amount - 1, has = h.can( what );
                const bool full = !has && ables( h ) == ABLE;
                says( i, has ? 172 : full ? 173 : 171 );
                abilities.cell( 2 + what, 0, place.about[0], sizeof place.about[0] );
                was = has || full;
                if ( !was )
                    learn( h, { static_cast<uint8_t>( what ), 1 } );
                break;
            }
            case LEARNING_STONE:
                says( i, 143 + was );
                if ( !was )
                    wiser( h, worldLearnt( h, 1000 ) );
                break;
            default: {
                static const struct
                {
                    uint8_t id, line, skill;
                } one[4] = { { CAMP, 80, 0 }, { TOWER_OF_DEFENSE, 39, 1 }, { STAR_AXIS, 100, 2 }, { GARDEN, 59, 3 } };
                for ( const auto & o : one )
                    if ( o.id == id ) {
                        says( i, o.line + was );
                        if ( !was )
                            h.skill[o.skill] = static_cast<uint8_t>( std::min( h.skill[o.skill] + 1, 99 ) );
                    }
            }
            }
            if ( !was && !place.kind && id != TREE && id != WITCH && place.line != 68 && place.line != 73 && place.line != 160 )
                learnt( i );
        }

        /* the cartographers: of the sea, the land, what is below; each once */
        void mapSeller( const int i )
        {
            const int sub = std::min<int>( m->kind[m->thing[i].kind].sub, 2 );
            bool was = false;
            for ( int k = 0; k < beens; ++k )
                was |= been[k].hero == everyone() && m->kind[m->thing[been[k].thing].kind].id == CARTOGRAPHER && m->kind[m->thing[been[k].thing].kind].sub == sub;
            const bool can = !was && w->have[GOLD] >= 1000;
            says( i, was ? 24 : can ? 25 + sub : 28, can ? CARTOGRAPHER : 0 );
            if ( can ) {
                option( ASK_RESOURCE, GOLD, "%d gold", 1000 );
                refusal();
            }
        }

        /* ---- places without a fight ---- */
        bool stalls;
        Stall stall H3_COLD;
        constexpr uint16_t EMPTY = 1; /* a place's amount: somebody was there; the weekly ones fill again */

        void openStall( const StallKind kind, const int thing )
        {
            stalls = true;
            stall.kind = kind;
            stall.thing = thing;
            snprintf( stall.name, sizeof stall.name, "%s", nameOf( m->thing[thing] ) );
            stall.town = -1;
        }

        /* another number of the map's now: what a week brings */
        void placesWeek()
        {
            for ( int i = 0; i < m->things; ++i ) {
                Thing & t = m->thing[i];
                switch ( m->kind[t.kind].id ) {
                case WINDMILL:
                case WATER_WHEEL:
                case MYSTICAL_GARDEN:
                case SPRING:
                    t.amount = 0;
                    break;
                case DWELLING_1:
                case DWELLING_4:
                case REFUGEES:
                    for ( int s = 0; s < 4; ++s )
                        if ( const int who = dweller( i, s ); who < CREATURES )
                            wait( t, s, creature[who].growth );
                }
            }
        }

        int spellOfLevel( const int level, const uint32_t by )
        {
            int n = 0;
            const auto may = [&]( const int id ) { return spell[id].level == level && !( m->noSpells[id / 8] >> id % 8 & 1 ); };
            for ( int id = 0; id < SPELLS; ++id )
                n += may( id );
            if ( !n )
                return -1;
            n = static_cast<int>( by % static_cast<uint32_t>( n ) );
            int id = 0;
            while ( !may( id ) || n-- )
                ++id;
            return id;
        }
        int someAbility( const uint32_t by, const uint32_t but ) /* but: bits of those that are not to be */
        {
            const uint32_t may = ~but & ~m->noAble & ~( 1u << NECROMANCY ) & ( ( 1u << ABILITIES ) - 1 );
            if ( !may )
                return -1;
            int n = static_cast<int>( by % static_cast<uint32_t>( __builtin_popcount( may ) ) ), what = 0;
            while ( !( may >> what & 1 ) || n-- )
                ++what;
            return what;
        }

        /* those whose amount means something from this stage on */
        bool placed( const uint8_t id )
        {
            return home( id ) || ( id >= SHRINE_1 && id <= SHRINE_3 ) || id == REFUGEES || id == WISE_MAN || id == WINDMILL || id == WATER_WHEEL || id == MYSTICAL_GARDEN
                   || id == SPRING || id == LEAN_TO || id == CORPSE || id == WAGON || id == TOMB || id == BLACK_MARKET;
        }
        void placesStart()
        {
            for ( int i = 0; i < m->things; ++i ) {
                Thing & t = m->thing[i];
                const uint8_t id = m->kind[t.kind].id;
                if ( abandoned( m->kind[t.kind] ) ) { /* what it brings + 1: one of those the map allows */
                    int may = t.amount & 127, n;
                    if ( !may )
                        may = 1 << GOLD;
                    for ( n = static_cast<int>( mix( i, 9 ) % static_cast<uint32_t>( __builtin_popcount( may ) ) ); n; --n )
                        may &= may - 1;
                    t.amount = static_cast<uint16_t>( 1 + __builtin_ctz( may ) );
                }
                else if ( barracks( id ) ) {
                    Force army[ARMY];
                    guardsOf( i, army );
                    if ( Post * const p = postMake( i ) )
                        memcpy( p->army, army, sizeof army );
                }
                if ( id >= SHRINE_1 && id <= SHRINE_3 && !t.amount )
                    t.amount = static_cast<uint16_t>( 1 + spellOfLevel( id - SHRINE_1 + 1, mix( i, 0 ) ) );
                else if ( id == WISE_MAN && !t.amount ) {
                    const uint32_t r = mix( i, 0 ), what = r % 3;
                    const int which = what == 0 ? static_cast<int>( mix( i, 1 ) % 4 ) : what == 1 ? someAbility( mix( i, 1 ), 0 ) : spellOfLevel( 1 + static_cast<int>( mix( i, 2 ) % 5 ), mix( i, 1 ) );
                    t.amount = static_cast<uint16_t>( which < 0 ? 1 : 1 + ( what << 8 | static_cast<uint32_t>( which ) ) );
                }
            }
            placesWeek();
            countHomes();
        }

        /* a random dwelling of the map: which one; false: it is none */
        bool chooseHome( const Thing & t, int & real, int & sub )
        {
            const Kind & k = m->kind[t.kind];
            if ( k.id != ANY_DWELLING && k.id != DWELLING_OF_LEVEL && k.id != DWELLING_OF_TOWN )
                return false;
            int type = -1;
            if ( k.id == DWELLING_OF_TOWN )
                type = k.sub % TOWN_TYPES;
            else if ( ( t.amount & 0x1FF ) == 0x1FF ) /* like a town, if that is known already */
                for ( int i = 0; i < m->things && type < 0; ++i )
                    if ( const Kind & o = m->kind[m->thing[i].kind]; o.id == TOWN && m->thing[i].phase == t.phase )
                        type = o.sub % TOWN_TYPES;
            if ( type < 0 ) {
                const int may = t.amount & 0x1FF ? t.amount & 0x1FF : 0x1FF;
                do
                    type = random( TOWN_TYPES );
                while ( !( may >> type & 1 ) );
            }
            const int low = t.amount >> 9 & 7, high = t.amount >> 12 & 7;
            const int level = k.id == DWELLING_OF_LEVEL ? k.sub % LEVELS : std::min( low - 1 + random( std::max( 1, high - low + 1 ) ), LEVELS - 1 );
            const int who = TOWNS[type].creature[std::max( level, 0 )][0];
            for ( int i = 0; i < static_cast<int>( sizeof HOMES ); ++i )
                if ( HOMES[i] == who )
                    sub = i; /* the last of them */
            real = DWELLING_1;
            return true;
        }

        void picture( const AskSet set, const int frame, const char * fmt, const int n ) /* what he gets */
        {
            option( set, frame, fmt, n );
            place.ask.all = true;
        }
        void wealth( const int what, const int n )
        {
            gain( what, n );
            picture( ASK_RESOURCE, what, "%d", n );
        }
        void artPicture( const int art )
        {
            option( ASK_ART, art, "" );
            worldArt( static_cast<uint16_t>( art ), label(), sizeof place.ask.option[0] );
            place.ask.all = true;
        }

        bool choose( uint8_t id, int & real, int & sub );

        /* an artifact of this class onto the hero; 0: there was no room */
        int treasure( const int kind )
        {
            int id, art;
            if ( !choose( static_cast<uint8_t>( kind ), id, art ) || !artGive( me(), static_cast<uint16_t>( art ) ) )
                return 0;
            field.good = false;
            return art;
        }

        void farther( const int points ) /* today */
        {
            Hero & h = me();
            h.points += points;
            h.most = std::max( h.most, h.points );
            field.good = false;
        }

        /* the hero's bit in blessed for the places of blessing(), in the order of its table; -1 */
        int blessedBit( const uint8_t id )
        {
            static const uint8_t of[] = { SWANS, FAERIES, FOUNTAIN_OF_FORTUNE, FOUNTAIN_OF_YOUTH, IDOL, OASIS, RALLY_FLAG, TEMPLE, WATERING_HOLE, BUOY, MERMAIDS };
            const uint8_t * const p = std::find( of, of + sizeof of, id );
            return p == of + sizeof of ? -1 : static_cast<int>( p - of );
        }
        /* has the hero been there, as far as it matters: 1, 0; -1: it is no such place */
        int hadIt( const int i, const Hero & h )
        {
            const uint8_t id = m->kind[m->thing[i].kind].id;
            if ( const int n = blessedBit( id ); n >= 0 )
                return h.blessed >> n & 1;
            switch ( id ) {
            case ARENA:
            case SCHOOL_OF_MAGIC:
            case SCHOOL_OF_WAR:
            case TREE:
            case LIBRARY:
            case LEARNING_STONE:
            case CAMP:
            case TOWER_OF_DEFENSE:
            case STAR_AXIS:
            case GARDEN:
                for ( int k = 0; k < beens; ++k )
                    if ( been[k].thing == i && been[k].hero == h.id )
                        return 1;
                return 0;
            default:
                return -1;
            }
        }

        /* what helps in the next battle, or costs it */
        bool blessing( const int i )
        {
            static const struct
            {
                uint8_t id, line, again;
                int8_t morale, luck;
                int16_t points;
            } GIVES[] = { /* the order: blessedBit() */ { SWANS, 29, 30, 0, 2, -1 },  { FAERIES, 49, 50, 0, 1, 0 },     { FOUNTAIN_OF_FORTUNE, 55, 56, 0, 0, 0 }, { FOUNTAIN_OF_YOUTH, 57, 58, 1, 0, 400 },
                          { IDOL, 62, 63, 0, 0, 0 },    { OASIS, 95, 94, 1, 0, 800 },     { RALLY_FLAG, 111, 110, 1, 1, 400 },      { TEMPLE, 140, 141, 1, 0, 0 },
                          { WATERING_HOLE, 166, 167, 1, 0, 400 }, { BUOY, 21, 22, 1, 0, 0 }, { MERMAIDS, 83, 82, 0, 1, 0 } };
            const uint8_t id = m->kind[m->thing[i].kind].id;
            Hero & h = me();
            for ( uint32_t n = 0; n < sizeof GIVES / sizeof GIVES[0]; ++n ) {
                const auto & g = GIVES[n];
                if ( g.id != id )
                    continue;
                if ( h.blessed >> n & 1 ) {
                    says( i, g.again );
                    return true;
                }
                h.blessed |= 1u << n;
                int morale = g.morale, luck = g.luck;
                const int day = w->day % 7 + 1;
                if ( id == FOUNTAIN_OF_FORTUNE ) { /* another each week */
                    static const int8_t brings[4] = { -1, 1, 2, 3 };
                    luck = brings[mix( i, w->day / 7 ) % 4];
                }
                else if ( id == IDOL ) {
                    luck = day == 7 || day & 1;
                    morale = day == 7 || !( day & 1 );
                }
                else if ( id == TEMPLE )
                    morale += day == 7;
                h.cheer = static_cast<int8_t>( h.cheer + morale );
                h.fortune = static_cast<int8_t>( h.fortune + luck );
                says( i, g.line );
                if ( morale )
                    picture( ASK_MORALE, 3 + morale, "%+d morale", morale );
                if ( luck )
                    picture( ASK_LUCK, 3 + luck, "%+d luck", luck );
                if ( g.points > 0 )
                    farther( g.points );
                else if ( g.points ) {
                    h.points = 0;
                    field.good = false;
                }
                return true;
            }
            return false;
        }

        void shrine( const int i )
        {
            Hero & h = me();
            const int id = m->thing[i].amount - 1, level = m->kind[m->thing[i].kind].id - SHRINE_1 + 1;
            says( i, 126 + level );
            if ( id < 0 || id >= SPELLS )
                return;
            const bool known = in( h.spells, id );
            snprintf( place.after, sizeof place.after, "%s.", spell[id].name );
            place.then = !h.book ? 131 : known ? 174 : level > 2 + h.can( WISDOM ) ? 130 : 0;
            if ( !place.then )
                h.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
            picture( ASK_SPELL, id, "", 0 );
            snprintf( place.ask.option[0], sizeof place.ask.option[0], "%s", spell[id].name );
        }

        void wiseMan( const int i )
        {
            Hero & h = me();
            const int amount = std::max( m->thing[i].amount - 1, 0 ), what = amount >> 8, which = amount & 255;
            says( i, 115 );
            if ( what == 2 && which < SPELLS && h.book && !in( h.spells, which ) && spell[which].level <= 2 + h.can( WISDOM ) ) {
                h.spells[which / 8] |= static_cast<uint8_t>( 1 << which % 8 );
                picture( ASK_SPELL, which, "", 0 );
                snprintf( place.ask.option[0], sizeof place.ask.option[0], "%s", spell[which].name );
            }
            else if ( const int has = h.can( which ); what == 1 && which < ABILITIES && has < 3 && ( has || ables( h ) < ABLE ) ) {
                learn( h, { static_cast<uint8_t>( which ), static_cast<uint8_t>( has + 1 ) } );
                picture( ASK_ABLE, which * 3 + 3 + has, "", 0 );
                worldAbility( which, has + 1, place.ask.option[0], sizeof place.ask.option[0] );
            }
            else {
                const int skill = what ? which % 4 : std::min( which, 3 );
                char gets[70];
                snprintf( gets, sizeof gets, "%%+d %s", phrase( "jktext.txt", 1 + skill ) );
                h.skill[skill] = static_cast<uint8_t>( std::min( h.skill[skill] + 1, 99 ) );
                picture( ASK_SKILL, skill, gets, 1 );
            }
            remove( i );
        }

        /* what is taken once, or once a week */
        bool forage( const int i )
        {
            Thing & t = m->thing[i];
            const uint8_t id = m->kind[t.kind].id;
            const bool empty = t.amount & EMPTY;
            const int luck = random( 100 );
            switch ( id ) {
            case WINDMILL:
                says( i, empty ? 169 : 170 );
                if ( !empty )
                    wealth( 1 + random( GOLD - 1 ), 3 + random( 4 ) );
                break;
            case WATER_WHEEL:
                says( i, empty ? 165 : 164 );
                if ( !empty )
                    wealth( GOLD, w->day < 7 ? 500 : 1000 );
                break;
            case MYSTICAL_GARDEN:
                says( i, empty ? 93 : 92 );
                if ( !empty )
                    luck < 50 ? wealth( GEMS, 5 ) : wealth( GOLD, 500 );
                break;
            case LEAN_TO:
                says( i, empty ? 65 : 64 );
                if ( !empty )
                    wealth( random( GOLD ), 1 + random( 5 ) );
                break;
            case CORPSE:
            case WAGON: {
                const bool wagon = id == WAGON;
                const int chance = wagon ? 20 : 10, art = empty || luck >= 2 * chance ? 0 : treasure( luck < chance ? ANY_ARTIFACT + 1 : ANY_ARTIFACT + 2 );
                says( i, art ? ( wagon ? 155 : 37 ) : wagon && !empty && luck >= 40 && luck < 90 ? 154 : wagon ? 156 : 38 );
                if ( art ) {
                    worldArt( static_cast<uint16_t>( art ), wagon ? place.about[0] : place.after, sizeof place.about[0] );
                    artPicture( art );
                }
                else if ( place.line == 154 )
                    wealth( random( GOLD ), 1 + random( 5 ) );
                break;
            }
            default:
                return false;
            }
            t.amount |= EMPTY;
            return true;
        }

        /* the tomb is opened: it was the warrior's */
        void rob( const int i )
        {
            Hero & h = me();
            Thing & t = m->thing[i];
            const int luck = random( 100 ), art = t.amount & EMPTY ? 0 : treasure( ANY_ARTIFACT + ( luck < 30 ? 1 : luck < 80 ? 2 : luck < 95 ? 3 : 4 ) );
            says( i, art ? 162 : 163 );
            constexpr uint32_t SHAME = 1u << 31;
            if ( art ) {
                worldArt( static_cast<uint16_t>( art ), place.about[0], sizeof place.about[0] );
                artPicture( art );
            }
            if ( !( h.blessed & SHAME ) ) {
                h.blessed |= SHAME;
                h.cheer = static_cast<int8_t>( h.cheer - 3 );
                picture( ASK_MORALE, 0, "%+d morale", -3 );
            }
            t.amount |= EMPTY;
        }

        /* ---- the sea ---- */
        /* what the ground does to a battle there */
        uint8_t fieldAt( const int x, const int y, const int z )
        {
            if ( wet( x, y, z ) )
                return FIELD_SHIP;
            if ( const uint8_t f = lands[tileOf( x, y, z )] & 127 )
                return f;
            for ( int d = 0; d < 8; ++d ) {
                const int nx = x + DX[d], ny = y + DY[d];
                if ( nx >= 0 && ny >= 0 && nx < m->size && ny < m->size && wet( nx, ny, z ) )
                    return FIELD_SHORE;
            }
            return FIELD_LAND;
        }

        /* where the picture of a thing has something, by the game's masks */
        void readLands( const Lod & lod )
        {
            static const uint8_t is[] = { FIELD_CLOVER, FIELD_CURSED, FIELD_EVIL, WINDY, FIELD_FIERY, FIELD_HOLY, FIELD_LUCID, FIELD_CLOUDS, FIELD_MAGIC, FIELD_ROCKS }; /* from CLOVER on */
            for ( int n = 0; n < m->kinds; ++n ) {
                const Kind & k = m->kind[n];
                const int what = k.id == CURSED_1 ? int( FIELD_CURSED ) : k.id == PLAINS_1 ? int( FIELD_MAGIC ) : k.id >= CLOVER && k.id <= ROCKS ? is[k.id - CLOVER] : 0;
                if ( !what )
                    continue;
                char name[16];
                snprintf( name, sizeof name, "%.8s", k.def );
                if ( char * const dot = strchr( name, '.' ) )
                    *dot = 0;
                strcat( name, ".msk" );
                Text mask = {};
                mask.load( lod, name );
                for ( int i = 0; i < m->things && mask.p && mask.n >= 8; ++i ) {
                    const Thing & t = m->thing[i];
                    for ( int r = 0; r < 6 && t.kind == n && t.z != NOWHERE; ++r )
                        for ( int c = 0; c < mask.p[0] && c < 8; ++c )
                            if ( mask.p[7 - r] >> ( 8 - mask.p[0] + c ) & 1 && t.x >= c && t.y >= r && t.x - c < m->size && t.y - r < m->size ) {
                                uint8_t & to = lands[tileOf( t.x - c, t.y - r, t.z )];
                                to = what == WINDY ? to | WINDY : static_cast<uint8_t>( ( to & WINDY ) | what );
                            }
                }
                mask.drop();
            }
        }

        bool boatMake( const int x, const int y, const int z, const int type, const int dir )
        {
            if ( boats == BOATS )
                return false;
            boat[boats++] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), static_cast<uint8_t>( z ), static_cast<uint8_t>( type ), static_cast<uint8_t>( dir ) };
            return true;
        }
        void boatGone( const int i )
        {
            boat[i] = boat[--boats];
        }

        void newMost( Hero & h ) /* he goes another way now: the day is over, but for one who boards quickly */
        {
            const int most = dayPoints( h );
            h.points = h.gives( QUICK_BOARDING ) ? h.points * most / std::max( h.most, 1 ) : 0;
            h.most = most;
        }
        void embark( const int i )
        {
            Hero & h = me();
            h.boat = static_cast<uint8_t>( 1 + boat[i].type );
            boatGone( i );
            newMost( h );
            makeGround();
            ++changes;
        }
        void leaveBoat() /* it stays where he is still */
        {
            Hero & h = me();
            boatMake( h.x, h.y, h.z, h.boat - 1, h.dir );
            h.boat = 0;
            newMost( h );
            makeGround();
            ++changes;
        }

        /* where a dock lets a boat down */
        DockState dockPlace( const int n, const int thing, int & x, int & y )
        {
            static const int8_t yard[][2] = { { -2, 0 }, { 2, 0 }, { -2, 1 }, { 2, 1 }, { -1, 1 }, { 1, 1 }, { 0, 1 }, { -2, -1 }, { 2, -1 }, { -1, -1 }, { 1, -1 }, { 0, -1 } },
                                harbour[][2] = { { -1, 2 }, { 1, 2 } };
            int fx = 0, fy = 0, z;
            if ( n >= 0 ) {
                fx = town[n].x;
                fy = town[n].y;
                z = town[n].z;
            }
            else {
                z = m->thing[thing].z;
                if ( !entrance( m->thing[thing], fx, fy ) )
                    return DOCK_NONE;
            }
            for ( int i = 0; i < ( n >= 0 ? 2 : 12 ); ++i ) {
                x = fx + ( n >= 0 ? harbour : yard )[i][0];
                y = fy + ( n >= 0 ? harbour : yard )[i][1];
                if ( x < 0 || y < 0 || x >= m->size || y >= m->size || !wet( x, y, z ) )
                    continue;
                if ( boatAt( x, y, z ) >= 0 || heroAt( x, y, z, -1 ) >= 0 || figureAt( x, y, z ) >= 0 )
                    return DOCK_TAKEN;
                if ( !( ground[tileOf( x, y, z )] & ( BLOCKED | VISIT ) ) )
                    return DOCK_CAN;
            }
            return DOCK_NONE;
        }

        void spoken( const int line ) /* of the general texts, about the hero */
        {
            says( -1, line );
            place.file = "genrltxt.txt";
            place.bare = true;
            snprintf( place.about[0], sizeof place.about[0], "%s", me().name );
        }

        /* Half of the weakest stack is lost, and he comes out of another one */
        void whirl( const int i )
        {
            Hero & h = me();
            Force * weakest = nullptr;
            int all = 0;
            for ( Force & f : h.army )
                if ( f.who < CREATURES && f.many ) {
                    all += f.many;
                    if ( !weakest || double( creature[f.who].value ) * f.many < double( creature[weakest->who].value ) * weakest->many )
                        weakest = &f;
                }
            if ( weakest && all > 1 && !h.gives( SAFE_WHIRLS ) ) {
                const int lost = ( weakest->many + 1 ) / 2;
                says( i, 168 );
                picture( ASK_ARMY, weakest->who + 2, "%d", -lost );
                weakest->many = static_cast<uint16_t>( weakest->many - lost );
                if ( !weakest->many )
                    *weakest = { NOBODY, 0 };
            }
            for ( int pass = 0, n = 0, at = 0; pass < 2; ++pass ) {
                for ( int o = 0; o < m->things; ++o ) {
                    const Thing & t = m->thing[o];
                    const Kind & k = m->kind[t.kind];
                    if ( o == i || t.z == NOWHERE || k.id != WHIRLPOOL || k.sub != m->kind[m->thing[i].kind].sub )
                        continue;
                    for ( int r = 0; r < 6; ++r )
                        for ( int c = 0; c < 8; ++c ) {
                            const int x = t.x - c, y = t.y - r;
                            if ( !( k.visit[r] >> c & 1 ) || x < 0 || y < 0 || x >= m->size || y >= m->size || !wet( x, y, t.z ) || heroAt( x, y, t.z, w->now ) >= 0 || figureAt( x, y, t.z ) >= 0 )
                                continue;
                            if ( !pass )
                                ++n;
                            else if ( !at-- ) {
                                h.x = static_cast<uint8_t>( x );
                                h.y = static_cast<uint8_t>( y );
                                h.z = t.z;
                                lookHero( h );
                                return;
                            }
                        }
                }
                if ( !n )
                    return tell( "The whirlpool leads nowhere" );
                at = random( n );
            }
        }

        /* the sea's own places; false: it is none of them */
        bool afloat( const int i )
        {
            Hero & h = me();
            Thing & t = m->thing[i];
            const uint8_t id = m->kind[t.kind].id;
            const int luck = random( 100 );
            switch ( id ) {
            case FLOTSAM: {
                const int what = luck / 25;
                says( i, 51 + what );
                if ( what )
                    wealth( WOOD, what == 3 ? 10 : 5 );
                if ( what > 1 )
                    wealth( GOLD, what == 3 ? 500 : 200 );
                remove( i );
                return true;
            }
            case SEA_CHEST: {
                const int art = luck < 20 || luck >= 30 ? 0 : treasure( ANY_ARTIFACT + 1 );
                says( i, luck < 20 ? 116 : art ? 117 : 118 );
                if ( luck >= 20 )
                    wealth( GOLD, art ? 1000 : 1500 );
                if ( art ) {
                    worldArt( static_cast<uint16_t>( art ), place.about[0], sizeof place.about[0] );
                    artPicture( art );
                }
                remove( i );
                return true;
            }
            case SURVIVOR: {
                const int art = treasure( ANY_ARTIFACT + ( luck < 55 ? 1 : luck < 75 ? 2 : luck < 95 ? 3 : 4 ) );
                if ( !art ) {
                    tell( "%s", phrase( 153 ) );
                    return true;
                }
                says( i, 125 );
                worldArt( static_cast<uint16_t>( art ), place.about[0], sizeof place.about[0] );
                artPicture( art );
                remove( i );
                return true;
            }
            case SIRENS: {
                constexpr uint32_t HEARD = 1u << 28;
                if ( h.blessed & HEARD ) {
                    says( i, 133 );
                    return true;
                }
                h.blessed |= HEARD;
                int sum = 0;
                for ( Force & f : h.army )
                    if ( f.who < CREATURES && f.many > 1 ) {
                        const int drown = ( f.many * 3 + 9 ) / 10;
                        sum += drown * creature[f.who].hp;
                        f.many = static_cast<uint16_t>( f.many - drown );
                    }
                sum = worldLearnt( h, sum );
                says( i, sum ? 132 : 134 );
                snprintf( place.about[0], sizeof place.about[0], "%d", sum );
                wiser( h, sum );
                return true;
            }
            case LIGHTHOUSE:
                if ( t.owner != w->player ) {
                    sceneThing( i );
                    t.owner = w->player;
                    lookAround();
                    says( i, 69 );
                }
                else
                    tell( "%s: it is yours", nameOf( t ) );
                return true;
            case WHIRLPOOL:
                whirl( i );
                return true;
            case DOCK: {
                if ( t.owner != w->player ) {
                    sceneThing( i );
                    t.owner = w->player;
                    lookAround();
                }
                int x, y;
                const DockState is = dockPlace( -1, i, x, y );
                if ( is == DOCK_TAKEN )
                    spoken( 52 );
                else if ( is == DOCK_NONE )
                    spoken( 135 );
                else
                    openStall( STALL_DOCK, i );
                return true;
            }
            default:
                return false;
            }
        }

        /* can he be there: himself, not over it */
        bool stays( const int x, const int y, const int z )
        {
            const uint16_t g = ground[tileOf( x, y, z )];
            return !( g & ( BLOCKED | VISIT ) ) && !( g & WET ) == !me().boat && heroAt( x, y, z, w->now ) < 0;
        }

        void fromGeneral( const int line, const uint8_t kind = 0 ) /* the text of a place is among the general ones */
        {
            const int i = place.thing;
            says( i, line, kind );
            place.file = "genrltxt.txt";
        }

        /* a dwelling is the hero's now, or it was: who waits there */
        void enterHome( const int i )
        {
            Thing & t = m->thing[i];
            const int who = dweller( i, 0 );
            if ( who == NOBODY )
                return;
            if ( t.owner != w->player && home( m->kind[t.kind].id ) ) {
                sceneThing( i );
                t.owner = w->player;
                countHomes();
                int x, y;
                if ( entrance( t, x, y ) )
                    look( x, y, t.z, 3 );
            }
            place.thing = i;
            if ( !t.amount ) {
                fromGeneral( 423 );
                snprintf( place.about[0], sizeof place.about[0], "%s", creature[who].plural );
            }
            else if ( home( m->kind[t.kind].id ) && rankOf( who ) == 1 ) { /* they come for nothing */
                says( i, 35, DWELLING_1 );
                snprintf( place.about[0], sizeof place.about[0], "%s", nameOf( t ) );
                snprintf( place.about[1], sizeof place.about[1], "%s", creature[who].plural );
                yesNo();
            }
            else
                openStall( STALL_DWELLING, i );
        }
        void joinHome( const int i )
        {
            Thing & t = m->thing[i];
            const int who = dweller( i, 0 );
            Force * const to = roomFor( me().army, who );
            place.thing = i;
            fromGeneral( to ? 424 : 426 );
            if ( to ) {
                snprintf( place.about[0], sizeof place.about[0], "%d", t.amount );
                *to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( ( to->who == NOBODY ? 0 : to->many ) + t.amount ) };
                t.amount = 0;
            }
            snprintf( place.about[to ? 1 : 0], sizeof place.about[0], "%s", creature[who].plural );
        }

        /* ---- places with a fight and with a key ---- */
        constexpr uint16_t THE_GRAIL = 2;
        constexpr uint16_t MET = 1, DONE_WITH = 2; /* a seer's amount: he told what he wants; there is nothing more */

        __attribute__( ( format( printf, 3, 4 ) ) ) void enlist( char * to, const uint32_t size, const char * fmt, ... ) /* one more in a list */
        {
            uint32_t n = static_cast<uint32_t>( strlen( to ) );
            if ( n && n + 3 < size ) {
                strcpy( to + n, ", " );
                n += 2;
            }
            va_list ap;
            va_start( ap, fmt );
            vsnprintf( to + n, size - n, fmt, ap );
            va_end( ap );
        }
        void enlistStack( char * to, const uint32_t size, const Force & f )
        {
            enlist( to, size, "%u %s", f.many, f.many == 1 ? creature[f.who].name : creature[f.who].plural );
        }

        /* into the hero's army; those who find no place wait in a window */
        void enroll( const int thing, const Force * who )
        {
            Hero & h = me();
            noArmy( spare.army );
            int left = 0;
            for ( int i = 0; i < ARMY; ++i ) {
                if ( who[i].who >= CREATURES || !who[i].many )
                    continue;
                if ( Force * const to = roomFor( h.army, who[i].who ) )
                    *to = { who[i].who, static_cast<uint16_t>( std::min( ( to->who == NOBODY ? 0 : to->many ) + who[i].many, 65535 ) ) };
                else
                    spare.army[left++] = who[i];
            }
            if ( left ) {
                spare.thing = static_cast<uint16_t>( thing );
                openStall( STALL_GARRISON, thing );
            }
            field.good = false;
        }

        void takeResource( const int r, const int64_t n ) /* or gives: never below nothing */
        {
            w->have[r] = static_cast<int>( std::max<int64_t>( 0, std::min<int64_t>( w->have[r] + n, 2000000000 ) ) );
        }

        /* What an event, a box or a seer gives is the hero's. text: the map's own words for all of it; without them each
         * part is said by itself, or nothing is with quiet */
        void bestow( const int thing, const Grant & g, const uint32_t text, const bool quiet )
        {
            Hero & h = me();
            bool any = false;
            const auto part = [&]( const int line ) {
                if ( quiet || ( text && any ) )
                    return;
                any = true;
                says( thing, text ? 0 : line );
                place.text = text;
                place.bare = true;
                snprintf( place.about[0], sizeof place.about[0], "%s", h.name );
            };
            const auto show = [&]( const AskSet set, const int frame, const char * fmt, const int n ) {
                if ( !quiet )
                    picture( set, frame, fmt, n );
            };
            const auto named = [&]( const char * name ) { snprintf( label(), sizeof place.ask.option[0], "%.39s", name ); };

            bool learns = g.experience != 0, some = false;
            for ( int i = 0; i < 4; ++i )
                learns |= g.primary[i] != 0;
            for ( const Able & a : g.able )
                learns |= a.level > h.can( a.what ) && ( h.can( a.what ) || ables( h ) < ABLE );
            if ( learns ) {
                part( 175 );
                if ( const int n = worldLearnt( h, g.experience ) ) {
                    wiser( h, n );
                    show( ASK_SKILL, 4, "%+d", n );
                }
                for ( int i = 0; i < 4; ++i )
                    if ( g.primary[i] ) {
                        h.skill[i] = static_cast<uint8_t>( std::min( h.skill[i] + g.primary[i], 99 ) );
                        show( ASK_SKILL, i, "%+d", g.primary[i] );
                    }
                for ( const Able & a : g.able )
                    if ( a.level > h.can( a.what ) && ( h.can( a.what ) || ables( h ) < ABLE ) ) {
                        learn( h, a );
                        show( ASK_ABLE, a.what * 3 + 2 + a.level, "", 0 );
                        if ( !quiet )
                            worldAbility( a.what, a.level, label(), sizeof place.ask.option[0] );
                    }
            }
            int count = 0;
            const auto may = [&]( const int id ) { return in( g.spells, id ) && h.book && !in( h.spells, id ) && spell[id].level <= 2 + h.can( WISDOM ); };
            for ( int id = 0; id < SPELLS; ++id )
                count += may( id );
            if ( count )
                part( count == 1 ? 184 : 188 );
            for ( int id = 0; id < SPELLS; ++id )
                if ( may( id ) ) {
                    h.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                    show( ASK_SPELL, id, "", 0 );
                    if ( !quiet )
                        named( spell[id].name );
                }
            if ( g.mana ) {
                part( g.mana > 0 ? 177 : 176 );
                h.mana = std::max( 0, std::min( h.mana + g.mana, 9999 ) );
                show( ASK_SKILL, 5, "%+d", g.mana );
            }
            if ( const int n = std::max<int>( -3, std::min<int>( g.morale, 3 ) ) ) {
                part( n > 0 ? 179 : 178 );
                h.cheer = static_cast<int8_t>( h.cheer + n );
                show( ASK_MORALE, 3 + n, "%+d morale", n );
            }
            if ( const int n = std::max<int>( -3, std::min<int>( g.luck, 3 ) ) ) {
                part( n > 0 ? 181 : 180 );
                h.fortune = static_cast<int8_t>( h.fortune + n );
                show( ASK_LUCK, 3 + n, "%+d luck", n );
            }
            for ( const int sign : { 1, -1 } ) {
                some = false;
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( g.goods[r] && ( g.goods[r] > 0 ) == ( sign > 0 ) ) {
                        if ( !some )
                            part( sign > 0 ? 183 : 182 );
                        some = true;
                        takeResource( r, g.goods[r] );
                        show( ASK_RESOURCE, r, "%+d", g.goods[r] );
                    }
            }
            some = false;
            for ( const uint16_t a : g.art )
                if ( a && artGive( h, a ) ) {
                    if ( !some )
                        part( 183 );
                    some = true;
                    if ( !quiet )
                        artPicture( a );
                }
            if ( guarded( g.army ) ) {
                int stacks = 0;
                const Force * one = nullptr;
                for ( const Force & f : g.army )
                    if ( f.who < CREATURES && f.many ) {
                        ++stacks;
                        one = &f;
                    }
                part( stacks == 1 && one->many == 1 ? 185 : 186 );
                if ( !quiet && !text )
                    place.about[0][0] = 0;
                for ( const Force & f : g.army )
                    if ( f.who < CREATURES && f.many ) {
                        show( ASK_ARMY, f.who + 2, "%d", f.many );
                        if ( !quiet && !text && stacks == 1 && f.many == 1 )
                            snprintf( place.about[0], sizeof place.about[0], "%s", creature[f.who].name );
                        else if ( !quiet && !text )
                            enlistStack( place.about[0], sizeof place.about[0], f );
                    }
                if ( !quiet && !text )
                    snprintf( place.about[1], sizeof place.about[1], "%s", h.name );
                enroll( thing, g.army );
            }
            if ( text && !any )
                part( 0 );
            ++changes;
            field.good = false;
        }

        const Deed * deedOf( const int i )
        {
            const Thing & t = m->thing[i];
            const int n = t.extra == NO_EXTRA ? 0 : m->extra[t.extra].deed;
            return n && n <= m->deeds ? &m->deed[n - 1] : nullptr;
        }

        /* an event that waits for him on this tile, -1 */
        int eventAt( const int x, const int y, const int z )
        {
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                if ( t.x == x && t.y == y && t.z == z && m->kind[t.kind].id == EVENT )
                    if ( const Deed * const d = deedOf( i ); d && d->players >> w->player & 1 )
                        return i;
            }
            return -1;
        }
        void happen( const int i )
        {
            const Deed & d = *deedOf( i );
            const uint32_t text = m->extra[m->thing[i].extra].text;
            if ( watched( i ) ) {
                says( i, 16, EVENT );
                place.text = text;
                place.bare = true;
                return;
            }
            const bool once = d.once;
            bestow( i, d.gives, postOf( i ) ? 0 : text, false );
            if ( once )
                remove( i );
        }
        void openBox( const int i, const bool fought )
        {
            const Deed * const d = deedOf( i );
            const int before = queued;
            const uint32_t text = fought || m->thing[i].extra == NO_EXTRA ? 0 : m->extra[m->thing[i].extra].text;
            if ( d )
                bestow( i, d->gives, text, false );
            if ( !place.tells && queued == before )
                says( i, 15 );
            remove( i );
        }

        /* ---- banks ---- */
        void visitBank( const int i )
        {
            Hero & h = me();
            const Thing & t = m->thing[i];
            const uint8_t id = m->kind[t.kind].id;
            constexpr uint32_t GRAVES = 1u << 30, CURSE = 1u << 29, DROWNED = 1u << 27, SUNK = 1u << 26;
            if ( !( t.amount & EMPTY ) ) {
                says( i, id == CREATURE_BANK ? 32 : id == UTOPIA ? 47 : id == CRYPT ? 119 : id == SHIPWRECK ? 122 : id == DERELICT ? 41 : 105, CREATURE_BANK );
                snprintf( place.about[0], sizeof place.about[0], "%s", nameOf( t ) );
                yesNo();
                return;
            }
            says( i, id == CRYPT ? 120 : id == PYRAMID ? 107 : id == SHIPWRECK ? 123 : id == DERELICT ? 42 : 33 );
            snprintf( place.about[0], sizeof place.about[0], "%s", nameOf( t ) );
            const uint32_t bit = id == CRYPT ? GRAVES : id == PYRAMID ? CURSE : id == SHIPWRECK ? DROWNED : id == DERELICT ? SUNK : 0;
            if ( !bit || h.blessed & bit )
                return;
            h.blessed |= bit;
            if ( id != PYRAMID ) {
                h.cheer = static_cast<int8_t>( h.cheer - 1 );
                picture( ASK_MORALE, 2, "%+d morale", -1 );
            }
            else {
                h.fortune = static_cast<int8_t>( h.fortune - 2 );
                picture( ASK_LUCK, 1, "%+d luck", -2 );
            }
        }
        void robBank( const int i )
        {
            Hero & h = me();
            Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            const int rich = richness( i );
            t.amount |= EMPTY;
            if ( k.id == PYRAMID ) {
                const int id = spellOfLevel( 5, mix( i, 1 ) );
                says( i, 106 );
                if ( id < 0 )
                    return;
                snprintf( place.after, sizeof place.after, "%s.", spell[id].name );
                place.then = !h.book ? 109 : 5 > 2 + h.can( WISDOM ) ? 108 : 0;
                if ( !place.then )
                    h.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
                picture( ASK_SPELL, id, "", 0 );
                snprintf( place.ask.option[0], sizeof place.ask.option[0], "%s", spell[id].name );
                return;
            }
            says( i, k.id == CRYPT ? 121 : k.id == SHIPWRECK ? 124 : k.id == DERELICT ? 43 : 34 );
            char * const list = place.about[1];
            constexpr uint32_t SIZE = sizeof place.about[1];
            const auto brings = [&]( const int r, const int n ) {
                if ( !n )
                    return;
                char s[24];
                resources.cell( r, 0, s, sizeof s );
                takeResource( r, n );
                enlist( list, SIZE, "%d %s", n, s );
                picture( ASK_RESOURCE, r, "%d", n );
            };
            const auto finds = [&]( const int kind, const int n ) {
                for ( int a = 0; a < n; ++a )
                    if ( const int art = treasure( ANY_ARTIFACT + kind ) ) {
                        char s[40];
                        worldArt( static_cast<uint16_t>( art ), s, sizeof s );
                        enlist( list, SIZE, "%s", s );
                        artPicture( art );
                    }
            };
            if ( k.id == CRYPT ) {
                static const uint8_t gold[4] = { 15, 20, 25, 50 };
                brings( GOLD, 100 * gold[rich] );
                finds( 1, rich / 2 );
            }
            else if ( k.id == SHIPWRECK || k.id == DERELICT ) {
                static const uint8_t gold[2][4] = { { 20, 30, 40, 50 }, { 30, 30, 40, 60 } };
                brings( GOLD, 100 * gold[k.id == DERELICT][rich] );
                if ( rich == 3 )
                    finds( 2, 1 );
                else
                    finds( 1, rich == 2 || ( rich && k.id == DERELICT ) );
            }
            else if ( k.id == UTOPIA ) {
                static const uint8_t arts[4][4] = { { 1, 1, 1, 1 }, { 0, 1, 1, 2 }, { 0, 0, 1, 3 }, { 0, 0, 0, 4 } };
                snprintf( place.about[0], sizeof place.about[0], "Dragons" );
                brings( GOLD, 10000 * ( 2 + rich ) );
                for ( int n = 0; n < 4; ++n )
                    finds( 1 + n, arts[rich][n] );
            }
            else {
                const auto & b = BANKS[k.sub % 7];
                snprintf( place.about[0], sizeof place.about[0], "%s", creature[b.who].plural );
                for ( int r = WOOD; r < GOLD; ++r )
                    if ( r == b.what || b.what == RESOURCES )
                        brings( r, b.gives[rich] );
                brings( GOLD, 100 * b.gold[rich] );
                if ( b.joins[rich] ) {
                    Force who[ARMY];
                    noArmy( who );
                    who[0] = { b.join, b.joins[rich] };
                    enlistStack( list, SIZE, who[0] );
                    picture( ASK_ARMY, b.join + 2, "%d", b.joins[rich] );
                    enroll( i, who );
                }
            }
        }

        /* ---- mines and garrisons ---- */
        void takeMine( const int i )
        {
            Thing & t = m->thing[i];
            int x, y;
            sceneThing( i );
            t.owner = w->player;
            if ( entrance( t, x, y ) )
                look( x, y, t.z, 3 );
            tell( "%s", nameOf( t ) );
        }
        void visitMine( const int i )
        {
            if ( m->thing[i].owner == w->player )
                openStall( STALL_GARRISON, i );
            else if ( watched( i ) ) {
                says( i, abandoned( m->kind[m->thing[i].kind] ) ? 84 : 187, CREATURE_BANK );
                yesNo();
            }
            else
                takeMine( i );
        }
        void visitGarrison( const int i, const int x, const int y )
        {
            Thing & t = m->thing[i];
            if ( t.owner != w->player ) {
                if ( watched( i ) ) {
                    attack( i, x, y, false );
                    return;
                }
                sceneThing( i );
                t.owner = w->player;
                look( x, y, t.z, 3 );
                makeGround();
            }
            openStall( STALL_GARRISON, i );
        }

        /* the hero is over those who stood there; false: it is no such place */
        /* one of the person's, in the others' turn */
        void personLoses( const int k )
        {
            if ( const uint16_t i = standsAs[0][k]; i != NO_EXTRA )
                m->thing[i].z = NOWHERE;
            uint8_t * const now = seen;
            w = &person;
            seen = sights[person.player];
            dismiss( k );
            w = &other;
            seen = now;
            makeGround();
        }
        void rivalGone( const int i )
        {
            for ( int k = 0; w == &other && k < person.heroes; ++k )
                if ( standsAs[0][k] == i )
                    return personLoses( k );
            for ( Kept & k : kept )
                if ( k.player < 8 && k.thing == i )
                    k.player = 255;
            remove( i );
        }
        /* he is beaten: his artifacts are the winner's */
        void robHero( const int i )
        {
            Hero & rival = rivalHero( i );
            bool some = false;
            for ( int n = 0; n < PACK_PLACE + rival.packed; ++n ) {
                const uint16_t art = n < WORN || n >= PACK_PLACE ? artAt( rival, n ) : 0;
                if ( !artNumber( art ) || !artGive( me(), art ) )
                    continue;
                if ( !some ) {
                    place.thing = -1;
                    fromGeneral( 31 );
                    place.bare = true;
                    place.ask.all = true;
                    some = true;
                }
                option( ASK_ART, artNumber( art ), "" );
                worldArt( art, label(), sizeof place.ask.option[0] );
            }
            rivalGone( i );
            ++changes;
        }

        bool beatGuards( const int i )
        {
            const Kind k = m->kind[m->thing[i].kind];
            if ( bank( k.id ) ) {
                if ( Post * const p = postOf( i ) )
                    noArmy( p->army );
                robBank( i );
                return true;
            }
            if ( home( k.id ) )
                return false;
            if ( hero( k.id ) ) {
                robHero( i );
                return true;
            }
            if ( Post * const p = postMake( i ) )
                noArmy( p->army );
            if ( barracks( k.id ) )
                visitGarrison( i, me().x, me().y );
            else if ( k.id == MINE || k.id == ABANDONED ) {
                if ( abandoned( k ) )
                    says( i, 85 );
                takeMine( i );
            }
            else if ( k.id == EVENT )
                happen( i );
            else if ( k.id == PANDORA )
                openBox( i, true );
            else
                return false;
            return true;
        }

        /* ---- seers, and guards with a quest ---- */
        /* where it is on him: a place, -1; in a combined one: its place, and part is true */
        int artOn( const Hero & h, const int number, bool & part )
        {
            part = false;
            for ( int p = 0; p < PACK_PLACE + h.packed; ++p )
                if ( ( p < WORN || p >= PACK_PLACE ) && artNumber( artAt( h, p ) ) == number )
                    return p;
            for ( int p = 0; p < PACK_PLACE + h.packed; ++p )
                if ( const ArtSet * const s = p < WORN || p >= PACK_PLACE ? artSet( artNumber( artAt( h, p ) ) ) : nullptr )
                    for ( int k = 0; k < s->parts; ++k )
                        if ( s->part[k] == number ) {
                            part = true;
                            return p;
                        }
            return -1;
        }
        bool errandDone( const Deed & d )
        {
            const Hero & h = me();
            const Grant & g = d.wants;
            switch ( d.errand ) {
            case REACH_LEVEL:
                return h.level >= static_cast<int>( d.what );
            case HAVE_SKILLS:
                for ( int i = 0; i < 4; ++i )
                    if ( h.value( i ) < g.primary[i] )
                        return false;
                return true;
            case BEAT_HERO:
            case BEAT_MONSTER: {
                if ( d.target == NO_EXTRA )
                    return false;
                const Thing & t = m->thing[d.target];
                return t.z == NOWHERE && ( d.errand == BEAT_MONSTER || t.owner != w->player ); /* his own hero has left the map's list too */
            }
            case BRING_ARTS:
                for ( const uint16_t a : g.art )
                    if ( bool part; a && artOn( h, a, part ) < 0 )
                        return false;
                return true;
            case BRING_ARMY: {
                int all = 0, want = 0;
                for ( const Force & f : h.army )
                    all += f.who == NOBODY ? 0 : f.many;
                for ( const Force & f : g.army ) {
                    if ( f.who == NOBODY )
                        continue;
                    int n = 0;
                    for ( const Force & o : h.army )
                        n += o.who == f.who ? o.many : 0;
                    if ( n < f.many )
                        return false;
                    want += f.many;
                }
                return all > want || guarded( d.gives.army ); /* somebody stays with him */
            }
            case BRING_GOODS:
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( w->have[r] < g.goods[r] )
                        return false;
                return true;
            case BE_HERO:
                return h.id == d.what;
            case BE_PLAYER:
                return w->player == d.what;
            default:
                return false;
            }
        }
        void errandPaid( const Deed & d )
        {
            Hero & h = me();
            for ( const uint16_t a : d.wants.art )
                if ( a ) {
                    bool part;
                    int p = artOn( h, a, part );
                    if ( p >= 0 && part ) {
                        artSplit( h, p );
                        p = artOn( h, a, part );
                    }
                    if ( p >= 0 && !part )
                        artTake( h, p );
                }
            for ( const Force & f : d.wants.army ) {
                int n = f.who == NOBODY ? 0 : f.many;
                for ( Force & o : h.army )
                    if ( n && o.who == f.who ) {
                        const int now = std::min<int>( n, o.many );
                        n -= now;
                        o.many = static_cast<uint16_t>( o.many - now );
                        if ( !o.many )
                            o = { NOBODY, 0 };
                    }
            }
            for ( int r = 0; r < RESOURCES; ++r )
                takeResource( r, -int64_t( d.wants.goods[r] ) );
        }
        /* for the holes of a seer's words, and the pictures of it */
        void errandSaid( const Deed & d )
        {
            char * const list = place.about[0];
            constexpr uint32_t SIZE = sizeof place.about[0];
            char s[40];
            switch ( d.errand ) {
            case REACH_LEVEL:
                snprintf( list, SIZE, "%d", static_cast<int>( d.what ) );
                break;
            case HAVE_SKILLS: {
                for ( int i = 0; i < 4; ++i )
                    if ( d.wants.primary[i] ) {
                        enlist( list, SIZE, "%d %s", d.wants.primary[i], phrase( "priskill.txt", i ) );
                        picture( ASK_SKILL, i, "%d", d.wants.primary[i] );
                    }
                break;
            }
            case BEAT_HERO: {
                const Extra * const e = d.target == NO_EXTRA || m->thing[d.target].extra == NO_EXTRA ? nullptr : &m->extra[m->thing[d.target].extra];
                if ( e && e->name[0] )
                    snprintf( list, SIZE, "%s", e->name );
                else if ( e && e->hero < 156 )
                    people.cell( 2 + e->hero, 0, list, SIZE );
                else
                    snprintf( list, SIZE, "the hero" );
                break;
            }
            case BEAT_MONSTER: {
                if ( d.target == NO_EXTRA )
                    break;
                const Thing & t = m->thing[d.target];
                const int who = m->kind[t.kind].sub;
                static const char * const REGIONS[9] = { "northwestern", "northern", "northeastern", "western", "central", "eastern", "southwestern", "southern", "southeastern" };
                if ( who < CREATURES ) {
                    snprintf( list, SIZE, "%s", creature[who].plural );
                    picture( ASK_ARMY, who + 2, "", 0 );
                }
                snprintf( place.about[1], sizeof place.about[1], "%s", REGIONS[std::min( t.y * 3 / m->size, 2 ) * 3 + std::min( t.x * 3 / m->size, 2 )] );
                break;
            }
            case BRING_ARTS:
                for ( const uint16_t a : d.wants.art )
                    if ( a ) {
                        worldArt( a, s, sizeof s );
                        enlist( list, SIZE, "%s", s );
                        artPicture( a );
                    }
                break;
            case BRING_ARMY:
                for ( const Force & f : d.wants.army )
                    if ( f.who < CREATURES ) {
                        enlistStack( list, SIZE, f );
                        picture( ASK_ARMY, f.who + 2, "%d", f.many );
                    }
                break;
            case BRING_GOODS:
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( d.wants.goods[r] ) {
                        resources.cell( r, 0, s, sizeof s );
                        enlist( list, SIZE, "%d %s", d.wants.goods[r], s );
                        picture( ASK_RESOURCE, r, "%d", d.wants.goods[r] );
                    }
                break;
            case BE_HERO:
                people.cell( 2 + static_cast<int>( d.what ), 0, list, SIZE );
                break;
            case BE_PLAYER: {
                static const char * const COLOURS[8] = { "Red", "Blue", "Tan", "Green", "Orange", "Purple", "Teal", "Pink" };
                snprintf( list, SIZE, "%s", COLOURS[d.what & 7] );
                break;
            }
            default:
                break;
            }
        }
        /* what he gives, before it is given: the hero may refuse */
        void rewardShown( const Grant & g )
        {
            if ( g.experience )
                picture( ASK_SKILL, 4, "%d", worldLearnt( me(), g.experience ) );
            if ( g.mana )
                picture( ASK_SKILL, 5, "%+d", g.mana );
            if ( g.morale )
                picture( ASK_MORALE, 3 + std::max<int>( -3, std::min<int>( g.morale, 3 ) ), "%+d morale", g.morale );
            if ( g.luck )
                picture( ASK_LUCK, 3 + std::max<int>( -3, std::min<int>( g.luck, 3 ) ), "%+d luck", g.luck );
            for ( int r = 0; r < RESOURCES; ++r )
                if ( g.goods[r] )
                    picture( ASK_RESOURCE, r, "%d", g.goods[r] );
            for ( int i = 0; i < 4; ++i )
                if ( g.primary[i] )
                    picture( ASK_SKILL, i, "%+d", g.primary[i] );
            for ( const Able & a : g.able )
                if ( a.level ) {
                    picture( ASK_ABLE, a.what * 3 + 2 + a.level, "", 0 );
                    worldAbility( a.what, a.level, label(), sizeof place.ask.option[0] );
                }
            for ( const uint16_t a : g.art )
                if ( a )
                    artPicture( a );
            for ( int id = 0; id < SPELLS; ++id )
                if ( in( g.spells, id ) ) {
                    picture( ASK_SPELL, id, "", 0 );
                    snprintf( label(), sizeof place.ask.option[0], "%s", spell[id].name );
                }
            for ( const Force & f : g.army )
                if ( f.who < CREATURES )
                    picture( ASK_ARMY, f.who + 2, "%d", f.many );
        }

        void visitSeer( const int i )
        {
            Thing & t = m->thing[i];
            const Deed * const d = deedOf( i );
            const bool guard = m->kind[t.kind].id == QUEST_GUARD;
            const int column = 1 + static_cast<int>( mix( i, 3 ) % 3 ) + 3 * guard;
            const auto speaks = [&]( const int line, const uint32_t text, const uint8_t kind = 0 ) {
                says( i, line, kind );
                place.file = "seerhut.txt";
                place.column = column;
                place.text = text;
            };
            const auto named = [&]( char * to, const uint32_t size ) { seers.cell( 50 + static_cast<int>( mix( i, 4 ) % 48 ), 0, to, size ); };
            if ( guard && ( !d || d->errand == NO_ERRAND ) ) {
                remove( i );
                return;
            }
            if ( !d || d->errand == NO_ERRAND || t.amount & DONE_WITH || ( d->last >= 0 && d->last <= w->day ) ) {
                speaks( 1, 0 );
                named( place.about[0], sizeof place.about[0] );
                return;
            }
            const int line = 2 + 5 * ( d->errand - 1 );
            const bool first = !( t.amount & MET ), done = errandDone( *d );
            t.amount |= MET;
            bool told = false; /* it is in the quest log */
            for ( int k = 0; k < beens && !told; ++k )
                told = been[k].thing == i && been[k].hero == everyone();
            if ( !told )
                learnt( i, true );
            if ( first || !done ) {
                speaks( line + !first, d->said[!first] );
                errandSaid( *d );
                place.days = d->last >= 0 ? d->last - w->day : 0;
            }
            if ( done ) {
                speaks( line + 2, d->said[2], SEER );
                errandSaid( *d );
                place.ask.options = 0;
                rewardShown( d->gives );
                if ( place.ask.options )
                    refusal();
                else
                    yesNo();
            }
        }
        void reward( const int i )
        {
            const Deed * const d = deedOf( i );
            if ( !d || !errandDone( *d ) )
                return;
            errandPaid( *d );
            m->thing[i].amount |= DONE_WITH;
            bestow( i, d->gives, 0, true );
            if ( m->kind[m->thing[i].kind].id == QUEST_GUARD )
                remove( i );
        }
        /* before the things get their phases: whom the quests are about */
        void findTargets()
        {
            /* the nearest one: the format's places are not always exact, as VCMI found */
            const auto nearest = [&]( const uint8_t * at, const int what ) {
                int best = NO_EXTRA, far = 1 << 30;
                for ( int i = 0; i < m->things && what >= 0; ++i ) {
                    const Thing & t = m->thing[i];
                    const uint8_t id = m->kind[t.kind].id;
                    if ( t.z != at[2] || !( what == TOWN ? id == TOWN : what == HERO ? hero( id ) || id == PLACE_FOR_HERO : monster( id ) ) )
                        continue;
                    int x = t.x, y = t.y;
                    entrance( t, x, y );
                    const int d = ( x - at[0] ) * ( x - at[0] ) + ( y - at[1] ) * ( y - at[1] );
                    if ( d < far ) {
                        far = d;
                        best = i;
                    }
                }
                return static_cast<uint16_t>( best );
            };
            winThing = nearest( m->winAt, m->win == WIN_HERO ? HERO : m->win == WIN_BEAST ? int( MONSTER ) : m->win == WIN_CITY || m->win == WIN_GRAIL || m->win == WIN_TOWN || m->win == WIN_BRING ? int( TOWN ) : -1 );
            lossThing = nearest( m->lossAt, m->loss == LOSS_TOWN ? int( TOWN ) : m->loss == LOSS_HERO ? int( HERO ) : -1 );
            for ( int n = 0; n < m->deeds; ++n ) {
                Deed & d = m->deed[n];
                d.target = NO_EXTRA;
                if ( d.errand != BEAT_HERO && d.errand != BEAT_MONSTER )
                    continue;
                for ( int i = 0; i < m->things && d.target == NO_EXTRA; ++i ) {
                    const uint8_t id = m->kind[m->thing[i].kind].id;
                    if ( m->thing[i].phase == ( d.what & 0xFFFF ) && ( d.errand == BEAT_MONSTER ? monster( id ) : id == HERO || id == ANY_HERO || id == PRISON || id == PLACE_FOR_HERO ) )
                        d.target = static_cast<uint16_t>( i );
                }
            }
        }

        /* ---- obelisks and the grail ---- */
        void visitObelisk( const int i )
        {
            static char found[40];
            int all = 0, was = 0;
            bool here = false;
            for ( int k = 0; k < m->things; ++k )
                all += m->kind[m->thing[k].kind].id == OBELISK;
            for ( int k = 0; k < beens; ++k )
                if ( been[k].hero == everyone() && m->kind[m->thing[been[k].thing].kind].id == OBELISK ) {
                    ++was;
                    here |= been[k].thing == i;
                }
            says( i, here ? 97 : 96 );
            if ( !here ) {
                learnt( i, true );
                openStall( STALL_PUZZLE, i ); /* what is seen of the puzzle now */
            }
            snprintf( found, sizeof found, "(%d of %d)", was + !here, all );
            place.more = found;
        }
        /* where the author put it, somewhere near that, or anywhere */
        void bury()
        {
            int x = 0, y = 0, z = 0, radius = 2 * m->size;
            bool given = false;
            for ( int i = 0; i < m->things; ++i )
                if ( Thing & t = m->thing[i]; m->kind[t.kind].id == BURIED ) {
                    if ( t.z != NOWHERE && !given ) {
                        x = t.x;
                        y = t.y;
                        z = t.z;
                        radius = t.amount;
                        given = true;
                    }
                    t.z = NOWHERE;
                }
            makeGround();
            memset( grail, 0, sizeof grail );
            const auto put = [&]( const int gx, const int gy, const int gz ) {
                grail[0] = static_cast<uint8_t>( gx );
                grail[1] = static_cast<uint8_t>( gy );
                grail[2] = static_cast<uint8_t>( gz );
                grail[3] = 1;
            };
            if ( given && !radius )
                return put( x, y, z );
            constexpr int EDGE = 9;
            const auto may = [&]( const int gx, const int gy, const int gz ) {
                return !( ground[tileOf( gx, gy, gz )] & ( BLOCKED | VISIT | WET ) ) && ( !given || ( gx - x ) * ( gx - x ) + ( gy - y ) * ( gy - y ) <= radius * radius );
            };
            for ( int n = 0, at = -1; at < 0 || n; ) {
                const bool count = at < 0;
                for ( int gz = 0; gz < m->levels; ++gz )
                    for ( int gy = EDGE; gy < m->size - EDGE; ++gy )
                        for ( int gx = EDGE; gx < m->size - EDGE; ++gx )
                            if ( may( gx, gy, gz ) ) {
                                if ( count )
                                    ++n;
                                else if ( !at-- )
                                    return put( gx, gy, gz );
                            }
                if ( !count || !n )
                    return;
                at = static_cast<int>( mix( 0x6A11, 0 ) % static_cast<uint32_t>( n ) );
            }
        }
        void offerGrail( const int n )
        {
            bool part;
            const Town & t = town[n];
            if ( t.has & bit( GRAIL ) || !( TOWNS[t.type].there & bit( GRAIL ) ) || artOn( me(), THE_GRAIL, part ) < 0 )
                return;
            says( t.thing, 598, BURIED );
            place.file = "genrltxt.txt";
            place.bare = true;
            yesNo();
        }
        void enshrine( const int thing )
        {
            const int n = townOf( thing );
            bool part;
            const int p = artOn( me(), THE_GRAIL, part );
            if ( n < 0 || p < 0 || town[n].owner != w->player )
                return;
            artTake( me(), p );
            town[n].has |= bit( GRAIL );
            lookAround();
        }

        /* ---- the end of the game ---- */
        void townOrHero( bool * towned, bool * manned ) /* of each player */
        {
            for ( int i = 0; i < 8; ++i )
                towned[i] = manned[i] = false;
            for ( int i = 0; i < towns; ++i )
                if ( town[i].owner < 8 )
                    towned[town[i].owner] = true;
            for ( int i = 0; i < m->things; ++i )
                if ( const Thing & t = m->thing[i]; t.z != NOWHERE && t.owner < 8 && hero( m->kind[t.kind].id ) )
                    manned[t.owner] = true;
            manned[w->player] = w->heroes > 0;
        }
        void colourName( const int player, char * to, const uint32_t size )
        {
            static const char * const names[8] = { "Red", "Blue", "Tan", "Green", "Orange", "Purple", "Teal", "Pink" };
            snprintf( to, size, "%s", names[player & 7] );
        }
        /* a line of the general texts about the end, with a name in it */
        void ends( const int line, const char * name = "", const int number = -1 )
        {
            place.thing = -1;
            fromGeneral( line );
            place.bare = true;
            if ( number >= 0 )
                snprintf( place.about[0], sizeof place.about[0], "%d", number );
            snprintf( place.about[number >= 0], sizeof place.about[0], "%s", name );
        }
        /* who is out has nothing any more: his mines, dwellings and so on are nobody's, their guards stay (as VCMI has it) */
        void unclaim( const int p )
        {
            for ( int i = 0; i < m->things; ++i ) {
                Thing & t = m->thing[i];
                if ( t.owner != p || hero( m->kind[t.kind].id ) || townOf( i ) >= 0 )
                    continue;
                sceneThing( i );
                t.owner = 255;
            }
        }
        void eliminated( const int p )
        {
            char s[12];
            colourName( p, s, sizeof s );
            outs |= static_cast<uint8_t>( 1 << p );
            ends( 6, s );
            for ( int i = 0; i < m->things; ++i )
                if ( m->thing[i].z != NOWHERE && m->thing[i].owner == p && hero( m->kind[m->thing[i].kind].id ) )
                    rivalGone( i );
            unclaim( p );
        }

        bool wears( const int art )
        {
            bool part;
            for ( int i = 0; i < w->heroes; ++i )
                if ( artOn( w->list[i], art, part ) >= 0 )
                    return true;
            return false;
        }
        bool allFlagged( const int one, const int other ) /* and there is one at all */
        {
            bool any = false;
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const uint8_t id = m->kind[t.kind].id;
                if ( t.z == NOWHERE || ( id != one && id != other ) )
                    continue;
                if ( !friendly( t.owner ) )
                    return false;
                any = true;
            }
            return any;
        }
        /* the map's own victory; if so it is told. looked: things on the map are worth a look */
        bool wonSpecially( const bool looked )
        {
            char s[64] = "";
            const int n = winThing == NO_EXTRA ? -1 : townOf( winThing );
            const auto force = []( const Force * a, const int who ) {
                int sum = 0;
                for ( int i = 0; i < ARMY; ++i )
                    sum += a[i].who == who ? a[i].many : 0;
                return sum;
            };
            const auto stands = [&]( const Town & t ) {
                const uint64_t hall[3] = { bit( TOWN_HALL ), bit( CITY_HALL ), bit( CAPITOL ) }, fort[3] = { bit( FORT ), bit( CITADEL ), bit( CASTLE ) };
                return t.has & hall[std::min<int>( m->winWhat, 2 )] && t.has & fort[std::min<uint32_t>( m->winMany, 2 )];
            };
            switch ( m->win ) {
            case WIN_ART:
                if ( !wears( m->winWhat ) )
                    return false;
                worldArt( m->winWhat, s, sizeof s );
                ends( 281, s );
                return true;
            case WIN_ARMY: {
                int sum = 0;
                for ( int i = 0; i < w->heroes; ++i )
                    sum += force( w->list[i].army, m->winWhat );
                for ( int i = 0; i < towns; ++i )
                    if ( town[i].owner == w->player && worldKeeper( town[i] ) < 0 )
                        sum += force( town[i].guard, m->winWhat );
                if ( sum < static_cast<int>( m->winMany ) || m->winWhat >= CREATURES )
                    return false;
                ends( 277, creature[m->winWhat].plural, static_cast<int>( m->winMany ) );
                return true;
            }
            case WIN_GOODS:
                if ( m->winWhat >= RESOURCES || w->have[m->winWhat] < static_cast<int>( m->winMany ) )
                    return false;
                worldResource( m->winWhat, s, sizeof s );
                ends( 279, s, static_cast<int>( m->winMany ) );
                return true;
            case WIN_CITY:
                if ( n < 0 || town[n].owner != w->player || !stands( town[n] ) )
                    return false;
                ends( 283 );
                return true;
            case WIN_GRAIL: {
                bool any = false;
                for ( int i = 0; i < towns; ++i )
                    any |= town[i].owner == w->player && town[i].has & bit( GRAIL ) && ( n < 0 || m->winAt[2] > 2 || i == n );
                if ( any )
                    ends( 285 );
                return any;
            }
            case WIN_HERO:
                if ( winThing == NO_EXTRA || m->thing[winThing].z != NOWHERE || friendly( m->thing[winThing].owner ) )
                    return false;
                snprintf( s, sizeof s, "%s", rivalHero( winThing ).name );
                ends( 253, s );
                return true;
            case WIN_TOWN:
                if ( n < 0 || !friendly( town[n].owner ) )
                    return false;
                ends( 250, town[n].name );
                return true;
            case WIN_BEAST:
                if ( winThing == NO_EXTRA || m->thing[winThing].z != NOWHERE )
                    return false;
                ends( 287 );
                return true;
            case WIN_DWELLINGS:
            case WIN_MINES:
                if ( !looked || !( m->win == WIN_MINES ? allFlagged( MINE, MINE ) : allFlagged( DWELLING_1, DWELLING_4 ) ) )
                    return false;
                ends( m->win == WIN_MINES ? 291 : 289 );
                return true;
            case WIN_BRING:
                if ( n >= 0 )
                    for ( const int who : { heroAt( town[n].x, town[n].y, town[n].z, -1 ), worldKeeper( town[n] ) } ) {
                        bool part;
                        if ( who < 0 || artOn( w->list[who], m->winWhat, part ) < 0 )
                            continue;
                        worldArt( m->winWhat, s, sizeof s );
                        ends( 293, s );
                        return true;
                    }
                return false;
            default:
                return false;
            }
        }
        /* and its own defeat */
        bool lostSpecially()
        {
            if ( m->loss == LOSS_TIME && w->day >= m->lossDays ) {
                ends( 255 );
                return true;
            }
            if ( m->loss == LOSS_TOWN && lossThing != NO_EXTRA && lossHeld ) {
                const int n = townOf( lossThing );
                if ( n < 0 || friendly( town[n].owner ) )
                    return false;
                ends( 252, town[n].name );
                return true;
            }
            if ( m->loss == LOSS_HERO && lossHero != 255 && lossOwner == w->player ) {
                for ( int i = 0; i < w->heroes; ++i )
                    if ( w->list[i].id == lossHero )
                        return false;
                char s[32];
                const Extra * const e = lossThing == NO_EXTRA || m->thing[lossThing].extra == NO_EXTRA ? nullptr : &m->extra[m->thing[lossThing].extra];
                if ( e && e->name[0] )
                    snprintf( s, sizeof s, "%s", e->name );
                else
                    people.cell( 2 + lossHero, 0, s, sizeof s );
                ends( 254, s );
                return true;
            }
            return false;
        }

        /* ---- what the map has for this day ---- */
        void dayBrings()
        {
            for ( int e = 0; e < m->dates; ++e ) {
                const Dated & d = m->dated[e];
                if ( w->day < d.first || ( w->day != d.first && ( !d.every || ( w->day - d.first ) % d.every ) ) )
                    continue;
                int n = -1;
                for ( int i = 0; i < towns && d.town != NO_EXTRA && n < 0; ++i )
                    if ( m->thing[town[i].thing].extra == d.town )
                        n = i;
                if ( d.town != NO_EXTRA && n < 0 )
                    continue;
                const uint8_t whose = n < 0 ? w->player : town[n].owner;
                const bool mine = whose == w->player;
                if ( whose > 7 || !( d.players >> whose & 1 ) || !( human( whose ) ? d.human : d.computer ) || ( !mine && ( w != &person || playing( whose ) ) ) )
                    continue;
                if ( mine ) {
                    says( n < 0 ? -1 : int( town[n].thing ), 0 );
                    place.text = d.text;
                    place.bare = true;
                    for ( int r = 0; r < RESOURCES; ++r )
                        if ( d.goods[r] ) {
                            takeResource( r, d.goods[r] );
                            picture( ASK_RESOURCE, r, "%+d", d.goods[r] );
                        }
                }
                bool some = false;
                if ( n >= 0 ) {
                    Town & t = town[n];
                    const uint64_t more = readBuilt( d.bits, TOWNS[t.type] ) & ~t.has;
                    t.has |= more;
                    complete( t );
                    for ( int id = 0; id < BUILDINGS && mine && more; ++id )
                        if ( more & bit( id ) ) {
                            char s[48];
                            worldBuilding( t, id, s, sizeof s );
                            enlist( place.after, sizeof place.after, "%s", s );
                        }
                    some = more != 0;
                    for ( int l = 0; l < LEVELS; ++l )
                        if ( d.army[l] && t.has & bit( DWELLING + l ) ) {
                            t.pool[l] = static_cast<uint16_t>( std::min( t.pool[l] + d.army[l], 9999 ) );
                            if ( mine )
                                picture( ASK_ARMY, TOWNS[t.type].creature[l][t.has >> ( DWELLING_UP + l ) & 1] + 2, "%+d", d.army[l] );
                        }
                }
                if ( mine && !d.text && !place.ask.options && !some )
                    place.tells = false;
                else if ( mine && !d.text ) { /* the author did not say anything */
                    place.line = 0;
                    place.file = "";
                }
            }
            if ( plays )
                teach();
        }


        void stableBoy( const int i )
        {
            Hero & h = me();
            constexpr int CAVALIER = 10;
            bool riders = false;
            for ( const Force & f : h.army )
                riders |= f.who == CAVALIER;
            says( i, riders ? ( h.stables ? 139 : 138 ) : h.stables ? 136 : 137 );
            if ( riders ) {
                Force * champions = nullptr;
                for ( Force & f : h.army )
                    if ( f.who == CAVALIER || f.who == CAVALIER + 1 ) {
                        f.who = CAVALIER + 1;
                        if ( champions ) {
                            champions->many = static_cast<uint16_t>( std::min( champions->many + f.many, 65535 ) );
                            f = { NOBODY, 0 };
                        }
                        else
                            champions = &f;
                    }
            }
            if ( !h.stables ) {
                h.stables = true;
                farther( 400 );
            }
        }

        /* all of these; false: none of them */
        bool quiet( const int i )
        {
            Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            Hero & h = me();
            if ( blessing( i ) || forage( i ) || afloat( i ) )
                return true;
            switch ( k.id ) {
            case SHRINE_1:
            case SHRINE_1 + 1:
            case SHRINE_3:
                shrine( i );
                break;
            case WISE_MAN:
                wiseMan( i );
                break;
            case WELL:
                says( i, h.drank ? 78 : h.mana >= worldManaMost( h ) ? 79 : 77 );
                if ( place.line == 77 ) {
                    h.mana = worldManaMost( h );
                    h.drank = true;
                }
                break;
            case SPRING:
                says( i, t.amount & EMPTY ? 75 : h.mana >= 2 * worldManaMost( h ) ? 76 : 74 );
                if ( place.line == 74 ) {
                    h.mana = 2 * worldManaMost( h );
                    t.amount = EMPTY;
                }
                break;
            case STABLES:
                stableBoy( i );
                break;
            case SANCTUARY:
                says( i, 114 );
                break;
            case SIGN:
            case BOTTLE:
                says( i, 0 );
                if ( t.extra != NO_EXTRA && m->extra[t.extra].text )
                    place.text = m->extra[t.extra].text;
                else {
                    place.file = "randsign.txt";
                    place.line = static_cast<int>( mix( i, 0 ) % 24 );
                }
                if ( k.id == BOTTLE )
                    remove( i );
                break;
            case TOMB:
                says( i, 161, TOMB );
                yesNo();
                break;
            case MONOLITH_OUT:
                says( i, 70 );
                break;
            case DWELLING_1:
            case DWELLING_4: {
                Force guards[ARMY];
                if ( t.owner != w->player && guardsOf( i, guards ) ) {
                    place.thing = i;
                    fromGeneral( 422, DWELLING_4 );
                    snprintf( place.about[0], sizeof place.about[0], "%s", nameOf( t ) );
                    const Force * f = guards; /* the first may have fallen in a fight before */
                    while ( f->who >= CREATURES || !f->many )
                        ++f;
                    snprintf( place.about[1], sizeof place.about[1], "%u", f->many );
                    snprintf( place.about[2], sizeof place.about[2], "%s", creature[f->who].plural );
                    yesNo();
                }
                else
                    enterHome( i );
                break;
            }
            case CREATURE_BANK:
            case UTOPIA:
            case CRYPT:
            case PYRAMID:
            case SHIPWRECK:
            case DERELICT:
                visitBank( i );
                break;
            case GARRISON:
            case GARRISON_2:
                visitGarrison( i, me().x, me().y );
                break;
            case ABANDONED:
                visitMine( i );
                break;
            case KEYMASTER:
                says( i, key( k ) ? 20 : 19 );
                seat[w->player & 7].keys |= static_cast<uint8_t>( 1 << ( k.sub & 7 ) );
                makeGround();
                break;
            case BORDER_GUARD:
                says( i, key( k ) ? 17 : 18, key( k ) ? BORDER_GUARD : 0 );
                if ( key( k ) )
                    yesNo();
                break;
            case BORDER_GATE:
                says( i, 18 );
                break;
            case SEER:
            case QUEST_GUARD:
                visitSeer( i );
                break;
            case PANDORA:
                says( i, 14, PANDORA );
                yesNo();
                break;
            case OBELISK:
                visitObelisk( i );
                break;
            case DEN:
                openStall( STALL_THIEVES, i );
                break;
            case HERO:
            case ANY_HERO:
                if ( friendly( t.owner ) )
                    tell( "%s is on your side", rivalHero( i ).name );
                else
                    attack( i, me().x, me().y, false );
                break;
            case REFUGEES:
                if ( t.amount )
                    enterHome( i );
                else {
                    says( i, 44 );
                    snprintf( place.about[0], sizeof place.about[0], "%s", nameOf( t ) );
                }
                break;
            case TRADING_POST:
            case TRADING_POST_2:
                openStall( STALL_POST, i );
                break;
            case BLACK_MARKET:
                openStall( STALL_BLACK, i );
                break;
            case FREELANCERS:
                openStall( STALL_FREELANCE, i );
                break;
            case ALTAR:
                openStall( STALL_ALTAR, i );
                break;
            case UNIVERSITY:
                openStall( STALL_UNIVERSITY, i );
                break;
            case HILL_FORT:
                openStall( STALL_FORT, i );
                break;
            case INN:
                openStall( STALL_TAVERN, i );
                break;
            default:
                return false;
            }
            return true;
        }

        /* ---- wild creatures: they fight, join or flee; the way of it is VCMI's CGCreature's (GPL-2.0-or-later) ---- */
        enum Mood : uint8_t /* place.kind has them, after the classes of things */
        {
            FIGHTS = 250, /* it was only to be read */
            JOINS,
            SELLS,
            FLEES
        };
        double leads( const Hero & h )
        {
            return std::sqrt( ( 1 + 0.05 * h.value( 0 ) ) * ( 1 + 0.05 * h.value( 1 ) ) );
        }
        int feeOf( const int i )
        {
            return creature[m->kind[m->thing[i].kind].sub % CREATURES].cost[GOLD] * herd( m->thing[i] );
        }
        Mood moodOf( const int i, const bool joins = true )
        {
            const Thing & t = m->thing[i];
            const int who = m->kind[t.kind].sub % CREATURES, temper = t.temper & 7;
            const uint32_t luck = mix( i, 13 );
            const int anger = temper == 0 ? -4 : temper == 1 ? 1 + luck % 7 : temper == 2 ? 1 + luck % 10 : temper == 3 ? 4 + luck % 7 : 10;
            const double power = armyStrength( me().army ) * leads( me() ) / std::max( 1.0, double( creature[who].value ) * herd( t ) );
            const int fear = power >= 7 ? 11 : power >= 1 ? static_cast<int>( 2 * ( power - 1 ) ) : power >= 0.5 ? -1 : power >= 0.333 ? -2 : -3;
            int kin = 0, all = 0;
            for ( const Force & f : me().army )
                if ( f.who < CREATURES ) {
                    all += f.many;
                    kin += f.who == who || worldBetter( f.who ) == who || worldBetter( who ) == f.who ? f.many : 0;
                }
            const int likes = ( kin > 0 ) + ( 2 * kin > all ), tongue = me().can( DIPLOMACY );
            if ( fear + tongue + likes < anger )
                return FIGHTS;
            if ( joins && tongue + likes + 1 >= anger )
                return JOINS;
            if ( joins && 2 * tongue + likes + 1 >= anger )
                return SELLS;
            return fear + tongue + likes > anger && !( t.temper & STAYS_PUT ) ? FLEES : FIGHTS;
        }
        struct
        {
            uint8_t x, y;
            bool here;
        } faced; /* where they were met */
        void battleWith( const int i )
        {
            attack( i, faced.x, faced.y, faced.here );
            comeX = faced.x;
            comeY = faced.y;
        }
        void scatter( const int i )
        {
            says( i, 91, FLEES );
            snprintf( place.about[0], sizeof place.about[0], "%s", creature[m->kind[m->thing[i].kind].sub % CREATURES].plural );
            yesNo();
        }
        void encounter( const int i, const int x, const int y, const bool here )
        {
            const Thing & t = m->thing[i];
            const Creature & c = creature[m->kind[t.kind].sub % CREATURES];
            const uint32_t text = t.extra == NO_EXTRA ? 0 : m->extra[t.extra].text;
            const Mood mood = moodOf( i );
            faced = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), here };
            if ( text ) { /* what the map lets them say */
                says( i, 0, mood == FIGHTS ? FIGHTS : 0 );
                place.text = text;
            }
            if ( mood == JOINS ) {
                says( i, 86, JOINS );
                snprintf( place.about[0], sizeof place.about[0], "%s", c.plural );
                yesNo();
            }
            else if ( mood == SELLS ) {
                says( i, 90, SELLS );
                snprintf( place.about[0], sizeof place.about[0], "%d", herd( t ) );
                snprintf( place.about[1], sizeof place.about[1], "%s", c.plural );
                snprintf( place.about[2], sizeof place.about[2], "%d", feeOf( i ) );
                yesNo();
            }
            else if ( mood == FLEES )
                scatter( i );
            else if ( !text )
                battleWith( i );
        }
        void arrive( int x, int y );
        void goOn() /* they are not there any more: to the tile he came to */
        {
            if ( faced.here && !stalls ) /* the window with those who found no room comes first */
                arrive( faced.x, faced.y );
        }
        void loot( const int i ) /* what they had with them */
        {
            if ( const uint16_t x = m->thing[i].extra; x != NO_EXTRA ) {
                const Extra & e = m->extra[x];
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( e.goods[r] )
                        gain( r, e.goods[r] );
                if ( e.pack[0] )
                    find( e.pack[0], i );
            }
        }
        void refused( const int i )
        {
            if ( moodOf( i, false ) == FLEES )
                return scatter( i );
            says( i, 87, FIGHTS );
        }
        void moodAnswer( const int i, const uint8_t kind, const bool yes )
        {
            if ( kind == FIGHTS || ( kind == FLEES && yes ) )
                return battleWith( i );
            const int fee = kind == SELLS ? feeOf( i ) : 0;
            if ( kind != FLEES && ( !yes || w->have[GOLD] < fee ) ) {
                if ( yes ) {
                    place.thing = i;
                    fromGeneral( 30 );
                }
                return refused( i );
            }
            if ( kind != FLEES ) {
                w->have[GOLD] -= fee;
                loot( i );
                Force who[ARMY];
                noArmy( who );
                who[0] = { static_cast<uint16_t>( m->kind[m->thing[i].kind].sub % CREATURES ), static_cast<uint16_t>( herd( m->thing[i] ) ) };
                enroll( i, who );
            }
            remove( i );
            ++changes;
            goOn();
        }

        void visit( const int x, const int y )
        {
            met = heroAt( x, y, me().z, w->now );
            if ( met >= 0 )
                scholars( me(), w->list[met] );
            const int i = met < 0 ? thingAt( x, y, me().z ) : -1;
            if ( i < 0 )
                return;
            Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            ++changes; /* an owner may */
            if ( w == &person )
                placeVisited( k.id, k.sub );
            if ( monster( k.id ) ) {
                encounter( i, x, y, false );
                return;
            }
            switch ( k.id ) {
            case RESOURCE:
            case ARTIFACT:
            case SCROLL:
                if ( watched( i ) ) { /* does he want to fight for it */
                    const uint32_t text = m->extra[t.extra].text;
                    if ( !text && k.id != ARTIFACT ) { /* he is not asked */
                        attack( i, me().x, me().y, false );
                        break;
                    }
                    says( i, 421, ARTIFACT );
                    place.file = "genrltxt.txt";
                    place.text = text;
                    Force army[ARMY];
                    guardsOf( i, army );
                    int who = 0, many = 0;
                    for ( const Force & f : army )
                        if ( f.who != NOBODY )
                            who = f.who, many += f.many;
                    snprintf( place.about[0], sizeof place.about[0], "%s", howMany( many, true ) );
                    for ( int n = 1; n < 3; ++n )
                        snprintf( place.about[n], sizeof place.about[0], "%s", creature[who].plural );
                    yesNo();
                }
                else
                    collect( i, false );
                break;
            case CAMPFIRE: {
                const int n = 4 + random( 3 );
                found.count = 0;
                finds( GOLD, n * 100 );
                finds( random( GOLD ), n );
                remove( i );
                break;
            }
            case CHEST: {
                const int n = 1000 + 500 * random( 3 );
                says( i, 146, k.id );
                place.sum = n;
                option( ASK_RESOURCE, GOLD, "%d gold", n );
                option( ASK_SKILL, 4, "%d experience", worldLearnt( me(), n - 500 ) );
                break;
            }
            case FACTORY:
                factory( i );
                break;
            case CARTOGRAPHER:
                mapSeller( i );
                break;
            case OBSERVATORY:
            case PILLAR:
                says( i, k.id == PILLAR ? 99 : 98 );
                look( x, y, me().z, 20 );
                break;
            case COVER: /* it hides the place from the others; the computer players do not come here */
                says( i, 31 );
                if ( w == &person )
                    shroud( w->player, x, y, me().z );
                break;
            case EYE:
                says( i, 48 );
                break;
            case HUT:
                says( i, 61 );
                for ( int n = 0; n < m->things; ++n ) {
                    const Thing & o = m->thing[n];
                    int ex, ey;
                    if ( o.z != NOWHERE && m->kind[o.kind].id == EYE && m->kind[o.kind].sub == k.sub && entrance( o, ex, ey ) ) {
                        look( ex, ey, o.z, 10 );
                        if ( w == &person )
                            sceneShow( ex, ey, o.z );
                    }
                }
                break;
            case ARENA:
            case SCHOOL_OF_MAGIC:
            case SCHOOL_OF_WAR:
            case TREE:
            case LIBRARY:
            case WITCH:
            case TOWER_OF_DEFENSE:
            case CAMP:
            case STAR_AXIS:
            case GARDEN:
            case LEARNING_STONE:
                lesson( i );
                break;
            case TOWN: {
                const int n = townOf( i );
                if ( n < 0 )
                    break;
                if ( town[n].owner == w->player ) {
                    entered = n;
                    teach();
                    offerGrail( n );
                }
                else if ( guarded( town[n].guard ) || keeperOf( n ) >= 0 || keptKeeper( n ) )
                    attack( i, x, y, false );
                else
                    capture( n );
                break;
            }
            case MINE:
                visitMine( i );
                break;
            case PRISON:
                freePrisoner( i, x, y );
                break;
            case GATE:
            case MONOLITH:
            case MONOLITH_IN:
                through( i );
                break;
            default:
                if ( !quiet( i ) )
                    tell( "%s: nothing happens yet", nameOf( t ) );
            }
        }

        /* the hero came to a tile: those who watch it attack first, then he takes what is there */
        void arrive( const int x, const int y )
        {
            if ( const int i = me().boat ? -1 : boatAt( x, y, me().z ); i >= 0 ) {
                embark( i );
                return;
            }
            if ( ground[tileOf( x, y, me().z )] & GUARDED )
                for ( int d = 0; d < 8; ++d ) {
                    const int gx = x + DX[d], gy = y + DY[d];
                    const int i = gx < 0 || gy < 0 || gx >= m->size || gy >= m->size ? -1 : thingAt( gx, gy, me().z );
                    if ( i >= 0 && monster( m->kind[m->thing[i].kind].id ) && wet( gx, gy, me().z ) == wet( x, y, me().z ) ) {
                        encounter( i, x, y, true );
                        return;
                    }
                }
            if ( const int i = eventAt( x, y, me().z ); i >= 0 )
                happen( i );
            else if ( ground[tileOf( x, y, me().z )] & VISIT )
                visit( x, y );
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
                for ( int pass = 0; pass < 2; ++pass ) { /* none for the second time as long as there are others */
                    int n = 0;
                    const auto may = [&]( const int a ) {
                        const char c = artClass( a );
                        return !artSet( a ) && !( m->noArts[a / 8] >> a % 8 & 1 ) && !( artsOut[a / 8] >> a % 8 & 1 ) && ( hasSea || !artOnWater( a ) )
                               && ( id == ANY_ARTIFACT ? c && strchr( letters, c ) : c == letters[id - ANY_ARTIFACT - 1] );
                    };
                    for ( int a = 7; a < ARTS; ++a )
                        n += may( a );
                    if ( n )
                        for ( sub = 7, n = random( n ); !may( sub ) || n--; )
                            ++sub;
                    if ( n < 0 ) {
                        artsOut[sub / 8] |= static_cast<uint8_t>( 1 << sub % 8 );
                        return true;
                    }
                    for ( int a = 7; a < ARTS; ++a )
                        if ( id == ANY_ARTIFACT || artClass( a ) == letters[id - ANY_ARTIFACT - 1] )
                            artsOut[a / 8] &= static_cast<uint8_t>( ~( 1 << a % 8 ) );
                }
                sub = 7;
                return true;
            }
            return false;
        }
    }

    const World & world()
    {
        return person;
    }

    bool worldPlays()
    {
        return plays;
    }

    void worldDrop()
    {
        bigFree( ground );
        bigFree( lands );
        lands = nullptr;
        boats = 0;
        for ( uint8_t *& p : sights ) {
            bigFree( p );
            p = nullptr;
        }
        bigFree( reach );
        bigFree( cameBy );
        bigFree( heap );
        ground = nullptr;
        cameBy = seen = nullptr;
        reach = nullptr;
        heap = nullptr;
        names.drop();
        artifacts.drop();
        resources.drop();
        mines.drop();
        common.drop();
        special.drop();
        dwellings.drop();
        people.drop();
        ranks.drop();
        abilities.drop();
        grades.drop();
        homes.drop();
        rareHomes.drop();
        tents.drop();
        banks.drop();
        seers.drop();
        bigFree( creature );
        bigFree( spell );
        bigFree( cost );
        bigFree( town );
        creature = nullptr;
        spell = nullptr;
        cost = nullptr;
        town = nullptr;
        towns = 0;
        entered = met = -1;
        fights = arrived = rising = stalls = place.tells = false;
        beaten = beens = queued = posts = holes = 0;
        deaf = false;
        place.kind = 0;
        memset( seat, 0, sizeof seat );
        turning = waits = false;
        pastDrop();
        handed = leaves = duel = starting = vacant = false;
        boardOf = NO_PLAYER;
        persons = unheard = 0;
        memset( gift, 0, sizeof gift );
        memset( inns, 0, sizeof inns );
        w = &person;
        for ( Kept & k : kept )
            k.player = 255;
        memset( standsAs, 0xFF, sizeof standsAs );
        memset( grail, 0, sizeof grail );
        spare.thing = NO_EXTRA;
        plays = false;
        found.count = 0;
        cheated = 0;
        ended = wished = GOES_ON;
        m = nullptr;
        memset( &person, 0, sizeof person );
        memset( &other, 0, sizeof other );
        w->now = MOST_HEROES;
        me().x = me().y = me().z = me().town = NOWHERE;
        me().most = 1500;
        noArmy( me().army );
    }

    void worldDifficulty( const int level )
    {
        difficulty = std::max( 0, std::min( level, 4 ) );
    }

    void worldRivals( const bool play )
    {
        others = play;
    }

    namespace
    {
        int spareKind() /* -1: no memory */
        {
            int kind = 0;
            while ( kind < m->kinds && !( m->kind[kind].id == HERO && !m->kind[kind].def[0] ) )
                ++kind;
            if ( kind == m->kinds ) {
                Kind k = {};
                k.id = HERO;
                k.type = 3;
                k.visit[0] = 1;
                kind = m->addKind( k );
            }
            return kind;
        }
        /* those that heroes may stand as; more: they are not among the map's yet */
        void spareThings( const bool more )
        {
            const int kind = spareKind();
            if ( more ) {
                ofMap = m->things;
                m->things += SPARE_THINGS;
            }
            for ( int i = ofMap; i < ofMap + SPARE_THINGS; ++i )
                m->thing[i] = { 0, 0, NOWHERE, 255, static_cast<uint16_t>( std::max( kind, 0 ) ), 0, 0, NO_EXTRA, 0 };
        }
        /* the map's heroes of the others become those who can move */
        void keepRivals()
        {
            for ( int i = 0; i < ofMap; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( !hero( m->kind[t.kind].id ) || t.z == NOWHERE || t.owner > 7 || t.owner == w->player || !entrance( t, x, y ) )
                    continue;
                rivalMade( i );
                rival.x = static_cast<uint8_t>( x );
                rival.y = static_cast<uint8_t>( y );
                rival.z = t.z;
                rival.dir = 2;
                rival.boat = wet( x, y, t.z ) ? static_cast<uint8_t>( 1 + boatOf( rival.type / 2 ) ) : 0;
                keep( rival, static_cast<uint16_t>( i ), t.owner );
            }
        }
        void hush() /* nobody reads what was said to him */
        {
            queued = 0;
            place.tells = deaf = stalls = false;
            place.kind = 0;
            entered = met = -1;
            spare.thing = NO_EXTRA;
        }
        /* what the end of the game is for the one at the board */
        void sides()
        {
            rivals = 0;
            for ( int p = 0; p < 8; ++p )
                rivals |= static_cast<uint8_t>( ( began >> p & 1 && p != person.player && ( m->team[p] == 255 || m->team[p] != m->team[person.player] ) ) << p );
            lossHeld = m->loss == LOSS_TOWN && lossOwner < 8 && ( lossOwner == person.player || ( m->team[lossOwner] != 255 && m->team[lossOwner] == m->team[person.player] ) );
        }
        void dropPerson()
        {
            vacant = true;
        }
        void innTo( World & to, const Tavern & from )
        {
            memcpy( to.offer, from.offer, sizeof to.offer );
            memcpy( to.offered, from.offered, sizeof to.offered );
        }
        void innFrom( Tavern & to, const World & from )
        {
            memcpy( to.offer, from.offer, sizeof to.offer );
            memcpy( to.offered, from.offered, sizeof to.offered );
        }
        void nobody( World & of ) /* its last hero, and who is chosen */
        {
            Hero & none = of.list[MOST_HEROES];
            none.x = none.y = none.z = none.town = NOWHERE;
            none.most = 1500;
            noArmy( none.army );
            of.now = MOST_HEROES;
            for ( int i = of.heroes; i--; )
                if ( of.list[i].z != NOWHERE )
                    of.now = i;
        }
        void putAway() /* the person: he waits with the others, his heroes stand on the map */
        {
            const int p = person.player;
            for ( int i = 0; i < person.heroes; ++i )
                keep( person.list[i], standsAs[0][i], p );
            memset( standsAs[0], 0xFF, sizeof standsAs[0] );
            memcpy( seat[p].have, person.have, sizeof person.have );
            innFrom( inns[p], person );
            vacant = true;
        }
        /* another person comes to the board; his heroes are on the map as things still */
        void takeBoard( const int p )
        {
            const int day = vacant ? other.day : person.day;
            if ( !vacant ) {
                if ( turning && boardOf == NO_PLAYER )
                    boardOf = person.player;
                putAway();
            }
            memset( &person, 0, sizeof person );
            person.player = static_cast<uint8_t>( p );
            person.day = day;
            memcpy( person.have, seat[p].have, sizeof person.have );
            innTo( person, inns[p] );
            for ( Kept & k : kept )
                if ( k.player == p && person.heroes < MOST_HEROES ) {
                    unpack( person.list[person.heroes], k );
                    standsAs[0][person.heroes++] = k.thing;
                    k.player = 255;
                }
            nobody( person );
            vacant = false;
            if ( w == &person ) {
                seen = sights[p];
                field.good = false;
                countHomes();
            }
            judged.day = -1;
            sides();
        }
        void offMap() /* the person's heroes are themselves, not things */
        {
            for ( int i = 0; i < person.heroes; ++i )
                if ( const uint16_t t = standsAs[0][i]; t != NO_EXTRA )
                    m->thing[t].z = NOWHERE;
        }
        void boardBack() /* a battle is over in which another person came to the board */
        {
            if ( duel ) {
                duel = false;
                putAway();
                memcpy( &person, &other, sizeof person );
                memcpy( standsAs[0], standsAs[1], sizeof standsAs[0] );
                memset( standsAs[1], 0xFF, sizeof standsAs[1] );
                vacant = false;
                w = &person;
                seen = sights[person.player];
                field.good = false;
                countHomes();
                judged.day = -1;
                sides();
                for ( int z = 0; z < m->levels; ++z )
                    for ( int y = 0; y < m->size; ++y )
                        sceneSeen( y, 0, m->size - 1, z );
                makeGround();
            }
            else if ( boardOf != NO_PLAYER ) {
                const int p = boardOf;
                boardOf = NO_PLAYER;
                takeBoard( p );
                boardOf = NO_PLAYER;
            }
        }
        /* at whose gate a new hero of his comes when the game begins: a town, -1: he has none to come */
        int gateOf( const int p, const bool some )
        {
            const Seat & s = m->seat[p];
            const auto free = [&]( const Town & t ) { return figureAt( t.x, t.y, t.z ) < 0 && heroAt( t.x, t.y, t.z, -1 ) < 0; };
            for ( int i = 0; i < towns && s.mainTown && s.newHero; ++i )
                if ( const Town & t = town[i]; t.owner == p && t.x == s.at[0] && t.y == s.at[1] && t.z == s.at[2] )
                    return free( t ) ? i : -1;
            for ( int i = 0; i < towns && !some; ++i )
                if ( town[i].owner == p && free( town[i] ) )
                    return i;
            return -1;
        }
        void comes( const int p, const int n ) /* he, there, to the one played for */
        {
            static Hero h H3_COLD;
            memset( &h, 0, sizeof h );
            h.x = town[n].x;
            h.y = town[n].y;
            h.z = town[n].z;
            h.type = static_cast<uint8_t>( town[n].type * 2 + random( 2 ) );
            h.dir = 4;
            whoComes( h, nullptr, -1, p );
            makeHero( h, nullptr, true );
            addHero( h );
        }
        /* what one gets at the start; the numbers are VCMI's. To the one played for */
        void bonus()
        {
            const int p = w->player;
            const uint32_t luck = mix( 60000 + p, 1 ), sum = mix( 60000 + p, 2 );
            int what = setup.bonus[p];
            if ( what == BONUS_ANY || what >= BONUSES )
                what = BONUS_ART + luck % 3;
            if ( what == BONUS_ART && !w->heroes )
                what = BONUS_GOLD;
            const uint8_t type = m->seat[p].mainTown || w->heroes == 0 ? static_cast<uint8_t>( ownType() ) : static_cast<uint8_t>( w->list[0].type / 2 );
            const int rare = worldRare( type );
            came.bonus[p] = static_cast<uint8_t>( what );
            if ( came.town[p] == ANYONE ) /* he has none on the map */
                came.town[p] = type;
            if ( what == BONUS_GOLD )
                w->have[GOLD] += 500 + static_cast<int>( sum % 6 ) * 100;
            else if ( what == BONUS_ART ) {
                int id = 0, sub = 0;
                const uint32_t was = seed;
                seed = sum;
                if ( choose( ANY_ARTIFACT + 1, id, sub ) )
                    artGive( w->list[0], static_cast<uint16_t>( sub ) );
                seed = was;
            }
            else if ( rare == RESOURCES ) {
                w->have[WOOD] += 5 + static_cast<int>( sum % 6 );
                w->have[ORE] += 5 + static_cast<int>( sum / 6 % 6 );
            }
            else
                w->have[rare] += 3 + static_cast<int>( sum % 4 );
        }
        /* the turn of a computer player: all that the rules do is for him now */
        void sitDown( const int p )
        {
            memset( &other, 0, sizeof other );
            w = &other;
            w->player = static_cast<uint8_t>( p );
            w->day = person.day;
            memcpy( w->have, seat[p].have, sizeof w->have );
            memset( standsAs[1], 0xFF, sizeof standsAs[1] );
            for ( Kept & k : kept )
                if ( k.player == p && w->heroes < MOST_HEROES ) {
                    unpack( w->list[w->heroes], k );
                    standsAs[1][w->heroes++] = k.thing;
                    if ( k.thing != NO_EXTRA )
                        m->thing[k.thing].z = NOWHERE;
                    k.player = 255;
                }
            nobody( other );
            if ( human( p ) )
                innTo( other, inns[p] );
            seen = sights[p];
            field.good = false;
            countHomes();
        }
        void standUp()
        {
            const int p = w->player;
            hush();
            for ( int i = 0; i < w->heroes; ++i )
                keep( w->list[i], standsAs[1][i], p );
            memcpy( seat[p].have, w->have, sizeof w->have );
            if ( human( p ) )
                innFrom( inns[p], other );
            memset( standsAs[1], 0xFF, sizeof standsAs[1] );
            w = &person;
            seen = sights[w->player];
            field.good = false;
            countHomes();
        }
        const int START[5][RESOURCES] = { /* a person's */
            { 30, 15, 30, 15, 15, 15, 30000 }, { 20, 10, 20, 10, 10, 10, 20000 }, { 15, 7, 15, 7, 7, 7, 15000 }, { 10, 4, 10, 4, 4, 4, 10000 }, {} };
        void takeSeats() /* the others begin to play */
        {
            static const int start[5][3] = { { 5, 2, 5000 }, { 10, 4, 7500 }, { 15, 7, 10000 }, { 15, 7, 10000 }, { 15, 7, 10000 } }; /* wood and ore, the rare ones, gold */
            const int bits = ( m->size * m->size * m->levels + 7 ) / 8;
            for ( int p = 0; p < 8 && others; ++p ) {
                if ( p == person.player || !( m->players >> p & 1 ) || outs >> p & 1 )
                    continue;
                if ( !( sights[p] = static_cast<uint8_t *>( bigAlloc( bits ) ) ) )
                    continue; /* no memory: he only stands there */
                memset( sights[p], 0, bits );
                for ( int r = 0; r < RESOURCES; ++r )
                    seat[p].have[r] = human( p ) ? START[difficulty][r] : start[difficulty][r == GOLD ? 2 : r == WOOD || r == ORE ? 0 : 1];
                sitDown( p );
                if ( const int n = gateOf( p, w->heroes > 0 ); n >= 0 && w->heroes < WANDERING )
                    comes( p, n );
                if ( planned && !marching )
                    bonus();
                lookAround();
                if ( human( p ) ) {
                    for ( int i = 0; i < w->heroes; ++i )
                        if ( lossThing != NO_EXTRA && standsAs[1][i] == lossThing )
                            lossHero = w->list[i].id;
                    newWeek();
                    unheard |= static_cast<uint8_t>( 1 << p );
                }
                else
                    dayBrings();
                standUp();
            }
            makeGround();
        }
    }

    bool worldStart( Map & map, const Lod & lod, const uint32_t from )
    {
        worldDrop();
        m = &map;
        seed = from;
        tavernSeed = from ^ 0x5bd1e995;
        spellSeed = from ^ 0x1b873593;
        herdSeed = from ^ 0x2545f491;
        riseSeed = from ^ 0x9e3779b9;
        placeSeed = ( from ^ 0x6c078965 ) | 1;
        names.load( lod, "objnames.txt" );
        artifacts.load( lod, "artraits.txt" );
        resources.load( lod, "restypes.txt" );
        mines.load( lod, "minename.txt" );
        common.load( lod, "bldgneut.txt" );
        special.load( lod, "bldgspec.txt" );
        dwellings.load( lod, "dwelling.txt" );
        people.load( lod, "hotraits.txt" );
        ranks.load( lod, "hctraits.txt" );
        abilities.load( lod, "sstraits.txt" );
        grades.load( lod, "skilllev.txt" );
        homes.load( lod, "crgen1.txt" );
        rareHomes.load( lod, "crgen4.txt" );
        tents.load( lod, "tentcolr.txt" );
        banks.load( lod, "crbanks.txt" );
        seers.load( lod, "seerhut.txt" );
        constexpr int DARKNESS = 62;
        worldLine( lod, &DARKNESS, 1, unknown, sizeof unknown );
        constexpr int ENOUGH = 2, SORCERESS = 736;
        worldLine( lod, &ENOUGH, 1, enough, sizeof enough );
        worldLine( lod, &SORCERESS, 1, sorceress, sizeof sorceress );

        artRead( artifacts.p, artifacts.n );
        memset( artsOut, 0, sizeof artsOut );
        hasSea = false;
        for ( int i = 0; i < map.size * map.size; ++i )
            hasSea |= map.tile[i].terrain == 8;

        starting = true;
        cameNone();
        for ( int p = 0; p < 8; ++p ) { /* all his random towns are of one kind */
            const Seat & s = map.seat[p];
            const uint16_t may = s.towns ? s.towns : 255;
            int n = s.anyTown ? static_cast<int>( mix( 61000 + p, 1 ) % static_cast<uint32_t>( __builtin_popcount( may ) ) ) : 0, kind = 0;
            while ( !( may >> kind & 1 ) || n-- )
                ++kind;
            typeOf[p] = planned && s.anyTown && setup.town[p] < TOWN_TYPES ? setup.town[p] : static_cast<uint8_t>( kind );
            if ( s.anyTown )
                came.town[p] = typeOf[p];
        }

        Templates all = {};
        all.list.load( lod, "objects.txt" );
        for ( int n = 0; n < 2 * map.things; ++n ) { /* the dwellings after the towns they may be like */
            const int i = n % map.things;
            Thing & t = map.thing[i];
            if ( const uint8_t is = map.kind[t.kind].id; ( is >= ANY_DWELLING && is <= DWELLING_OF_TOWN ) != ( n >= map.things ) )
                continue;
            const uint8_t priority = map.kind[t.kind].priority;
            int id = 0, sub = 0;
            Kind k;
            if ( !choose( map.kind[t.kind].id, id, sub ) && !chooseHome( t, id, sub ) )
                continue;
            if ( id == TOWN && t.owner < 8 )
                sub = typeOf[t.owner];
            if ( id == DWELLING_1 )
                t.amount = 0;
            int known = -1;
            for ( int l = map.kinds - 1; l >= 0 && known < 0; --l )
                if ( map.kind[l].id == id && map.kind[l].sub == sub )
                    known = l;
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
        findTargets();
        marchPlaces();
        lossOwner = lossThing == NO_EXTRA ? uint8_t( NO_PLAYER ) : map.thing[lossThing].owner;
        for ( int i = 0; i < map.things; ++i )
            map.thing[i].phase = static_cast<uint16_t>( i * 7 );

        const int area = map.size * map.size;
        ground = static_cast<uint16_t *>( bigAlloc( area * map.levels * sizeof( uint16_t ) ) );
        lands = static_cast<uint8_t *>( bigAlloc( area * map.levels ) );
        const int bits = ( area * map.levels + 7 ) / 8;
        seen = static_cast<uint8_t *>( bigAlloc( bits ) );
        reach = static_cast<uint32_t *>( bigAlloc( area * sizeof( uint32_t ) ) );
        cameBy = static_cast<uint8_t *>( bigAlloc( area ) );
        heap = static_cast<uint64_t *>( bigAlloc( HEAP * sizeof( uint64_t ) ) );
        if ( !ground || !lands || !seen || !reach || !cameBy || !heap || !readCreatures( lod ) || !readSpells( lod ) || !readCosts( lod ) || !makeTowns( lod ) ) {
            lastError = "no memory for the game";
            worldDrop();
            return false;
        }

        memset( ground, 0, area * map.levels * sizeof( uint16_t ) );
        memset( lands, 0, area * map.levels );
        for ( int i = 0; i < map.things; ++i )
            if ( Thing & t = map.thing[i]; map.kind[t.kind].id == VESSEL ) {
                int x, y;
                if ( entrance( t, x, y ) && x < map.size && y < map.size )
                    boatMake( x, y, t.z, std::min<int>( map.kind[t.kind].sub, 2 ), 2 );
                t.z = NOWHERE;
            }
        memset( seen, 0, bits );
        lossHero = 255;

        /* the first person, or the first player one may have: the heroes of the map, or one at the gate of a town */
        static Hero h H3_COLD;
        uint8_t may = map.humans;
        for ( int p = 0; p < 8 && planned; ++p )
            may = static_cast<uint8_t>( ( p ? may : 0 ) | ( setup.who[p] != 0 ) << p );
        for ( int n = -1; n < 8 && !plays; ++n )
            if ( const int p = n < 0 ? int( starts ) : n; p < 8 && may >> p & 1 ) {
                w->player = static_cast<uint8_t>( p );
                for ( int i = 0; i < map.things && w->heroes < WANDERING; ++i ) {
                    Thing & t = map.thing[i];
                    const Kind & k = map.kind[t.kind];
                    int x, y;
                    if ( t.owner != p || !hero( k.id ) || !entrance( t, x, y ) )
                        continue;
                    memset( &h, 0, sizeof h );
                    h.x = static_cast<uint8_t>( x );
                    h.y = static_cast<uint8_t>( y );
                    h.z = t.z;
                    h.type = static_cast<uint8_t>( k.id == HERO && k.sub < 18 ? k.sub : typeOf[p] * 2 + random( 2 ) );
                    h.dir = 2;
                    if ( wet( x, y, t.z ) )
                        h.boat = static_cast<uint8_t>( 1 + boatOf( h.type / 2 ) );
                    t.z = NOWHERE; /* it is the player's own now, not the map's */
                    const Extra * const e = t.extra == NO_EXTRA ? nullptr : &map.extra[t.extra];
                    if ( const Veteran * const v = comesAt( i ) )
                        marchHero( h, *v );
                    else {
                        whoComes( h, e, i, p );
                        makeHero( h, e, true );
                    }
                    if ( i == lossThing )
                        lossHero = h.id;
                    addHero( h );
                }
                if ( const int g = gateOf( p, w->heroes > 0 ); g >= 0 && w->heroes < WANDERING )
                    comes( p, g );
                plays = w->heroes > 0;
            }
        persons = planned ? may : static_cast<uint8_t>( 1 << w->player );
        dayFirst = static_cast<uint8_t>( persons ? __builtin_ctz( persons ) : 0 );
        herds( false );
        placesStart();
        std::swap( seed, riseSeed );
        for ( int i = 0; i < map.things; ++i ) {
            Thing & t = map.thing[i];
            const uint8_t id = map.kind[t.kind].id;
            if ( id == TREE )
                t.amount = static_cast<uint16_t>( random( 3 ) );
            else if ( id == WITCH ) { /* what she teaches; 0: nothing */
                const uint32_t may = ( t.extra == NO_EXTRA ? 0 : map.extra[t.extra].teaches ) & ~map.noAble & ( ( 1u << ABILITIES ) - 1 );
                int n = may ? random( __builtin_popcount( may ) ) : 0, what = 0;
                while ( may && ( !( may >> what & 1 ) || n-- ) )
                    ++what;
                t.amount = static_cast<uint16_t>( may ? what + 1 : 0 );
            }
        }
        std::swap( seed, riseSeed );
        if ( plays ) {
            w->now = 0;
            newWeek();
            for ( int i = 0; i < towns; ++i )
                if ( town[i].owner < 8 && town[i].owner != w->player && !others && !guarded( town[i].guard ) )
                    rivalGuard( town[i] );
        }
        outs = 0;
        memcpy( w->have, START[difficulty], sizeof w->have );
        if ( plays && marching ) {
            marchGift();
            marchLeft();
        }
        else if ( plays && planned )
            bonus();
        sights[w->player & 7] = seen;
        if ( plays )
            lookAround();
        makeGround();
        bury();
        teach();
        if ( plays )
            dayBrings();
        bool towned[8], manned[8];
        townOrHero( towned, manned );
        began = 0;
        for ( int p = 0; p < 8; ++p )
            began |= static_cast<uint8_t>( ( map.players >> p & 1 && ( towned[p] || manned[p] ) ) << p );
        outs = static_cast<uint8_t>( ~began );
        memset( bare, 0, sizeof bare );
        sides();
        judged.day = -1;
        spareThings( true );
        if ( plays ) {
            keepRivals();
            takeSeats();
        }
        starting = false;
        return plays;
    }

    void worldClick( const int x, const int y, const int level )
    {
        if ( !plays || turning || x < 0 || y < 0 || x >= m->size || y >= m->size )
            return;
        if ( me().walking ) {
            worldStop();
            return;
        }
        if ( !worldSeen( x, y, level ) )
            return;
        const int i = thingAt( x, y, level ), body = i < 0 ? bodyAt( x, y, level ) : -1;
        if ( body >= 0 && m->kind[m->thing[body].kind].id == TOWN ) { /* its walls: one's own is looked into, to another one goes */
            const int n = townOf( body );
            if ( n >= 0 && town[n].owner == w->player )
                entered = n;
            else if ( n >= 0 )
                worldClick( town[n].x, town[n].y, level );
            return;
        }
        if ( !someone() || me().z != level )
            return;
        if ( x == me().x && y == me().y && i >= 0 && m->kind[m->thing[i].kind].id == TOWN ) {
            entered = townOf( i );
            return;
        }
        me().sleeps = false;
        if ( me().steps > me().at && me().path[me().steps - 1].x == x && me().path[me().steps - 1].y == y ) {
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
        if ( turning )
            return AIM_NOTHING;
        if ( plays && !worldSeen( x, y, z ) )
            return AIM_NOTHING;
        if ( plays && !someone() ) { /* only towns can be looked into */
            const int i = x < 0 || y < 0 || x >= m->size || y >= m->size ? -1 : bodyAt( x, y, z ), n = i < 0 ? -1 : townOf( i );
            return n >= 0 && town[n].owner == w->player ? AIM_TOWN : AIM_NOTHING;
        }
        if ( !plays || me().walking || z != me().z || x < 0 || y < 0 || x >= m->size || y >= m->size )
            return AIM_NOTHING;
        fieldBegin();
        if ( last.changes != changes || last.x != x || last.y != y ) { /* as worldClick() */
            last = { changes, x, y, -1, AIM_NOTHING }; /* target -1: no way to look for */
            int i = thingAt( x, y, z ), tx = x, ty = y;
            const int body = i < 0 ? bodyAt( x, y, z ) : -1;
            if ( body >= 0 && m->kind[m->thing[body].kind].id == TOWN && townOf( body ) >= 0 ) {
                const Town & t = town[townOf( body )];
                if ( t.owner == w->player )
                    return last.look = AIM_TOWN;
                i = body;
                tx = t.x;
                ty = t.y;
            }
            const uint8_t id = i < 0 ? 0 : m->kind[m->thing[i].kind].id;
            const int n = i < 0 ? -1 : townOf( i );
            if ( tx == me().x && ty == me().y )
                return last.look = n >= 0 ? AIM_TOWN : AIM_HERO;
            const uint16_t g = ground[tileOf( tx, ty, z )];
            if ( !goal( tileOf( tx, ty, z ) ) )
                return AIM_NOTHING;
            const bool meets = heroAt( tx, ty, z, w->now ) >= 0;
            bool fight = ( i >= 0 && ( monster( id ) || ( hero( id ) && !friendly( m->thing[i].owner ) ) ) ) || g & GUARDED;
            if ( n >= 0 && town[n].owner != w->player )
                fight |= guarded( town[n].guard );
            else if ( i >= 0 && barracks( id ) && m->thing[i].owner != w->player )
                fight |= watched( i );
            last.look = meets ? AIM_MEET : fight ? AIM_ATTACK : me().boat && !( g & WET ) ? AIM_LAND : g & MOORED ? AIM_SAIL : g & WET ? ( g & VISIT ? AIM_FLOATING : AIM_SAIL ) : g & VISIT ? AIM_VISIT : AIM_MOVE;
            last.target = ty * m->size + tx;
        }
        if ( last.target < 0 )
            return last.look;
        uint32_t cost;
        int dir;
        if ( !landing( last.target, cost, dir, 200 ) )
            return AIM_LATER;
        if ( cost == FAR )
            return AIM_NOTHING;
        turn = turnOf( cost );
        return last.look;
    }

    void worldGo()
    {
        if ( plays && someone() && !me().walking && me().at < me().steps && me().path[me().at].dir == UNFOUND )
            sameWay();
        if ( plays && someone() && !me().walking && me().at < me().steps ) {
            me().walking = true;
            me().done = 0;
        }
    }

    void worldStop()
    {
        if ( me().walking && me().at < me().steps ) { /* at the end of this step */
            scenePath();
            const Hero & h = me();
            int to = h.at + 1;
            while ( to < h.steps && hovers( tileOf( h.path[to - 1].x, h.path[to - 1].y, h.z ) ) )
                ++to; /* he comes down first */
            me().steps = to;
        }
    }

    namespace
    {
        /* see yards.inc */
        void grow( Town & t, int level, int day );
        void yardsWeek( Town & t, int day );
        void proclaim( int day );
        void newcomers( int day );
        void summon( Town & t, int day );
        int merchants();

        void dawn() /* a new day of the one played for */
        {
            for ( int i = 0; i < w->heroes; ++i ) {
                Hero & h = w->list[i];
                h.drank = false;
                h.fly = h.wade = h.doors = h.disguise = h.visions = 0;
                h.stables &= w->day % 7 != 0;
                h.most = h.points = dayPoints( h );
                h.mana = std::max( h.mana, h.gives( ALL_MANA ) ? worldManaMost( h ) : std::min( h.mana + 1 + h.more( MYSTICISM, h.can( MYSTICISM ) ) + h.gives( MANA ), worldManaMost( h ) ) );
            }
            for ( int i = 0; i < towns; ++i ) /* a night in a town with a guild */
                for ( const int who : { worldVisitor( town[i] ), worldKeeper( town[i] ) } )
                    if ( who >= 0 && town[i].owner == w->player && worldGuild( town[i] ) )
                        w->list[who].mana = std::max( w->list[who].mana, worldManaMost( w->list[who] ) );
            int sum[RESOURCES];
            worldIncome( sum );
            if ( w->day % 7 == 0 ) { /* the crystal dragons leave some of themselves behind */
                bool any = false;
                const auto look = [&]( const Force * f ) {
                    for ( int i = 0; i < ARMY; ++i )
                        any |= f[i].who == CRYSTAL_DRAGON && f[i].many;
                };
                for ( int i = 0; i < w->heroes; ++i )
                    look( w->list[i].army );
                for ( int i = 0; i < towns; ++i )
                    if ( town[i].owner == w->player )
                        look( town[i].guard );
                sum[CRYSTAL] += any ? 3 : 0;
            }
            for ( int r = 0; r < RESOURCES; ++r )
                w->have[r] += sum[r];
            countHomes();
            for ( int i = 0; i < towns; ++i ) {
                Town & t = town[i];
                if ( t.owner != w->player )
                    continue;
                t.built = false;
                for ( int l = 0; l < LEVELS && w->day % 7 == 0; ++l )
                    grow( t, l, w->day );
                if ( w->day % 7 == 0 )
                    yardsWeek( t, w->day );
            }
            lookAround();
            if ( !human( w->player ) )
                dayBrings(); /* a person gets it when he sees it: morning() */
        }
        void newDay()
        {
            ++person.day;
            const bool week = person.day % 7 == 0;
            if ( week ) {
                newWeek();
                herds( true );
                placesWeek();
            }
            for ( int i = 0; i < towns; ++i ) { /* those nobody plays for */
                Town & t = town[i];
                if ( t.owner == person.player || ( t.owner < 8 && playing( t.owner ) ) )
                    continue;
                t.built = false;
                for ( int l = 0; l < LEVELS && week; ++l )
                    grow( t, l, person.day );
                if ( week )
                    t.owner < 8 ? rivalGuard( t ) : neutralGuard( t, 1 + person.day / 7 );
            }
            newcomers( person.day );
            for ( int i = 0; i < towns; ++i ) /* the cover of darkness; then each sees again what is around his own */
                if ( const Town & t = town[i]; t.type == 4 && t.owner < 8 && t.has >> SPECIAL_1 & 1 )
                    shroud( t.owner, t.x, t.y, t.z );
            for ( int p = 0; p < 8; ++p )
                if ( playing( p ) ) {
                    sitDown( p );
                    if ( week && human( p ) )
                        newWeek();
                    dawn();
                    standUp();
                    alive();
                }
            dawn();
            bool towned[8], manned[8];
            townOrHero( towned, manned );
            for ( int p = 0; p < 8; ++p )
                bare[p] = static_cast<uint8_t>( towned[p] ? 0 : std::min( bare[p] + 1, WEEK_WITHOUT ) );
            unheard |= persons;
        }
        void gifts() /* of the other persons */
        {
            for ( int p = 0; p < 8; ++p ) {
                int ( &g )[RESOURCES] = gift[person.player & 7][p];
                if ( std::none_of( g, g + RESOURCES, []( const int n ) { return n; } ) )
                    continue;
                place.thing = -1;
                fromGeneral( 359 );
                place.bare = true;
                snprintf( place.about[0], sizeof place.about[0], "%s", worldPersonName( p )[0] ? worldPersonName( p ) : worldColour( p ) );
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( g[r] )
                        picture( ASK_RESOURCE, r, "%+d", g[r] );
                memset( g, 0, sizeof g );
            }
        }
        void morning() /* the one at the board hears of the new day */
        {
            const bool week = person.day && person.day % 7 == 0;
            dayBrings();
            gifts();
            if ( !person.day )
                return;
            if ( week )
                proclaim( person.day );
            if ( const int days = WEEK_WITHOUT - bare[w->player]; days > 0 && days < WEEK_WITHOUT && w->heroes ) {
                says( -1, days > 1 ? 128 : 129 );
                place.file = "arraytxt.txt";
                place.bare = true;
                colourName( w->player, place.about[0], sizeof place.about[0] );
                snprintf( place.about[1], sizeof place.about[1], "%d", days );
            }
            daySound( person.day );
            tell( "%s: %d, %s: %d, %s: %d", phrase( 63 ), w->day / 28 + 1, phrase( 64 ), w->day / 7 % 4 + 1, phrase( 65 ), w->day % 7 + 1 );
            sameWay();
        }
    }

    void worldEndTurn()
    {
        if ( !plays || turning || me().walking || fights )
            return;
        leaves = false;
        for ( int p = 0; p < 8; ++p )
            if ( playing( p ) )
                return othersBegin();
        newDay();
        makeGround();
        worldMorning();
    }

    bool worldTurning()
    {
        return turning;
    }

    int worldWanderers( int * to ) /* the person's */
    {
        World * const now = w;
        w = &person;
        const int n = wanderers( to );
        w = now;
        return n;
    }

    void worldSelect( const int i )
    {
        if ( !plays || me().walking || i == w->now || i < 0 || i > MOST_HEROES || ( i < MOST_HEROES && ( i >= w->heroes || w->list[i].z == NOWHERE ) ) )
            return;
        scenePath(); /* the other one keeps his way, it is not seen */
        w->now = i;
        makeGround();
        sameWay();
    }

    int worldNext()
    {
        int list[WANDERING], at = -1;
        const int n = wanderers( list );
        for ( int i = 0; i < n; ++i )
            if ( list[i] == w->now )
                at = i;
        for ( int i = 1; i <= n; ++i ) {
            const Hero & h = w->list[list[( at + i ) % n]];
            if ( !h.sleeps && h.points >= 100 )
                return list[( at + i ) % n];
        }
        return -1;
    }

    int worldMet()
    {
        if ( turning )
            return -1;
        const int i = met;
        met = -1;
        return i;
    }

    void tricksStep();
    void worldStep( const uint32_t ms )
    {
        if ( plays && !turning )
            tricksStep();
        person.messageMs = person.messageMs > ms ? person.messageMs - ms : 0;
        if ( worldReplaying() )
            pastStep( ms );
        else if ( turning )
            othersStep( ms );
        else if ( plays )
            walk( ms, prefs.heroMs() );
    }
    static void walk( const uint32_t ms, const uint32_t tile )
    {
        if ( !me().walking )
            return;
        Hero & h = me();
        static uint32_t part;
        if ( !h.done ) { /* a step begins: is there movement for it */
            const Step & s = me().path[me().at];
            ways();
            const bool flies = way.air[0] >= 0;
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
            if ( h.boat && !( ground[to] & WET ) )
                leaveBoat();
            if ( ground[to] & BESIDE && ( !flies || h.at + 1 == h.steps ) ) {
                h.walking = false;
                const int x = s.x, y = s.y;
                clearPath();
                const int i = heroAt( x, y, h.z, w->now ) < 0 ? thingAt( x, y, h.z ) : -1;
                if ( i < 0 || monster( m->kind[m->thing[i].kind].id ) ) /* himself or a friend: no others step in */
                    visit( x, y );
                else
                    arrive( x, y );
                return;
            }
        }
        part += ms;
        h.done = static_cast<uint16_t>( std::min<uint32_t>( 32, std::max<uint32_t>( 1, part * 32 / tile ) ) );
        if ( h.done < 32 )
            return;
        pastTrod( h );
        const Step s = me().path[me().at++];
        sceneTile( s.x, s.y );
        h.x = s.x;
        h.y = s.y;
        h.done = 0;
        lookHero( h );
        if ( me().at < me().steps ) {
            const Step & next = me().path[me().at];
            const uint16_t there = ground[tileOf( next.x, next.y, h.z )];
            if ( way.air[0] >= 0 || ( ( !( ground[tileOf( h.x, h.y, h.z )] & GUARDED ) || there & WILD ) && eventAt( h.x, h.y, h.z ) < 0 ) )
                return; /* the next step takes over */
            /* somebody he did not see when he set out watches this tile */
        }
        h.walking = false;
        clearPath();
        arrive( h.x, h.y );
    }

    int worldExperience( const int level )
    {
        static const int first[15] = { 0, 1000, 2000, 3200, 4600, 6200, 8000, 10000, 12200, 14700, 17500, 20600, 24320, 28784, 34140 };
        if ( level <= 15 )
            return first[std::max( level, 1 ) - 1];
        static int all[MOST_LEVELS + 1] H3_COLD;
        if ( !all[15] ) {
            memcpy( all + 1, first, sizeof first );
            for ( int i = 16; i <= MOST_LEVELS; ++i ) /* a fifth more each time */
                all[i] = all[i - 1] + static_cast<int>( ( all[i - 1] - all[i - 2] ) * 6ll / 5 );
        }
        return all[std::min( level, MOST_LEVELS )];
    }

    int worldLearnt( const Hero & h, const int experience )
    {
        return experience + experience * h.more( LEARNING, 5 * h.can( LEARNING ) ) / 100;
    }

    int worldManaMost( const Hero & h )
    {
        static const uint8_t percent[4] = { 0, 25, 50, 100 };
        return h.value( 3 ) * ( 100 + h.more( INTELLIGENCE, percent[h.can( INTELLIGENCE )] ) ) / 10;
    }

    static const Rise * nextRise()
    {
        for ( int i = 0; i < w->heroes && !rising && plays; ++i ) {
            Hero & h = w->list[i];
            if ( h.level >= levelLimit() || h.experience < worldExperience( h.level + 1 ) )
                continue;
            grow( h, rise );
            rise.hero = i;
            h.skill[rise.primary] = static_cast<uint8_t>( std::min( h.skill[rise.primary] + 1, 99 ) );
            rising = true;
        }
        return rising ? &rise : nullptr;
    }
    const Rise * worldRise()
    {
        return turning ? nullptr : nextRise();
    }

    void worldRose( const int choice )
    {
        if ( !rising )
            return;
        rising = false;
        if ( choice >= 0 && choice < rise.choices )
            learn( w->list[rise.hero], rise.choice[choice] );
        if ( rise.hero == w->now )
            sameWay();
        teach();
        ++changes;
    }

    bool worldAbility( const int what, const int level, char * name, const uint32_t size, char * about, const uint32_t aboutSize )
    {
        char grade[16] = "", s[32];
        if ( level )
            grades.cell( level - 1, 0, grade, sizeof grade );
        abilities.cell( 2 + what, 0, s, sizeof s );
        snprintf( name, size, level ? "%s %s" : "%s%s", grade, s );
        if ( about ) {
            abilities.cell( 2 + what, std::max( level, 1 ), about, aboutSize );
            const char * from = strchr( about, '}' );
            from = about[0] == '{' && from ? from + 1 : about;
            while ( *from == ' ' )
                ++from;
            memmove( about, from, strlen( from ) + 1 );
        }
        return true;
    }

    int worldArtsOf( const Hero & h )
    {
        int n = h.packed;
        for ( const uint16_t art : h.worn )
            n += artNumber( art ) != 0;
        return n;
    }
    bool worldMayDismiss() /* not the last thing he has */
    {
        bool more = w->heroes > 1;
        for ( int k = 0; k < towns; ++k )
            more |= town[k].owner == w->player;
        return more;
    }
    bool worldDismiss( const int i )
    {
        if ( i < 0 || i >= w->heroes || me().walking || rising || !worldMayDismiss() )
            return false;
        tell( "%s is dismissed", w->list[i].name );
        const int now = w->now;
        dismiss( i );
        if ( i != now ) { /* the chosen one stays chosen */
            w->now = now < MOST_HEROES ? now - ( now > i ) : now;
            makeGround();
            sameWay();
        }
        return true;
    }

    bool worldAsks( const Lod & lod, Ask & to )
    {
        if ( turning || ( !queued && !place.tells ) )
            return false;
        static Said first H3_COLD;
        deaf = queued > 0;
        if ( deaf ) {
            first = queue[0];
            memmove( queue, queue + 1, --queued * sizeof queue[0] );
        }
        else
            place.tells = false;
        const Said & place = deaf ? first : h3::place;
        to = place.ask;
        const uint8_t of = place.thing >= 0 ? m->kind[m->thing[place.thing].kind].id : 0;
        to.news = !place.kind && place.thing >= 0 && ( !place.text || of == SIGN || of == BOTTLE ) && !place.days && !to.plain && ( !to.options || to.all );
        char word[32] = "";
        static char s[sizeof to.text] H3_COLD, full[sizeof to.text] H3_COLD;
        if ( place.text )
            snprintf( s, sizeof s, "%s", m->text + place.text );
        else if ( place.file && !place.file[0] )
            s[0] = 0;
        else {
            Text list = {};
            list.load( lod, place.art ? "artevent.txt" : place.file ? place.file : "advevent.txt" );
            list.cell( place.art ? place.art : place.line, place.column, s, sizeof s, true );
            if ( place.word )
                list.cell( place.word, 0, word, sizeof word );
            list.drop();
        }
        size_t k = 0;
        int hole = 0;
        for ( const char * p = s; !place.text && *p && k + 1 < sizeof full; ++p )
            if ( p[0] == '%' && ( p[1] == 's' || p[1] == 'd' || ( p[1] == '+' && p[2] == 'd' ) ) ) {
                p += p[1] == '+';
                for ( const char * q = !hole && place.word ? word : hole < 5 ? place.about[hole] : ""; *q && k + 1 < sizeof full; )
                    full[k++] = *q++;
                ++hole;
                ++p;
            }
            else
                full[k++] = *p;
        full[k] = 0;
        if ( !place.text )
            memcpy( s, full, k + 1 );
        snprintf( to.text, sizeof to.text, "%s", s ); /* its {title}, if it has one, is in it */
        if ( place.after[0] )
            snprintf( to.text + strlen( to.text ), sizeof to.text - strlen( to.text ), "%s", place.after );
        if ( place.then ) {
            Text list = {};
            list.load( lod, "advevent.txt" );
            const size_t n = strlen( to.text );
            list.cell( place.then, 0, to.text + n, sizeof to.text - static_cast<uint32_t>( n ), true );
            list.drop();
        }
        if ( place.days ) {
            char left[80];
            seers.cell( 47, 1, left, sizeof left );
            if ( char * const at = strstr( left, "%d" ) ) {
                const size_t n = strlen( to.text );
                snprintf( to.text + n, sizeof to.text - n, "\n%.*s%d%s", static_cast<int>( at - left ), left, place.days, at + 2 );
            }
        }
        if ( place.more )
            snprintf( to.text + strlen( to.text ), sizeof to.text - strlen( to.text ), "\n%s", place.more );
        return true;
    }

    bool worldFound( Ask & to )
    {
        if ( turning || !found.count )
            return false;
        memset( &to, 0, sizeof to );
        char name[24];
        resources.cell( found.what[0], 0, name, sizeof name );
        said( to.text, sizeof to.text, "advevent.txt", found.count > 1 ? 23 : 113, 0, { name } );
        for ( int i = 0; i < found.count; ++i ) {
            char many[16];
            snprintf( many, sizeof many, "%d", found.many[i] );
            askShow( to, ASK_RESOURCE, found.what[i], many );
        }
        to.news = true;
        found.count = 0;
        return true;
    }

    void worldAnswer( const int n )
    {
        if ( deaf ) { /* it was only to be read */
            deaf = false;
            return;
        }
        if ( !plays || !someone() )
            return;
        Hero & h = me();
        const int i = place.thing;
        const auto add = [&]( const int what, const int many ) { h.skill[what] = static_cast<uint8_t>( std::min( h.skill[what] + many, 99 ) ); };
        const uint8_t kind = place.kind;
        place.kind = 0;
        if ( kind >= FIGHTS )
            return moodAnswer( i, kind, !n );
        switch ( kind ) {
        case CHEST:
            if ( n )
                wiser( h, worldLearnt( h, place.sum - 500 ) );
            else
                gain( GOLD, place.sum );
            remove( i );
            ++changes;
            return;
        case ARTIFACT:
            if ( !n )
                attack( i, h.x, h.y, false );
            return;
        case CARTOGRAPHER:
            if ( n || w->have[GOLD] < 1000 )
                return;
            w->have[GOLD] -= 1000;
            for ( int z = 0, sub = m->kind[m->thing[i].kind].sub; z < m->levels; ++z )
                if ( sub != ( z ? 1 : 2 ) )
                    lookAll( z, [sub]( const int terrain ) { return sub ? terrain < 8 : terrain == 8; } );
            learnt( i, true );
            return;
        case DWELLING_1:
            if ( !n )
                joinHome( i );
            return;
        case EVENT: /* they were not to be asked */
            attack( i, h.x, h.y, false );
            return;
        case PANDORA:
            if ( n )
                return;
            if ( watched( i ) )
                says( i, 16, EVENT );
            else
                openBox( i, false );
            return;
        case BORDER_GUARD:
            if ( !n )
                remove( i );
            return;
        case SEER:
            if ( n < std::max( place.ask.options - 1, 1 ) )
                reward( i );
            return;
        case BURIED:
            if ( !n )
                enshrine( i );
            return;
        case CREATURE_BANK:
        case DWELLING_4: /* its guards */
            if ( !n )
                attack( i, h.x, h.y, false );
            return;
        case TOMB:
            if ( !n )
                rob( i );
            return;
        case FACTORY:
            if ( n < place.ask.options - 1 )
                worldBuyMachine( w->now, place.sum >> 8 * n & 255 );
            return;
        case ARENA:
            add( n ? 1 : 0, 2 );
            break;
        case SCHOOL_OF_MAGIC:
        case SCHOOL_OF_WAR:
            if ( n > 1 || w->have[GOLD] < 1000 )
                return;
            w->have[GOLD] -= 1000;
            add( ( kind == SCHOOL_OF_MAGIC ? 2 : 0 ) + n, 1 );
            break;
        case TREE: {
            const int price = m->thing[i].amount % 3;
            if ( n )
                return;
            if ( price )
                w->have[price == 1 ? GOLD : GEMS] -= price == 1 ? 2000 : 10;
            wiser( h, worldExperience( std::min( h.level + 1, MOST_LEVELS ) ) - worldExperience( h.level ) );
            break;
        }
        default:
            return;
        }
        learnt( i );
    }

    const Battle * worldBattle()
    {
        const bool now = fights && ( !turning || battle.mine );
        if ( now ) {
            fights = false;
            waits = turning;
        }
        return now ? &battle : nullptr;
    }

    namespace
    {
        void rested( Hero & h ) /* a battle ends what helped in it */
        {
            h.blessed = 0;
            h.cheer = h.fortune = 0;
        }
        /* he waits there, alone but for one creature, or with his army if it was paid for */
        void toTavern( const int owner, const Hero & h, const Force * army = nullptr )
        {
            World * const of = owner == person.player ? &person : human( owner ) && owner == w->player ? w : nullptr;
            Kept * room = nullptr;
            for ( Kept & k : kept )
                if ( k.player == 255 )
                    room = &k;
            if ( !of && ( !room || !playing( owner ) ) )
                return;
            const int slot = of ? beaten++ % OFFERS : 0;
            static Hero waits H3_COLD;
            Hero & to = of ? of->offer[slot] : waits;
            to = h;
            to.steps = to.at = 0;
            to.walking = false;
            to.boat = 0;
            to.town = NOWHERE;
            rested( to );
            if ( army )
                memcpy( to.army, army, sizeof to.army );
            else
                noArmy( to.army );
            if ( !guarded( to.army ) )
                to.army[0] = { TOWNS[to.type / 2 % TOWN_TYPES].creature[0][0], 1 };
            if ( of )
                of->offered[slot] = true;
            else { /* till the new week, or till his player calls him: heroIn() */
                to.z = NOWHERE;
                pack( *room, to, NO_PLAYER );
                room->thing = NO_EXTRA;
                room->player = static_cast<uint8_t>( 8 + owner );
            }
        }
        int purse( const int player )
        {
            return player == w->player ? w->have[GOLD] : player == person.player ? person.have[GOLD] : static_cast<int>( seat[player & 7].have[GOLD] );
        }
        void purseAdd( const int player, const int gold )
        {
            if ( player == w->player )
                w->have[GOLD] += gold;
            else if ( player == person.player )
                person.have[GOLD] += gold;
            else
                seat[player & 7].have[GOLD] += gold;
        }
        void pay( const int from, const int to, const int gold )
        {
            const int sum = std::min<int>( gold, purse( from ) );
            purseAdd( from, -sum );
            purseAdd( to, sum );
        }
        /* the chosen hero attacked; left, right: what stays of the two armies. foe: how it was for the other side */
        void fought( const Outcome how, const Force * left, const Force * right, const int experience, const int theirs, const Outcome foe )
        {
            const int i = battle.thing, n = townOf( i ), now = w->now, keeper = n < 0 ? -1 : keeperOf( n );
            const uint8_t id = m->kind[m->thing[i].kind].id;
            Hero & h = me();
            const bool fled = foe == BATTLE_FLED || foe == BATTLE_SOLD;
            if ( how == BATTLE_WON ) {
                memcpy( h.army, left, sizeof h.army );
                if ( !guarded( h.army ) ) /* all who won were risen for the battle only */
                    h.army[0] = { TOWNS[h.type / 2 % TOWN_TYPES].creature[0][0], 1 };
                wiser( h, experience + ( battle.hero ? worldLearnt( h, 500 ) : 0 ) );
                tell( "%s is victorious", h.name );
                rested( h );
                if ( n >= 0 ) {
                    if ( keeper >= 0 ) {
                        if ( fled )
                            toTavern( person.player, person.list[keeper] );
                        personLoses( keeper );
                    }
                    noArmy( town[n].guard );
                    capture( n );
                }
                else if ( fled && hero( id ) ) {
                    static Hero he H3_COLD;
                    he = rivalHero( i );
                    const int owner = m->thing[i].owner;
                    if ( foe == BATTLE_SOLD )
                        pay( owner, w->player, worldRansom( he, right ) );
                    rivalGone( i );
                    toTavern( owner, he, foe == BATTLE_SOLD ? right : nullptr );
                }
                else if ( !monster( id ) && beatGuards( i ) )
                    ;
                else if ( home( id ) )
                    enterHome( i );
                else if ( !monster( id ) )
                    collect( i, true );
                else {
                    loot( i );
                    remove( i );
                }
                ++changes;
                if ( arrived )
                    arrive( comeX, comeY );
                return;
            }
            if ( hero( id ) || keeper >= 0 ) {
                Hero & d = keeper >= 0 ? person.list[keeper] : rivalHero( i );
                memcpy( d.army, right, sizeof d.army );
                wiser( d, theirs + worldLearnt( d, 500 ) );
                rested( d );
                for ( int a = 0; how == BATTLE_LOST && a < PACK_PLACE + h.packed; ++a )
                    if ( const uint16_t art = a < WORN || a >= PACK_PLACE ? artAt( h, a ) : 0; artNumber( art ) )
                        artGive( d, art );
                if ( keeper < 0 )
                    rivalKeep( i );
            }
            else if ( n >= 0 )
                memcpy( town[n].guard, right, sizeof town[n].guard );
            else if ( monster( id ) ) {
                int many = 0;
                for ( int k = 0; k < ARMY; ++k )
                    many += right[k].who == NOBODY ? 0 : right[k].many;
                if ( !many ) /* a spell was the end of all of them */
                    remove( i );
                m->thing[i].amount = static_cast<uint16_t>( std::max( 1, std::min( many, 4000 ) ) | ( m->thing[i].amount & SAME_AMOUNT ) );
            }
            else if ( Post * const p = postMake( i ) )
                memcpy( p->army, right, sizeof p->army );
            if ( how == BATTLE_FLED || how == BATTLE_SOLD ) {
                if ( how == BATTLE_SOLD )
                    pay( w->player, m->thing[i].owner, worldRansom( h, left ) );
                toTavern( w->player, h, how == BATTLE_SOLD ? left : nullptr );
                said( w->message, sizeof w->message, how == BATTLE_SOLD ? 307 : 308, { h.name } );
                w->messageMs = 5000;
            }
            else
                tell( "%s is defeated", h.name );
            dismiss( now );
        }
        int bounty( const Force * before, const Force * after ) /* the experience for those who fell */
        {
            int sum = 0;
            for ( int i = 0; i < ARMY; ++i )
                if ( before[i].who < CREATURES )
                    sum += std::max( 0, before[i].many - ( after[i].who == before[i].who ? after[i].many : 0 ) ) * creature[before[i].who].hp;
            return sum;
        }
        /* what mana the two of them have now, and the winner learnt these spells of the other one */
        void spent( const int left, const int right, const bool lefts = true, const uint8_t * learnt = nullptr, const int spells = 0 )
        {
            const auto learn = [&]( Hero & h ) {
                for ( int i = 0; i < spells; ++i )
                    h.spells[learnt[i] / 8] |= static_cast<uint8_t>( 1 << learnt[i] % 8 );
            };
            /* what the Skyship lent stays there */
            const bool lent = battle.home && town[battle.home - 1].type == 2 && town[battle.home - 1].has >> GRAIL & 1;
            const auto kept = [lent]( const Hero & h, const int now ) { return lent ? std::min( h.mana, now ) : now; };
            me().mana = left;
            if ( lefts )
                learn( me() );
            const int n = townOf( battle.thing ), keeper = n < 0 ? -1 : keeperOf( n );
            if ( keeper >= 0 ) {
                person.list[keeper].mana = kept( person.list[keeper], right );
                if ( !lefts )
                    learn( person.list[keeper] );
            }
            else if ( battle.hero && n < 0 ) {
                rivalHero( battle.thing ).mana = kept( rivalHero( battle.thing ), right );
                if ( !lefts )
                    learn( rivalHero( battle.thing ) );
                rivalKeep( battle.thing );
            }
        }
        Hero * mineInBattle() /* the person's; nullptr: a town without one */
        {
            return battle.mine ? const_cast<Hero *>( battle.hero ) : &me();
        }
    }

    int worldRansom( const Hero & h, const Force * army )
    {
        static const uint8_t less[4] = { 0, 20, 40, 60 };
        int64_t sum = 0;
        for ( int i = 0; i < ARMY; ++i )
            if ( army[i].who < CREATURES )
                sum += int64_t( creature[army[i].who].cost[GOLD] ) * army[i].many;
        return static_cast<int>( sum * std::max( 0, 100 - less[h.can( DIPLOMACY )] - h.gives( SURRENDERING ) ) / 100 );
    }

    void worldFought( const Outcome how, const Force * mine, const Force * theirs, const int experience, const Outcome theirHow )
    {
        waits = false;
        const bool goesOn = duel && arrived && ( battle.mine ? how != BATTLE_WON : how == BATTLE_WON );
        arrived &= !duel;
        if ( !battle.mine )
            fought( how, mine, theirs, experience, 0, theirHow );
        else if ( how == BATTLE_WON )
            fought( theirHow, theirs, mine, 0, experience, BATTLE_WON );
        else
            fought( BATTLE_WON, theirs, mine, worldLearnt( me(), bounty( battle.army[1], mine ) ), 0, how );
        if ( !fights )
            boardBack();
        if ( goesOn )
            arrive( comeX, comeY );
    }
    int worldGold( const int player )
    {
        return purse( player );
    }
    void worldSide( const int side )
    {
        if ( battle.both )
            battle.mine = static_cast<uint8_t>( side );
    }

    /* ---- artifacts ---- */

    /* ---- the sea ---- */
    void worldLands( const Lod & sprites )
    {
        if ( plays )
            readLands( sprites );
    }
    int worldBoats( const WorldBoat *& list )
    {
        list = boat;
        return boats;
    }
    DockState worldDockState( const int n, const int thing )
    {
        int x, y;
        const DockState is = dockPlace( n, thing, x, y );
        return is == DOCK_CAN && ( w->have[GOLD] < BOAT_GOLD || w->have[WOOD] < BOAT_WOOD ) ? DOCK_POOR : is == DOCK_CAN && boats == BOATS ? DOCK_TAKEN : is;
    }
    int worldDockBoat( const int n )
    {
        return n < 0 ? 1 : boatOf( town[n].type );
    }
    bool worldDockBuild( const int n, const int thing )
    {
        int x, y;
        if ( worldDockState( n, thing ) != DOCK_CAN || dockPlace( n, thing, x, y ) != DOCK_CAN )
            return false;
        w->have[GOLD] -= BOAT_GOLD;
        w->have[WOOD] -= BOAT_WOOD;
        boatMake( x, y, n < 0 ? m->thing[thing].z : town[n].z, worldDockBoat( n ), 2 );
        makeGround();
        ++changes;
        return true;
    }

    /* ---- the spells for the map ---- */
    namespace
    {
        constexpr int REACH_X = 9, REACH_Y = 8; /* tiles of what is on the screen */

        bool lasts( const int id ) /* % of the times, by how well it is known */
        {
            return random( 100 ) < spell[id].effect[worldMastery( me(), id )];
        }
        void paid( const int id )
        {
            if ( w == &person )
                spellSound( id );
            Hero & h = me();
            h.mana = std::max( 0, h.mana - spell[id].cost[worldMastery( h, id )] );
            ++changes;
            field.good = false;
        }
        int tires( const int id )
        {
            return worldMastery( me(), id ) == 3 ? 200 : 300;
        }
        void moves( const int x, const int y, const int z )
        {
            Hero & h = me();
            clearPath();
            h.x = static_cast<uint8_t>( x );
            h.y = static_cast<uint8_t>( y );
            h.z = static_cast<uint8_t>( z );
            field.good = false;
            makeGround();
            lookHero( h );
        }

        bool summonBoat()
        {
            const Hero & h = me();
            int at = -1;
            for ( int d = 0; d < 8 && at < 0; ++d ) {
                const int x = h.x + DX[d], y = h.y + DY[d];
                if ( x >= 0 && y >= 0 && x < m->size && y < m->size && wet( x, y, h.z ) && !( ground[tileOf( x, y, h.z )] & ( BLOCKED | VISIT ) ) )
                    at = d;
            }
            if ( h.boat || at < 0 ) {
                spoken( h.boat ? 334 : 335 );
                return false;
            }
            const bool works = lasts( SUMMON_BOAT );
            int best = -1, bestD = 1 << 30;
            for ( int i = 0; i < boats; ++i ) {
                const int d = ( boat[i].x - h.x ) * ( boat[i].x - h.x ) + ( boat[i].y - h.y ) * ( boat[i].y - h.y ) + ( boat[i].z != h.z ) * 100000;
                if ( d < bestD ) {
                    bestD = d;
                    best = i;
                }
            }
            if ( best < 0 && ( worldMastery( h, SUMMON_BOAT ) < 2 || boats == BOATS ) ) {
                spoken( 336 );
                return false;
            }
            paid( SUMMON_BOAT );
            if ( !works ) {
                spoken( 337 );
                return true;
            }
            if ( best < 0 )
                boatMake( 0, 0, 0, 0, 2 ), best = boats - 1;
            boat[best].x = static_cast<uint8_t>( h.x + DX[at] );
            boat[best].y = static_cast<uint8_t>( h.y + DY[at] );
            boat[best].z = h.z;
            makeGround();
            sameWay();
            castSaid( SUMMON_BOAT );
            return true;
        }
    }

    int worldPortals( int * to, const int most )
    {
        const Hero & h = me();
        int n = 0;
        const auto far = [&]( const int i ) { return ( town[i].x - h.x ) * ( town[i].x - h.x ) + ( town[i].y - h.y ) * ( town[i].y - h.y ); };
        for ( int i = 0; i < towns && n < most; ++i ) {
            if ( !friendly( town[i].owner ) )
                continue;
            int at = n++;
            for ( ; at && far( to[at - 1] ) > far( i ); --at )
                to[at] = to[at - 1];
            to[at] = i;
        }
        return n;
    }
    void worldPortal( const int n )
    {
        if ( !plays || !someone() || n < 0 || n >= towns || !friendly( town[n].owner ) )
            return;
        if ( worldVisitor( town[n] ) >= 0 || figureAt( town[n].x, town[n].y, town[n].z ) >= 0 ) { /* a friend's hero, too */
            spoken( 124 );
            return;
        }
        Hero & h = me();
        h.points = std::max( 0, h.points - tires( TOWN_PORTAL ) );
        paid( TOWN_PORTAL );
        moves( town[n].x, town[n].y, town[n].z );
        h.dir = 4;
        if ( town[n].owner == w->player ) {
            entered = n;
            teach();
            offerGrail( n );
        }
    }

    CastState worldCast( const int id )
    {
        if ( !plays || !someone() || me().walking || fights || id < 0 || id > TOWN_PORTAL || !worldKnows( me(), id ) )
            return CAST_NOT;
        Hero & h = me();
        if ( spell[id].level > 1 && ( lands[tileOf( h.x, h.y, h.z )] & 127 ) == FIELD_CURSED ) {
            spoken( 538 );
            return CAST_NOT;
        }
        const int grade = worldMastery( h, id ), price = spell[id].cost[grade];
        if ( h.mana < price ) {
            spoken( 207 );
            snprintf( place.about[0], sizeof place.about[0], "%d", price );
            snprintf( place.about[1], sizeof place.about[1], "%d", h.mana );
            return CAST_NOT;
        }
        const auto no = [&]( const int line ) {
            spoken( line );
            return CAST_NOT;
        };
        const uint8_t more = grade == 3 ? 1 : grade == 2 ? 2 : 3;
        switch ( id ) {
        case SUMMON_BOAT:
            return summonBoat() ? CAST_DONE : CAST_NOT;
        case SCUTTLE_BOAT:
            return CAST_AIM;
        case VISIONS:
            h.visions = static_cast<uint8_t>( 1 + grade );
            castSaid( id );
            break;
        case VIEW_EARTH:
        case VIEW_AIR:
            paid( id );
            return CAST_VIEW;
        case DISGUISE:
            h.disguise = static_cast<uint8_t>( 1 + grade );
            castSaid( id );
            break;
        case FLY:
            if ( h.boat )
                return no( 193 );
            h.fly = more;
            castSaid( id );
            break;
        case WATER_WALK:
            if ( h.boat )
                return no( 136 );
            h.wade = more;
            castSaid( id );
            break;
        case DIMENSION_DOOR:
            return h.points <= 0 ? no( 126 ) : h.doors >= ( grade == 3 ? 4 : grade == 2 ? 3 : 2 ) ? no( 339 ) : CAST_AIM;
        case TOWN_PORTAL: {
            if ( h.boat )
                return no( 136 );
            if ( h.points < tires( id ) )
                return no( 126 );
            int one;
            if ( !worldPortals( &one, 1 ) )
                return no( 125 );
            if ( grade > 1 )
                return CAST_TOWN;
            int all[64];
            worldPortals( all, 64 );
            const Town & t = town[all[0]];
            if ( worldVisitor( t ) >= 0 || figureAt( t.x, t.y, t.z ) >= 0 )
                return no( 124 );
            worldPortal( all[0] );
            return CAST_DONE;
        }
        default:
            return CAST_NOT;
        }
        paid( id );
        sameWay();
        return CAST_DONE;
    }

    bool worldCastMay( const int id, const int x, const int y )
    {
        if ( !plays || !someone() || x < 0 || y < 0 || x >= m->size || y >= m->size || std::abs( x - me().x ) > REACH_X || std::abs( y - me().y ) > REACH_Y )
            return false;
        return id == SCUTTLE_BOAT ? boatAt( x, y, me().z ) >= 0 && worldSeen( x, y, me().z ) : x != me().x || y != me().y;
    }

    void worldCastAt( const int id, const int x, const int y )
    {
        if ( !worldCastMay( id, x, y ) || me().mana < spell[id].cost[worldMastery( me(), id )] )
            return;
        Hero & h = me();
        if ( id == SCUTTLE_BOAT ) {
            const bool works = lasts( id );
            paid( id );
            if ( !works ) {
                spoken( 338 );
                return;
            }
            boatGone( boatAt( x, y, h.z ) );
            makeGround();
            sameWay();
            castSaid( SCUTTLE_BOAT );
            return;
        }
        if ( id != DIMENSION_DOOR )
            return;
        const bool works = stays( x, y, h.z );
        h.points = std::max( 0, h.points - tires( id ) );
        ++h.doors;
        paid( id );
        if ( works )
            moves( x, y, h.z );
        else
            spoken( 71 );
    }

    int worldMarks( const int z, const int id, Mark * const to, const int most )
    {
        const int grade = id < 0 ? 0 : worldMastery( me(), id );
        enum : uint8_t { M_TOWN, M_HERO, M_ART, M_TELEPORT, M_GATE, M_MINE, M_RES = 12, M_NONE = 255 };
        int n = 0;
        const auto add = [&]( const int x, const int y, const uint8_t what, const int owner ) {
            if ( n < most )
                to[n++] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), what, static_cast<uint8_t>( owner < 8 ? owner : 8 ) };
        };
        for ( int i = 0; i < m->things; ++i ) {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            int x, y;
            if ( t.z != z || !entrance( t, x, y ) || x >= m->size || y >= m->size )
                continue;
            const auto kindOf = [&]() -> int {
                if ( hero( k.id ) )
                    return M_HERO;
                if ( abandoned( k ) )
                    return M_MINE + ( std::max<int>( t.amount, 1 ) - 1 ) % RESOURCES;
                switch ( k.id ) {
                case TOWN:
                    return M_TOWN;
                case ARTIFACT:
                case SCROLL:
                    return M_ART;
                case MONOLITH:
                case MONOLITH_IN:
                case MONOLITH_OUT:
                case WHIRLPOOL:
                    return M_TELEPORT;
                case GATE:
                    return M_GATE;
                case MINE:
                    return M_MINE + k.sub;
                case RESOURCE:
                    return M_RES + std::min<int>( k.sub, GOLD );
                default:
                    return M_NONE;
                }
            };
            const uint8_t what = static_cast<uint8_t>( kindOf() );
            if ( what == M_NONE )
                continue;
            const bool shown = id == VIEW_AIR ? what == M_ART || ( what == M_HERO && grade > 1 ) || ( what == M_TOWN && grade > 2 )
                               : id == VIEW_EARTH && ( what >= M_RES || ( what >= M_MINE && grade > 1 ) );
            if ( shown || !dark( tileOf( x, y, z ) ) )
                add( x, y, what, t.owner );
        }
        for ( int i = 0; i < w->heroes; ++i )
            if ( w->list[i].z == z )
                add( w->list[i].x, w->list[i].y, M_HERO, w->player );
        return n;
    }

    /* ---- the end of the game ---- */
    bool worldJudge()
    {
        if ( !plays || turning || ended || fights || rising || stalls || queued || place.tells || place.kind || me().walking )
            return false;
        const bool looked = judged.changes != changes || judged.day != w->day;
        judged = { changes, w->day };
        if ( looked ) {
            bool towned[8], manned[8];
            townOrHero( towned, manned );
            for ( int p = 0; p < 8; ++p )
                if ( p != w->player && !( outs >> p & 1 ) && !towned[p] && ( !manned[p] || bare[p] >= WEEK_WITHOUT ) )
                    eliminated( p );
            if ( !towned[w->player] && ( !manned[w->player] || bare[w->player] >= WEEK_WITHOUT ) ) {
                char s[12];
                colourName( w->player, s, sizeof s );
                ends( 8, s );
                if ( !several() )
                    ended = LOST;
                else if ( !leaves ) { /* the other persons go on */
                    while ( w->heroes )
                        dismiss( 0 );
                    outs |= static_cast<uint8_t>( 1 << w->player );
                    unclaim( w->player );
                    leaves = true;
                }
            }
        }
        if ( leaves )
            return queued || place.tells;
        if ( !ended && wonSpecially( looked ) )
            ended = WON;
        if ( !ended && rivals && !( rivals & ~outs ) && ( m->win == 255 || m->alsoUsual || m->win == WIN_HERO ) ) {
            ends( 660 );
            ended = WON;
        }
        if ( !ended && wished == WON ) {
            ends( 660 );
            ended = WON;
        }
        if ( !ended && ( wished == LOST || lostSpecially() ) )
            ended = LOST;
        if ( ended == LOST )
            ends( 96 );
        return queued || place.tells;
    }

    Ending worldEnding()
    {
        return queued || place.tells ? GOES_ON : ended;
    }

    /* as VCMI counts it */
    Result worldResult()
    {
        static const uint8_t part[5] = { 8, 10, 13, 16, 20 };
        int held = 0;
        bool grails = wears( THE_GRAIL );
        for ( int i = 0; i < towns; ++i )
            if ( town[i].owner == w->player ) {
                ++held;
                grails |= ( town[i].has & bit( GRAIL ) ) != 0;
            }
        Result r;
        r.days = w->day + 1;
        r.base = std::max( 0, 200 - ( r.days + 10 ) / ( held + 5 ) + ( rivals & ~outs ? 0 : 25 ) + ( grails ? 25 : 0 ) );
        r.points = r.base * part[difficulty] / 10;
        r.difficulty = difficulty;
        snprintf( r.rank, sizeof r.rank, "%s", creature[scoreCreature( r.points )].name );
        return r;
    }

    void worldArt( const uint16_t art, char * name, const uint32_t size, char * about, const uint32_t aboutSize )
    {
        const int number = artNumber( art ), id = art - ART_SCROLL;
        const bool scroll = art >= ART_SCROLL && id < SPELLS;
        char s[64];
        artifacts.cell( number + 2, 0, s, sizeof s );
        if ( scroll )
            snprintf( name, size, "Scroll: %s", spell[id].name );
        else
            snprintf( name, size, "%s", s );
        if ( !about )
            return;
        static char all[700] H3_COLD;
        artifacts.cell( number + 2, 22, all, sizeof all );
        const char * from = strchr( all, '}' ); /* its name is in front */
        from = from ? from + 1 : all;
        while ( *from == ' ' )
            ++from;
        const char * const hole = strchr( from, '[' ), * const end = hole ? strchr( hole, ']' ) : nullptr; /* a translation has its own words inside */
        if ( end && scroll )
            snprintf( about, aboutSize, "%.*s%s%s", static_cast<int>( hole - from ), from, spell[id].name, end + 1 );
        else
            snprintf( about, aboutSize, "%s", from );
    }

    static bool moved( const bool did )
    {
        if ( did ) {
            ++changes;
            field.good = false;
        }
        return did;
    }
    bool worldArtMove( const int a, const int from, const int b, const int to )
    {
        return a >= 0 && b >= 0 && a < w->heroes && b < w->heroes && moved( artMove( w->list[a], from, w->list[b], to ) );
    }
    int worldArtWhole( const int hero, const int at )
    {
        return hero >= 0 && hero < w->heroes ? artWhole( w->list[hero], at ) : 0;
    }
    bool worldArtJoin( const int hero, const int whole )
    {
        return hero >= 0 && hero < w->heroes && moved( artJoin( w->list[hero], whole ) );
    }
    bool worldArtSplit( const int hero, const int at )
    {
        return hero >= 0 && hero < w->heroes && moved( artSplit( w->list[hero], at ) );
    }

    int worldSmith( const Town & t, const int id )
    {
        static const uint8_t what[TOWN_TYPES] = { BALLISTA, TENT, CART, CART, TENT, BALLISTA, CART, TENT, BALLISTA };
        return id == BLACKSMITH ? what[t.type] : id == SPECIAL_3 && t.type == 6 ? static_cast<int>( BALLISTA ) : 0; /* the Stronghold's yard */
    }

    bool worldBuyMachine( const int i, const int who )
    {
        if ( i < 0 || i >= w->heroes || who < BALLISTA || who >= FIGHTING )
            return false;
        const int price = creature[who].cost[GOLD], bit = machineBit( who );
        if ( w->list[i].machines & bit || w->have[GOLD] < price )
            return false;
        w->have[GOLD] -= price;
        w->list[i].machines |= static_cast<uint8_t>( bit );
        ++changes;
        return true;
    }

    void worldMachines( const int left )
    {
        if ( Hero * const h = mineInBattle() )
            h->machines = static_cast<uint8_t>( left );
    }

    void worldLookAround()
    {
        if ( plays )
            lookAround();
    }

    bool worldClosed( const int x, const int y, const int z )
    {
        return ground && ( ground[tileOf( x, y, z )] & ( BLOCKED | VISIT ) ) == BLOCKED;
    }

    bool worldSeen( const int x, const int y, const int z ) /* by the person */
    {
        return m && x >= 0 && y >= 0 && x < m->size && y < m->size && z < m->levels && ( !plays || !sights[person.player & 7] || sights[person.player & 7][tileOf( x, y, z ) / 8] >> tileOf( x, y, z ) % 8 & 1 );
    }

    /* the spell, or the rogues who go before him: 1 + how well */
    static int visionsOf( const Hero & h )
    {
        for ( const Force & f : h.army )
            if ( f.who == ROGUE && f.many )
                return 4;
        return h.visions;
    }

    void worldName( const int x, const int y, const int z, char * to, const uint32_t size )
    {
        if ( plays && !worldSeen( x, y, z ) ) {
            snprintf( to, size, "%s", x < m->size && y < m->size ? unknown : "" );
            return;
        }
        const int hero = heroAt( x, y, z, -1 );
        if ( hero >= 0 ) {
            snprintf( to, size, "%s, %s", w->list[hero].name, w->list[hero].rank );
            return;
        }
        if ( boatAt( x, y, z ) >= 0 ) {
            names.cell( VESSEL, 0, to, size );
            return;
        }
        const int i = m && x >= 0 && y >= 0 && x < m->size && y < m->size && z < m->levels ? shownAt( x, y, z ) : -1;
        const int n = i < 0 ? -1 : townOf( i );
        snprintf( to, size, "%s", n >= 0 ? town[n].name : i < 0 ? "" : nameOf( m->thing[i] ) );
        const int sight = someone() ? visionsOf( me() ) : 0;
        if ( i < 0 || !sight )
            return;
        /* the spell: how many they are; what a hero, and what a town has with him */
        const int far = std::max( 3, me().value( 2 ) * std::max( sight - 1, 1 ) ), dx = x - me().x, dy = y - me().y;
        const uint8_t id = m->kind[m->thing[i].kind].id;
        if ( z != me().z || dx * dx + dy * dy > far * far )
            return;
        const auto all = [&]( const Force * a ) {
            for ( int k = 0, any = 0; k < ARMY; ++k )
                if ( a[k].who < CREATURES && a[k].many ) {
                    const size_t at = strlen( to );
                    snprintf( to + at, size - at, "%s%u %s", any++ ? ", " : ": ", a[k].many, a[k].many == 1 ? creature[a[k].who].name : creature[a[k].who].plural );
                }
        };
        if ( monster( id ) && m->kind[m->thing[i].kind].sub < CREATURES )
{
            static const char * const like[4] = { "they will fight", "they want to join", "they may join for gold", "they will flee" };
            snprintf( to, size, "%d %s: %s", herd( m->thing[i] ), creature[m->kind[m->thing[i].kind].sub].plural, like[moodOf( i ) - FIGHTS] );
        }
        else if ( ( id == HERO || id == ANY_HERO ) && sight > 2 )
            all( rivalHero( i ).army );
        else if ( n >= 0 && sight > 3 )
            all( town[n].guard );
    }

    void worldCell( const Lod & texts, const char * file, const int line, const int column, char * to, const uint32_t size )
    {
        Text list;
        list.load( texts, file );
        to[0] = 0;
        if ( list.p )
            list.cell( line, column, to, size, true );
        list.drop();
    }

    void worldCreatureAbout( const Lod & texts, const int who, char * to, const uint32_t size )
    {
        to[0] = 0;
        Text list;
        list.load( texts, "crtraits.txt" );
        for ( int line = 0; line < 200 && list.p; ++line )
            if ( creatureOf( line ) == who ) {
                list.cell( line, 21 + nameForms( list ), to, size, true );
                break;
            }
        list.drop();
    }

    bool worldTell( const Lod & texts, const int x, const int y, const int z, Shows & to )
    {
        to = {};
        if ( !m || x < 0 || y < 0 || x >= m->size || y >= m->size || z >= m->levels )
            return false;
        worldName( x, y, z, to.title, sizeof to.title );
        if ( plays && !worldSeen( x, y, z ) )
            return to.title[0];
        if ( const int hero = heroAt( x, y, z, -1 ); hero >= 0 ) {
            to.hero = &w->list[hero];
            to.close = true;
            return true;
        }
        const int i = boatAt( x, y, z ) >= 0 ? -1 : shownAt( x, y, z );
        if ( i < 0 || !to.title[0] ) {
            if ( !to.title[0] ) {
                worldCell( texts, "terrname.txt", m->at( x, y, z ).terrain, 0, to.title, sizeof to.title );
                if ( m->at( x, y, z ).terrain < 8 && !( ground[tileOf( x, y, z )] & ( BLOCKED | VISIT ) ) )
                    snprintf( to.text, sizeof to.text, "(digging ok)" );
            }
            return to.title[0];
        }
        const Thing & t = m->thing[i];
        const uint8_t id = m->kind[t.kind].id;
        const int n = townOf( i );
        const int sight = plays && someone() ? visionsOf( me() ) : 0;
        const int dx = x - me().x, dy = y - me().y, far = std::max( 3, me().value( 2 ) * std::max( sight - 1, 1 ) );
        const bool shown = sight && z == me().z && dx * dx + dy * dy <= far * far;
        if ( h3::hero( id ) || n >= 0 ) {
            if ( n >= 0 )
                to.town = &town[n];
            else
                to.hero = &rivalHero( i );
            const int owner = n >= 0 ? town[n].owner : t.owner;
            to.close = ( owner < 8 && plays && friendly( owner ) ) || ( shown && sight > ( n >= 0 ? 3 : 2 ) );
            return true;
        }
        size_t k = 0;
        const auto add = [&]( const char * s ) {
            if ( s[0] )
                k += snprintf( to.text + k, sizeof to.text - k, "%s%s", k ? "\n" : "", s );
            k = std::min( k, sizeof to.text - 1 );
        };
        /* the line of xtrainfo.txt that says what it gives */
        static const uint8_t GIVES[] = { BUOY, SWANS, FAERIES, FOUNTAIN_OF_FORTUNE, GARDEN, LEARNING_STONE, LIBRARY, TOWER_OF_DEFENSE, CAMP, SCHOOL_OF_MAGIC, SCHOOL_OF_WAR, STAR_AXIS, WITCH, OASIS,
                                         HILL_FORT, SPRING, MERMAIDS, RALLY_FLAG, TREE, SHRINE_1, SHRINE_1 + 1, SHRINE_3, IDOL, TEMPLE, UNIVERSITY, WELL, FOUNTAIN_OF_YOUTH, WATERING_HOLE };
        for ( size_t g = 0; g < sizeof GIVES; ++g )
            if ( GIVES[g] == id ) {
                char s[120];
                worldCell( texts, "xtrainfo.txt", static_cast<int>( g ), 0, s, sizeof s );
                add( s );
            }
        if ( t.owner < 8 && ( id == MINE || id == ABANDONED || id == LIGHTHOUSE || id == DOCK || barracks( id ) || home( id ) ) ) {
            add( phrase( "arraytxt.txt", 23 + t.owner ) );
        }
        const int was = !plays || !someone() ? -1 : hadIt( i, me() );
        if ( was >= 0 )
            add( was ? "(Visited)" : "(Not visited)" );
        return true;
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
        if ( turning )
            return -1;
        const int i = entered;
        entered = -1;
        return i;
    }

    void worldEnter( const int i )
    {
        entered = i;
    }

    bool worldNewcomer( const int thing )
    {
        return plays && thing >= ofMap + SPARE_THINGS;
    }

    int worldVisitor( const Town & t )
    {
        if ( plays && w == &other && t.owner == person.player ) { /* seen by the person's windows in the others' turn */
            for ( int i = 0; i < person.heroes; ++i )
                if ( person.list[i].x == t.x && person.list[i].y == t.y && person.list[i].z == t.z )
                    return i;
            return -1;
        }
        return plays && w->player == t.owner ? heroAt( t.x, t.y, t.z, -1 ) : -1;
    }

    int worldKeeper( const Town & t )
    {
        const World & of = t.owner == person.player ? person : *w;
        for ( int i = 0; i < of.heroes; ++i )
            if ( of.list[i].town == &t - town )
                return i;
        return -1;
    }

    static Force * guardOf( Town & t )
    {
        const int keeper = worldKeeper( t );
        return keeper < 0 ? t.guard : ( t.owner == person.player ? person : *w ).list[keeper].army;
    }
    const Force * worldGuard( const Town & t )
    {
        return guardOf( town[&t - town] );
    }

    static Force * roomFor( Force * a, int who );

    SwapState worldSwap( const int i )
    {
        Town & t = town[i];
        const int in = worldVisitor( t ), out = worldKeeper( t );
        if ( in < 0 && out < 0 )
            return SWAP_NOBODY;
        if ( in < 0 && wanderers() >= WANDERING )
            return SWAP_MANY;
        if ( out < 0 ) { /* the garrison joins him */
            Force all[ARMY];
            memcpy( all, w->list[in].army, sizeof all );
            for ( const Force & f : t.guard ) {
                if ( f.who == NOBODY )
                    continue;
                Force * const to = roomFor( all, f.who );
                if ( !to )
                    return SWAP_ROOM;
                *to = { f.who, static_cast<uint16_t>( std::min( ( to->who == NOBODY ? 0 : to->many ) + f.many, 65535 ) ) };
            }
            memcpy( w->list[in].army, all, sizeof all );
            noArmy( t.guard );
        }
        if ( in >= 0 && in == w->now )
            clearPath();
        if ( in >= 0 ) {
            Hero & h = w->list[in];
            h.x = h.y = h.z = NOWHERE;
            h.town = static_cast<uint8_t>( i );
            h.steps = h.at = 0;
        }
        if ( out >= 0 ) {
            Hero & h = w->list[out];
            h.x = t.x;
            h.y = t.y;
            h.z = t.z;
            h.dir = 4;
            h.town = NOWHERE;
        }
        if ( me().z == NOWHERE ) { /* somebody else is the chosen one */
            const int next = out >= 0 ? out : worldNext();
            int list[WANDERING];
            w->now = next >= 0 ? next : wanderers( list ) ? list[0] : MOST_HEROES;
        }
        makeGround();
        sameWay();
        teach();
        return SWAPPED;
    }

    HireState worldHireState( const Town & t, const int i )
    {
        return !w->offered[i]                                                    ? HIRE_NOBODY
               : wanderers() >= WANDERING || crammed() ? HIRE_MANY
               : worldVisitor( t ) >= 0                                   ? HIRE_GATE
               : w->have[GOLD] < HERO_COST                                 ? HIRE_POOR
                                                                          : HIRE_CAN;
    }

    bool worldHire( const int n, const int i )
    {
        const Town & t = town[n];
        if ( !( t.has & bit( TAVERN ) ) || worldHireState( t, i ) != HIRE_CAN )
            return false;
        w->have[GOLD] -= HERO_COST;
        Hero & h = w->offer[i];
        h.x = t.x;
        h.y = t.y;
        h.z = t.z;
        h.dir = 4;
        const int hero = addHero( h );
        lookHero( w->list[hero] );
        offer( i, false, false );
        worldSelect( hero );
        teach();
        return true;
    }

    void worldRumor( const Lod & lod, char * to, const uint32_t size )
    {
        Text list = {};
        list.load( lod, "randtvrn.txt" );
        int lines = 0;
        Quotes q( list.p, list.n );
        for ( uint32_t i = 0; i < list.n; ++i )
            lines += !q.in( static_cast<char>( list.p[i] ) ) && list.p[i] == '\n';
        list.cell( lines ? static_cast<int>( ( w->day / 7 + 1 ) * 7919u % static_cast<uint32_t>( lines ) ) : 0, 0, to, size );
        list.drop();
    }

    /* The original's table (heroes.thelazy.net, Marketplace): VCMI's formula, but for the rounding of what gold one gets.
     * h3town checks it */
    bool marketRate( const int markets, const int give, const int want, int & gives, int & gets )
    {
        gives = gets = 0;
        if ( give == want || give < 0 || want < 0 || give >= RESOURCES || want >= RESOURCES )
            return false;
        const auto value = []( const int r ) { return r == GOLD ? 1 : r == WOOD || r == ORE ? 250 : 500; };
        const int part = std::max( 2, std::min( markets + 1, 10 ) ), g = value( give ), v = value( want ); /* of 20 */
        if ( want == GOLD ) {
            gives = 1;
            gets = ( g * part + ( part == 7 ? 10 : 0 ) ) / 20;
        }
        else {
            gives = ( 2 * 20 * v + g * part ) / ( 2 * g * part );
            gets = 1;
        }
        return true;
    }

    int worldMarkets()
    {
        int n = 0;
        for ( int i = 0; i < towns; ++i )
            n += town[i].owner == w->player && town[i].has & bit( MARKETPLACE );
        return n;
    }

    int worldOthers( uint8_t to[8] )
    {
        int n = 0;
        for ( int p = 0; p < 8; ++p )
            if ( p != w->player && playing( p ) )
                to[n++] = static_cast<uint8_t>( p );
        return n;
    }
    const char * worldColour( const int player )
    {
        static char s[8];
        colourName( player, s, sizeof s );
        return s;
    }
    bool worldGive( const int resource, const int player, const int sum )
    {
        if ( w != &person || resource < 0 || resource >= RESOURCES || player < 0 || player > 7 || player == w->player || !playing( player ) || sum <= 0 || sum > w->have[resource] )
            return false;
        w->have[resource] -= sum;
        seat[player].have[resource] += sum;
        if ( human( player ) )
            gift[player][w->player][resource] += sum;
        return true;
    }
    bool worldDeal( const int give, const int want, const int times, const int markets )
    {
        int gives, gets;
        if ( !marketRate( markets < 0 ? worldMarkets() : markets, give, want, gives, gets ) || times <= 0 || times > w->have[give] / gives )
            return false;
        w->have[give] -= gives * times;
        w->have[want] += gets * times;
        return true;
    }

    const Spell & worldSpell( const int id )
    {
        return spell[id];
    }

    /* "{Name}  text": without the name */
    void worldSpellAbout( const Lod & lod, const int id, char * to, const uint32_t size )
    {
        Text list;
        list.load( lod, "sptraits.txt" );
        list.cell( id < 10 ? 5 + id : 8 + id, 29, to, size );
        list.drop();
        const char * from = strchr( to, '}' );
        from = to[0] == '{' && from ? from + 1 : to;
        while ( *from == ' ' )
            ++from;
        memmove( to, from, strlen( from ) + 1 );
    }

    int worldGuild( const Town & t )
    {
        int n = 0;
        while ( n < GUILD && t.has & bit( MAGE_GUILD + n ) )
            ++n;
        return n;
    }

    int worldScrolls( const Town & t, const int level )
    {
        const bool library = t.type == 2 && t.has & bit( SPECIAL_3 ); /* the Tower's */
        return level < TOWNS[t.type].mage ? 5 - level + library : 0;
    }

    bool worldKnows( const Hero & h, const int id )
    {
        if ( in( h.spells, id ) )
            return true;
        if ( !h.book )
            return false;
        for ( const uint16_t a : h.worn )
            if ( a == ART_SCROLL + id )
                return true;
        bool any = h.gives( SPELL, id ) || h.gives( LEVEL_OF, spell[id].level );
        for ( int s = EARTH; s <= AIR && !any; s *= 2 )
            any = spell[id].schools & s && h.gives( SCHOOL_OF, s );
        return any;
    }

    int worldMastery( const Hero & h, const int id )
    {
        static const uint8_t SCHOOL[4] = { EARTH_MAGIC, WATER_MAGIC, FIRE_MAGIC, AIR_MAGIC }; /* School's bits */
        int n = std::min( h.gives( SPELL, id ), 3 );
        for ( int i = 0; i < 4; ++i )
            if ( spell[id].schools >> i & 1 )
                n = std::max( n, h.can( SCHOOL[i] ) );
        if ( plays && !spell[id].battle && h.z < m->levels ) { /* the ground helps, for the map's own spells */
            static const uint8_t helps[4] = { FIELD_ROCKS, FIELD_LUCID, FIELD_FIERY, FIELD_CLOUDS };
            const uint8_t here = lands[tileOf( h.x, h.y, h.z )] & 127;
            for ( int i = 0; i < 4; ++i )
                if ( here == FIELD_MAGIC || ( spell[id].schools >> i & 1 && here == helps[i] ) )
                    n = 3;
        }
        return n;
    }

    void worldMana( const int left, const int theirs, const uint8_t * const learnt, const int spells )
    {
        if ( battle.hero && theirs >= 0 )
            spent( battle.mine ? theirs : left, battle.mine ? left : theirs, !battle.mine, learnt, spells );
        else if ( Hero * const h = mineInBattle() )
            h->mana = left;
        ++changes;
    }

    bool worldBuyBook( const int who )
    {
        if ( who < 0 || who >= w->heroes || w->list[who].book || worldNoMagic( w->list[who] ) || w->have[GOLD] < BOOK_COST )
            return false;
        for ( int i = 0; i < towns; ++i )
            if ( town[i].owner == w->player && worldGuild( town[i] ) && ( worldVisitor( town[i] ) == who || worldKeeper( town[i] ) == who ) ) {
                w->have[GOLD] -= BOOK_COST;
                w->list[who].book = true;
                teach();
                return true;
            }
        return false;
    }

    void worldResource( const int r, char * name, const uint32_t size )
    {
        resources.cell( r, 0, name, size );
    }

    void worldWord( const Lod & texts, const WordOf of, const int n, char * const to, const uint32_t size )
    {
        to[0] = 0;
        if ( of == WORD_BUILDING ) {
            const bool there = common.p != nullptr;
            if ( !there ) {
                common.load( texts, "bldgneut.txt" );
                special.load( texts, "bldgspec.txt" );
                dwellings.load( texts, "dwelling.txt" );
            }
            static Town t H3_COLD;
            t.type = static_cast<uint8_t>( n / 64 % TOWN_TYPES );
            worldBuilding( t, n % 64, to, size );
            for ( Text * const l : { &common, &special, &dwellings } )
                if ( !there )
                    l->drop();
        }
        else if ( of == WORD_SPELL ) {
            const bool there = spell != nullptr;
            if ( n >= 0 && n < SPELLS && ( there || readSpells( texts ) ) )
                snprintf( to, size, "%s", spell[n].name );
            if ( !there ) {
                bigFree( spell );
                spell = nullptr;
            }
        }
        else {
            const bool there = creature != nullptr;
            if ( n >= 0 && n < CREATURES && ( there || readCreatures( texts ) ) )
                snprintf( to, size, "%s", creature[n].plural );
            if ( !there ) {
                bigFree( creature );
                creature = nullptr;
            }
        }
    }

    bool worldFigures( const Lod & texts, Figures & to )
    {
        const bool beasts = creature != nullptr, spells = spell != nullptr;
        const bool ok = ( beasts || readCreatures( texts ) ) && ( spells || readSpells( texts ) );
        for ( int i = 0; ok && i < CREATURES; ++i ) {
            to.value[i] = creature[i].value;
            to.growth[i] = creature[i].growth;
            to.few[i] = creature[i].few;
            to.lots[i] = creature[i].lots;
        }
        for ( int i = 0; ok && i < SPELLS; ++i ) {
            to.level[i] = spell[i].level;
            to.schools[i] = spell[i].schools;
        }
        memcpy( to.home, HOMES, sizeof to.home );
        static_assert( sizeof to.home == sizeof HOMES );
        if ( !beasts ) {
            bigFree( creature );
            creature = nullptr;
        }
        if ( !spells ) {
            bigFree( spell );
            spell = nullptr;
        }
        return ok;
    }

    void worldLine( const Lod & texts, const int * lines, const int count, char * to, const uint32_t each )
    {
        Text list;
        list.load( texts, "genrltxt.txt" );
        for ( int i = 0; i < count; ++i )
            list.cell( lines[i], 0, to + i * each, each );
        list.drop();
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
            int x, y;
            if ( dockPlace( static_cast<int>( &t - town ), -1, x, y ) == DOCK_NONE )
                return NEVER;
        }
        if ( worldMissing( t, id ) )
            return NEEDS;
        if ( t.built )
            return TODAY;
        for ( int r = 0; r < RESOURCES; ++r )
            if ( w->have[r] < cost[t.type][id][r] )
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
        if ( id == BLACKSMITH ) /* each town's has a line of its own */
            common.cell( 19 + t.type, 1, about, aboutSize );
        else
            list->cell( line, 1, about, aboutSize );
    }

    static void raise( Town & t, const int id )
    {
        int before[LEVELS];
        for ( int l = 0; l < LEVELS; ++l )
            before[l] = worldGrowth( t, l );
        t.has |= bit( id );
        complete( t );
        teach();
        if ( id == SPECIAL_2 || id == GRAIL )
            lookAround();
        if ( id == SPECIAL_3 && t.type == 5 )
            summon( t, w->day );
        if ( id >= DWELLING && id < DWELLING_UP ) /* the first ones come at once; for the rest one waits a week */
            t.pool[id - DWELLING] = static_cast<uint16_t>( t.pool[id - DWELLING] + worldGrowth( t, id - DWELLING ) - before[id - DWELLING] );
    }

    bool worldBuild( const int i, const int id )
    {
        Town & t = town[i];
        if ( worldBuildState( t, id ) != CAN )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w->have[r] -= cost[t.type][id][r];
        raise( t, id );
        t.built = true;
        if ( w == &person )
            soundPlay( "BUILDTWN" );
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
        if ( t.owner != w->player )
            return n;
        int part = 0;
        for ( int i = 0; i < w->heroes; ++i ) {
            part = std::max( part, w->list[i].gives( GROWTH_PART ) );
            if ( w->list[i].town == &t - town || i == worldVisitor( t ) )
                n += w->list[i].gives( GROWTH, level );
        }
        part += t.has & bit( GRAIL ) ? 50 : 0;
        return n + c.growth * part / 100 + homesOf[f.creature[level][0]];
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
            if ( w->have[r] < c.cost[r] * many )
                return false;
        Force * to = roomFor( guardOf( t ), who );
        const int visitor = worldVisitor( t );
        if ( !to && visitor >= 0 )
            to = roomFor( w->list[visitor].army, who );
        if ( !to )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w->have[r] -= c.cost[r] * many;
        t.pool[level] = static_cast<uint16_t>( t.pool[level] - many );
        *to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( ( to->who == NOBODY ? 0 : to->many ) + many ) };
        return true;
    }

    /* cells 0..6 of the first army, 7..13 of the second; a hero is never without an army */
    static bool move( Force * first, const bool firstHero, Force * second, const int from, const int to )
    {
        const bool across = from / ARMY != to / ARMY;
        if ( from == to || ( ( from >= ARMY || to >= ARMY ) && !second ) )
            return false;
        Force * const army = from < ARMY ? first : second;
        Force &a = army[from % ARMY], &b = ( to < ARMY ? first : second )[to % ARMY];
        if ( a.who == NOBODY )
            return false;
        int left = 0;
        for ( int i = 0; i < ARMY; ++i )
            left += army[i].who != NOBODY;
        if ( across && ( from >= ARMY || firstHero ) && left < 2 && ( b.who == NOBODY || b.who == a.who ) )
            return false;
        if ( a.who != b.who ) {
            std::swap( a, b );
            return true;
        }
        b.many = static_cast<uint16_t>( std::min( a.many + b.many, 65535 ) );
        a = { NOBODY, 0 };
        return true;
    }

    bool worldMove( const int i, const int from, const int to )
    {
        Town & t = town[i];
        const int visitor = worldVisitor( t );
        return move( guardOf( t ), worldKeeper( t ) >= 0, visitor < 0 ? nullptr : w->list[visitor].army, from, to );
    }

    bool worldTrade( const int a, const int b, const int from, const int to )
    {
        return move( w->list[a].army, true, w->list[b].army, from, to );
    }

    void worldForm( const int hero, const bool tight, const bool plain )
    {
        w->list[hero].tight = tight;
        w->list[hero].plain = plain;
    }

    void worldDivide( const Force & from, const Force & to, const int there )
    {
        const uint16_t who = from.who;
        const int all = from.many + ( to.who == who ? to.many : 0 );
        const auto put = [&]( const Force & f, const int many ) { const_cast<Force &>( f ) = { many ? who : NOBODY, static_cast<uint16_t>( many ) }; };
        put( from, all - there );
        put( to, there );
    }

    int worldTownIncome( const Town & t )
    {
        return ( t.has & bit( CAPITOL ) ? 4000 : t.has & bit( CITY_HALL ) ? 2000 : t.has & bit( TOWN_HALL ) ? 1000 : 500 )
               + ( t.has & bit( GRAIL ) ? 5000 : 0 );
    }

    const Force * worldPost( const int thing )
    {
        const Post * const p = spare.thing != NO_EXTRA ? &spare : postMake( thing );
        return p ? p->army : nullptr;
    }

    bool worldPostMay( const int thing, const int from, const int to )
    {
        const Thing & t = m->thing[thing];
        return spare.thing != NO_EXTRA ? to >= ARMY : from >= ARMY || t.extra == NO_EXTRA || !m->extra[t.extra].stays;
    }
    bool worldPostMove( const int thing, const int from, const int to )
    {
        Post * const p = spare.thing != NO_EXTRA ? &spare : postMake( thing );
        return p && worldPostMay( thing, from, to ) && move( p->army, false, me().army, from, to );
    }

    void worldPostLeave()
    {
        spare.thing = NO_EXTRA;
        field.good = false;
    }

    int worldHoles( const uint8_t ( *&at )[3] )
    {
        at = hole;
        return holes;
    }

    void worldDig()
    {
        if ( !plays || !someone() || me().walking || fights || place.tells )
            return;
        Hero & h = me();
        bool free = !( ground[tileOf( h.x, h.y, h.z )] & ( BLOCKED | VISIT ) ) && holes < HOLES;
        for ( int i = 0; i < holes; ++i )
            free &= hole[i][0] != h.x || hole[i][1] != h.y || hole[i][2] != h.z;
        const bool room = h.packed < PACK;
        const bool here = grail[3] == 1 && grail[0] == h.x && grail[1] == h.y && grail[2] == h.z;
        const int line = h.boat ? 61 : h.points < h.most ? 57 : !room ? 248 : !free ? 98 : here ? 59 : 60;
        says( -1, line );
        place.file = "genrltxt.txt";
        if ( line != 59 && line != 60 )
            return;
        if ( w == &person )
            soundPlay( here ? "ULTIMATEARTIFACT" : "DIGSOUND" );
        h.points = 0;
        field.good = false;
        hole[holes][0] = h.x;
        hole[holes][1] = h.y;
        hole[holes++][2] = h.z;
        for ( int y = -1; y < 2; ++y )
            for ( int x = -1; x < 2; ++x )
                sceneTile( h.x + x, h.y + y );
        clearPath();
        if ( here ) {
            grail[3] = 2;
            artGive( h, THE_GRAIL );
            worldArt( THE_GRAIL, place.after, sizeof place.after );
            artPicture( THE_GRAIL );
        }
    }

    void worldSleep( const bool yes )
    {
        if ( someone() )
            me().sleeps = yes;
    }

    const char * worldMapName()
    {
        return m ? m->name : "";
    }

    /* ---- places with a window of their own ---- */

    bool worldStall( Stall & to )
    {
        if ( turning )
            return false; /* it is for the one whose turn it is */
        const bool now = stalls;
        stalls = false;
        if ( now )
            to = stall;
        return now;
    }

    /* The black market has three treasures, three minor artifacts and a major one, others each month. Which
     * are sold: the lowest bits of its amount, good for the month in the others */
    static int soldAt( const Thing & t )
    {
        const int month = w->day / 28 % 256;
        int sold = t.amount >> 8 == month ? t.amount & 127 : 0;
        if ( const int n = townOf( static_cast<int>( &t - m->thing ) ); n >= 0 ) { /* all of the towns' merchants have the same */
            sold = 0;
            for ( int i = 0; i < towns; ++i )
                sold |= town[i].sold >> 8 == month ? town[i].sold & 127 : 0;
        }
        return sold;
    }
    int worldWare( const int thing, const int n )
    {
        static const char letters[] = "TNJ";
        if ( n < 0 || n >= WARES || soldAt( m->thing[thing] ) >> n & 1 )
            return 0;
        int have[WARES];
        for ( int i = 0; i <= n; ++i ) {
            const auto may = [&]( const int a ) {
                for ( int k = 0; k < i; ++k )
                    if ( have[k] == a )
                        return false;
                return artClass( a ) == letters[i / 3] && !artSet( a ) && !( m->noArts[a / 8] >> a % 8 & 1 ) && ( hasSea || !artOnWater( a ) );
            };
            int count = 0, a = 7;
            for ( int k = 7; k < ARTS; ++k )
                count += may( k );
            have[i] = 0;
            if ( !count )
                continue;
            for ( int at = static_cast<int>( mix( townOf( thing ) < 0 ? thing : 73000, 1000 + w->day / 28 * WARES + i ) % static_cast<uint32_t>( count ) ); !may( a ) || at--; )
                ++a;
            have[i] = a;
        }
        return have[n];
    }

    static int worth( const int r )
    {
        return r == GOLD ? 1 : r == WOOD || r == ORE ? 250 : 500;
    }
    int worldWarePrice( const int art, const int r )
    {
        char s[16];
        artifacts.cell( art + 2, 1, s, sizeof s );
        const int part = std::min( merchants() + 3, 12 ); /* of 20; other things than gold count half */
        const int g = atoi( s ) * 20 * ( r == GOLD ? 1 : 2 );
        return std::max( 1, ( 2 * g + part * worth( r ) ) / ( 2 * part * worth( r ) ) );
    }
    bool worldWareBuy( const int thing, const int n, const int r )
    {
        const int art = worldWare( thing, n );
        if ( !art || r < 0 || r >= RESOURCES || !someone() )
            return false;
        const int price = worldWarePrice( art, r );
        if ( w->have[r] < price || !artGive( me(), static_cast<uint16_t>( art ) ) )
            return false;
        w->have[r] -= price;
        Thing & t = m->thing[thing];
        const int home = townOf( thing );
        ( home < 0 ? t.amount : town[home].sold ) = static_cast<uint16_t>( ( w->day / 28 % 256 ) << 8 | soldAt( t ) | 1 << n );
        return moved( true );
    }

    bool worldHireling( const int who, const int want, int & gives, int & gets )
    {
        gives = gets = 0;
        if ( who < 0 || who >= CREATURES || want < 0 || want >= RESOURCES )
            return false;
        static const uint8_t parts[9] = { 0, 30, 45, 50, 65, 70, 85, 90, 100 }; /* % of the price, by the markets */
        const int r = creature[who].cost[GOLD] * parts[std::min( merchants(), 8 )], g = worth( want ) * 100;
        gives = r > g ? 1 : ( 2 * g + r ) / ( 2 * r );
        gets = r > g ? ( r + g - 1 ) / g : 1;
        return true;
    }
    static int stacks( const Force * a )
    {
        int n = 0;
        for ( int i = 0; i < ARMY; ++i )
            n += a[i].who != NOBODY;
        return n;
    }
    static void fewer( Force & f, const int by )
    {
        f.many = static_cast<uint16_t>( f.many - by );
        if ( !f.many )
            f = { NOBODY, 0 };
    }
    bool worldHirelingSell( const int cell, const int want, const int times )
    {
        int gives, gets;
        if ( !someone() || cell < 0 || cell >= ARMY || times <= 0 )
            return false;
        Force & f = me().army[cell];
        if ( f.who == NOBODY || !worldHireling( f.who, want, gives, gets ) || times > f.many / gives || ( f.many == times * gives && stacks( me().army ) == 1 ) )
            return false;
        w->have[want] += times * gets;
        fewer( f, times * gives );
        return moved( true );
    }

    bool worldGood( const Hero & h )
    {
        return h.type / 2 < 3;
    }
    bool worldEvil( const Hero & h )
    {
        return h.type / 2 >= 3 && h.type / 2 < 6;
    }
    int worldOffering( const int who )
    {
        return who < 0 || who >= CREATURES ? 0 : creature[who].value / 40 * 5;
    }
    int worldRelic( const int art )
    {
        const char c = artClass( artNumber( static_cast<uint16_t>( art ) ) );
        return c == 'T' ? 1000 : c == 'N' ? 1500 : c == 'J' ? 3000 : c == 'R' ? 6000 : 0;
    }
    bool worldOfferArmy( const int * many )
    {
        if ( !someone() || worldGood( me() ) )
            return false;
        int sum = 0, left = 0;
        for ( int i = 0; i < ARMY; ++i )
            if ( const Force & f = me().army[i]; f.who != NOBODY ) {
                if ( many[i] < 0 || many[i] > f.many )
                    return false;
                left += f.many - many[i];
                sum += many[i] * worldOffering( f.who );
            }
        if ( !left || !sum )
            return false;
        for ( int i = 0; i < ARMY; ++i )
            if ( me().army[i].who != NOBODY )
                fewer( me().army[i], many[i] );
        wiser( me(), worldLearnt( me(), sum ) );
        return moved( true );
    }
    void worldOfferArts( const uint16_t * arts, const int count )
    {
        int sum = 0;
        for ( int i = 0; i < count; ++i )
            sum += worldRelic( arts[i] );
        if ( someone() )
            wiser( me(), worldLearnt( me(), sum ) );
        moved( true );
    }

    void worldCourses( const int thing, uint8_t to[4] )
    {
        if ( townOf( thing ) >= 0 ) { /* the Conflux teaches the four schools */
            static const uint8_t schools[4] = { FIRE_MAGIC, AIR_MAGIC, WATER_MAGIC, EARTH_MAGIC };
            memcpy( to, schools, 4 );
            return;
        }
        uint32_t was = 0;
        for ( int i = 0; i < 4; ++i ) {
            const int what = someAbility( mix( thing, 10 + i ), was );
            to[i] = static_cast<uint8_t>( what < 0 ? ABILITIES : what );
            was |= what < 0 ? 0 : 1u << what;
        }
    }
    CourseState worldCourseState( const int what )
    {
        return me().can( what ) ? COURSE_KNOWN : what >= ABILITIES || ables( me() ) == ABLE ? COURSE_FULL : w->have[GOLD] < TUITION ? COURSE_POOR : COURSE_CAN;
    }
    bool worldCourse( const int what )
    {
        if ( !someone() || worldCourseState( what ) != COURSE_CAN )
            return false;
        w->have[GOLD] -= TUITION;
        learn( me(), { static_cast<uint8_t>( what ), 1 } );
        return moved( true );
    }

    int worldBetter( const int who )
    {
        for ( int t = 0; t < TOWN_TYPES; ++t )
            for ( int l = 0; l < LEVELS; ++l )
                if ( TOWNS[t].creature[l][0] == who && TOWNS[t].creature[l][1] != who )
                    return TOWNS[t].creature[l][1];
        return NOBODY;
    }
    void worldBetterCost( const int cell, int sum[RESOURCES] )
    {
        memset( sum, 0, RESOURCES * sizeof( int ) );
        const Force & f = me().army[cell];
        const int to = f.who == NOBODY ? int( NOBODY ) : worldBetter( f.who );
        if ( to == NOBODY )
            return;
        const int part = std::min( rankOf( f.who ) - 1, 4 ); /* quarters: the weakest for nothing */
        for ( int r = 0; r < RESOURCES; ++r )
            sum[r] = std::max( 0, creature[to].cost[r] - creature[f.who].cost[r] ) * part / 4 * f.many;
    }
    bool worldImprove( const int cell )
    {
        if ( !someone() || cell < 0 || cell >= ARMY || me().army[cell].who == NOBODY )
            return false;
        Force & f = me().army[cell];
        const int to = worldBetter( f.who );
        int sum[RESOURCES];
        worldBetterCost( cell, sum );
        for ( int r = 0; r < RESOURCES; ++r )
            if ( to == NOBODY || w->have[r] < sum[r] )
                return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w->have[r] -= sum[r];
        f.who = static_cast<uint16_t>( to );
        return moved( true );
    }

    void worldDismissForce( const Force & f )
    {
        const_cast<Force &>( f ) = { NOBODY, 0 };
    }
    int worldTownOf( const int hero )
    {
        for ( int i = 0; i < towns; ++i )
            if ( town[i].owner == w->player && ( worldKeeper( town[i] ) == hero || worldVisitor( town[i] ) == hero ) )
                return i;
        return -1;
    }
    int worldBetterHere( const Force & f, const int hero, const int n, int sum[RESOURCES] )
    {
        memset( sum, 0, RESOURCES * sizeof( int ) );
        if ( f.who >= CREATURES )
            return NOBODY;
        int to = NOBODY;
        /* those whom these two teach: the archers of a Castle and a Rampart, the monks and the mages */
        static const uint8_t bows[] = { 2, 3, 18, 19 }, wise[] = { 8, 9, 34, 35 };
        const int craft = hero < 0 || w->list[hero].facts().craft != CRAFT_BETTER ? int( NOBODY ) : w->list[hero].facts().of[0];
        for ( int i = 0; i < 4 && craft != NOBODY; ++i )
            if ( f.who == ( craft == SHARPSHOOTER ? bows : wise )[i] )
                to = craft;
        for ( int l = 0; l < LEVELS && n >= 0 && to == NOBODY; ++l )
            if ( const auto & c = TOWNS[town[n].type].creature[l]; c[0] == f.who && c[1] != f.who && town[n].has & bit( DWELLING_UP + l ) )
                to = c[1];
        for ( int r = 0; r < RESOURCES && to != NOBODY; ++r )
            sum[r] = std::max( 0, creature[to].cost[r] - creature[f.who].cost[r] ) * f.many;
        return to;
    }
    bool worldImproveHere( const Force & f, const int hero, const int n )
    {
        int sum[RESOURCES];
        const int to = worldBetterHere( f, hero, n, sum );
        if ( to == NOBODY )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            if ( w->have[r] < sum[r] )
                return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w->have[r] -= sum[r];
        const_cast<Force &>( f ).who = static_cast<uint16_t>( to );
        return moved( true );
    }

    int worldDwelling( const int thing, const int slot, int & many )
    {
        if ( const int n = townOf( thing ); n >= 0 ) { /* a portal of summoning */
            many = slot ? 0 : town[n].callers;
            return slot || !homesOf[town[n].caller % CREATURES] || !( town[n].has >> SPECIAL_3 & 1 ) ? int( NOBODY ) : town[n].caller;
        }
        const int who = dweller( thing, slot );
        many = who == NOBODY ? 0 : waiting( m->thing[thing], slot );
        return who;
    }
    bool worldDwellingHire( const int thing, const int slot, const int many )
    {
        int there;
        const int who = worldDwelling( thing, slot, there );
        if ( const int n = townOf( thing ); n >= 0 && who != NOBODY ) { /* to the garrison, as the town's own */
            Town & t = town[n];
            std::swap( t.pool[0], t.callers );
            const bool did = worldRecruit( n, 0, who, many );
            std::swap( t.pool[0], t.callers );
            return moved( did );
        }
        if ( !someone() || who == NOBODY || many <= 0 || many > there )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            if ( w->have[r] < creature[who].cost[r] * many )
                return false;
        Force * const to = roomFor( me().army, who );
        if ( !to )
            return false;
        for ( int r = 0; r < RESOURCES; ++r )
            w->have[r] -= creature[who].cost[r] * many;
        *to = { static_cast<uint16_t>( who ), static_cast<uint16_t>( ( to->who == NOBODY ? 0 : to->many ) + many ) };
        wait( m->thing[thing], slot, there - many );
        return moved( true );
    }

    /* a tavern on the map: the new hero comes beside the one who is there */
    static bool besideMe( int & x, int & y )
    {
        for ( int d = 0; d < 8; ++d ) {
            x = me().x + DX[( d + 4 ) % 8];
            y = me().y + DY[( d + 4 ) % 8];
            if ( x >= 0 && y >= 0 && x < m->size && y < m->size && !( ground[tileOf( x, y, me().z )] & ( BLOCKED | VISIT | GUARDED | WET ) ) && heroAt( x, y, me().z, -1 ) < 0 )
                return true;
        }
        return false;
    }
    HireState worldInnState( const int i )
    {
        int x, y;
        return !w->offered[i]                                                    ? HIRE_NOBODY
               : wanderers() >= WANDERING || crammed() ? HIRE_MANY
               : !someone() || !besideMe( x, y )                          ? HIRE_GATE
               : w->have[GOLD] < HERO_COST                                 ? HIRE_POOR
                                                                          : HIRE_CAN;
    }
    bool worldInnHire( const int i )
    {
        int x, y;
        if ( worldInnState( i ) != HIRE_CAN || !besideMe( x, y ) )
            return false;
        w->have[GOLD] -= HERO_COST;
        Hero & h = w->offer[i];
        h.x = static_cast<uint8_t>( x );
        h.y = static_cast<uint8_t>( y );
        h.z = me().z;
        h.dir = 4;
        lookHero( w->list[addHero( h )] );
        offer( i, false, false );
        makeGround();
        return moved( true );
    }

    /* ---- saved games ---- */
    namespace
    {
        struct State /* what is no list */
        {
            int32_t day, have[RESOURCES], heroes, now, difficulty, beaten;
            uint32_t seeds[5];
            uint8_t player, offered[OFFERS];
            uint32_t placeSeed; /* 0: the places of stage 6 were not there yet */
            uint8_t stage;      /* 7: the keys, the grail, the guarded places; 0: before them */
            uint8_t keys, grail[4];
            uint8_t arts[sizeof artsOut];
            uint8_t outs, bare[8], lossHero; /* from stage 8 on */
            uint8_t unheard, dayFirst;       /* from stage 11 on: the persons */
            Setup setup;
            Came came; /* from stage 12 on */
            uint8_t cheated; /* from stage 13 on, with the heroes' tricks */
        };
        constexpr uint32_t tag( const char ( &s )[5] )
        {
            return static_cast<uint32_t>( s[0] ) | static_cast<uint32_t>( s[1] ) << 8 | static_cast<uint32_t>( s[2] ) << 16 | static_cast<uint32_t>( s[3] ) << 24;
        }
        struct Chunk
        {
            uint32_t name, each, count;
        };
        constexpr uint32_t KIND_BYTES = offsetof( Kind, visit ) + sizeof( Kind::visit ); /* without the sprite */
        constexpr uint32_t DONE = tag( "DONE" );
        constexpr uint32_t eyes( const int p ) /* what this one knows */
        {
            return tag( "EYE0" ) + ( static_cast<uint32_t>( p ) << 24 );
        }

        /* its elements; nullptr: no such piece */
        const uint8_t * pieceOf( const uint8_t * p, const uint32_t n, const uint32_t name, Chunk & to )
        {
            for ( uint32_t at = sizeof( SaveHead ); n >= sizeof to && at <= n - sizeof to; ) {
                memcpy( &to, p + at, sizeof to );
                at += sizeof to;
                const uint64_t bytes = static_cast<uint64_t>( to.each ) * to.count;
                if ( bytes > n - at )
                    break;
                if ( to.name == name )
                    return p + at;
                at += static_cast<uint32_t>( bytes );
            }
            return nullptr;
        }
    }

    bool worldCalm()
    {
        if ( !plays || turning || fights || rising || stalls || queued || place.tells || place.kind || ended || entered >= 0 || met >= 0 )
            return false;
        for ( int i = 0; i < w->heroes; ++i )
            if ( w->list[i].walking )
                return false;
        return true;
    }

    bool worldSave( const MapHead & map, const uint32_t when, const SavePut put )
    {
        if ( !worldCalm() )
            return false;
        uint32_t sum = crc32( 0, nullptr, 0 );
        const auto add = [&]( const void * const from, const uint32_t n ) {
            sum = crc32( sum, static_cast<const Bytef *>( from ), n );
            return put( from, n );
        };
        const auto piece = [&]( const uint32_t name, const void * const from, const uint32_t each, const int count ) {
            const Chunk k = { name, each, static_cast<uint32_t>( count ) };
            return add( &k, sizeof k ) && add( from, each * k.count );
        };
        SaveHead head;
        memset( &head, 0, sizeof head );
        head.magic = SAVE_MAGIC;
        head.version = SAVE_VERSION;
        head.map = map;
        head.day = w->day;
        head.difficulty = static_cast<uint8_t>( difficulty );
        head.player = w->player;
        head.heroes = static_cast<uint8_t>( w->heroes );
        for ( int i = 0; i < towns; ++i )
            head.towns = static_cast<uint8_t>( head.towns + ( town[i].owner == w->player ) );
        head.when = when;
        State s;
        memset( &s, 0, sizeof s );
        s.day = w->day;
        memcpy( s.have, w->have, sizeof s.have );
        s.heroes = w->heroes;
        s.now = w->now;
        s.difficulty = difficulty;
        s.beaten = beaten;
        const uint32_t seeds[5] = { seed, tavernSeed, spellSeed, herdSeed, riseSeed };
        memcpy( s.seeds, seeds, sizeof seeds );
        s.player = w->player;
        s.placeSeed = placeSeed;
        s.stage = 13;
        s.cheated = cheated;
        s.unheard = unheard;
        s.dayFirst = dayFirst;
        s.setup = setup;
        s.came = came;
        s.outs = outs;
        memcpy( s.bare, bare, sizeof bare );
        s.lossHero = lossHero;
        s.keys = seat[person.player].keys;
        memcpy( s.grail, grail, sizeof grail );
        memcpy( s.arts, artsOut, sizeof artsOut );
        for ( int i = 0; i < OFFERS; ++i )
            s.offered[i] = w->offered[i];
        bool ok = add( &head, sizeof head ) && piece( tag( "STAT" ), &s, sizeof s, 1 ) && piece( tag( "HERO" ), w->list, sizeof( Hero ), MOST_HEROES + 1 )
                  && piece( tag( "OFFR" ), w->offer, sizeof( Hero ), OFFERS ) && piece( tag( "TOWN" ), town, sizeof( Town ), towns )
                  && piece( tag( "THNG" ), m->thing, sizeof( Thing ), m->things ) && piece( tag( "BEEN" ), been, sizeof( Been ), beens )
                  && piece( tag( "POST" ), post, sizeof( Post ), posts ) && piece( tag( "HOLE" ), hole, 3, holes ) && piece( tag( "BOAT" ), boat, sizeof( WorldBoat ), boats )
                  && piece( tag( "SEEN" ), seen, 1, ( m->size * m->size * m->levels + 7 ) / 8 ) && piece( tag( "SEAT" ), seat, sizeof seat[0], 8 )
                  && piece( tag( "KEPT" ), kept, sizeof( Kept ), KEPT ) && ( !several() || piece( tag( "INNS" ), inns, sizeof( Tavern ), 8 ) );
        if ( const uint8_t * const g = reinterpret_cast<const uint8_t *>( gift ); std::any_of( g, g + sizeof gift, []( const uint8_t n ) { return n; } ) )
            ok = ok && piece( tag( "GIFT" ), gift, sizeof gift[0], 8 );
        if ( marching )
            ok = ok && piece( tag( "CAMP" ), &crusade, sizeof crusade, 1 ) && piece( tag( "VETS" ), veteran, sizeof( Veteran ), veterans );
        for ( int p = 0; p < 8; ++p )
            if ( p != person.player && sights[p] )
                ok = ok && piece( eyes( p ), sights[p], 1, ( m->size * m->size * m->levels + 7 ) / 8 );
        const Chunk k = { tag( "KIND" ), KIND_BYTES, static_cast<uint32_t>( m->kinds ) };
        ok = ok && add( &k, sizeof k );
        for ( int i = 0; i < m->kinds && ok; ++i )
            ok = add( &m->kind[i], KIND_BYTES );
        const Chunk end = { DONE, sizeof sum, 1 };
        ok = ok && add( &end, sizeof end );
        return ok && put( &sum, sizeof sum );
    }

    bool saveRight( const SaveHead & h )
    {
        return h.magic == SAVE_MAGIC && h.version == SAVE_VERSION && !h.map.file[sizeof h.map.file - 1] && !h.map.name[sizeof h.map.name - 1];
    }

    bool worldLoad( const uint8_t * const p, const uint32_t n )
    {
        SaveHead head;
        Chunk stat, heroes, offers, places, things, kinds, learnt, known, armies, dug, fleet, seats, those, end;
        lastError = "this is no saved game, or the file is spoiled";
        if ( n < sizeof head + sizeof end + 4 )
            return false;
        memcpy( &head, p, sizeof head );
        uint32_t sum;
        memcpy( &sum, p + n - 4, 4 );
        if ( !saveRight( head ) || crc32( crc32( 0, nullptr, 0 ), p, n - 4 ) != sum )
            return false;
        const uint8_t * const s = pieceOf( p, n, tag( "STAT" ), stat ), * const h = pieceOf( p, n, tag( "HERO" ), heroes ), * const o = pieceOf( p, n, tag( "OFFR" ), offers ),
                      * const t = pieceOf( p, n, tag( "TOWN" ), places ), * const g = pieceOf( p, n, tag( "THNG" ), things ), * const k = pieceOf( p, n, tag( "KIND" ), kinds ),
                      * const b = pieceOf( p, n, tag( "BEEN" ), learnt ), * const e = pieceOf( p, n, tag( "SEEN" ), known ),
                      * const a = pieceOf( p, n, tag( "POST" ), armies ), * const d = pieceOf( p, n, tag( "HOLE" ), dug ),
                      * const f = pieceOf( p, n, tag( "BOAT" ), fleet ), * const c = pieceOf( p, n, tag( "SEAT" ), seats ), * const r = pieceOf( p, n, tag( "KEPT" ), those );
        if ( !s || !h || !o || !t || !g || !k || !b || !pieceOf( p, n, DONE, end ) )
            return false;
        lastError = "the game was saved by a newer version";
        if ( stat.each > sizeof( State ) || heroes.each > sizeof( Hero ) || offers.each > sizeof( Hero ) || places.each > sizeof( Town ) || things.each > sizeof( Thing )
             || kinds.each != KIND_BYTES || learnt.each > sizeof( Been ) || heroes.count > MOST_HEROES + 1 || offers.count > OFFERS || learnt.count > BEEN
             || ( a && ( armies.each != sizeof( Post ) || armies.count > POSTS ) ) || ( d && ( dug.each != 3 || dug.count > HOLES ) ) || ( f && ( fleet.each != sizeof( WorldBoat ) || fleet.count > BOATS ) )
             || ( c && ( seats.each != sizeof seat[0] || seats.count != 8 ) ) || ( r && ( those.each != sizeof( Kept ) || those.count > KEPT ) ) || !c != !r )
            return false;
        Chunk rooms;
        const uint8_t * const q = pieceOf( p, n, tag( "INNS" ), rooms );
        if ( q && ( rooms.each != sizeof( Tavern ) || rooms.count != 8 ) )
            return false;
        lastError = "the map is not the one the game was saved on";
        const uint32_t before = static_cast<uint32_t>( ofMap + SPARE_THINGS ); /* any newcomers */
        if ( !plays || things.count + ( c ? 0 : SPARE_THINGS ) < before || things.count > before + ( c ? NEWCOMERS : -SPARE_THINGS ) || places.count != static_cast<uint32_t>( towns )
             || ( e && ( known.each != 1 || known.count != static_cast<uint32_t>( m->size * m->size * m->levels + 7 ) / 8 ) ) )
            return false;
        const auto copy = [&]( void * const to, const uint32_t each, const uint8_t * from, const Chunk & a ) {
            for ( uint32_t i = 0; i < a.count; ++i, from += a.each ) {
                uint8_t * const q = static_cast<uint8_t *>( to ) + i * each;
                memset( q, 0, each );
                memcpy( q, from, a.each );
            }
        };
        State now;
        copy( &now, sizeof now, s, stat );
        lastError = "this is no saved game, or the file is spoiled";
        if ( now.heroes < 0 || now.heroes > MOST_HEROES || now.now < 0 || now.now > MOST_HEROES || now.player > 7 || ( now.stage >= 11 && now.player != person.player ) )
            return false;
        for ( uint32_t i = 0; i < things.count; ++i ) {
            Thing a = {};
            memcpy( &a, g + i * things.each, std::min<uint32_t>( things.each, sizeof a ) );
            if ( a.kind >= kinds.count )
                return false;
        }
        while ( static_cast<uint32_t>( m->kinds ) < kinds.count )
            if ( m->addKind( Kind() ) < 0 ) {
                lastError = "no memory for the saved game";
                return false;
            }
        lastError = nullptr;
        m->kinds = static_cast<int>( kinds.count );
        copy( m->kind, sizeof( Kind ), k, kinds );
        m->things = std::max( m->things, static_cast<int>( things.count ) );
        for ( uint32_t i = before; i < things.count; ++i ) {
            copy( m->thing + i, sizeof( Thing ), g + i * things.each, { things.name, things.each, 1 } );
            m->thing[i].extra = NO_EXTRA;
        }
        for ( uint32_t i = 0; i < std::min( things.count, before ); ++i ) { /* the number of its extra is this program's own reading of the map */
            const uint16_t extra = m->thing[i].extra, amount = m->thing[i].amount;
            const uint8_t temper = m->thing[i].temper; /* it does not change either */
            copy( m->thing + i, sizeof( Thing ), g + i * things.each, { things.name, things.each, 1 } );
            m->thing[i].extra = extra;
            m->thing[i].temper = temper;
            if ( !now.placeSeed && placed( m->kind[m->thing[i].kind].id ) )
                m->thing[i].amount = amount; /* as at the beginning */
            if ( now.stage < 7 && abandoned( m->kind[m->thing[i].kind] ) )
                m->thing[i].amount = amount;
            if ( m->kind[m->thing[i].kind].id == BURIED || m->kind[m->thing[i].kind].id == VESSEL )
                m->thing[i].z = NOWHERE;
        }
        copy( town, sizeof( Town ), t, places );
        copy( w->list, sizeof( Hero ), h, heroes );
        copy( w->offer, sizeof( Hero ), o, offers );
        copy( been, sizeof( Been ), b, learnt );
        beens = static_cast<int>( learnt.count );
        if ( a ) { /* else those of the map stay */
            copy( post, sizeof( Post ), a, armies );
            posts = static_cast<int>( armies.count );
        }
        holes = 0;
        if ( d ) {
            memcpy( hole, d, dug.count * 3 );
            holes = static_cast<int>( dug.count );
        }
        if ( f ) { /* else those of the map stay */
            memcpy( boat, f, fleet.count * sizeof( WorldBoat ) );
            boats = static_cast<int>( fleet.count );
        }
        seat[now.player].keys = now.keys;
        if ( now.stage >= 7 ) {
            memcpy( grail, now.grail, sizeof grail );
            memcpy( artsOut, now.arts, sizeof artsOut );
        }
        memset( bare, 0, sizeof bare );
        if ( now.stage >= 8 ) {
            outs = now.outs;
            for ( int p = 0; p < 8; ++p ) /* games saved before they lost what they had */
                if ( outs >> p & 1 )
                    unclaim( p );
            memcpy( bare, now.bare, sizeof bare );
            lossHero = now.lossHero;
        }
        else if ( lossHero != 255 && ( lossThing == NO_EXTRA || m->thing[lossThing].extra == NO_EXTRA || m->extra[m->thing[lossThing].extra].hero > 155 ) )
            lossHero = 255; /* who he was is not known */
        if ( now.stage >= 11 ) {
            unheard = now.unheard;
            dayFirst = now.dayFirst & 7;
        }
        else
            unheard = 0;
        if ( now.stage >= 12 )
            came = now.came;
        else
            cameNone();
        if ( q )
            memcpy( inns, q, sizeof inns );
        cheated = now.stage >= 13 ? now.cheated : 0;
        if ( now.stage < 13 ) { /* there was nothing in that byte */
            for ( Hero & a : w->list )
                a.tricks = 0;
            for ( Hero & a : w->offer )
                a.tricks = 0;
            for ( Tavern & i : inns )
                for ( Hero & a : i.offer )
                    a.tricks = 0;
        }
        memset( gift, 0, sizeof gift );
        Chunk given;
        if ( const uint8_t * const from = pieceOf( p, n, tag( "GIFT" ), given ); from && given.each == sizeof gift[0] && given.count == 8 )
            memcpy( gift, from, sizeof gift );
        for ( int i = 0; i < beens; ++i )
            if ( been[i].hero == 255 )
                been[i].hero = static_cast<uint8_t>( 240 + now.player );
        ended = wished = GOES_ON;
        judged.day = -1;
        spare.thing = NO_EXTRA;
        w->day = now.day;
        memcpy( w->have, now.have, sizeof w->have );
        w->heroes = now.heroes;
        w->now = now.now;
        w->player = now.player;
        for ( int i = 0; i < OFFERS; ++i )
            w->offered[i] = now.offered[i] != 0;
        w->message[0] = 0;
        w->messageMs = 0;
        difficulty = std::max<int>( 0, std::min<int>( now.difficulty, 4 ) );
        beaten = now.beaten;
        seed = now.seeds[0];
        tavernSeed = now.seeds[1];
        spellSeed = now.seeds[2];
        herdSeed = now.seeds[3];
        riseSeed = now.seeds[4];
        if ( now.placeSeed )
            placeSeed = now.placeSeed;
        memset( standsAs, 0xFF, sizeof standsAs );
        for ( Kept & k : kept )
            k.player = 255;
        if ( c ) {
            memcpy( seat, c, sizeof seat );
            copy( kept, sizeof( Kept ), r, those );
            for ( Kept & k : kept )
                if ( now.stage < 13 )
                    k.hero[WAY + offsetof( Hero, tricks ) - BEHIND] = 0;
            for ( Kept & k : kept )
                if ( k.player < 8 && k.thing != NO_EXTRA && k.thing >= m->things )
                    k.player = 255;
        }
        for ( int i = 0; i < 8; ++i )
            if ( Chunk o; sights[i] && i != person.player )
                if ( const uint8_t * const from = pieceOf( p, n, eyes( i ), o ); from && o.each == 1 && o.count == static_cast<uint32_t>( m->size * m->size * m->levels + 7 ) / 8 )
                    memcpy( sights[i], from, o.count );
        countHomes();
        entered = met = -1;
        fights = arrived = rising = stalls = false;
        place.tells = deaf = false;
        place.kind = 0;
        queued = 0;
        ++changes;
        const int bits = ( m->size * m->size * m->levels + 7 ) / 8;
        memset( seen, 0, bits );
        if ( e )
            memcpy( seen, e, bits );
        else /* the game is older than the darkness: what is seen from all that he has */
            lookAround();
        if ( !c ) { /* the others did not play then */
            spareThings( false );
            for ( int i = 0; i < 8; ++i )
                if ( playing( i ) )
                    memset( sights[i], 0, bits );
            keepRivals();
            for ( int i = 0; i < 8; ++i )
                if ( playing( i ) ) {
                    sitDown( i );
                    lookAround();
                    standUp();
                }
        }
        makeGround();
        return true;
    }
}

#include "realm.inc"

#include "yards.inc"

#include "rivals.inc"

#include "past.inc"

#include "seats.inc"

#include "march.inc"

#include "cheats.inc"
