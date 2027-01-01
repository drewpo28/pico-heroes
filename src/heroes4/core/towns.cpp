/*
 * pico-heroes - see h4.h: the towns' rules. What is built and what it needs, the creatures who wait there, the garrison and the army
 * at the gate, the tavern, the shipyard. The prices are those of the game's tables, the needs those of its list of the town trees.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "table.h"
#include "sound.h"

#include <algorithm>
#include <cstdlib>

namespace h4
{
    namespace
    {
        constexpr int WEEK = 7;
        constexpr uint32_t ONE = 700; /* of a pool: a creature, by a hundredth of a seventh */
        constexpr uint32_t PORTAL_FIRST = 350, PORTAL_DAILY = 100; /* experience */
        const char * const WORDS[BUILDINGS] = { "village hall", "town hall", "city hall", "fort", "citadel", "castle", "shipyard", "caravan", "prison", "tavern", "blacksmith", "grail",
                                                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                                "mage guild 1", "mage guild 2", "mage guild 3", "mage guild 4", "mage guild 5", nullptr, nullptr,
                                                "seminary", "stables", "abbey", "university", "treasury", "skeleton transformer", "necromancy amplifier", "academy", "training grounds",
                                                "mana vortex", "creature portal", "rainbow", "grove", "breeding pit", "magic dampener", "arena" };
        /* those that only some of the towns have: a bit for each */
        constexpr uint8_t LIFE = 1, ORDER = 2, DEATH = 4, CHAOS = 8, NATURE = 16, MIGHT = 32;
        uint8_t whose( const int b )
        {
            switch ( b ) {
            case SEMINARY:
            case STABLES:
            case ABBEY:
                return LIFE;
            case UNIVERSITY:
            case TREASURY:
                return ORDER;
            case TRANSFORMER:
            case AMPLIFIER:
                return DEATH;
            case ACADEMY:
            case VORTEX:
                return CHAOS;
            case GROUNDS_OF_TRAINING:
                return CHAOS | MIGHT;
            case PORTAL:
            case RAINBOW:
            case GROVE:
                return NATURE;
            case PENS:
            case DAMPENER:
            case ARENA_OF_HONOR:
                return MIGHT;
            default:
                return b >= GUILD && b < LIBRARY + 2 ? 63 & ~MIGHT : 63;
            }
        }
        const char * const DWELLS[TOWNS][DWELLINGS] = {
            { "squire guild", "archery range", "guardhouse", "ballista works", "barracks", "monastary", "knight chapter", "altar of light" },
            { "dwarven mines", "halfling burrow", "golem factory", "mage tower", "golden pavilion", "altar of wishes", "dragon factory", "cloud castle" },
            { "cemetery", "torture chamber", "barrow mound", "kennels", "mansion", "spawn pit", "dragon graveyard", "temple of the damned" },
            { "bandit gen", "orc camp", "statuary garden", "labyrinth", "nightmare", "lava tube", "hydra pond", "dragon cave" },
            { "wolf den", "fae trees", "tiger den", "homestead", "griffin cliffs", "unicorn glade", "funeral pyre", "magic forest" },
            { "berserker", "centaur stables", "nomad camp", "harpy nest", "ogre fort", "cyclops cave", "cliff nest", "behemoth crag" } };
        const char * const LIVES[TOWNS][DWELLINGS] = { { "squire", "crossbowman", "pikeman", "ballista", "crusader", "monk", "champion", "archangel" },
                                                       { "dwarf", "halfling", "gold golem", "mage", "naga", "genie", "dragon golem", "titan" },
                                                       { "skeleton", "imp", "ghost", "cerberus", "vampire", "venom spawn", "bone dragon", "archdevil" },
                                                       { "bandit", "orc", "medusa", "minotaur", "nightmare", "efreet", "hydra", "black dragon" },
                                                       { "wolf", "sprite", "white tiger", "elf", "griffin", "unicorn", "phoenix", "faerie dragon" },
                                                       { "berserker", "centaur", "nomad", "harpy", "ogre mage", "cyclops", "thunderbird", "behemoth" } };
        const char * const CALLED[] = { "leprechaun", "satyr", "air elemental", "earth elemental", "fire elemental", "water elemental", "waspwort", "mantis" };
        /* the magic next to the town's */
        const char * const LIBRARIES[TOWNS][2] = { { "nature library", "order library" }, { "life library", "death library" },   { "order library", "chaos library" },
                                                   { "death library", "nature library" }, { "chaos library", "life library" }, { nullptr, nullptr } };

        /* besides what is so in all towns: a dwelling needs the fort and one of the level before, a higher level of anything the one before */
        const struct
        {
            uint8_t town, building, needs, too;
        } NEEDED[] = { { LIFE, DWELLING + 2, TAVERN, 0 },
                       { LIFE, DWELLING + 3, DWELLING + 1, 0 },
                       { LIFE, DWELLING + 4, SMITHY, 0 },
                       { LIFE, DWELLING + 5, ABBEY, 0 },
                       { LIFE, DWELLING + 6, STABLES, SMITHY },
                       { LIFE, DWELLING + 7, SEMINARY, 0 },
                       { LIFE, SEMINARY, ABBEY, 0 },
                       { LIFE, ABBEY, FORT, 0 },
                       { ORDER, DWELLING + 2, GUILD, 0 },
                       { ORDER, DWELLING + 3, GUILD, 0 },
                       { ORDER, DWELLING + 4, TREASURY, 0 },
                       { ORDER, DWELLING + 5, LIBRARY, 0 },
                       { ORDER, DWELLING + 6, SMITHY, UNIVERSITY },
                       { ORDER, DWELLING + 7, CASTLE, 0 },
                       { ORDER, TREASURY, TOWN_HALL, FORT },
                       { ORDER, UNIVERSITY, FORT, 0 },
                       { DEATH, DWELLING + 2, TRANSFORMER, 0 },
                       { DEATH, DWELLING + 3, DWELLING + 1, 0 },
                       { DEATH, DWELLING + 4, TAVERN, 0 },
                       { DEATH, DWELLING + 5, GUILD, 0 },
                       { DEATH, DWELLING + 6, AMPLIFIER, 0 },
                       { DEATH, DWELLING + 7, LIBRARY + 1, 0 },
                       { DEATH, TRANSFORMER, DWELLING, 0 },
                       { DEATH, AMPLIFIER, FORT, GUILD },
                       { CHAOS, DWELLING + 2, GUILD, 0 },
                       { CHAOS, DWELLING + 3, GROUNDS_OF_TRAINING, 0 },
                       { CHAOS, DWELLING + 4, CARAVAN, 0 },
                       { CHAOS, DWELLING + 5, SMITHY, 0 },
                       { CHAOS, DWELLING + 6, LIBRARY + 1, 0 },
                       { CHAOS, DWELLING + 7, LIBRARY, 0 },
                       { CHAOS, ACADEMY, FORT, 0 },
                       { CHAOS, GROUNDS_OF_TRAINING, FORT, 0 },
                       { CHAOS, VORTEX, GUILD + 1, 0 },
                       { NATURE, DWELLING + 2, GROVE, 0 },
                       { NATURE, DWELLING + 3, SMITHY, 0 },
                       { NATURE, DWELLING + 4, CITADEL, 0 },
                       { NATURE, DWELLING + 5, RAINBOW, 0 },
                       { NATURE, DWELLING + 6, PORTAL, 0 },
                       { NATURE, DWELLING + 7, LIBRARY, 0 },
                       { NATURE, PORTAL, GUILD, 0 },
                       { MIGHT, DWELLING + 2, CARAVAN, 0 },
                       { MIGHT, DWELLING + 3, CITADEL, 0 },
                       { MIGHT, DWELLING + 4, TAVERN, 0 },
                       { MIGHT, DWELLING + 5, GROUNDS_OF_TRAINING, 0 },
                       { MIGHT, DWELLING + 6, CASTLE, 0 },
                       { MIGHT, DWELLING + 7, ARENA_OF_HONOR, SMITHY },
                       { MIGHT, DAMPENER, FORT, 0 },
                       { MIGHT, ARENA_OF_HONOR, FORT, 0 } };

        constexpr uint64_t bit( const int b )
        {
            return uint64_t{ 1 } << b;
        }
        struct Needs
        {
            uint64_t all, any; /* of any one is enough; 0: none */
            int bars;          /* it is built in the place of that one, -1 */
        };
        Needs needsOf( const int type, const int b )
        {
            Needs n{ 0, 0, -1 };
            const auto level = [&]( const int l ) { n.any = bit( DWELLING + l * 2 ) | bit( DWELLING + l * 2 + 1 ); };
            if ( b >= DWELLING && b < DWELLING + DWELLINGS ) {
                n.all = bit( FORT );
                if ( const int l = ( b - DWELLING ) / 2 ) {
                    level( l - 1 );
                    n.bars = DWELLING + ( ( b - DWELLING ) ^ 1 );
                }
            }
            else if ( b == TOWN_HALL || b == CITY_HALL || b == CITADEL || b == CASTLE || ( b > GUILD && b < GUILD + 5 ) )
                n.all = bit( b - 1 );
            else if ( b == CARAVAN || b == SHIPYARD )
                n.all = bit( FORT );
            else if ( b == LIBRARY || b == LIBRARY + 1 )
                n.all = bit( GUILD );
            else if ( b == PORTAL || b == PENS )
                level( 2 );
            for ( const auto & k : NEEDED )
                if ( k.building == b && k.town >> type & 1 ) {
                    n.all |= bit( k.needs ) | ( k.too ? bit( k.too ) : 0 );
                    if ( k.needs >= DWELLING && k.needs < DWELLING + DWELLINGS )
                        n.any = 0; /* it is one of them */
                }
            if ( !n.all && b != VILLAGE_HALL )
                n.all = bit( VILLAGE_HALL );
            return n;
        }

        bool isTown( const Thing & t )
        {
            return ( t.kind == A_TOWN || t.kind == ANY_TOWN ) && t.many < TOWNS;
        }
        const char * const CLASS[11] = { "knight", "priest", "lord", "mage", "death_knight", "necromancer", "thief", "sorcerer", "archer", "druid", "barbarian" };
        const uint8_t FILLS[5] = { 35, 50, 65, 80, 100 };
        /* the places of March::blessed behind those on the map */
        constexpr int ABBEY_BLESSED = 16, RAINBOW_BLESSED = 17;
    }

    const char * World::wordOf( const int type, const int b )
    {
        if ( b < 0 || b >= BUILDINGS || !( whose( b ) >> type & 1 ) )
            return nullptr;
        return b >= DWELLING && b < DWELLING + DWELLINGS ? DWELLS[type][b - DWELLING] : b == LIBRARY || b == LIBRARY + 1 ? LIBRARIES[type][b - LIBRARY] : WORDS[b];
    }

    int World::townOf( const Thing & t ) const
    {
        const uint32_t i = static_cast<uint32_t>( &t - _map->thing );
        for ( int k = 0; k < _towns; ++k )
            if ( _town[k].thing == i )
                return k;
        return -1;
    }

    /* ---- the start ---- */
    bool World::found( const Store & s, const int * const kind )
    {
        Map & m = *_map;
        _town = static_cast<Town *>( bigAlloc( m.sites * sizeof( Town ) + 1 ) );
        _cost = static_cast<uint16_t( * )[MATERIALS]>( bigAlloc( TOWNS * BUILDINGS * sizeof *_cost ) );
        _hired = static_cast<uint8_t *>( bigAlloc( HEROES ) );
        if ( !_town || !_cost || !_hired )
            return false;
        memset( static_cast<void *>( _town ), 0, m.sites * sizeof( Town ) );
        memset( _cost, 0, TOWNS * BUILDINGS * sizeof *_cost );
        memset( _hired, 0, HEROES );
        /* the prices: a heading begins each town */
        Table t( s, "table.buildings" );
        t.row();
        for ( int type = -1; t.row(); ) {
            if ( !t.cell( 0 ).n && t.cell( 1 ).n ) {
                ++type;
                continue;
            }
            for ( int b = 0; b < BUILDINGS && type >= 0 && type < TOWNS && t.cell( 0 ).n; ++b )
                if ( const char * const w = wordOf( type, b ); w && t.cell( 0 ).is( w ) )
                    for ( int k = 0; k < MATERIALS; ++k )
                        _cost[type * BUILDINGS + b][k] = static_cast<uint16_t>( t.number( 2 + k ) );
        }
        const auto creatureOf = [this]( const char * const w ) {
            for ( int c = 0; c < _creatures; ++c )
                if ( !strcasecmp( _creature[c].word, w ) )
                    return static_cast<uint16_t>( c );
            return NONE;
        };
        for ( int k = 0; k < TOWNS; ++k )
            for ( int d = 0; d < DWELLINGS; ++d )
                _live[k][d] = creatureOf( LIVES[k][d] );
        _calls = 0;
        for ( const char * const w : CALLED )
            if ( const uint16_t c = creatureOf( w ); c != NONE )
                _call[_calls++] = c;

        for ( uint32_t i = 0; i < m.sites; ++i ) {
            const Site & from = m.site[i];
            Thing & on = m.thing[from.thing];
            if ( !isTown( on ) )
                continue;
            Town & to = _town[_towns++];
            to.thing = from.thing;
            to.type = static_cast<uint8_t>( on.many );
            to.summons = _calls ? _call[0] : NONE;
            snprintf( to.name, sizeof to.name, "%s", from.name );
            const bool owned = on.owner < PLAYERS;
            uint64_t built = bit( VILLAGE_HALL ) | bit( PRISON ), legal = 0;
            const int fort = on.boat & 3;
            for ( int b = 0; b < BUILDINGS; ++b )
                legal |= wordOf( to.type, b ) ? bit( b ) : 0;
            if ( from.chosen ) {
                uint64_t is = 0, may = 0;
                for ( int k = 0; k < 6; ++k )
                    is |= static_cast<uint64_t>( from.bits[k] ) << k * 8, may |= static_cast<uint64_t>( from.bits[6 + k] ) << k * 8;
                built |= is & legal;
                legal &= may;
            }
            else if ( fort ) {
                built |= bit( FORT ) | bit( DWELLING ) | bit( DWELLING + 1 );
                if ( owned )
                    built |= bit( TAVERN ) | ( to.type == 5 ? 0 : bit( GUILD ) );
            }
            else {
                built |= owned ? bit( TAVERN ) : 0;
                built |= bit( DWELLING + static_cast<int>( chance( 2 ) ) );
            }
            to.legal = legal & ~bit( GRAIL ); /* that one is not bought */
            guilds( to, from.taught ? from.must : nullptr, from.taught ? from.may : nullptr );
            campus( to, m.courseOf( from.thing ) );
            for ( int b = 0; b < BUILDINGS; ++b )
                if ( built >> b & 1 )
                    add( to, b );
            for ( int d = 0; d < DWELLINGS; ++d ) /* a whole week's, not half of it */
                if ( const uint16_t c = _live[to.type][d]; built >> ( DWELLING + d ) & 1 && c != NONE )
                    to.pool[d] = _creature[c].growth * ONE;
            memcpy( to.stack, from.stack, sizeof to.stack );
            ready( to.stack, owned && kind[on.owner] >= 0 ? kind[on.owner] : to.type );
            if ( from.held )
                continue;
            /* nobody said who is inside: the first creatures of the town */
            for ( Stack & k : to.stack )
                k = { NONE, 0 };
            const int one = static_cast<int>( chance( 2 ) );
            for ( int d = 0; d < 2; ++d )
                if ( const uint16_t c = _live[to.type][d]; c != NONE && ( fort || !owned || d == one ) )
                    into( to.stack, c, std::max<int>( _creature[c].growth, 1 ) );
            if ( const uint16_t c = _live[to.type][2 + chance( 2 )]; fort && !owned && c != NONE )
                into( to.stack, c, std::max<int>( _creature[c].growth, 1 ) );
        }
        /* names the map does not give, each once while there are others */
        static const char * const NAMES[TOWNS] = { "Life_Town", "Order_Town", "Death_Town", "Chaos_Town", "Nature_Town", "Might_Town" };
        uint64_t used[TOWNS] = {};
        Table names( s, "table.random_names" );
        for ( int i = 0; i < _towns; ++i ) {
            Town & to = _town[i];
            if ( to.name[0] )
                continue;
            for ( int turn = 0; turn < 2 && !to.name[0]; ++turn ) {
                uint32_t n = 0;
                int k = 0, is = -1;
                for ( names.again(); names.row(); )
                    if ( names.cell( 0 ).is( NAMES[to.type] ) ) {
                        if ( k < 64 && !( used[to.type] >> k & 1 ) && !chance( ++n ) ) {
                            copy( to.name, sizeof to.name, names.cell( 1 ) );
                            is = k;
                        }
                        ++k;
                    }
                used[to.type] = is < 0 ? 0 : used[to.type] | uint64_t{ 1 } << is;
            }
        }
        return true;
    }

    /* after the ways are known: a shipyard without water is of no use */
    void World::moor()
    {
        for ( int i = 0; i < _towns; ++i )
            if ( Spot to{}; !shipAt( i, to ) )
                _town[i].legal &= ~bit( SHIPYARD );
    }

    /* ---- building ---- */
    void World::add( Town & t, const int b )
    {
        t.built |= bit( b );
        if ( b >= DWELLING && b < DWELLING + DWELLINGS ) {
            const uint16_t c = _live[t.type][b - DWELLING];
            t.pool[b - DWELLING] = c == NONE ? 0 : ( _creature[c].growth + 1u ) / 2 * ONE;
        }
        else if ( b == PORTAL )
            t.pool[SUMMONED] = PORTAL_FIRST * ONE;
        Thing & on = _map->thing[t.thing];
        const uint8_t walls = b == FORT ? 1 : b == CITADEL ? 2 : b == CASTLE ? 3 : 0;
        if ( walls <= ( on.boat & 3 ) )
            return;
        on.boat = static_cast<uint8_t>( ( on.boat & ~3 ) | walls );
        if ( !_view )
            return;
        const uint32_t * const end = _map->model + _map->models;
        const uint32_t * const is = std::find( static_cast<const uint32_t *>( _map->model ), end, walled( on, walls ) );
        if ( is != end ) /* a game an earlier version saved does not know it */
            looks( on, static_cast<uint16_t>( is - _map->model ) );
    }

    /* whether it can ever be: what is forbidden takes along what needs it */
    bool World::possible( const Town & t, const int b, const uint64_t asked ) const
    {
        if ( t.built >> b & 1 )
            return true;
        if ( !( t.legal >> b & 1 ) || asked >> b & 1 )
            return false;
        const Needs n = needsOf( t.type, b );
        if ( n.bars >= 0 && t.built >> n.bars & 1 )
            return false;
        bool one = !n.any;
        for ( int k = 0; k < BUILDINGS; ++k ) {
            if ( n.all >> k & 1 && !possible( t, k, asked | bit( b ) ) )
                return false;
            one = one || ( n.any >> k & 1 && possible( t, k, asked | bit( b ) ) );
        }
        return one;
    }

    May World::may( const int town, const int b ) const
    {
        const Town & t = _town[town];
        if ( t.built >> b & 1 )
            return BUILT;
        if ( !wordOf( t.type, b ) || !possible( t, b, 0 ) )
            return NEVER;
        const uint8_t owner = where( t ).owner;
        if ( owner != me )
            return FOREIGN;
        const Needs n = needsOf( t.type, b );
        if ( ( t.built & n.all ) != n.all || ( n.any && !( t.built & n.any ) ) )
            return NEEDS;
        if ( t.today )
            return TODAY;
        for ( int k = 0; k < MATERIALS; ++k )
            if ( funds[owner][k] < costOf( t.type, b )[k] )
                return POOR;
        return MAY;
    }

    bool World::build( const int town, const int b )
    {
        if ( may( town, b ) != MAY )
            return false;
        Town & t = _town[town];
        for ( int k = 0; k < MATERIALS; ++k )
            gain( me, k, -static_cast<int32_t>( costOf( t.type, b )[k] ) );
        add( t, b );
        if ( me == eye )
            sound( "miscellaneous.town_build" );
        t.today = 1;
        if ( b == FORT || b == CITADEL || b == CASTLE )
            ++owns; /* the panel shows its walls */
        return true;
    }

    int World::refuge( const int player, Exit * const why ) const
    {
        constexpr int NEAR = 10; /* cells: there the enemy would be at once */
        int best = -1, least = 0;
        Exit is = NO_TOWN;
        const Spot at = chosen >= 0 ? _army[chosen].at : Spot{};
        for ( int i = 0; i < _towns; ++i )
            if ( const Thing & t = where( _town[i] ); player < PLAYERS && t.owner < PLAYERS && friends( t.owner, player ) ) {
                const int r = t.row - at.row, c = t.column - at.column, far = r * r + c * c;
                Spot to{};
                if ( t.level == at.level && far < NEAR * NEAR )
                    is = is == NO_TOWN ? TOO_CLOSE : is;
                else if ( !exitOf( t, false, to ) )
                    is = SHUT_IN;
                else if ( best < 0 || far < least )
                    best = i, least = far;
            }
        if ( why )
            *why = best < 0 ? is : EXITS;
        return best;
    }
    bool World::phrase( const char * const key, char * const to, const uint32_t room ) const
    {
        to[0] = 0;
        if ( _mute )
            return false;
        for ( Table t( *_store, "strings.text" ); t.row(); )
            if ( t.cell( 0 ).is( key ) ) {
                copy( to, room, t.cell( 1 ) );
                return true;
            }
        return false;
    }

    const char * World::spoken( const char * const word, const bool man, char * const to, const uint32_t room ) const
    {
        static const struct
        {
            const char *word, *his, *her, *hers; /* her key in the game's list: "her" is there twice */
        } SAID[] = { { "%he", "he", "she", "she" }, { "%his", "his", "her", "her" }, { "%him", "him", "her", "her.accusative" }, { "%himself", "himself", "herself", "herself" } };
        to[0] = 0;
        for ( const auto & k : SAID )
            if ( !strcasecmp( word, k.word ) ) {
                char key[24];
                snprintf( key, sizeof key, "%s.hero", man ? k.his : k.hers );
                if ( !phrase( key, to, room ) || !to[0] )
                    snprintf( to, room, "%s", man ? k.his : k.her );
                const uint8_t c = static_cast<uint8_t>( to[0] );
                if ( word[1] == 'H' && ( ( c >= 'a' && c <= 'z' ) || c >= 0xE0 ) ) /* the same distance in Latin and in Windows-1251 */
                    to[0] = static_cast<char>( c - 32 );
            }
        return to;
    }
    void World::speaks( char * const text, const uint32_t room, const bool man ) const
    {
        char s[24];
        for ( const char * const word : { "%himself", "%Himself", "%he", "%his", "%him", "%He", "%His", "%Him" } )
            if ( strstr( text, word ) )
                replaced( text, room, word, spoken( word, man, s, sizeof s ) );
    }
    const char * World::colour( const int player, char * const to, const uint32_t room ) const
    {
        char key[16];
        snprintf( key, sizeof key, "%s.color", colour( player ) );
        key[0] = static_cast<char>( key[0] + 32 );
        if ( !phrase( key, to, room ) )
            snprintf( to, room, "%s", colour( player ) );
        return to;
    }
    const char * World::person( const int player, char * const to, const uint32_t room ) const
    {
        if ( player < 0 || player >= PLAYERS || !setup.name[player][0] || !human( player ) )
            return colour( player, to, room );
        snprintf( to, room, "%s", setup.name[player] );
        return to;
    }
    const char * World::side( const int alignment, char * const to, const uint32_t room ) const
    {
        static const char * const KEY[TOWNS] = { "life.town", "order.town", "death.town", "chaos.town", "nature.town", "might.town" };
        to[0] = 0;
        if ( alignment >= 0 && alignment < TOWNS )
            phrase( KEY[alignment], to, room );
        return to;
    }

    void World::titleOf( const int type, const int b, char * const to, const uint32_t room, char * const help, const uint32_t helpRoom ) const
    {
        to[0] = 0;
        if ( help )
            help[0] = 0;
        const char * const w = wordOf( type, b );
        Table t( *_store, "table.buildings" );
        t.row();
        for ( int k = -1; w && t.row(); )
            if ( !t.cell( 0 ).n && t.cell( 1 ).n )
                ++k;
            else if ( k == type && t.cell( 0 ).is( w ) ) {
                copy( to, room, t.cell( 1 ) );
                for ( size_t n = strlen( to ); n && to[n - 1] == ' '; )
                    to[--n] = 0;
                if ( help )
                    copy( help, helpRoom, t.cell( 9 ) );
                return;
            }
    }

    void World::needs( const int town, const int b, char * const to, const uint32_t room ) const
    {
        const Town & t = _town[town];
        const Needs n = needsOf( t.type, b );
        const uint64_t all = n.all & ~t.built;
        const bool any = n.any && !( t.built & n.any );
        if ( t.built >> b & 1 || ( !all && !any ) ) {
            phrase( t.built >> b & 1 ? "" : "all_requirements_met.town_build", to, room );
            return;
        }
        phrase( "requires.town_build", to, room );
        size_t at = strlen( to );
        bool first = true;
        const auto put = [&]( const int k, const char * const between ) {
            char name[40];
            titleOf( t.type, k, name, sizeof name );
            at = std::min<size_t>( room - 1, at + snprintf( to + at, room - at, "%s%s", first ? "" : between, name ) );
            first = false;
        };
        for ( int k = 0; k < BUILDINGS; ++k )
            if ( all >> k & 1 )
                put( k, ", " );
        if ( any ) {
            char word[16], either[24];
            phrase( "or.town_build", word, sizeof word );
            snprintf( either, sizeof either, " %s ", word );
            const char * between = ", ";
            for ( int k = 0; k < BUILDINGS; ++k )
                if ( n.any >> k & 1 )
                    put( k, between ), between = either;
        }
    }

    /* ---- who waits there ---- */
    int World::livesIn( const int town, const int d ) const
    {
        if ( town & SITE ) {
            const uint16_t is = _state[town & ~SITE].what[0];
            return is == NONE ? -1 : is;
        }
        const Town & t = _town[town];
        const uint16_t c = d == SUMMONED ? t.summons : _live[t.type][d];
        return c == NONE || !( t.built >> ( d == SUMMONED ? int( PORTAL ) : DWELLING + d ) & 1 ) ? -1 : c;
    }
    int World::waiting( const int town, const int d ) const
    {
        const int c = livesIn( town, d );
        if ( c < 0 )
            return 0;
        if ( town & SITE )
            return _state[town & ~SITE].many;
        const uint32_t n = _town[town].pool[d] / ONE;
        return static_cast<int>( std::min<uint32_t>( d == SUMMONED ? n / std::max<int>( _creature[c].experience, 1 ) : n, 9999 ) );
    }
    int World::growth( const int town, const int d, const int fine ) const
    {
        const int c = livesIn( town, d );
        if ( c < 0 )
            return 0;
        if ( d == SUMMONED )
            return static_cast<int>( PORTAL_DAILY * WEEK / std::max<int>( _creature[c].experience, 1 ) );
        int more = _town[town].built >> PENS & 1 ? 50 : 0;
        const uint8_t owner = where( _town[town] ).owner;
        for ( int i = 0; i < _towns; ++i ) /* the grail of Might */
            if ( _town[i].type == 5 && _town[i].built >> GRAIL & 1 && ( i == town || ( owner < PLAYERS && where( _town[i] ).owner == owner ) ) )
                more += i == town ? 100 : 25;
        if ( const int lord = governor( town ); lord >= 0 )
            more += 10 * _map->hero[lord].skill[skill::NOBILITY];
        if ( const int level = _creature[c].level; level >= 1 && level <= 4 ) /* the statue of legion, or a part of it, in the town or before the gate */
            for ( const Stack * const s : { _town[town].stack, gateOf( town ) >= 0 ? _army[gateOf( town )].stack : nullptr } )
                for ( int i = 0; s && i < STACKS; ++i )
                    if ( s[i].what != NONE && s[i].what & HERO )
                        more += boon( s[i].what & ~HERO, B_GROWS + level - 1 );
        return _creature[c].growth * ( 100 + more ) / fine;
    }
    void World::summon( const int town, const int creature )
    {
        for ( int i = 0; i < _calls; ++i )
            if ( _call[i] == creature )
                _town[town].summons = static_cast<uint16_t>( creature );
    }

    bool World::roomFor( const int town, const int creature ) const
    {
        for ( const Stack & s : hirersOf( town ) )
            if ( s.what == NONE || ( s.what == creature && !( creature & HERO ) ) )
                return true;
        return false;
    }
    /* a hero who does the hiring may have a purse for it */
    void World::prices( const int town, const int creature, uint16_t ( &to )[MATERIALS] ) const
    {
        const int gate = town & SITE ? -1 : gateOf( town ), less = std::max( boonOf( hirersOf( town ), B_THRIFT ), gate < 0 ? 0 : boonOf( _army[gate].stack, B_THRIFT ) );
        for ( int k = 0; k < MATERIALS; ++k )
            to[k] = static_cast<uint16_t>( _creature[creature].cost[k] - _creature[creature].cost[k] * less / 100 );
    }
    int World::payable( const int town, const int d ) const
    {
        const int c = livesIn( town, d );
        if ( c < 0 || ( town & SITE ? _map->thing[_map->place[town & ~SITE].thing] : where( _town[town] ) ).owner != me || !roomFor( town, c ) )
            return 0;
        int n = waiting( town, d );
        uint16_t price[MATERIALS];
        prices( town, c, price );
        for ( int k = 0; k < MATERIALS; ++k )
            if ( price[k] )
                n = std::min<int>( n, funds[me][k] / price[k] );
        return n;
    }
    bool World::into( Stack ( &s )[STACKS], const uint16_t what, const int n ) const
    {
        Stack * to = nullptr;
        for ( Stack & k : s )
            if ( k.what == what && !( what & HERO ) ) {
                k.many = static_cast<uint16_t>( std::min( k.many + n, 65535 ) );
                return true;
            }
            else if ( k.what == NONE && !to )
                to = &k;
        if ( to )
            *to = { what, static_cast<uint16_t>( n ) };
        return to != nullptr;
    }
    bool World::hire( const int town, const int d, const int n )
    {
        if ( n < 1 || n > payable( town, d ) )
            return false;
        const int c = livesIn( town, d );
        uint16_t price[MATERIALS];
        prices( town, c, price );
        if ( town & SITE ) {
            State & s = _state[town & ~SITE];
            const bool sent = _convoys && _convoys->town >= 0;
            into( sent ? _convoys->load : _army[chosen].stack, static_cast<uint16_t>( c ), n );
            s.many = static_cast<uint16_t>( s.many - n );
            if ( !sent )
                joined();
        }
        else {
            Town & t = _town[town];
            into( t.stack, static_cast<uint16_t>( c ), n );
            t.pool[d] -= n * ONE * ( d == SUMMONED ? std::max<int>( _creature[c].experience, 1 ) : 1 );
        }
        for ( int k = 0; k < MATERIALS; ++k )
            gain( me, k, -static_cast<int32_t>( price[k] ) * n );
        return true;
    }
    bool World::hireAll( const int town ) /* the highest level first, the portal last */
    {
        bool some = false;
        for ( int k = DWELLINGS; k >= 0; --k )
            some = hire( town, k ? k - 1 : SUMMONED, payable( town, k ? k - 1 : SUMMONED ) ) || some;
        return some;
    }

    /* ---- the morning ---- */
    uint32_t World::progress( const Town & t ) const
    {
        int all[3] = {}, built[3] = {};
        for ( int b = 0; b < BUILDINGS; ++b ) {
            if ( !( t.legal >> b & 1 ) || b == GRAIL || b == SHIPYARD || b == FORT || b == CITADEL || b == CASTLE )
                continue;
            const int k = ( b >= DWELLING && b < DWELLING + DWELLINGS ) || b == PORTAL ? 2 : b >= GUILD && b < LIBRARY + 2 ? 1 : 0;
            ++all[k];
            built[k] += t.built >> b & 1;
        }
        all[2] = std::min( all[2], 6 ); /* of two dwellings only one can be built */
        uint32_t is = 0;
        for ( int k = 0; k < 3; ++k )
            is |= static_cast<uint32_t>( all[k] ? std::min( 100, 100 * built[k] / all[k] ) : 0 ) << 8 * k;
        return is;
    }
    int World::payOf( const Town & t ) const
    {
        return ( t.built >> CITY_HALL & 1 ? 1000 : t.built >> TOWN_HALL & 1 ? 750 : 500 ) + ( t.built >> GRAIL & 1 ? 3000 : 0 );
    }
    void World::grow()
    {
        /* the interest is that of what was there before the income */
        for ( int i = 0; i < _towns; ++i )
            if ( const uint8_t owner = where( _town[i] ).owner; owner < PLAYERS && _town[i].built >> TREASURY & 1 )
                gain( owner, GOLD, static_cast<int32_t>( funds[owner][GOLD] * int64_t{ 137 } / 10000 ) );
        for ( int i = 0; i < _towns; ++i ) {
            Town & t = _town[i];
            const uint8_t owner = where( t ).owner;
            t.today = t.spent = 0;
            t.tavern -= t.tavern > 0;
            t.vortex -= t.vortex > 0;
            if ( t.built >> PORTAL & 1 ) {
                t.pool[SUMMONED] += PORTAL_DAILY * ONE;
                if ( owner >= PLAYERS && day % 10 == 0 && _calls )
                    t.summons = _call[chance( static_cast<uint32_t>( _calls ) )];
            }
            if ( owner < PLAYERS ) {
                gain( owner, GOLD, payOf( t ) );
                for ( int d = 0; d < DWELLINGS; ++d )
                    if ( livesIn( i, d ) >= 0 )
                        t.pool[d] = std::min<uint32_t>( t.pool[d] + growth( i, d, 1 ) * ONE / ( 100 * WEEK ), 9999 * ONE );
            }
            else
                for ( int d = 0; d <= DWELLINGS; ++d ) { /* they go inside until twice as many are there as still wait */
                    const int c = livesIn( i, d );
                    int have = 0;
                    for ( const Stack & s : t.stack )
                        have += c >= 0 && s.what == c ? s.many : 0;
                    const int go = c < 0 ? 0 : ( 2 * waiting( i, d ) - have ) / 3;
                    if ( go > 0 && into( t.stack, static_cast<uint16_t>( c ), go ) )
                        t.pool[d] -= go * ONE * ( d == SUMMONED ? std::max<int>( _creature[c].experience, 1 ) : 1 );
                }
            /* a night under the roof of the guild, or before the gate */
            if ( t.built >> GUILD & 1 )
                for ( int row = 0; row < 2; ++row )
                    if ( const Stack * const s = rowOf( i, row, false ); s && ( !row || owner == _army[gateOf( i )].owner ) )
                        for ( int k = 0; k < STACKS; ++k )
                            if ( s[k].what != NONE && s[k].what & HERO ) {
                                Deeds & h = _deeds[s[k].what & ~HERO];
                                h.points = std::max<int16_t>( h.points, static_cast<int16_t>( mostPoints( s[k].what & ~HERO ) ) );
                            }
        }
    }

    /* ---- the garrison and the army at the gate ---- */
    int World::gateOf( const int town ) const
    {
        const Thing & t = where( _town[town] );
        const Head * const h = _view ? _view->headOf( t ) : nullptr;
        const int owner = guests( town ) ? me : t.owner;
        int is = -1;
        for ( int i = 0; h && i < _armies; ++i ) {
            const Army & a = _army[i];
            if ( !a.there || a.empty() || a.owner != owner || a.boat != 255 || a.at.level != t.level || a.at.row < t.row - 1 || a.at.row > t.row + h->rows || a.at.column < t.column - 1 || a.at.column > t.column + h->columns )
                continue;
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                const Spot in{ static_cast<int16_t>( a.at.row + ROW_BY[d] ), static_cast<int16_t>( a.at.column + COLUMN_BY[d] ), t.level, false };
                if ( Ways::enters( t, *h, in ) && _ways.entry( a.at, d ) && ( is < 0 || i == chosen ) )
                    is = i;
            }
        }
        return is;
    }
    Stack World::stackOf( const int town, const int row, const int slot ) const
    {
        if ( town == PAIR )
            return _pair[row] < 0 ? Stack{ NONE, 0 } : _army[_pair[row]].stack[slot];
        if ( town & SITE )
            return !row ? _map->band[_map->place[town & ~SITE].band].stack[slot] : row > 1 || _lodger < 0 ? Stack{ NONE, 0 } : _army[_lodger].stack[slot];
        if ( row == 2 )
            return _convoys ? _convoys->load[slot] : Stack{ NONE, 0 };
        const int at = row ? gateOf( town ) : 0;
        return at < 0 ? Stack{ NONE, 0 } : row ? _army[at].stack[slot] : _town[town].stack[slot];
    }
    int World::newArmy()
    {
        int i = 0;
        while ( i < _armies && _army[i].there )
            ++i;
        if ( i == _room )
            return -1;
        _armies = std::max( _armies, i + 1 );
        orphans( i, true );
        _army[i] = {};
        _march[i] = {};
        for ( Stack & k : _army[i].stack )
            k = { NONE, 0 };
        _army[i].figure = -1;
        _army[i].boat = 255;
        return i;
    }
    void World::quarters( const int army, const int town )
    {
        const uint16_t inside = static_cast<uint16_t>( OF_TOWN | town );
        const bool left = _army[army].empty();
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( _gift[i].of == ( left ? static_cast<uint16_t>( army ) : inside ) )
                _gift[i].of = left ? inside : static_cast<uint16_t>( army );
    }
    /* make: an army that is not there comes to be before the gate */
    Stack * World::rowOf( const int town, const int row, const bool make )
    {
        if ( town == PAIR )
            return _pair[row] < 0 ? nullptr : _army[_pair[row]].stack;
        const bool site = town & SITE;
        if ( site && ( !row || _lodger >= 0 ) )
            return row ? _army[_lodger].stack : _map->band[_map->place[town & ~SITE].band].stack;
        if ( row == 2 )
            return _convoys ? _convoys->load : nullptr;
        if ( !row )
            return _town[town].stack;
        if ( const int at = site ? -1 : gateOf( town ); at >= 0 )
            return _army[at].stack;
        const Thing & t = site ? _map->thing[_map->place[town & ~SITE].thing] : where( _town[town] );
        const int owner = !site && guests( town ) ? me : t.owner;
        Spot to{};
        int mine = 0;
        for ( int i = 0; i < _armies; ++i )
            mine += _army[i].there && _army[i].owner == owner && !_army[i].empty();
        if ( !make || mine >= 8 || !exitOf( t, false, to ) )
            return nullptr;
        const int i = newArmy();
        if ( i < 0 )
            return nullptr;
        Army & a = _army[i];
        a.at = to;
        a.owner = static_cast<uint8_t>( owner );
        a.there = true;
        a.facing = 3;
        a.left = -1; /* settled() sees to it */
        if ( site )
            _lodger = static_cast<int16_t>( i );
        return a.stack;
    }
    void World::settled( const int town )
    {
        const Thing & t = where( _town[town] );
        const int owner = guests( town ) ? me : t.owner;
        int i = 0;
        for ( ; i < _armies; ++i ) /* one that has just come, or is no more */
            if ( Army & a = _army[i]; a.there && a.owner == owner && a.boat == 255 && ( a.empty() || a.left < 0 ) )
                break;
        if ( i == _armies )
            i = gateOf( town );
        if ( i < 0 )
            return;
        Army & a = _army[i];
        if ( a.empty() ) {
            quarters( i, town );
            a.there = false;
            _ways.hold( a.at, Ways::FREE );
            if ( chosen == i ) {
                chosen = -1;
                _steps = 0;
                arrows();
                _view->put( 0, {} );
            }
        }
        else {
            if ( a.left < 0 )
                quarters( i, town );
            return drawnUp( i, mostOf( a, false ) * ( 100 - _town[town].spent ) / 100 );
        }
        _ways.guard( t.level );
        stand( i );
        _fog.begin();
        watch();
        ++changes;
    }
    void World::drawnUp( const int i, const int most )
    {
        Army & a = _army[i];
        a.left = a.left < 0 ? most : std::min<int32_t>( a.left, most );
        if ( const int16_t is = static_cast<int16_t>( figure( a ) ); is != a.figure ) {
            a.figure = is;
            for ( int k = 0; k < 4 && is >= 0 && a.owner == eye; ++k )
                for ( int d = 0; d < DIRECTIONS; ++d )
                    head( _figure[is], static_cast<Doing>( k ), d );
        }
        _ways.hold( a.at, heldBy( a ) );
        _ways.guard( a.at.level );
        stand( i );
        _fog.begin();
        watch();
        ++changes;
    }

    /* ---- who guards a mine or a pass ---- */
    void World::billets( const int place, const int army )
    {
        Place & p = _map->place[place];
        if ( p.band == NONE ) {
            Band b = {};
            for ( Stack & k : b.stack )
                k = { NONE, 0 };
            if ( !more( _map->band, _map->bands, b ) )
                return;
            p.band = static_cast<uint16_t>( _map->bands - 1 );
            p.guarded = false;
        }
        const bool own = _map->thing[p.thing].owner == me;
        tells( army < 0 ? p.stays ? "view_garrison_no_remove" : "view_garrison" : own ? p.stays ? "visit_garrison_no_remove" : "visit_garrison" : p.stays ? "visit_garrison_no_remove_ally" : "visit_garrison_ally" );
        say->kind = Say::NOTHING;
        _lodger = static_cast<int16_t>( army );
        inn = SITE | place;
    }
    bool World::lodges( const Thing & t, const int army )
    {
        const Place * const p = _map->placeOf( t );
        if ( !p || ( KIND[p->kind].is != IS_MINE && KIND[p->kind].is != IS_GARRISON ) || _against != PEACE || ( army < 0 ? t.owner != me : !friends( t.owner, me ) ) )
            return false;
        _at = static_cast<int>( p - _map->place );
        Table texts( *_store, "table.adventure object" );
        _table = &texts;
        nameOf( t, say->title, sizeof say->title );
        say->icons = say->rows = 0;
        inn = -1;
        billets( _at, army );
        _table = nullptr;
        return inn >= 0;
    }
    bool World::lodging( const int site ) const
    {
        const Thing & t = _map->thing[_map->place[site & ~SITE].thing];
        if ( _lodger >= 0 || t.owner != me )
            return _lodger >= 0;
        int mine = 0;
        for ( int i = 0; i < _armies; ++i )
            mine += _army[i].there && _army[i].owner == me && !_army[i].empty();
        Spot out{};
        return mine < 8 && exitOf( t, false, out );
    }
    const Thing * World::passAt( const Spot & s ) const
    {
        for ( uint32_t i = 0; i < _map->places; ++i )
            if ( const Thing & t = _map->thing[_map->place[i].thing]; KIND[_map->place[i].kind].is == IS_GARRISON && t.kind == A_WAY && t.level == s.level )
                if ( const Head * const h = _view->headOf( t ); h && Ways::enters( t, *h, s ) )
                    return &t;
        return nullptr;
    }
    void World::billeted( const int site )
    {
        Place & p = _map->place[site & ~SITE];
        const Stack( &in )[STACKS] = _map->band[p.band].stack;
        p.guarded = std::any_of( in, in + STACKS, []( const Stack & s ) { return s.what != NONE; } );
        ++changes;
        if ( _lodger < 0 )
            return;
        const int i = _lodger;
        if ( _army[i].empty() ) {
            vanish( i, OF_BAND | p.band );
            _lodger = -1;
            _fog.begin();
            watch();
            return;
        }
        for ( uint32_t k = 0; k < _gifts && !p.guarded; ++k )
            if ( _gift[k].of == ( OF_BAND | p.band ) )
                _gift[k].of = static_cast<uint16_t>( i );
        const uint16_t is = _state[site & ~SITE].what[2];
        drawnUp( i, mostOf( _army[i], _army[i].boat != 255 ) * ( 100 - ( is / 101 == day % 600 ? is % 101 : 0 ) ) / 100 );
    }

    bool World::mayMove( const int town, const int row, const int slot, const int row2, const int slot2, const int n ) const
    {
        const Stack from = stackOf( town, row, slot ), to = stackOf( town, row2, slot2 );
        if ( town != PAIR && town & SITE ) { /* nothing is taken from an ally, nor from who has sworn to stay */
            const Place & p = _map->place[town & ~SITE];
            const bool own = _map->thing[p.thing].owner == me, joins = !( from.what & HERO ) && ( to.what == NONE || to.what == from.what );
            if ( row > 1 || row2 > 1 || ( !own && !row ) || ( row != row2 && ( !own || p.stays ) && ( !row || !joins ) ) || !( row + row2 ? lodging( town ) : true ) )
                return false;
        }
        else if ( ( town == PAIR ? _pair[0] < 0 || _pair[row2] < 0 : guests( town ) ? !row || !row2 : where( _town[town] ).owner != me ) )
            return false;
        if ( from.what == NONE || ( row == row2 && slot == slot2 ) || n < 0 || n > from.many )
            return false;
        const bool part = n && n < from.many, site = town != PAIR && town & SITE;
        if ( part && ( from.what & HERO || ( to.what != NONE && to.what != from.what ) ) )
            return false;
        if ( to.what == from.what && from.many + to.many > 65535 )
            return false;
        if ( town == PAIR ) { /* the last one stays, and who goes over needs the time for it */
            const Army & a = _army[_pair[row]];
            const bool alone = std::count_if( a.stack, a.stack + STACKS, []( const Stack & s ) { return s.what != NONE; } ) == 1;
            return row == row2 || ( a.left >= passage() && ( to.what == NONE || to.what == from.what || _army[_pair[row2]].left >= passage() ) && !( alone && !part && _army[_pair[row2]].boat != a.boat ) );
        }
        if ( site )
            return true;
        Spot out{};
        return ( row != 1 && row2 != 1 ) || gateOf( town ) >= 0 || exitOf( where( _town[town] ), false, out );
    }
    bool World::move( const int town, const int row, const int slot, const int row2, const int slot2, const int n )
    {
        if ( !mayMove( town, row, slot, row2, slot2, n ) )
            return false;
        const bool site = town != PAIR && town & SITE;
        const int gate = town == PAIR || site ? -1 : gateOf( town );
        Stack * const a = rowOf( town, row, false );
        Stack * const b = rowOf( town, row2, true );
        if ( !a || !b )
            return false;
        Stack &from = a[slot], &to = b[slot2];
        if ( town == PAIR && row != row2 ) {
            Army &one = _army[_pair[row]], &other = _army[_pair[row2]];
            const bool boards = one.boat != other.boat && !other.empty(); /* on board or ashore: nothing is left of the day */
            const int32_t l[2] = { boards ? 0 : one.left - passage(), boards ? 0 : other.left - passage() };
            if ( to.what != NONE && to.what != from.what )
                one.left = std::min( one.left, l[1] );
            other.left = other.empty() ? l[0] : std::min( other.left, l[0] );
        }
        if ( site && row != row2 && _army[_lodger].left >= 0 && ( row || to.what != NONE ) ) { /* who joins them has walked today */
            uint16_t & is = _state[town & ~SITE].what[2];
            const int most = std::max( 1, mostOf( _army[_lodger], _army[_lodger].boat != 255 ) ), was = is / 101 == day % 600 ? is % 101 : 0;
            is = static_cast<uint16_t>( day % 600 * 101 + std::max( was, std::clamp<int>( 100 - _army[_lodger].left * 100 / most, 0, 100 ) ) );
        }
        if ( Town & t = _town[town == PAIR || site ? 0 : town]; row != row2 && gate >= 0 && ( row == 1 || ( row2 == 1 && to.what != NONE ) ) ) { /* who comes in has walked today */
            const int most = std::max( 1, mostOf( _army[gate], false ) );
            t.spent = std::max<uint8_t>( t.spent, static_cast<uint8_t>( std::clamp<int32_t>( 100 - _army[gate].left * 100 / most, 0, 100 ) ) );
        }
        if ( to.what == from.what && !( from.what & HERO ) ) {
            const uint16_t k = n ? static_cast<uint16_t>( n ) : from.many;
            to.many = static_cast<uint16_t>( to.many + k );
            from.many = static_cast<uint16_t>( from.many - k );
        }
        else if ( n && n < from.many ) {
            to = { from.what, static_cast<uint16_t>( n ) };
            from.many = static_cast<uint16_t>( from.many - n );
        }
        else
            std::swap( from, to );
        if ( !from.many )
            from = { NONE, 0 };
        if ( town == PAIR )
            ++changes;
        else if ( site )
            billeted( town );
        else if ( row == 1 || row2 == 1 )
            settled( town );
        return true;
    }
    /* ---- two armies of the map ---- */
    int World::passage() const /* from the one to the other: a step */
    {
        const Spot &a = _army[_pair[0]].at, &b = _army[_pair[1]].at;
        const int is = Ways::costOf( _map->cell( b.row, b.column, b.level )->ground & 31 );
        return a.row != b.row && a.column != b.column ? is * 3 / 2 : is;
    }
    Stack World::lags( const int row, const int slot, const int row2, const int slot2 ) const
    {
        if ( row != row2 && _pair[0] >= 0 && _pair[1] >= 0 ) {
            const Stack from = stackOf( PAIR, row, slot ), to = stackOf( PAIR, row2, slot2 );
            const int is = passage();
            if ( from.what != NONE && _army[_pair[row]].left < is )
                return from;
            if ( from.what != NONE && to.what != NONE && to.what != from.what && _army[_pair[row2]].left < is )
                return to;
        }
        return { NONE, 0 };
    }
    bool World::couple( const int army, const int other )
    {
        _pair[0] = static_cast<int16_t>( army );
        _pair[1] = static_cast<int16_t>( other );
        const Army & a = _army[army];
        int mine = 0;
        for ( int i = 0; i < _armies; ++i )
            mine += _army[i].there && _army[i].owner == a.owner && !_army[i].empty();
        if ( other >= 0 || mine >= 8 || a.boat != 255 )
            return other >= 0;
        for ( int d = 0; d < DIRECTIONS; ++d ) {
            Spot to;
            if ( !_ways.next( a.at, d, to ) || _ways.sea( to ) || _ways.held( to ) != Ways::FREE || _ways.enters( to ) || _ways.blocked( to ) )
                continue;
            const uint8_t owner = a.owner, facing = a.facing;
            const int i = newArmy();
            if ( i < 0 )
                return false;
            _army[i].at = to;
            _army[i].owner = owner;
            _army[i].facing = facing;
            _pair[1] = static_cast<int16_t>( i );
            return true;
        }
        return false;
    }
    int World::uncouple()
    {
        const int p[2] = { _pair[0], _pair[1] };
        _pair[0] = _pair[1] = -1;
        int is = -1;
        for ( int k = 2; k--; ) {
            if ( p[k] < 0 )
                continue;
            Army & a = _army[p[k]];
            if ( a.empty() ) { /* what it carried is the other's */
                if ( p[1 - k] >= 0 && a.there )
                    vanish( p[k], p[1 - k] );
                for ( uint32_t i = 0; i < _gifts && !a.there; ++i )
                    if ( _gift[i].of == p[k] )
                        _gift[i].of = static_cast<uint16_t>( p[1 - k] );
                continue;
            }
            a.there = true;
            a.left = std::clamp<int32_t>( a.left, 0, mostOf( a, a.boat != 255 ) );
            reshape( p[k] );
            _ways.hold( a.at, heldBy( a ) );
            _ways.guard( a.at.level );
            stand( p[k] );
            is = p[k];
        }
        choose( is );
        _fog.begin();
        watch();
        ++changes;
        ++owns;
        return is;
    }
    void World::dismiss( const int slot )
    {
        Stack & s = _army[_pair[0]].stack[slot];
        int n = 0;
        for ( const Stack & k : _army[_pair[0]].stack )
            n += k.what != NONE;
        if ( n > 1 && s.what != NONE && !( s.what & HERO ) ) {
            s = { NONE, 0 };
            ++changes;
        }
    }
    void World::forms( const int army, const int how )
    {
        _march[army].form = static_cast<uint8_t>( how );
    }

    /* as many as there is room for */
    bool World::moveAll( const int town, const int to )
    {
        return moveRow( town, 1 - to, to );
    }

    /* ---- what the town gives to who is there; the map's places with the same names do the same ---- */
    void World::once( const int town, const int which, const Stack ( &s )[STACKS] )
    {
        const int was = _at;
        _at = HERO + town * 4 + which;
        for ( const Stack & k : s ) {
            if ( k.what == NONE || !( k.what & HERO ) )
                continue;
            const int hero = k.what & ~HERO;
            if ( visited( hero, true ) )
                continue;
            Deeds & d = _deeds[hero];
            const auto by = []( int8_t & v ) { v = static_cast<int8_t>( std::min( v + 3, 120 ) ); };
            if ( which == 0 )
                raise( hero, 1000, me == eye );
            else if ( which == 1 )
                by( d.attack );
            else if ( which == 2 )
                by( d.defence );
            else {
                d.more = static_cast<int16_t>( d.more + 3 );
                d.points = static_cast<int16_t>( d.points + 3 );
            }
        }
        _at = was;
    }
    void World::arrive( const int town )
    {
        Town & t = _town[town];
        const bool guest = guests( town );
        if ( where( t ).owner != me && !guest )
            return;
        const auto has = [&t]( const int b ) { return ( t.built >> b & 1 ) != 0; };
        const int gate = gateOf( town );
        if ( me != eye && !guest ) /* a person is asked */
            houses( town );
        for ( int row = guest; row < ( gate < 0 ? 1 : 2 ); ++row ) {
            Stack( &s )[STACKS] = row ? _army[gate].stack : t.stack;
            if ( has( ACADEMY ) )
                once( town, 0, s );
            if ( has( GROUNDS_OF_TRAINING ) )
                once( town, 1, s );
            if ( has( ARENA_OF_HONOR ) )
                once( town, 2, s );
            if ( has( GROVE ) )
                once( town, 3, s );
            for ( const Stack & k : s ) /* the dead live again */
                if ( k.what != NONE && k.what & HERO )
                    _deeds[k.what & ~HERO].dead = false, _deeds[k.what & ~HERO].hurt = 0;
            settles( town, s );
            study( town, s );
            int guild = -1;
            while ( guild < 4 && has( GUILD + guild + 1 ) )
                ++guild;
            for ( const Stack & k : s )
                if ( guild >= 0 && k.what != NONE && k.what & HERO ) {
                    Deeds & d = _deeds[k.what & ~HERO];
                    d.points = std::max<int16_t>( d.points, static_cast<int16_t>( mostPoints( k.what & ~HERO ) * FILLS[guild] / 100 ) );
                }
        }
        if ( gate < 0 )
            return;
        March & m = _march[gate];
        if ( has( ABBEY ) && !( m.blessed >> ABBEY_BLESSED & 1 ) ) {
            m.blessed |= 1u << ABBEY_BLESSED;
            m.morale = static_cast<int8_t>( std::min( m.morale + 2, 10 ) );
        }
        if ( has( RAINBOW ) && !( m.blessed >> RAINBOW_BLESSED & 1 ) ) {
            m.blessed |= 1u << RAINBOW_BLESSED;
            m.luck = static_cast<int8_t>( std::min( m.luck + 2, 10 ) );
        }
        if ( has( STABLES ) ) {
            if ( !m.left[0] )
                _army[gate].left += FASTER[0];
            m.left[0] = WEEK;
        }
    }

    /* ---- the tavern ---- */
    /* the same ones for a week; who is in the game already comes only when there is nobody else */
    void World::offers( const int town, const int man, Offer ( &to )[TRADES_] ) const
    {
        const int type = town & SITE ? 0 : _town[town].type;
        uint32_t best[TRADES_] = {}, row = 0;
        bool isNew[TRADES_] = {};
        for ( int i = 0; i < TRADES_; ++i ) {
            Offer & o = to[i];
            o = {};
            o.trade = static_cast<uint8_t>( i );
            o.man = static_cast<uint8_t>( man );
            const int far = ( i / 2 - type + 5 ) % 5;
            if ( town & SITE )
                o.cost = 2000;
            else if ( type == 5 )
                o.cost = i == 10 ? 1500 : i & 1 ? -1 : 2500;
            else
                o.cost = i == 10 ? -1 : !far ? 1500 : far == 1 || far == 4 ? 2000 : -1;
        }
        const uint32_t seed = ( static_cast<uint32_t>( town ) * 31 + static_cast<uint32_t>( day / WEEK ) ) * 2654435761u + _map->seed;
        for ( Table list( *_store, "table.heroes" ); list.row() && row < HEROES * 8; ++row ) {
            if ( !list.cell( 5 ).is( "x" ) || !list.cell( 2 ).is( man ? "male" : "female" ) )
                continue;
            const bool anew = !( _hired[row / 8] >> row % 8 & 1 );
            const uint32_t is = ( seed ^ row * 0x9E3779B1u ) * 2246822519u >> 4;
            for ( int i = 0; i < TRADES_; ++i ) {
                Offer & o = to[i];
                if ( !list.cell( 3 ).is( CLASS[i] ) || ( o.name[0] && ( anew == isNew[i] ? is <= best[i] : isNew[i] ) ) )
                    continue;
                isNew[i] = anew;
                best[i] = is;
                o.row = row;
                o.face = Store::hash( list.cell( 0 ).s, list.cell( 0 ).n );
                copy( o.name, sizeof o.name, list.cell( 1 ) );
                copy( o.life, sizeof o.life, list.cell( 4 ) );
            }
        }
    }
    bool World::hireHero( const int town, const Offer & o )
    {
        const bool site = town & SITE;
        if ( site ? _state[town & ~SITE].left != 0 : where( _town[town] ).owner != me || !( _town[town].built >> TAVERN & 1 ) || _town[town].tavern )
            return false;
        if ( o.cost < 0 || !o.name[0] || funds[me][GOLD] < o.cost || !roomFor( town, HERO ) || _map->heroes >= HERO - 1u )
            return false;
        if ( _map->heroes >= _heroRoom ) {
            Deeds * const more_ = static_cast<Deeds *>( bigAlloc( ( _heroRoom + 16 ) * sizeof( Deeds ) ) );
            if ( !more_ )
                return false;
            memset( static_cast<void *>( more_ ), 0, ( _heroRoom + 16 ) * sizeof( Deeds ) );
            memcpy( static_cast<void *>( more_ ), _deeds, _heroRoom * sizeof( Deeds ) );
            bigFree( _deeds );
            _deeds = more_;
            _heroRoom += 16;
        }
        Hero h = {};
        h.who = NONE;
        h.trade = o.trade;
        h.man = o.man;
        h.level = 1;
        h.face = o.face;
        snprintf( h.name, sizeof h.name, "%.20s", o.name );
        const uint32_t is = _map->heroes;
        if ( !more( _map->hero, _map->heroes, h ) )
            return false;
        _deeds[is] = {};
        taught( static_cast<int>( is ) );
        gain( me, GOLD, -o.cost );
        _hired[o.row / 8] = static_cast<uint8_t>( _hired[o.row / 8] | 1 << o.row % 8 );
        if ( site ) {
            _state[town & ~SITE].left = WEEK;
            into( _army[chosen].stack, static_cast<uint16_t>( HERO | is ), 1 );
            joined();
            return true;
        }
        Town & t = _town[town];
        t.tavern = WEEK;
        into( t.stack, static_cast<uint16_t>( HERO | is ), 1 );
        settles( town, t.stack );
        return true;
    }

    /* ---- ships ---- */
    bool World::shipAt( const int town, Spot & to ) const
    {
        return shipBy( where( _town[town] ), to );
    }
    bool World::shipBy( const Thing & t, Spot & to ) const
    {
        const Head * const h = _view->headOf( t );
        constexpr int FAR = 3;
        /* the water nearest to where one leaves the yard, with land beside it to go aboard from: else the ship may lie at another shore */
        Spot door{};
        const bool known = exitOf( t, false, door, true );
        int best = -1, least = 1 << 20;
        for ( int r = t.row - FAR; h && r < t.row + h->rows + FAR; ++r )
            for ( int c = t.column - FAR; c < t.column + h->columns + FAR; ++c ) {
                const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), t.level, false };
                if ( !_ways.there( s ) || !_ways.sea( s ) || _ways.held( s ) != Ways::FREE || _ways.enters( s ) )
                    continue;
                int far = 1 << 19; /* no land beside it: only when there is nothing better */
                for ( int d = 0; d < DIRECTIONS; ++d ) {
                    const Spot by{ static_cast<int16_t>( r + ROW_BY[d] ), static_cast<int16_t>( c + COLUMN_BY[d] ), t.level, false };
                    if ( _ways.there( by ) && !_ways.sea( by ) && !_ways.blocked( by ) && !_ways.enters( by ) )
                        far = std::min( far, known ? std::max( std::abs( by.row - door.row ), std::abs( by.column - door.column ) ) * 2 + ( d & 1 ) : d & 1 );
                }
                if ( far > least || ( far == least && r + c <= best ) )
                    continue;
                least = far;
                best = r + c;
                to = s;
            }
        return best >= 0;
    }
    bool World::buyShip( const int town )
    {
        Spot at{};
        const Town & t = _town[town];
        if ( ( where( t ).owner != me && !guests( town ) ) || !( t.built >> SHIPYARD & 1 ) || funds[me][GOLD] < SHIP_GOLD || funds[me][WOOD] < SHIP_WOOD || !shipAt( town, at ) )
            return false;
        return launches( at, t.type );
    }
    bool World::launches( const Spot & at, const uint8_t kind )
    {
        const int i = newArmy();
        if ( i < 0 )
            return false;
        Army & a = _army[i];
        a.at = at;
        a.owner = NOBODY;
        a.boat = kind;
        _march[i].sailor = static_cast<uint8_t>( me + 1 );
        a.facing = 2;
        a.there = true;
        a.figure = static_cast<int16_t>( figure( a ) );
        gain( me, GOLD, -SHIP_GOLD );
        gain( me, WOOD, -SHIP_WOOD );
        _ways.hold( at, Ways::SHIP );
        stand( i );
        ++changes;
        return true;
    }

    /* ---- somebody else's town: an empty one is taken; false: it is not a town of ours to speak of ---- */
    bool World::enterTown( Thing & t )
    {
        const int i = townOf( t );
        if ( i < 0 )
            return false;
        Table texts( *_store, _mute ? "" : "table.adventure object" );
        _table = &texts;
        snprintf( say->title, sizeof say->title, "%s", _town[i].name );
        const bool held = std::any_of( _town[i].stack, _town[i].stack + STACKS, []( const Stack & s ) { return s.what != NONE; } );
        uint16_t who[STACKS];
        if ( held ) {
            _against = A_CASTLE;
        }
        else if ( !heroesOf( _army[chosen], who ) ) {
            say->kind = Say::TELLS;
            Place p{}; /* those the map leaves open are none of its places */
            p.kind = kindOf( { "town", 4 } );
            words( p, "no_heroes", say->text, sizeof say->text );
        }
        else {
            say->kind = Say::TELLS;
            phrase( "town_captured_town.misc", say->text, sizeof say->text );
            t.owner = static_cast<uint8_t>( me );
            owned( t );
            raids( i, me );
            releases( i );
            comes( t );
        }
        put( "%town_name", say->title );
        _table = nullptr;
        return true;
    }
}
