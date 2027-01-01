/*
 * pico-heroes - see h4.h: what is taken, claimed and visited on the map.
 *
 * What needs more than a word is in sites.cpp and teach.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "script.h"
#include "skills.h"
#include "table.h"
#include "sound.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <new>

namespace h4
{
    const Kinds KIND[] = { { "", IS_NOTHING },
                           { "material_pile", IS_PILE },
                           { "random_material_pile", IS_ANY_PILE },
                           { "campfire", IS_CAMPFIRE },
                           { "treasure", IS_TREASURE },
                           { "corpse", IS_CORPSE },
                           { "shipwreck_survivor", IS_SURVIVOR },
                           { "flotsam", IS_FLOTSAM },
                           { "artifact", IS_ARTIFACT },
                           { "random_artifact", IS_ANY_ARTIFACT },
                           { "random_potion", IS_ANY_POTION },
                           { "medicine_wagon", IS_WAGON },
                           { "magic_gem", IS_GEM },
                           { "ocean_bottle", IS_BOTTLE },
                           { "sign", IS_SIGN },
                           { "mine", IS_MINE },
                           { "creature_dwelling", IS_DWELLING },
                           { "random_creature_dwelling", IS_ANY_DWELLING },
                           { "windmill", IS_WINDMILL },
                           { "weekly_material_generator", IS_WEEKLY },
                           { "random_weekly_material_generator", IS_ANY_WEEKLY },
                           { "movement_booster", IS_BOOSTER },
                           { "pathfinder", IS_LODGE },
                           { "fountain", IS_FOUNTAIN },
                           { "buoy", IS_LUCKY },
                           { "blattner_stone", IS_LUCKY },
                           { "dolphin_school", IS_LUCKY },
                           { "oyster", IS_LUCKY },
                           { "faerie_ring", IS_LUCKY },
                           { "clover_field", IS_LUCKY },
                           { "rainbow", IS_LUCKY },
                           { "idol_of_fortune", IS_LUCKY },
                           { "mana_recharger", IS_MANA },
                           { "arena", IS_ARENA },
                           { "training_grounds", IS_TRAINING },
                           { "academy", IS_STONE },
                           { "tree_of_knowledge", IS_TREE },
                           { "temple", IS_TEMPLE },
                           { "random_temple", IS_ANY_TEMPLE },
                           { "gateway", IS_PORTAL },
                           { "teleporter_entrance", IS_ONE_WAY },
                           { "teleporter_exit", IS_EXIT },
                           { "whirlpool", IS_WHIRLPOOL },
                           { "subterranean_gate", IS_TUNNEL },
                           { "keymaster_tent", IS_TENT },
                           { "border_gate", IS_GATE },
                           { "border_guard", IS_GUARD },
                           { "chain", IS_CHAIN },
                           /* they have a name, and that is all so far */
                           { "abandoned_mine", IS_OLD_MINE },
                           { "vein", IS_VEIN },
                           { "creature_bank", IS_LAIR },
                           { "coliseum", IS_GAME },
                           { "school", IS_SCHOOL },
                           { "shrine", IS_SHRINE },
                           { "random_shrine", IS_ANY_SHRINE },
                           { "teacher", IS_ALTAR },
                           { "random_teacher", IS_ANY_ALTAR },
                           { "tower", IS_TOWER },
                           { "sphinx", IS_DREAM },
                           { "sanctuary", IS_REFUGE },
                           { "mercenary_camp", IS_CAMP },
                           { "obelisk", IS_ORACLE },
                           { "sacred_grove", IS_SPRING },
                           { "eye_of_the_magi", IS_EYE },
                           { "hut_of_the_magi", IS_WINDOW },
                           { "garrison", IS_GARRISON },
                           { "conservatory", IS_SHELF },
                           { "random_conservatory", IS_ANY_SHELF },
                           { "shipyard", IS_YARD },
                           { "blacksmith", IS_SMITH },
                           { "trading_post", IS_MARKET },
                           { "seers_hut", IS_HUT },
                           { "quest_gate", IS_QUEST_GATE },
                           { "quest_guard", IS_QUEST_GUARD },
                           { "ferry", IS_FERRY },
                           { "cartographer", IS_MAPS },
                           { "lighthouse", IS_LIGHT },
                           { "pandoras_box", IS_BOX },
                           { "prison", IS_PRISON },
                           { "tavern", IS_INN },
                           { "port", IS_HAVEN },
                           { "town", IS_OTHER },
                           { "event_trigger", IS_TRIGGER },
                           { "deletion_marker", IS_DELETER },
                           { nullptr, IS_NOTHING } };

    const uint16_t FASTER[4] = { 500, 1000, 750, 100 };
    const uint8_t EASIER[5] = { LAVA, SNOW, SAND, ROUGH, SWAMP };

    uint8_t kindOf( const Word & w )
    {
        for ( int i = 1; KIND[i].word; ++i )
            if ( w.is( KIND[i].word ) )
                return static_cast<uint8_t>( i );
        return 0;
    }

    namespace
    {
        const char * upTo( const char * s, const char c ) /* where it is, or the end */
        {
            while ( *s && *s != c )
                ++s;
            return s;
        }
        const char *const TEXTS = "table.adventure object", *const STRINGS = "strings.text", *const RELICS = "table.artifacts";
        constexpr int POTION = 8, WEEK = 7;
        /* what a level of an artifact is called there */
        const char * const RELIC_LEVEL[4] = { "item", "treasure", "minor", "major" };

        const char *const PILES = "gold_pile|wood_pile|ore_pile|crystal_pile|sulfur_pile|pot_of_mecury|gem_pile", *const MINES = "gold_mine|sawmill|ore_pit|crystal_mine|sulfur_mine|alchemists_lab|gem_mine",
                          *const WEEKLY = "water_wheel|woodcutters_cottage|miners_guild|crystal_garden|imp_pit|apprentices_lab|leprechaun";
        const char * const OLD_MINES = "abandoned_gold_mine|abandoned_sawmill|abandoned_ore_pit|abandoned_crystal_mine|abandoned_sulfur_mine|abandoned_alchemists_lab|abandoned_gem_mine";
        const char * const PILE_FILE[MATERIALS] = { "Gold", "Wood", "Ore", "Crystal", "Sulfur", "Mercury", "Gem" };
        const char * const WEEKLY_FILE[MATERIALS] = { "Water Wheel", "woodcutters_cottage", "Miner's Guilds", "Crystal Pool", "Imp Pit", "Apprentice's Lab", "Leprechaun" };
        const char * const ALTARS = "tactician|trainer|scout|noble|priest|scholar|lich|sorcerer|druid";
        const char * const TEMPLES = "life|order|death|chaos|nature";
        const char * const SCHOOLS[5] = { "life", "order", "death", "chaos", "nature" };
        const char * const TEMPLE_FILE[5] = { "Light", "Order", "Darkness", "Chaos", "Nature" };
        const uint16_t A_DAY[MATERIALS] = { 1000, 2, 2, 1, 1, 1, 1 }, A_WEEK[MATERIALS] = { 1000, 10, 10, 5, 5, 5, 5 };
        /* at the start of a game, by its difficulty: gold, wood, ore, of the others each. The computer's players have it the other way round */
        const uint16_t PURSE[5][4] = { { 20000, 20, 20, 10 }, { 15000, 15, 15, 7 }, { 10000, 10, 10, 5 }, { 5000, 10, 10, 5 }, { 0, 10, 10, 5 } };

        /* where creatures live: the word of the place when it is not theirs, and its picture */
        const struct
        {
            const char *creature, *word, *file;
        } HOME[] = { { "air elemental", nullptr, "Altar of Air" },
                     { "archangel", "angel", "Altar of Light" },
                     { "ballista", nullptr, "Ballista Works" },
                     { "bandit", nullptr, "Den Of thieves" },
                     { "behemoth", nullptr, "Behemoth Crag" },
                     { "beholder", nullptr, "PillarOfEyes" },
                     { "berserker", nullptr, "Berserker Dwelling" },
                     { "black dragon", nullptr, "Dragon Cave" },
                     { "bone dragon", nullptr, "Dragon Graveyard" },
                     { "centaur", nullptr, "Centaur Stables" },
                     { "cerberus", nullptr, "Kennels" },
                     { "champion", nullptr, "Knight's Chapter" },
                     { "crossbowman", nullptr, "Archery Range" },
                     { "crusader", nullptr, "Barracks" },
                     { "cyclops", nullptr, "Cyclops Cave" },
                     { "archdevil", "devil", "Temple of the Damned" },
                     { "dragon golem", nullptr, "Dragon Factory" },
                     { "dwarf", nullptr, "Dwarven Mines" },
                     { "earth elemental", nullptr, "Altar of Earth" },
                     { "efreet", nullptr, "Lava Tube" },
                     { "elf", nullptr, "Homestead" },
                     { "faerie dragon", nullptr, "Magic Forest" },
                     { "fire elemental", nullptr, "Altar of Fire" },
                     { "gargoyle", nullptr, "Parapet" },
                     { "genie", nullptr, "Altar of Wishes" },
                     { "ghost", nullptr, "Barrow Mound" },
                     { "gold golem", nullptr, "Golem Factory" },
                     { "griffin", nullptr, "Griffin Cliffs" },
                     { "halfling", nullptr, "Halfling Burrow" },
                     { "harpy", nullptr, "Harpy Nest" },
                     { "hydra", nullptr, "Hydra Pond" },
                     { "ice demon", nullptr, "Ice Gate" },
                     { "imp", nullptr, "Torture Chamber" },
                     { "leprechaun", nullptr, "Magic Rainbow" },
                     { "mage", nullptr, "Mage Tower" },
                     { "mantis", nullptr, "Mantis Nest" },
                     { "medusa", nullptr, "Statuary Garden" },
                     { "minotaur", nullptr, "Minotaur's Maze" },
                     { "monk", nullptr, "Monestary" },
                     { "mummy", nullptr, "Embalmers Lab" },
                     { "naga", nullptr, "Golden Pavilion" },
                     { "nightmare", nullptr, "Black Wood" },
                     { "nomad", nullptr, "Nomad Tents" },
                     { "ogre mage", nullptr, "Ogre Fort" },
                     { "orc", nullptr, "Orc Camp" },
                     { "peasant", nullptr, "Hovel" },
                     { "phoenix", nullptr, "Funeral Pyre" },
                     { "pikeman", nullptr, "Guardhouse" },
                     { "pirate", nullptr, nullptr },
                     { "satyr", "saytr", "Wine_Keg" },
                     { "skeleton", nullptr, "Cemetery" },
                     { "sprite", nullptr, "Fae Trees" },
                     { "squire", nullptr, "Squire's Guild" },
                     { "thunderbird", nullptr, "Cliff Nest" },
                     { "titan", nullptr, "Cloud Castle" },
                     { "troglodyte", nullptr, "Troglodyte Warren" },
                     { "troll", nullptr, "Troll Cave" },
                     { "unicorn", nullptr, "Unicorn Glade" },
                     { "vampire", nullptr, "Mansion" },
                     { "venom spawn", nullptr, "Spawning Pit" },
                     { "waspwort", nullptr, "hot_house" },
                     { "water elemental", nullptr, "Altar of Water" },
                     { "white tiger", nullptr, "Tiger Den" },
                     { "wolf", nullptr, "Wolf Den" },
                     { "zombie", nullptr, "Crypt" } };
        uint32_t homeOf( const int i ) /* the hash of its word */
        {
            char word[40];
            snprintf( word, sizeof word, "%s_dwelling", HOME[i].word ? HOME[i].word : HOME[i].creature );
            std::replace( word, word + strlen( word ), ' ', '_' );
            return Store::hash( word, static_cast<uint32_t>( strlen( word ) ) );
        }

        /* what helps on the way: movement at once and every day, for so many days; the lodges make a ground easy instead */
        const char * const BOOSTERS = "stables|oasis|watering_hole|rally_flag";
        const uint8_t DAYS[4] = { WEEK, 1, 1, 28 };
        const char * const LODGES = "brimstone_lodge|winter_lodge|desert_hut|barbarians_camp|wet_log_inn";

        const char * const FOUNTAINS = "fountain_of_strength|spring_of_speed|fountain_of_vigor|pool_of_power|fountain_of_fortune|fountain_of_youth";
        enum Spells : uint8_t { STRENGTH = 1, SPEED = 2, VIGOR = 4 };
        const struct
        {
            const char * word;
            int8_t luck, morale;
        } LUCKY[] = { { "buoy", 0, 1 }, { "blattner_stone", 1, 1 }, { "dolphin_school", 2, 0 }, { "oyster", 1, 0 }, { "faerie_ring", 1, 0 }, { "clover_field", 1, 0 }, { "rainbow", 2, 0 }, { "idol_of_fortune", 0, 0 } };
        constexpr int FORTUNE = 8, YOUTH = 9, PRAYED = 10; /* their places in March::blessed, behind these; then five temples */

        const char * const WELLS = "magic_well|fountain_of_magic|magicians_pool|scarlet_swan_lake|magic_spring|mana_vortex";
        const uint8_t FILLS[5] = { 35, 50, 65, 80, 100 };
        const char * const GEM = "opal_of_magic|sapphire_of_health|ruby_of_offense|emerald_of_speed";
        const char * const CHESTS = "travelers_backpack|mages_chest|treasure_chest|sea_chest";
        const char * const KEYS = "teal|red|blue|green|yellow|purple";
        constexpr int TREE_GOLD = 2500, TREE_GEMS = 5, LESS = 500; /* so much less experience than gold a chest gives */

        /* the words World keeps: the materials, then these */
        const char * const KEPT[] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems", "and.dialog", "experience.dialog", "luck.dialog", "morale.dialog", "movement.dialog", "speed.dialog", "damage.dialog", "spell_points.dialog",
                                      "hit_points.dialog", "defense.misc", "day.text" };
        using namespace kept;
        static_assert( sizeof KEPT / sizeof *KEPT == KEPTS );

        uint32_t hashed( const char * const s )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ) );
        }
        /* which of the words between | has this hash, -1 */
        int among( const uint32_t hash, const char * p )
        {
            for ( int i = 0;; ++i ) {
                const char * const e = upTo( p, '|' );
                if ( Store::hash( p, static_cast<uint32_t>( e - p ) ) == hash )
                    return i;
                if ( !*e )
                    return -1;
                p = e + 1;
            }
        }
        uint32_t nth( const char * p, int n )
        {
            for ( ; n; --n )
                p = strchr( p, '|' ) + 1;
            return Store::hash( p, static_cast<uint32_t>( upTo( p, '|' ) - p ) );
        }
        /* every such %word of a text becomes the other */
        void change( char * const s, const uint32_t room, const char * const what, const char * const by )
        {
            const size_t n = strlen( what ), m = strlen( by );
            for ( char * p = s; ( p = strstr( p, what ) ); ) {
                const char next = p[n];
                if ( next == '_' || ( next >= 'a' && next <= 'z' ) ) {
                    p += n; /* that is a longer one */
                    continue;
                }
                const size_t rest = strlen( p + n ) + 1, all = static_cast<size_t>( p - s ) + m + rest;
                if ( all > room )
                    return;
                memmove( p + m, p + n, rest );
                memcpy( p, by, m );
                p += m;
            }
        }
        /* there are no spells yet: "Scroll of ..." is a scroll, "Level ... Shrine" a shrine */
        void spellless( char * const s, const uint32_t room )
        {
            change( s, room, " of %spell_name", "" );
            change( s, room, " %spell_name", "" ); /* other languages have no word between */
            change( s, room, "Level %spell_level %magic_type ", "" );
        }
    }
    void replaced( char * const s, const uint32_t room, const char * const what, const char * const by )
    {
        change( s, room, what, by );
    }
    /* from the third level on each needs a fifth more than the one before, in whole hundreds */
    uint32_t needs( const int level )
    {
        uint32_t all = 0;
        for ( uint32_t i = 2, step = 1000; i <= static_cast<uint32_t>( level ); ++i ) {
            all += step;
            if ( i > 2 )
                step = step * 12 / 1000 * 100;
        }
        return all;
    }

    /* ---- at the start ---- */
    void World::picture( Thing & t, const char * const file )
    {
        char name[96];
        snprintf( name, sizeof name, "adv_object.%s.h4d", file );
        if ( const uint32_t h = hashed( name ); _store->find( h ) )
            if ( const int k = _map->modelOf( h ); k >= 0 )
                t.model = static_cast<uint16_t>( k );
    }

    /* the files know them by a number: that is the order of the alphabet, but for those that came later, were renamed or are no more */
    void World::numbers( const Store & s )
    {
        static const char * const NONE_OF[] = { "blowgun", "hiking_boots", "rangers_mocassins", "padded_helm", "emerald", "pearl", "box" };
        static const struct
        {
            const char * word;
            uint8_t number;
        } OWN[] = { { "barbarian_throwing_club", 21 }, { "breeze_the_falcon", 123 }, { "nomad_blackbow", 125 }, { "deadwood_staff", 146 },
                    { "true_gryphonheart_blade", 229 }, { "false_gryphonheart_blade", 230 }, { "grail", 231 }, { "cloak_of_darkness", 232 }, { "ring_of_light", 233 }, { "tiger_armor", 234 }, { "tiger_helm", 235 },
                    { "frost_hammer", 236 }, { "harmonic_chainmail", 237 }, { "necklace_of_muses", 238 }, { "aiffes_mandolin", 239 }, { "necklace_of_balance", 240 }, { "flame_of_chaos", 241 }, { "ice_scales", 242 },
                    { "archmages_hat", 243 }, { "staff_of_disruption", 244 }, { "wayfaring_boots", 245 }, { "ring_of_flares", 246 }, { "angelfeather_cloak", 247 } };
        /* of those above, where they stand among the others */
        static const uint8_t GAP[] = { 21, 123, 125, 146 };
        Word * const word = static_cast<Word *>( bigAlloc( ( _relics + 1 ) * sizeof( Word ) ) );
        Table t( s, RELICS );
        if ( !word )
            return;
        t.row();
        t.row();
        for ( int i = 0; i < _relics && t.row(); ++i ) {
            word[i] = t.cell( 0 );
            if ( memchr( word[i].s, ' ', word[i].n ) ) /* a heading */
                word[i].n = 0;
            for ( const char * const w : NONE_OF )
                if ( word[i].is( w ) )
                    word[i].n = 0;
            for ( const auto & w : OWN )
                if ( word[i].is( w.word ) ) {
                    _relic[i].number = w.number;
                    word[i].n = 0;
                }
        }
        for ( int i = 0; i < _relics; ++i ) {
            if ( !word[i].n )
                continue;
            int n = 0;
            for ( int k = 0; k < _relics; ++k )
                if ( word[k].n && k != i ) {
                    const int is = strncasecmp( word[k].s, word[i].s, std::min( word[k].n, word[i].n ) );
                    n += is < 0 || ( !is && word[k].n < word[i].n );
                }
            for ( const uint8_t g : GAP )
                n += g <= n;
            _relic[i].number = static_cast<uint8_t>( n );
        }
        bigFree( word );
    }
    int World::relicNumbered( const uint32_t number, const uint32_t spell ) const
    {
        if ( number == 124 || number == 166 )
            return spell < static_cast<uint32_t>( _spells ) ? static_cast<int>( ( number == 166 ? A_SCROLL : A_PARCHMENT ) | spell ) : -1;
        for ( int i = 0; i < _relics; ++i )
            if ( _relic[i].number == number && number != 255 )
                return i;
        return -1;
    }

    /* The artifacts, and which of them have a picture on the map: the files are called by the name or the word, in one of some folders */
    bool World::relics( const Store & s )
    {
        static const char * const FOLDERS[] = { "item",  "amulets", "armor", "boots",   "bows",   "cloaks",      "helms",  "miscellaneous", "miscellaneous.potions", "potions",
                                                "rings", "shields", "staves", "tomes-books-manuals", "wands", "weapons" };
        Table t( s, RELICS );
        if ( t.rows < 3 || !( _relic = static_cast<Relic *>( bigAlloc( t.rows * sizeof( Relic ) ) ) ) )
            return false;
        t.row();
        t.row();
        while ( t.row() ) {
            Relic & r = _relic[_relics++];
            const Word word = t.cell( 0 ), name = t.cell( 2 );
            r = { Store::hash( word.s, word.n ), 0, 255, 255, {}, 255, 0, static_cast<uint8_t>( t.cell( 1 ).is( "armor" ) ? Say::ARMOR : t.cell( 1 ).is( "weapon" ) ? Say::WEAPON : t.cell( 1 ).is( "special" ) ? Say::SPECIAL : Say::ITEM ), 255 };
            fitted( r, word, t.cell( 4 ) );
            for ( int i = 0; i < 4; ++i )
                if ( t.cell( 6 ).is( RELIC_LEVEL[i] ) )
                    r.level = static_cast<uint8_t>( i );
            if ( r.level < 4 && t.cell( 4 ).is( "potion" ) )
                r.level |= POTION;
            if ( r.level == 255 || !t.cell( 10 ).is( "x" ) || r.set == Say::SPECIAL ) /* the parts of the statue of legion are marked as the others, but their pictures for the map say DELETE in large letters: none of those comes at random */
                continue;
            for ( const char * const folder : FOLDERS ) {
                for ( int k = 0; k < 4 && !r.picture; ++k ) {
                    const Word & from = k ? name : word;
                    char to[128];
                    int n = snprintf( to, sizeof to, "adv_object.artifacts.%s.", folder );
                    for ( uint32_t i = 0; i < from.n && n < 120; ++i ) {
                        const char c = from.s[i] == '_' ? ' ' : from.s[i];
                        if ( !( ( c == ' ' && k == 2 ) || ( c == '\'' && k == 3 ) ) )
                            to[n++] = c;
                    }
                    snprintf( to + n, sizeof to - n, ".h4d" );
                    if ( const uint32_t h = hashed( to ); s.find( h ) )
                        r.picture = h;
                }
                if ( r.picture )
                    break;
            }
        }
        numbers( s );
        return true;
    }

    /* one of a level, or a potion: each comes once before any comes twice */
    int World::relic( const int level )
    {
        int is = -1;
        uint32_t n = 0;
        uint8_t used = 255;
        const auto fits = [level]( const Relic & r ) { return r.picture && ( level == POTION ? r.level & POTION : ( r.level & 7 ) == level ); };
        for ( int i = 0; i < _relics; ++i )
            if ( fits( _relic[i] ) )
                used = std::min( used, _relic[i].used );
        for ( int i = 0; i < _relics; ++i )
            if ( fits( _relic[i] ) && _relic[i].used == used && !chance( ++n ) )
                is = i;
        if ( is >= 0 && _relic[is].used < 255 )
            ++_relic[is].used;
        return is;
    }

    void World::weekly( State & s, const bool any )
    {
        if ( any ) {
            s.kind = static_cast<uint8_t>( CRYSTAL + chance( 4 ) );
            s.many = static_cast<uint16_t>( 4 + chance( 3 ) );
        }
        else /* in half of the weeks it is gold: then kind is what it would have been */
            s.many = s.kind != GOLD && chance( 2 ) ? 0 : A_WEEK[s.kind];
    }

    int32_t World::begunWith( const int level, const int material )
    {
        return PURSE[level][std::min( material, 3 )];
    }
    bool World::settle( const Store & s )
    {
        Map & m = *_map;
        _store = &s;
        say = static_cast<Say *>( bigAlloc( sizeof( Say ) ) );
        _state = static_cast<State *>( bigAlloc( m.places * sizeof( State ) + 1 ) );
        _deeds = static_cast<Deeds *>( bigAlloc( ( _heroRoom = m.heroes + 16 ) * sizeof( Deeds ) ) );
        _word = static_cast<char( * )[24]>( bigAlloc( KEPTS * 24 ) );
        if ( !say || !_state || !_deeds || !_word )
            return false;
        memset( static_cast<void *>( say ), 0, sizeof( Say ) );
        memset( static_cast<void *>( _state ), 0, m.places * sizeof( State ) );
        memset( static_cast<void *>( _deeds ), 0, _heroRoom * sizeof( Deeds ) );
        for ( int i = 0; i < KEPTS; ++i )
            snprintf( _word[i], sizeof *_word, "%.*s", static_cast<int>( upTo( KEPT[i], '.' ) - KEPT[i] ), KEPT[i] );
        {
            Table t( s, STRINGS );
            while ( t.row() )
                for ( int i = 0; i < KEPTS; ++i )
                    if ( t.cell( 0 ).is( KEPT[i] ) )
                        copy( _word[i], sizeof *_word, t.cell( 1 ) );
        }
        if ( !relics( s ) || !sited() )
            return false;
        for ( int p = 0; p < PLAYERS; ++p )
            for ( int i = 0; i < MATERIALS; ++i )
                funds[p][i] = begunWith( human( p ) ? setup.level : 4 - setup.level, i );
        memset( fame, 0, sizeof fame );
        cheated = false;
        for ( uint32_t i = 0; i < m.heroes; ++i ) {
            Deeds & d = _deeds[i];
            d.level = 1; /* taught() makes it what it is */
        }
        char file[80];
        for ( uint32_t i = 0; i < m.places; ++i ) {
            Place & p = m.place[i];
            State & is = _state[i];
            Thing & t = m.thing[p.thing];
            for ( uint16_t & w : is.what )
                w = NONE;
            const auto becomes = [&p]( const char * const kind, const uint32_t sort ) {
                p.kind = kindOf( { kind, static_cast<uint32_t>( strlen( kind ) ) } );
                p.sort = sort;
            };
            const auto keeps = [&]() { /* a band for its guards */
                Band b = {};
                for ( Stack & k : b.stack )
                    k = { NONE, 0 };
                p.band = static_cast<uint16_t>( m.bands );
                p.guarded = more( m.band, m.bands, b );
                return p.guarded;
            };
            if ( p.band != NONE )
                ready( m.band[p.band].stack, -1 );
            if ( KIND[p.kind].is == IS_PRISON ) {
                Stack one[STACKS];
                std::fill( one, one + STACKS, Stack{ NONE, 0 } );
                one[0].what = static_cast<uint16_t>( HERO | p.text );
                ready( one, -1 );
            }
            switch ( KIND[p.kind].is ) {
            case IS_ANY_PILE: {
                const int k = static_cast<int>( chance( MATERIALS ) );
                becomes( "material_pile", nth( PILES, k ) );
                snprintf( file, sizeof file, "Resources.%s", PILE_FILE[k] );
                picture( t, file );
                [[fallthrough]];
            }
            case IS_PILE:
                is.kind = static_cast<uint8_t>( std::max( among( p.sort, PILES ), 0 ) );
                is.many = static_cast<uint16_t>( is.kind == GOLD ? ( 4 + chance( 5 ) ) * 100 : is.kind <= ORE ? 4 + chance( 5 ) : 2 + chance( 3 ) );
                break;
            case IS_CAMPFIRE:
                is.what[0] = static_cast<uint16_t>( ( 3 + chance( 3 ) ) * 100 );
                is.kind = static_cast<uint8_t>( WOOD + chance( MATERIALS - 1 ) );
                is.many = static_cast<uint16_t>( is.what[0] / 100 * ( is.kind <= ORE ? 2 : 1 ) );
                break;
            case IS_FLOTSAM:
                is.kind = WOOD;
                is.many = static_cast<uint16_t>( 5 + chance( 6 ) );
                is.what[0] = static_cast<uint16_t>( 1000 - is.many * 100 );
                break;
            case IS_TREASURE:
                if ( const int k = among( p.sort, CHESTS ); k < 2 )
                    is.what[0] = static_cast<uint16_t>( relic( k == 1 ? 2 : 0 ) );
                else if ( const uint32_t luck = chance( 10 ); luck < 9 )
                    is.many = static_cast<uint16_t>( 1000 + luck / 3 * 500 );
                else
                    is.what[0] = static_cast<uint16_t>( relic( 1 ) );
                break;
            case IS_CORPSE:
            case IS_SURVIVOR:
                is.what[0] = static_cast<uint16_t>( relic( 1 ) );
                break;
            case IS_WAGON:
                for ( uint32_t k = 0, n = 2 + chance( 2 ); k < n; ++k )
                    is.what[k] = static_cast<uint16_t>( relic( POTION ) );
                break;
            case IS_ANY_ARTIFACT:
            case IS_ANY_POTION:
                is.what[0] = static_cast<uint16_t>( relic( KIND[p.kind].is == IS_ANY_POTION ? POTION : std::max( among( p.sort, "item|treasure|minor|major" ), 0 ) ) );
                if ( is.what[0] != NONE ) {
                    becomes( "artifact", _relic[is.what[0]].word );
                    if ( const int k = m.modelOf( _relic[is.what[0]].picture ); k >= 0 )
                        t.model = static_cast<uint16_t>( k );
                }
                break;
            case IS_ARTIFACT:
                for ( int k = 0; k < _relics; ++k )
                    if ( _relic[k].word == p.sort )
                        is.what[0] = static_cast<uint16_t>( k );
                break;
            case IS_MINE:
                is.kind = static_cast<uint8_t>( std::max( among( p.sort, MINES ), 0 ) );
                is.many = A_DAY[is.kind];
                break;
            case IS_OLD_MINE:
                is.kind = static_cast<uint8_t>( std::max( among( p.sort, OLD_MINES ), 0 ) );
                is.many = A_DAY[is.kind];
                if ( p.band == NONE && keeps() )
                    squat( m.band[p.band].stack, is.kind );
                break;
            case IS_WINDMILL:
                weekly( is, true );
                break;
            case IS_ANY_WEEKLY: {
                const int k = static_cast<int>( WOOD + chance( MATERIALS - 1 ) );
                becomes( "weekly_material_generator", nth( WEEKLY, k ) );
                snprintf( file, sizeof file, "mine.Weekly.%s", WEEKLY_FILE[k] );
                picture( t, file );
                [[fallthrough]];
            }
            case IS_WEEKLY:
                is.kind = static_cast<uint8_t>( std::max( among( p.sort, WEEKLY ), 0 ) );
                weekly( is, false );
                break;
            case IS_ANY_DWELLING: {
                int home = -1;
                uint32_t n = 0;
                for ( int h = 0; h < static_cast<int>( sizeof HOME / sizeof *HOME ); ++h )
                    for ( int c = 0; c < _creatures && HOME[h].file; ++c )
                        if ( !strcasecmp( _creature[c].word, HOME[h].creature ) && _creature[c].level == std::max<int>( p.number, 1 ) && ( p.linked >= TOWNS || p.linked == _creature[c].alignment ) && !chance( ++n ) )
                            home = h;
                if ( home < 0 )
                    break;
                becomes( "creature_dwelling", homeOf( home ) );
                snprintf( file, sizeof file, "creature generators.%s", HOME[home].file );
                picture( t, file );
                [[fallthrough]];
            }
            case IS_DWELLING:
                for ( int h = 0; h < static_cast<int>( sizeof HOME / sizeof *HOME ); ++h )
                    if ( homeOf( h ) == p.sort )
                        for ( int c = 0; c < _creatures; ++c )
                            if ( !strcasecmp( _creature[c].word, HOME[h].creature ) ) {
                                is.what[0] = static_cast<uint16_t>( c );
                                is.many = _creature[c].growth;
                                /* some of them stay with it till they are beaten */
                                static const uint16_t WORTH[5] = { 0, 0, 166, 750, 2000 };
                                if ( const Creature & k = _creature[c]; t.owner >= PLAYERS && k.level > 1 && k.level <= 4 && k.experience && keeps() )
                                    m.band[p.band].stack[0] = { static_cast<uint16_t>( c ), static_cast<uint16_t>( std::max( 1, ( WORTH[k.level] + k.experience / 2 ) / k.experience ) ) };
                            }
                break;
            case IS_ANY_TEMPLE: {
                const int k = p.linked < 5 ? p.linked : static_cast<int>( chance( 5 ) );
                becomes( "temple", nth( TEMPLES, k ) );
                snprintf( file, sizeof file, "moral-luck boosters.Temple of %s", TEMPLE_FILE[k] );
                picture( t, file );
                break;
            }
            case IS_ANY_SHELF:
                p.linked = p.linked < 5 ? p.linked : static_cast<uint8_t>( chance( 5 ) );
                becomes( "conservatory", hashed( SCHOOLS[p.linked] ) );
                snprintf( file, sizeof file, "mage_guilds.%s", SCHOOLS[p.linked] );
                picture( t, file );
                [[fallthrough]];
            case IS_SHELF:
                for ( uint8_t k = 0; k < 5; ++k )
                    p.linked = p.sort == hashed( SCHOOLS[k] ) ? k : p.linked;
                [[fallthrough]];
            case IS_SMITH:
                is.what[0] = static_cast<uint16_t>( chance( 65536 ) );
                break;
            case IS_ANY_SHRINE:
                p.linked = p.linked < 5 ? p.linked : static_cast<uint8_t>( chance( 5 ) );
                becomes( "shrine", p.sort );
                snprintf( file, sizeof file, "shrines.%s %d", SCHOOLS[p.linked], std::clamp<int>( p.number, 1, 5 ) );
                picture( t, file );
                [[fallthrough]];
            case IS_SHRINE: {
                const int k = oneOf( p.linked, std::clamp<int>( p.number, 1, 5 ) );
                is.many = k < 0 ? NONE : static_cast<uint16_t>( k );
                break;
            }
            case IS_ANY_ALTAR: {
                static const char * const FILE[9] = { "Tactician", "Combat", "Scout", "Noble", "Priest", "Scholar", "Lich", "Sorcerer", "Druid" };
                const Course * const c = m.courseOf( p.thing );
                const int all = 511, own = p.linked < 5 ? 1 << ( 4 + p.linked ) : p.linked == 5 ? 15 : all, may = c ? c->may[0] | c->may[1] << 8 : all;
                const int of = own & may ? own & may : may ? may : own;
                int k = 0;
                for ( int n = static_cast<int>( chance( static_cast<uint32_t>( __builtin_popcount( static_cast<unsigned>( of ) ) ) ) ) + 1; n; ++k )
                    n -= of >> k & 1;
                --k;
                becomes( "teacher", nth( ALTARS, k ) );
                snprintf( file, sizeof file, "Scholars.%s", FILE[k] );
                picture( t, file );
                [[fallthrough]];
            }
            case IS_ALTAR:
            case IS_SCHOOL:
                campus( p, is );
                break;
            case IS_TREE:
                is.kind = chance( 2 ) ? GEMS : GOLD;
                break;
            case IS_LUCKY:
                is.kind = static_cast<uint8_t>( chance( 2 ) ); /* an idol: luck or morale */
                break;
            default:
                sets( i );
            }
            h3::alive();
        }
        tunnels();
        return true;
    }

    /* the two of the two levels that are the nearest to each other belong together, then the next two */
    void World::tunnels()
    {
        const Map & m = *_map;
        for ( ;; ) {
            uint32_t least = 0xFFFFFFFF;
            int a = -1, b = -1;
            for ( uint32_t i = 0; i < m.places; ++i )
                for ( uint32_t k = 0; KIND[m.place[i].kind].is == IS_TUNNEL && _state[i].what[0] == NONE && k < m.places; ++k ) {
                    const Thing &t = m.thing[m.place[i].thing], &u = m.thing[m.place[k].thing];
                    if ( t.level || !u.level || KIND[m.place[k].kind].is != IS_TUNNEL || _state[k].what[0] != NONE )
                        continue;
                    const int r = t.row - u.row, c = t.column - u.column;
                    if ( const uint32_t far = static_cast<uint32_t>( r * r + c * c ); far < least )
                        least = far, a = static_cast<int>( i ), b = static_cast<int>( k );
                }
            if ( a < 0 )
                return;
            _state[a].what[0] = static_cast<uint16_t>( b );
            _state[b].what[0] = static_cast<uint16_t>( a );
        }
    }

    /* ---- flags, what is gone, a new day ---- */
    void World::flags()
    {
        ++owns;
        int n = 1 + ARROWS + _room * 2;
        for ( uint32_t i = 0; i < _map->things; ++i ) {
            const Thing & t = _map->thing[i];
            const Head * const h = _view->headOf( t );
            if ( !h || !h->flagged )
                continue;
            if ( regained( t ) )
                notes( t, 1 );
            Actor a = {};
            if ( t.owner < PLAYERS && _flag[t.owner] ) {
                const int column = h->deep ? std::clamp( ( h->flagX >> 5 ) - h->first, 0, h->deep - 1 ) : 0;
                a = { _flag[t.owner], static_cast<int16_t>( _map->x( t.row, t.column ) + h->flagX ), static_cast<int16_t>( _map->y( t.row, t.column ) - _view->highOf( t ) + h->flagY ),
                      static_cast<int16_t>( std::min( h->deep ? h->depths()[column] - t.row - t.column : -t.row - t.column, 32766 ) ), 0, t.level, _flag[t.owner]->fps, NONE };
            }
            _view->put( n++, a );
        }
    }

    void World::take( Thing & t )
    {
        const Head * const h = _view->headOf( t );
        const Thing was = t;
        ++owns;
        notes( t, 2 );
        _view->drop( t );
        if ( h )
            _ways.renew( was, *h, *_view );
    }

    void World::gain( const int player, const int material, const int32_t n )
    {
        if ( player < PLAYERS )
            funds[player][material] = std::clamp<int32_t>( funds[player][material] + n, 0, 99999999 );
    }

    void World::newDay()
    {
        grow();
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Thing & t = _map->thing[p.thing];
            State & s = _state[i];
            const Is is = KIND[p.kind].is;
            if ( is == IS_MINE && t.owner < PLAYERS )
                gain( t.owner, s.kind, s.many );
            else if ( is == IS_WINDMILL || is == IS_WEEKLY ) {
                s.left -= s.left > 0;
                if ( !s.left && t.owner < PLAYERS ) {
                    gain( t.owner, s.many ? s.kind : int( GOLD ), s.many ? s.many : 500 );
                    weekly( s, is == IS_WINDMILL );
                    s.left = WEEK;
                }
            }
            else if ( is == IS_MANA )
                s.left -= s.left > 0;
            else if ( is == IS_DWELLING && s.what[0] != NONE && t.owner < PLAYERS ) { /* a week's growth, day by day */
                const int week = _creature[s.what[0]].growth, d = day % WEEK;
                s.many = static_cast<uint16_t>( std::min( s.many + week * ( d + 1 ) / WEEK - week * d / WEEK, 9999 ) );
            }
            else
                nights( i );
        }
        for ( int i = 0; i < _armies; ++i )
            for ( uint8_t & d : _march[i].left )
                d -= d > 0;
        for ( int i = 0; i < _armies; ++i )
            _march[i].finds = 0;
        for ( uint32_t i = 0; i < _map->heroes; ++i ) { /* a night heals */
            _deeds[i].hurt = 0;
            _deeds[i].spells = static_cast<uint8_t>( _deeds[i].spells & ~SIGHT );
        }
        const auto rises = [this]( Stack ( &s )[STACKS], const int owner ) {
            for ( int i = 0; i < STACKS && owner < PLAYERS; ++i )
                if ( s[i].what != NONE && s[i].what & HERO )
                    wakes( s[i].what & ~HERO, owner, s );
        };
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there )
                rises( _army[i].stack, _army[i].owner );
        for ( int i = 0; i < _towns; ++i )
            rises( _town[i].stack, where( _town[i] ).owner );
        for ( uint32_t i = 0; i < _map->places; ++i ) /* who holds a pass or a mine */
            if ( const Place & p = _map->place[i]; p.guarded && p.band != NONE && ( KIND[p.kind].is == IS_GARRISON || KIND[p.kind].is == IS_MINE ) )
                rises( _map->band[p.band].stack, _map->thing[p.thing].owner );
    }

    const State * World::stateOf( const Thing & t ) const
    {
        const Place * const p = _map->placeOf( t );
        return p ? _state + ( p - _map->place ) : nullptr;
    }

    /* ---- the texts ---- */
    /* the one of its own sort goes before that of all of its kind */
    bool World::words( const Place & p, const char * const key, char * const to, const uint32_t room )
    {
        to[0] = 0;
        if ( !_table )
            return false;
        bool some = false;
        for ( _table->again(); _table->row(); ) {
            const Word sort = _table->cell( 1 );
            if ( !_table->cell( 0 ).is( KIND[p.kind].word ) || !_table->cell( 3 ).is( key ) || ( sort.n ? Store::hash( sort.s, sort.n ) != p.sort : some ) )
                continue;
            copy( to, room, _table->cell( 4 ) );
            some = true;
            if ( sort.n )
                break;
        }
        if ( KIND[p.kind].is == IS_SHRINE && _state[&p - _map->place].many < _spells ) {
            const Told taught_ = told( _state[&p - _map->place].many );
            char name[24], s[40];
            snprintf( name, sizeof name, "%d", taught_.level );
            change( to, room, "%spell_level", name );
            change( to, room, "%spell_name", taught_.name );
            snprintf( name, sizeof name, "%s.town", SCHOOLS[taught_.school] );
            phrase( name, s, sizeof s );
            change( to, room, "%magic_type", s );
            titleOfSkill( skill::LIFE + taught_.school, taught_.level, s, sizeof s );
            change( to, room, "%skill_name", s );
        }
        if ( KIND[p.kind].is == IS_SCHOOL ) {
            char list[160];
            uint32_t at = 0;
            list[0] = 0;
            for ( int i = 0, k; i < 4 && ( k = courseAt( _state[&p - _map->place], i ) ) >= 0 && at < sizeof list; ++i ) {
                char name[48];
                nameOfSkill( k, name, sizeof name );
                if ( !i && _named >= 0 ) { /* the one of its skills that was chosen */
                    char chosen_[48];
                    nameOfSkill( _named, chosen_, sizeof chosen_ );
                    change( to, room, "%skill_name", chosen_ );
                }
                else if ( !i && _named != UNNAMED )
                    change( to, room, "%skill_name", name );
                const bool last = i == 3 || courseAt( _state[&p - _map->place], i + 1 ) < 0;
                at += static_cast<uint32_t>( snprintf( list + at, sizeof list - at, "%s%s%s%s", !i ? "" : last ? " " : ", ", i && last ? _word[AND] : "", i && last ? " " : "", name ) );
            }
            change( to, room, "%skill_list", list );
        }
        if ( const State & s = _state[&p - _map->place]; strchr( to, '%' ) ) {
            const Is is = KIND[p.kind].is;
            char name[48];
            if ( is == IS_ALTAR && courseAt( s, 0 ) >= 0 ) {
                nameOfSkill( courseAt( s, 0 ), name, sizeof name );
                change( to, room, "%skill_type", name );
            }
            else if ( is == IS_MANA ) {
                snprintf( name, sizeof name, "%d%%", FILLS[std::clamp( among( p.sort, WELLS ), 0, 4 )] );
                change( to, room, "%percentage", name );
            }
            else if ( is == IS_WEEKLY && !strcmp( key, "help" ) && s.kind < MATERIALS )
                change( to, room, "%material_name", _word[s.kind] );
        }
        spellless( to, room );
        return some;
    }

    void World::nameOf( const Thing & t, char * const to, const uint32_t room )
    {
        const Place * const p = _map->placeOf( t );
        to[0] = 0;
        if ( !p )
            return;
        void * const room_ = _table ? nullptr : bigAlloc( sizeof( Table ) );
        Table * const mine = room_ ? new ( room_ ) Table( *_store, TEXTS ) : nullptr;
        if ( mine )
            _table = mine;
        if ( KIND[p->kind].is == IS_ARTIFACT && _state[p - _map->place].what[0] != NONE )
            nameOf( _state[p - _map->place].what[0], false, to, room );
        else
            /* what it teaches is told where there is room for it: not in a window's title */
            words( *p, ( KIND[p->kind].is == IS_SHRINE || ( KIND[p->kind].is == IS_SCHOOL && _state[p - _map->place].many == NONE && _state[p - _map->place].what[0] != NONE && _state[p - _map->place].what[1] == NONE ) ) && room >= 96 && _state[p - _map->place].kind >> me & 1 ? "name_visited" : "name", to, room );
        for ( char * c = to; ( c = strchr( c, '\n' ) ); )
            *c = ' ';
        if ( mine ) {
            mine->~Table();
            bigFree( mine );
            _table = nullptr;
        }
    }

    void World::nameOf( const int relic, const bool article, char * const to, const uint32_t room ) const
    {
        if ( relic & ( A_SCROLL | A_PARCHMENT ) ) { /* "Fireball Scroll" */
            const bool sheet = relic & A_PARCHMENT;
            const Told is = told( relic & 0xFF );
            for ( Table t( *_store, _mute ? "" : RELICS ); t.row(); )
                if ( t.cell( 0 ).is( sheet ? "parchment" : "scroll" ) ) {
                    copy( to, room, t.cell( article ? 3 : 2 ) );
                    if ( strstr( to, "%spell_name" ) ) {
                        change( to, room, "%spell_name", is.name );
                        return;
                    }
                }
            snprintf( to, room, "%s%s of %s", !article ? "" : "a ", sheet ? ( article ? "parchment" : "Parchment" ) : article ? "scroll" : "Scroll", is.name );
            return;
        }
        Table t( *_store, _mute ? "" : RELICS );
        to[0] = 0;
        for ( int i = -2; t.row(); ++i )
            if ( i == relic ) {
                copy( to, room, t.cell( article ? 3 : 2 ) );
                return spellless( to, room );
            }
    }

    void World::put( const char * const what, const char * const by )
    {
        change( say->text, sizeof say->text, what, by );
        change( say->left, sizeof say->left, what, by );
        change( say->right, sizeof say->right, what, by );
    }
    void World::put( const int32_t n, const int material )
    {
        char s[40];
        snprintf( s, sizeof s, "%ld %s", static_cast<long>( n ), _word[material] );
        put( "%material", s );
        put( "%material_name", _word[material] );
    }

    void World::tells( const char * const key )
    {
        const Place & p = _map->place[_at];
        say->kind = Say::TELLS;
        say->layout = Say::PLAIN;
        say->above = 0;
        words( p, key, say->text, sizeof say->text );
        put( "%object_name", say->title );
    }

    void World::icon( const Say::Set set, const uint32_t layer, const char * const caption, const int well, const bool framed )
    {
        if ( say->icons == sizeof say->icon / sizeof *say->icon )
            return;
        Say::Icon & i = say->icon[say->icons++];
        i.set = set;
        i.name = layer;
        i.well = static_cast<uint8_t>( well );
        i.framed = framed;
        snprintf( i.words, sizeof i.words, "%s", caption );
    }
    void World::iconOf( const int material, const int32_t n, const bool daily )
    {
        static const char * const LAYER[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
        char s[56];
        snprintf( s, sizeof s, daily ? "+%ld %s/%s" : "%ld %s", static_cast<long>( n ), _word[material], _word[DAY] );
        icon( Say::MATERIAL, hashed( LAYER[material] ), s );
    }
    void World::iconOf( const char * const stat, const int32_t n, const int word, const char * const whose )
    {
        char s[56];
        snprintf( s, sizeof s, "%s%s%+ld %s", whose ? whose : "", whose ? ": " : "", static_cast<long>( n ), _word[word] );
        icon( word == LUCK || word == MORALE ? Say::LUCK : Say::STAT, hashed( stat ), s );
    }

    void World::pictureOf( const int relic, const char * const name )
    {
        Say::Set set;
        uint32_t layer;
        looks( relic, set, layer );
        icon( set, layer, name );
    }
    void World::looks( const int relic, Say::Set & set, uint32_t & layer ) const
    {
        if ( relic & ( A_SCROLL | A_PARCHMENT ) ) {
            const Told is = told( relic & 0xFF );
            set = static_cast<Say::Set>( Say::SPELL + is.school );
            layer = is.icon;
            return;
        }
        set = static_cast<Say::Set>( _relic[relic].set );
        layer = _relic[relic].word;
    }
    void World::describe( const int relic, Say & s )
    {
        nameOf( relic, false, s.title, sizeof s.title );
        looks( relic, s.icon[0].set, s.icon[0].name );
        s.icons = 1;
        if ( relic & ( A_SCROLL | A_PARCHMENT ) ) {
            phrase( relic & A_SCROLL ? "scroll_help.artifact" : "parchment_help.artifact", s.text, sizeof s.text );
            replaced( s.text, sizeof s.text, "%spell_name", told( relic & 0xFF ).name );
            return;
        }
        Table t( *_store, RELICS );
        for ( int i = -2; t.row(); ++i )
            if ( i == relic )
                copy( s.text, sizeof s.text, t.cell( 7 ) );
    }
    void World::give( const int relic, const uint16_t to )
    {
        hand( relic, to == NONE ? static_cast<uint16_t>( chosen ) : to );
        char name[56];
        nameOf( relic, false, name, sizeof name );
        pictureOf( relic, name );
        put( "%artifact_name", name );
        nameOf( relic, true, name, sizeof name );
        put( "%an_artifact", name );
    }

    const char * World::wordAnd() const
    {
        return _word[AND];
    }

    /* ---- the heroes ---- */
    int World::heroesOf( const Army & a, uint16_t ( &who )[STACKS] ) const
    {
        int n = 0;
        for ( const Stack & s : a.stack )
            if ( s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead )
                who[n++] = s.what & static_cast<uint16_t>( ~HERO );
        return n;
    }
    void World::namesOf( const uint16_t * const who, const int n, char * const to, const uint32_t room ) const
    {
        uint32_t at = 0;
        to[0] = 0;
        for ( int i = 0; i < n && at < room; ++i ) {
            const char * const name = _map->hero[who[i]].name;
            const int k = snprintf( to + at, room - at, "%s%s%s%s", !i ? "" : i + 1 < n ? ", " : " ", i && i + 1 == n ? _word[AND] : "", i && i + 1 == n ? " " : "", name[0] ? name : "a hero" );
            at += static_cast<uint32_t>( std::max( k, 0 ) );
        }
    }
    bool World::visited( const int hero, const bool now )
    {
        for ( uint32_t i = 0; i < _visits; ++i )
            if ( _visit[i].a == _at && _visit[i].b == hero )
                return true;
        if ( now )
            more( _visit, _visits, Pair{ static_cast<uint16_t>( _at ), static_cast<uint16_t>( hero ) } );
        return false;
    }
    void World::raise( const int hero, const uint32_t experience, const bool asked )
    {
        Deeds & d = _deeds[hero];
        uint32_t is = d.experience + experience;
        /* the map may say how far its owner's heroes can come */
        if ( const int p = playerOf( hero ); p < PLAYERS && _map->highest[p] )
            is = std::max( d.experience, std::min<uint32_t>( is, h4::needs( std::min<int>( _map->highest[p], skill::LAST_LEVEL ) ) ) );
        d.experience = is;
        if ( !asked )
            ripens( hero );
    }
    void World::learn( const int hero, const uint32_t experience )
    {
        const int before = earned( hero );
        raise( hero, experience, me == eye );
        const int now = earned( hero );
        char whose[40];
        const char * const name = _map->hero[hero].name;
        if ( now > before )
            snprintf( whose, sizeof whose, "%s (%d)", name[0] ? name : "a hero", now );
        else
            snprintf( whose, sizeof whose, "%s", name[0] ? name : "a hero" );
        iconOf( "experience", static_cast<int32_t>( experience ), EXPERIENCE, whose );
    }

    /* what holds till the next battle; the text is of whether it does anything now */
    void World::bless( const int slot, const int luck, const int morale )
    {
        March & m = _march[chosen];
        if ( m.blessed >> slot & 1 )
            return tells( "empty" );
        m.blessed |= 1u << slot;
        m.luck = static_cast<int8_t>( std::min( m.luck + luck, 10 ) );
        m.morale = static_cast<int8_t>( std::min( m.morale + morale, 10 ) );
        tells( "initial" );
        char layer[16];
        snprintf( layer, sizeof layer, "%d luck", luck );
        if ( luck )
            iconOf( layer, luck, LUCK );
        snprintf( layer, sizeof layer, "%d morale", morale );
        if ( morale )
            iconOf( layer, morale, MORALE );
    }

    /* hero < 0: only what it would give, as the window shows it; else that hero has it, and nothing more is said */
    void World::gem( const int hero )
    {
        static const struct
        {
            const char * stat;
            int by;
        } GIVES[4] = { { "spell_points", 6 }, { "melee_defense", 6 }, { "melee_attack", 6 }, { "speed", 2 } };
        const int is = std::clamp( among( _map->place[_at].sort, GEM ), 0, 3 );
        if ( hero < 0 ) {
            char s[16];
            snprintf( s, sizeof s, "+%d", GIVES[is].by );
            return icon( Say::STAT, hashed( GIVES[is].stat ), s );
        }
        Deeds & d = _deeds[hero];
        switch ( is ) {
        case 0:
            d.more = static_cast<int16_t>( d.more + 6 );
            d.points = static_cast<int16_t>( d.points + 6 );
            break;
        case 1:
            d.defence = static_cast<int8_t>( std::min( d.defence + 6, 120 ) );
            break;
        case 2:
            d.attack = static_cast<int8_t>( std::min( d.attack + 6, 120 ) );
            break;
        default:
            d.speed = static_cast<int8_t>( std::min( d.speed + 2, 120 ) );
        }
        take( _map->thing[_map->place[_at].thing] );
    }

    void World::learnOfTree( const int hero )
    {
        const int material = _state[_at].kind, cost = material == GOLD ? TREE_GOLD : TREE_GEMS;
        if ( funds[me][material] < cost )
            return;
        gain( me, material, -cost );
        visited( hero, true );
        tells( "paid" );
        put( cost, material );
        learn( hero, h4::needs( earned( hero ) + 1 ) - _deeds[hero].experience );
    }

    /* ---- from one place to another ---- */
    /* where one stands who comes out of it: beside an entry, as near to the object's corner that is seen as there is room */
    bool World::exitOf( const Thing & t, const bool sea, Spot & to, const bool anyhow ) const
    {
        const Head * const h = _view->headOf( t );
        int best = -1;
        for ( int r = t.row - 1; h && r <= t.row + h->rows; ++r )
            for ( int c = t.column - 1; c <= t.column + h->columns; ++c ) {
                const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), t.level, false };
                if ( !_ways.there( s ) || _ways.sea( s ) != sea || ( !anyhow && _ways.held( s ) != Ways::FREE ) || _ways.enters( s ) || r + c <= best )
                    continue;
                for ( int d = 0; d < DIRECTIONS; ++d ) {
                    const Spot in{ static_cast<int16_t>( r + ROW_BY[d] ), static_cast<int16_t>( c + COLUMN_BY[d] ), t.level, false };
                    if ( Ways::enters( t, *h, in ) && _ways.entry( s, d ) ) {
                        best = r + c;
                        to = s;
                    }
                }
            }
        return best >= 0;
    }

    void World::jump( const uint32_t place )
    {
        Army & a = _army[chosen];
        Spot to{};
        if ( !exitOf( _map->thing[_map->place[place].thing], a.boat != 255, to ) )
            return tells( "denied_no_room" );
        if ( me == eye ) {
            sound( "miscellaneous.teleport_out" );
            sound( "miscellaneous.teleport_in" );
        }
        _ways.hold( a.at, Ways::FREE );
        const uint8_t level = a.at.level;
        a.at = to;
        _ways.hold( to, heldBy( a ) );
        _ways.guard( level );
        _ways.guard( to.level );
        _fog.begin();
        watch();
        stand( chosen );
        jumped = true;
        if ( KIND[_map->place[_at].kind].is == IS_WHIRLPOOL )
            whirl( a );
        say->kind = Say::NOTHING;
    }

    /* a tenth of all creatures are lost, but not the last one */
    void World::whirl( Army & a )
    {
        uint16_t who[STACKS];
        bool some = heroesOf( a, who ) > 0;
        for ( const Stack & s : a.stack )
            some = some || ( s.what != NONE && s.many > 1 );
        for ( Stack & s : a.stack )
            if ( s.what != NONE && !( s.what & HERO ) ) {
                const int lost = ( s.many + 9 ) / 10;
                if ( lost < s.many )
                    s.many = static_cast<uint16_t>( s.many - lost );
                else if ( some )
                    s = { NONE, 0 };
                else
                    some = true;
            }
    }

    /* ---- the visit ---- */
    void World::visit()
    {
        _against = PEACE;
        inn = -1;
        say->kind = Say::NOTHING;
        puzzle = -1;
        say->icons = say->rows = 0;
        say->layout = Say::PLAIN;
        say->above = 0;
        say->poor = false;
        say->title[0] = say->text[0] = say->left[0] = say->right[0] = 0;
        say->tune = nullptr;
        jumped = false;
        const Thing * const on = thingAt( entered );
        if ( on && chosen >= 0 && ( on->kind == A_TOWN || on->kind == ANY_TOWN ) && on->owner != me && ( friends( on->owner, me ) || enterTown( _map->thing[on - _map->thing] ) ) )
            return;
        const Place * const at = on ? _map->placeOf( *on ) : nullptr;
        if ( !at || chosen < 0 )
            return;
        _at = static_cast<int>( at - _map->place );
        const Place & p = *at;
        Thing & t = _map->thing[p.thing];
        State & s = _state[_at];
        Army & a = _army[chosen];
        const Head * const h = _view->headOf( t );
        say->x = static_cast<int16_t>( _map->x( t.row, t.column ) + ( h ? ( h->ix0 + h->ix1 ) / 2 : 0 ) );
        say->y = static_cast<int16_t>( _map->y( t.row, t.column ) - _view->highOf( t ) + ( h ? h->y0 : 0 ) );
        say->level = t.level;
        const Is is = KIND[p.kind].is;
        say->tune = me == eye ? tuneOf( _at ) : nullptr;
        if ( is == IS_PILE ) { /* no window for them */
            if ( me == eye )
                soundPick();
            gain( me, s.kind, s.many );
            say->kind = Say::RISES;
            snprintf( say->text, sizeof say->text, "+%d %s", s.many, _word[s.kind] );
            return take( t );
        }
        Table texts( *_store, _mute ? "" : TEXTS );
        _table = &texts;
        nameOf( t, say->title, sizeof say->title );
        uint16_t who[STACKS];
        const int heroes = heroesOf( a, who );
        char names[160];
        const auto note = [this]( const char * const s ) {
            say->kind = Say::NOTE;
            snprintf( say->text, sizeof say->text, "%s: %s", say->title, s );
        };
        /* of those who have not been here, each once */
        const auto once = [&]( const auto & does ) {
            uint16_t anew[STACKS];
            int n = 0;
            for ( int i = 0; i < heroes; ++i )
                if ( !visited( who[i], true ) )
                    anew[n++] = who[i];
            tells( !heroes ? "no_heroes" : !n ? "visited" : n == 1 ? "one_hero" : "several_heroes" );
            namesOf( anew, n, names, sizeof names );
            put( n > 1 ? "%hero_names" : "%hero_name", names );
            put( n > 1 ? "%Hero_names" : "%Hero_name", names );
            speaks( say->text, sizeof say->text, n && _map->hero[anew[0]].man == 1 );
            for ( int i = 0; i < n; ++i )
                does( anew[i] );
        };
        /* it is the player's now, or was before; false: that is all */
        const auto claims = [&]() {
            if ( t.owner == me )
                return true;
            if ( friends( t.owner, me ) ) {
                tells( is == IS_MINE || is == IS_OLD_MINE ? "help" : "refused_ally" );
                return false;
            }
            if ( p.guarded ) {
                warns( is == IS_DWELLING ? "guarded" : is == IS_OLD_MINE ? "initial" : "initial_guarded" );
                return false;
            }
            if ( !heroes ) {
                tells( "no_heroes" );
                return false;
            }
            t.owner = static_cast<uint8_t>( me );
            owned( t );
            if ( me == eye )
                sound( "miscellaneous.flag_mine" );
            return me < PLAYERS; /* those of nobody have no use for it, only nobody else has it */
        };
        /* the other ends, of its own colour: chosen when there are several */
        const auto goes = [&]( const Is to ) {
            const bool sea = a.boat != 255;
            Spot out;
            int n = 0, open = 0;
            for ( int turn = 0; turn < 2 && !open; ++turn )
                for ( uint32_t i = 0; i < _map->places; ++i ) {
                    const Place & o = _map->place[i];
                    if ( static_cast<int>( i ) == _at || KIND[o.kind].is != to || ( to != IS_WHIRLPOOL && to != IS_FERRY /* its second word is how the pier lies, not where it leads */ && o.sort != p.sort ) )
                        continue;
                    n += !turn;
                    if ( !turn && !exitOf( _map->thing[o.thing], sea, out ) )
                        continue;
                    if ( say->rows == sizeof say->row / sizeof *say->row )
                        break;
                    if ( turn && open )
                        break;
                    ++open;
                    say->of[say->rows] = static_cast<int16_t>( i );
                    snprintf( say->row[say->rows], sizeof *say->row, "%.40s %d", say->title, say->rows + 1 );
                    if ( o.text )
                        snprintf( say->row[say->rows], sizeof *say->row, "%s", _map->text + o.text );
                    ++say->rows;
                }
            if ( !n )
                return tells( "denied" );
            if ( to == IS_WHIRLPOOL || say->rows < 2 )
                return jump( static_cast<uint32_t>( say->of[to == IS_WHIRLPOOL ? chance( say->rows ) : 0] ) );
            tells( "initial" );
            say->kind = Say::CHOOSES;
            say->layout = Say::TELEPORT; /* the game's window: each with a small map of where it is */
        };
        March & m = _march[chosen];

        switch ( is ) {
        case IS_CAMPFIRE:
        case IS_FLOTSAM: {
            tells( "initial" );
            char list[96];
            snprintf( list, sizeof list, "%d %s %s %d %s", s.what[0], _word[GOLD], _word[AND], s.many, _word[s.kind] );
            if ( !s.what[0] )
                snprintf( list, sizeof list, "%d %s", s.many, _word[s.kind] );
            put( "%material_list", list );
            if ( s.what[0] )
                iconOf( GOLD, s.what[0] );
            iconOf( s.kind, s.many );
            gain( me, GOLD, s.what[0] );
            gain( me, s.kind, s.many );
            take( t );
            break;
        }
        case IS_TREASURE:
            if ( const int k = among( p.sort, CHESTS ); s.many ) {
                if ( k == 2 && heroes ) {
                    tells( "initial" );
                    say->kind = Say::CHEST;
                    words( p, "gold", say->left, sizeof say->left );
                    words( p, "experience", say->right, sizeof say->right );
                    put( s.many, GOLD );
                    snprintf( names, sizeof names, "%d", s.many - LESS );
                    put( "%experience", names );
                    break;
                }
                tells( k == 2 ? "creature_gold" : "gold" );
                put( s.many, GOLD );
                iconOf( GOLD, s.many );
                gain( me, GOLD, s.many );
            }
            else {
                tells( k < 2 ? "initial" : "artifact" );
                if ( s.what[0] != NONE )
                    give( s.what[0] );
            }
            take( t );
            break;
        case IS_CORPSE:
        case IS_SURVIVOR:
            tells( "initial" );
            if ( s.what[0] != NONE )
                give( s.what[0] );
            take( t );
            break;
        case IS_WAGON: {
            tells( "initial" );
            names[0] = 0;
            size_t n = 0;
            for ( int i = 0; i < 3; ++i )
                if ( s.what[i] != NONE ) {
                    give( s.what[i] );
                    const bool last = i == 2 || s.what[i + 1] == NONE;
                    n += static_cast<size_t>( snprintf( names + n, sizeof names - n, "%s%s%s%s", !i ? "" : last ? " " : ", ", i && last ? _word[AND] : "", i && last ? " " : "", say->icons ? say->icon[say->icons - 1].words : "" ) );
                    n = std::min( n, sizeof names - 1 );
                }
            put( "%artifact_list", names );
            take( t );
            break;
        }
        case IS_ARTIFACT:
        case IS_ANY_ARTIFACT:
        case IS_ANY_POTION:
            say->kind = Say::TELLS;
            if ( s.what[0] != NONE ) {
                Table relic( *_store, _mute ? "" : RELICS );
                for ( int i = -2; relic.row(); ++i )
                    if ( i == s.what[0] )
                        copy( say->text, sizeof say->text, relic.cell( 8 ) );
            }
            if ( s.what[0] != NONE )
                give( s.what[0] );
            take( t );
            break;
        case IS_GEM:
            /* the game's window: what it gives, and the heroes one of whom may have it; even when there is only one, for it may be left there */
            tells( heroes ? "initial" : "no heroes" );
            say->kind = heroes ? Say::CHOOSES : Say::ASKS;
            if ( heroes ) {
                say->layout = Say::PICKS;
                gem( -1 );
            }
            for ( int i = 0; i < heroes; ++i ) {
                say->of[i] = static_cast<int16_t>( who[i] );
                namesOf( who + i, 1, say->row[i], sizeof say->row[i] );
                face( who[i], say->row[i] );
                ++say->rows;
            }
            break;
        case IS_TOWER:
        case IS_MAPS:
        case IS_WINDOW: {
            const bool been = visited( NONE - 1 - me, true ); /* the player, whoever came */
            tells( been && is == IS_MAPS ? "empty" : "initial" );
            _fog.begin();
            const int rows = h ? h->rows : 1, columns = h ? h->columns : 1;
            if ( is == IS_TOWER )
                _fog.look( t.row, t.column, rows, columns, t.level, 24, Fog::KNOWN );
            else if ( is == IS_MAPS ) {
                _fog.look( t.row, t.column, rows, columns, t.level, 24, Fog::KNOWN, Fog::LAND );
                _fog.look( t.row, t.column, rows, columns, t.level, 36, Fog::KNOWN, Fog::SEA );
            }
            else
                for ( uint32_t i = 0; i < _map->places; ++i )
                    if ( const Place & o = _map->place[i]; KIND[o.kind].is == IS_EYE && o.sort == p.sort ) {
                        const Thing & eye = _map->thing[o.thing];
                        const Head * const e = _view->headOf( eye );
                        _fog.look( eye.row, eye.column, e ? e->rows : 1, e ? e->columns : 1, eye.level, 9, Fog::KNOWN );
                    }
            watch();
            break;
        }
        case IS_EYE:
            tells( "initial" );
            break;
        case IS_SIGN:
        case IS_BOTTLE:
            say->kind = Say::TELLS;
            snprintf( say->text, sizeof say->text, "%s", p.text ? _map->text + p.text : "" );
            if ( is == IS_BOTTLE )
                take( t );
            break;
        case IS_MINE:
            if ( me == eye && friends( t.owner, me ) )
                billets( _at, chosen );
            else if ( const bool mine = t.owner == me; claims() ) {
                tells( _beaten[0] ? "defeat" : mine ? "help" : "initial" );
                put( "%the_creatures", _beaten );
                put( s.many, s.kind );
                iconOf( s.kind, s.many, true );
            }
            break;
        case IS_OLD_MINE:
            if ( claims() ) { /* it works again */
                tells( _beaten[0] ? "defeat" : "initial_empty" );
                put( "%the_creatures", _beaten );
                put( s.many, s.kind );
                iconOf( s.kind, s.many, true );
                Place & to = _map->place[_at];
                to.kind = kindOf( { "mine", 4 } );
                to.sort = nth( MINES, s.kind );
            }
            break;
        case IS_GARRISON: /* the pass is open to its owner */
            if ( friends( t.owner, me ) ) {
                passes();
                if ( me == eye && !_beaten[0] )
                    billets( _at, chosen );
            }
            else if ( p.guarded )
                _against = A_PLACE;
            else {
                t.owner = static_cast<uint8_t>( me );
                passes();
                owned( t );
                if ( me == eye && !_beaten[0] )
                    billets( _at, chosen );
            }
            break;
        case IS_DWELLING:
        case IS_ANY_DWELLING:
            if ( claims() ) {
                recruits();
            }
            break;
        case IS_WINDMILL:
        case IS_WEEKLY:
            if ( claims() ) {
                const int material = s.many ? s.kind : int( GOLD ), n = s.many ? s.many : 500;
                tells( s.left ? "empty" : "initial" );
                put( n, material );
                put( "%material_name", _word[s.kind] );
                if ( !s.left ) {
                    iconOf( material, n );
                    gain( me, material, n );
                    weekly( s, is == IS_WINDMILL );
                    s.left = WEEK;
                }
            }
            break;
        case IS_BOOSTER:
        case IS_LODGE: {
            const int k = std::max( among( p.sort, is == IS_BOOSTER ? BOOSTERS : LODGES ), 0 ), slot = is == IS_BOOSTER ? k : 4 + k;
            if ( m.left[slot] ) {
                tells( "empty" );
                break;
            }
            m.left[slot] = is == IS_BOOSTER ? DAYS[k] : static_cast<uint8_t>( WEEK );
            tells( "initial" );
            if ( is == IS_BOOSTER ) {
                a.left += FASTER[k];
                iconOf( "movement", FASTER[k] / 100, MOVEMENT );
            }
            break;
        }
        case IS_FOUNTAIN: {
            const int k = among( p.sort, FOUNTAINS );
            if ( k > 3 ) {
                bless( k == 4 ? FORTUNE : YOUTH, k == 4, k == 5 );
                break;
            }
            static const uint8_t GIVES[4] = { STRENGTH, SPEED, VIGOR, STRENGTH | VIGOR };
            const uint8_t gives = GIVES[std::max( k, 0 )];
            bool anew = false;
            for ( int i = 0; i < heroes; ++i ) {
                anew = anew || ( _deeds[who[i]].spells & gives ) != gives;
                _deeds[who[i]].spells |= gives;
            }
            tells( !heroes ? "no_heroes" : anew ? "initial" : "empty" );
            if ( anew && gives & STRENGTH )
                iconOf( "damage", 20, DAMAGE );
            if ( anew && gives & SPEED )
                iconOf( "speed", 2, QUICK );
            if ( anew && gives & VIGOR )
                iconOf( "hit_points", 20, HEALTH );
            for ( int i = 0; i < say->icons; ++i ) /* per cent */
                if ( char * const c = strstr( say->icon[i].words, "20 " ) ) {
                    memmove( c + 3, c + 2, strlen( c + 2 ) + 1 );
                    c[2] = '%';
                }
            break;
        }
        case IS_LUCKY:
            for ( int i = 0; i < 8; ++i )
                if ( !strcmp( LUCKY[i].word, KIND[p.kind].word ) )
                    bless( i, i == 7 ? s.kind : LUCKY[i].luck, i == 7 ? !s.kind : LUCKY[i].morale );
            break;
        case IS_TEMPLE:
        case IS_ANY_TEMPLE: {
            const int of = std::max( among( p.sort, TEMPLES ), 0 );
            const int most = fervour( a, of );
            if ( most )
                bless( PRAYED + of, 0, most );
            const bool did = say->icons;
            tells( !most ? "pray.negative" : did ? "pray.positive" : "pray.empty" );
            if ( !did )
                break;
            /* as the game shows it: everyone of the army, and over each what he gained */
            char layer[16];
            snprintf( layer, sizeof layer, "%d morale", most );
            say->icons = 0; /* not the large picture of it */
            say->above = hashed( layer );
            snprintf( say->gained, sizeof say->gained, "+%d", most );
            for ( const Stack & k : a.stack )
                if ( k.what == NONE )
                    continue;
                else if ( k.what & HERO )
                    face( k.what & ~HERO, nameless( k.what & ~HERO ) );
                else {
                    char name[24];
                    snprintf( name, sizeof name, "%s", _creature[k.what].name );
                    name[0] = static_cast<char>( tolower( static_cast<unsigned char>( name[0] ) ) );
                    icon( Say::CREATURE, hashed( _creature[k.what].word ), name );
                }
            break;
        }
        case IS_MANA: {
            const int k = among( p.sort, WELLS );
            const bool vortex = k == 5;
            bool some = false;
            if ( vortex && !s.left ) { /* one hero steps into it, once a week: the game's window, with what each would gain */
                int n = 0;
                for ( int i = 0; i < heroes; ++i )
                    n += _deeds[who[i]].points < mostPoints( who[i] ) * 2;
                tells( !heroes ? "no_heroes" : n ? "initial" : "empty" );
                if ( !n )
                    break;
                say->kind = Say::CHOOSES;
                say->layout = Say::VORTEX;
                icon( Say::STAT, hashed( "spell_points" ), "" );
                for ( int i = 0; i < heroes; ++i ) {
                    const int gain = mostPoints( who[i] ) * 2 - _deeds[who[i]].points;
                    if ( gain <= 0 )
                        continue;
                    char by[12], gains[48];
                    snprintf( by, sizeof by, "%d", gain );
                    phrase( "mana_vortex_dialog.icon_text", gains, sizeof gains );
                    change( gains, sizeof gains, "%gain", by );
                    say->of[say->rows] = static_cast<int16_t>( who[i] );
                    say->of[Say::SEAT + say->rows] = static_cast<int16_t>( std::find_if( a.stack, a.stack + STACKS, [&]( const Stack & k ) { return k.what == ( HERO | who[i] ); } ) - a.stack );
                    namesOf( who + i, 1, say->row[say->rows], sizeof say->row[0] );
                    face( who[i], gains + ( gains[0] == ' ' ) );
                    ++say->rows;
                }
                break;
            }
            for ( int i = 0; i < heroes && !( vortex && s.left ); ++i ) {
                Deeds & d = _deeds[who[i]];
                const int most = mostPoints( who[i] ), to = vortex ? most * 2 : most * FILLS[std::clamp( k, 0, 4 )] / 100;
                if ( d.points >= to )
                    continue;
                namesOf( who + i, 1, names, sizeof names );
                names[30] = 0;
                iconOf( "spell_points", to - d.points, POINTS, names );
                d.points = static_cast<int16_t>( to );
                some = true;
            }
            const int keep = say->icons;
            tells( vortex && s.left ? "help_empty" : !heroes ? "no_heroes" : some ? "initial" : vortex ? "empty" : "full" );
            say->icons = static_cast<uint8_t>( keep );
            if ( vortex && some )
                s.left = WEEK;
            break;
        }
        case IS_ARENA:
            once( [this]( const int hero ) {
                _deeds[hero].defence = static_cast<int8_t>( std::min( _deeds[hero].defence + 3, 120 ) );
                iconOf( "melee_defense", 3, DEFENCE, _map->hero[hero].name );
            } );
            break;
        case IS_TRAINING:
            once( [this]( const int hero ) {
                _deeds[hero].attack = static_cast<int8_t>( std::min( _deeds[hero].attack + 3, 120 ) );
                iconOf( "damage", 3, DAMAGE, _map->hero[hero].name );
            } );
            break;
        case IS_SHRINE: {
            if ( s.many >= _spells )
                return;
            const Told k = told( s.many );
            uint16_t anew[STACKS];
            int n = 0;
            bool some = false;
            for ( int i = 0; i < heroes; ++i )
                if ( _deeds[who[i]].known[s.many >> 3] >> ( s.many & 7 ) & 1 )
                    some = true;
                else if ( learnSpell( who[i], s.many ) )
                    anew[n++] = who[i];
            s.kind = static_cast<uint8_t>( s.kind | 1 << me );
            tells( n ? "initial" : some ? "empty" : "denied" );
            icon( static_cast<Say::Set>( Say::SPELL + k.school ), k.icon, k.name, 0, true );
            for ( int i = 0; i < n; ++i )
                face( anew[i], nameless( anew[i] ) );
            if ( !n && !some ) {
                char name[40];
                const int is_ = skill::LIFE + k.school;
                titleOfSkill( is_, k.level, name, sizeof name );
                icon( static_cast<Say::Set>( Say::SKILL + skill::familyOf( is_ ) ), Store::hash( skill::WORD[is_], static_cast<uint32_t>( strlen( skill::WORD[is_] ) ) ), name, k.level, true );
            }
            break;
        }
        case IS_SCHOOL:
        case IS_ALTAR:
            s.kind = static_cast<uint8_t>( s.kind | 1 << me );
            enrols( std::any_of( a.stack, a.stack + STACKS, []( const Stack & k ) { return k.what != NONE && k.what & HERO; } ) );
            break;
        case IS_STONE:
            once( [this]( const int hero ) { learn( hero, 1000 ); } );
            break;
        case IS_SPRING:
            once( [this]( const int hero ) {
                _deeds[hero].more = static_cast<int16_t>( _deeds[hero].more + 3 );
                _deeds[hero].points = static_cast<int16_t>( _deeds[hero].points + 3 );
                iconOf( "spell_points", 3, POINTS, _map->hero[hero].name );
            } );
            break;
        case IS_TREE: {
            const int cost = s.kind == GOLD ? TREE_GOLD : TREE_GEMS;
            for ( int i = 0; i < heroes; ++i )
                if ( !visited( who[i], false ) ) {
                    say->of[say->rows] = static_cast<int16_t>( who[i] );
                    namesOf( who + i, 1, say->row[say->rows], sizeof say->row[0] );
                    ++say->rows;
                }
            if ( !say->rows ) {
                tells( heroes ? "empty" : "no_heroes" );
                break;
            }
            tells( "initial" );
            put( cost, s.kind );
            /* the game's window: a level, who may have it, and what it costs */
            say->layout = Say::TREE;
            char prize[24];
            phrase( "plus_1_level.tree_of_knowledge", prize, sizeof prize );
            icon( Say::STAT, hashed( "experience" ), prize );
            say->rows = std::min<uint8_t>( say->rows, 6 ); /* eight pictures at most */
            for ( int i = 0; i < say->rows; ++i )
                face( say->of[i], say->row[i] );
            iconOf( s.kind, cost );
            if ( char * const end = strchr( say->icon[say->icons - 1].words, ' ' ) ) /* the number alone: its place is small, and the picture says of what */
                *end = 0;
            say->kind = say->rows > 1 && funds[me][s.kind] >= cost ? Say::CHOOSES : Say::ASKS;
            say->poor = funds[me][s.kind] < cost;
            break;
        }
        case IS_PORTAL:
            goes( IS_PORTAL );
            break;
        case IS_ONE_WAY:
            goes( IS_EXIT );
            break;
        case IS_FERRY:
            goes( IS_FERRY );
            break;
        case IS_WHIRLPOOL:
            goes( IS_WHIRLPOOL );
            break;
        case IS_EXIT:
            tells( "initial" );
            break;
        case IS_TUNNEL:
            if ( s.what[0] == NONE )
                tells( "denied" );
            else
                jump( s.what[0] );
            break;
        case IS_TENT:
            if ( const int k = among( p.sort, KEYS ); k >= 0 ) {
                const bool had = _keys[me] >> k & 1;
                _keys[me] = static_cast<uint8_t>( _keys[me] | 1 << k );
                tells( had ? "empty" : "initial" );
                passes(); /* the gates of its colour stand open */
            }
            break;
        case IS_GATE:
        case IS_GUARD: {
            const bool has = hasKey( p );
            tells( has ? "accepted" : "denied" );
            say->kind = has && is == IS_GUARD ? Say::ASKS : Say::TELLS;
            Place tent = p;
            tent.kind = kindOf( { "keymaster_tent", 14 } );
            words( tent, "name", names, sizeof names );
            put( "%keymaster_tent_name", names );
            break;
        }
        case IS_HUT:
        case IS_QUEST_GATE:
        case IS_QUEST_GUARD:
            questVisit();
            break;
        case IS_BOX: /* whatever its events are */
            placed( p.text ? script::named( _map->text + p.text, static_cast<uint32_t>( strlen( _map->text + p.text ) ) ) : 0, p.thing );
            break;
        case IS_PRISON:
            frees( _at );
            break;
        case IS_CHAIN:
        case IS_NOTHING:
            break;
        default:
            if ( !calledOn() )
                note( "nothing happens here yet" );
        }
        _table = nullptr;
        if ( t.owner == me && _against == PEACE && ( is == IS_MINE || is == IS_OLD_MINE || is == IS_GARRISON || is == IS_YARD || is == IS_LIGHT ) )
            comes( t );
        settlesDown();
    }

    const char * World::useOf( const Place & p ) const
    {
        static const char * const BEEN = "visited.object", * const NONE_ = "no_benefit.object";
        const Is is = KIND[p.kind].is;
        if ( is == IS_TENT )
            return hasKey( p ) ? BEEN : nullptr;
        if ( chosen < 0 )
            return nullptr;
        const Army & a = _army[chosen];
        const March & m = _march[chosen];
        uint16_t who[STACKS];
        const int heroes = heroesOf( a, who ), at = static_cast<int>( &p - _map->place );
        const auto blessed = [&]( const int slot ) { return m.blessed >> slot & 1 ? NONE_ : nullptr; };
        switch ( is ) {
        case IS_ARENA:
        case IS_TRAINING:
        case IS_STONE:
        case IS_SPRING:
        case IS_TREE:
            for ( int i = 0; i < heroes; ++i )
                if ( std::none_of( _visit, _visit + _visits, [&]( const Pair & v ) { return v.a == at && v.b == who[i]; } ) )
                    return nullptr;
            return heroes ? BEEN : nullptr;
        case IS_BOOSTER:
        case IS_LODGE:
            return m.left[is == IS_BOOSTER ? std::max( among( p.sort, BOOSTERS ), 0 ) : 4 + std::max( among( p.sort, LODGES ), 0 )] ? NONE_ : nullptr;
        case IS_LUCKY:
            for ( int i = 0; i < 8; ++i )
                if ( !strcmp( LUCKY[i].word, KIND[p.kind].word ) )
                    return blessed( i );
            return nullptr;
        case IS_FOUNTAIN: {
            const int k = among( p.sort, FOUNTAINS );
            return k > 3 ? blessed( k == 4 ? FORTUNE : YOUTH ) : nullptr;
        }
        case IS_TEMPLE:
        case IS_ANY_TEMPLE: {
            const int of = std::max( among( p.sort, TEMPLES ), 0 );
            return fervour( a, of ) ? blessed( PRAYED + of ) : NONE_;
        }
        case IS_MANA: {
            const int k = among( p.sort, WELLS );
            for ( int i = 0; i < heroes; ++i )
                if ( const int most = mostPoints( who[i] ); _deeds[who[i]].points < ( k == 5 ? most * 2 : most * FILLS[std::clamp( k, 0, 4 )] / 100 ) && !( k == 5 && _state[at].left ) )
                    return nullptr;
            return heroes ? NONE_ : nullptr; /* creatures alone have not been there */
        }
        default:
            return nullptr;
        }
    }
    /* how much such an army's morale gains in a temple of that alignment */
    int World::fervour( const Army & a, const int of ) const
    {
        int most = 0;
        for ( const Stack & k : a.stack ) {
            if ( k.what == NONE )
                continue;
            const int is = k.what & HERO ? alignmentOf( k.what & ~HERO ) : _creature[k.what].alignment, far = ( is - of + 5 ) % 5;
            most = std::max( most, is >= 5 ? 0 : !far ? 2 : far == 1 || far == 4 ? 1 : 0 );
        }
        return most;
    }
    bool World::hasKey( const Place & p ) const
    {
        const int k = among( p.sort, KEYS );
        return k >= 0 && me < PLAYERS && _keys[me] >> k & 1;
    }

    void World::answer( const int choice )
    {
        if ( say->kind == Say::RUNS )
            return shied( choice );
        if ( replies( choice ) )
            return;
        const Say::Kind was = say->kind;
        const int of = choice > 0 && choice <= say->rows ? say->of[choice - 1] : -1;
        say->kind = Say::NOTHING;
        say->icons = say->rows = 0;
        say->layout = Say::PLAIN;
        say->above = 0;
        say->poor = false;
        jumped = false;
        if ( was < Say::ASKS || _at < 0 || ( chosen < 0 && !sheltered( _map->thing[_map->place[_at].thing] ) ) )
            return;
        Table texts( *_store, _mute ? "" : TEXTS );
        _table = &texts;
        const Place & p = _map->place[_at];
        Thing & t = _map->thing[p.thing];
        const State & s = _state[_at];
        if ( p.guarded ) {
            _against = choice > 0 ? A_PLACE : PEACE;
            _table = nullptr;
            return;
        }
        switch ( KIND[p.kind].is ) {
        case IS_TREASURE:
            if ( choice > 0 ) { /* shared among the heroes */
                uint16_t who[STACKS];
                const int n = heroesOf( _army[chosen], who );
                tells( "experience" );
                char more_[16];
                snprintf( more_, sizeof more_, "%d", s.many - LESS );
                put( "%experience", more_ );
                for ( int i = 0; i < n; ++i )
                    learn( who[i], static_cast<uint32_t>( s.many - LESS ) / n );
            }
            else {
                gain( me, GOLD, s.many );
                say->kind = Say::RISES;
                snprintf( say->text, sizeof say->text, "+%d %s", s.many, _word[GOLD] );
            }
            take( t );
            break;
        case IS_SCHOOL:
        case IS_ALTAR:
            if ( Class c; choice > 0 && classOf( _at, -1, c ) ) {
                if ( was == Say::LEARNS )
                    studies( c, true ); /* they choose for themselves */
                else if ( KIND[p.kind].is == IS_ALTAR )
                    take( t ); /* it is destroyed */
            }
            break;
        case IS_GEM:
            if ( of >= 0 )
                gem( of );
            else if ( choice > 0 )
                take( t );
            break;
        case IS_TREE:
            if ( of >= 0 )
                learnOfTree( of );
            break;
        case IS_LAIR: /* a lamp's wish: without an answer the first of them */
            if ( was == Say::CHOOSES )
                wished( of >= 0 ? of : say->of[0] );
            break;
        case IS_MANA: /* the vortex */
            if ( of >= 0 ) {
                _deeds[of].points = static_cast<int16_t>( std::max<int>( _deeds[of].points, mostPoints( of ) * 2 ) );
                _state[_at].left = WEEK;
                tells( "Accepted" );
            }
            break;
        case IS_PORTAL:
        case IS_ONE_WAY:
        case IS_FERRY:
            if ( of >= 0 )
                jump( static_cast<uint32_t>( of ) );
            break;
        case IS_GUARD:
            if ( choice > 0 )
                unchain( _at );
            break;
        default:
            settlesOn( choice, of );
        }
        _table = nullptr;
        settlesDown();
    }

    /* and every chain that touches it, or one that does */
    void World::unchain( const int place )
    {
        const auto near = [this]( const Thing & a, const Thing & b ) {
            const Head *const g = _view->headOf( a ), *const h = _view->headOf( b );
            if ( !g || !h || a.level != b.level )
                return false;
            const int r = std::max( b.row - a.row - g->rows, a.row - b.row - h->rows ), c = std::max( b.column - a.column - g->columns, a.column - b.column - h->columns );
            return r <= 0 && c <= 0 && ( r < 0 || c < 0 );
        };
        uint16_t * const list = static_cast<uint16_t *>( bigAlloc( _map->places * sizeof( uint16_t ) ) );
        uint32_t n = 0;
        if ( list )
            list[n++] = static_cast<uint16_t>( place );
        for ( uint32_t k = 0; k < n; ++k )
            for ( uint32_t i = 0; i < _map->places; ++i )
                if ( KIND[_map->place[i].kind].is == IS_CHAIN && std::find( list, list + n, i ) == list + n && near( _map->thing[_map->place[list[k]].thing], _map->thing[_map->place[i].thing] ) )
                    list[n++] = static_cast<uint16_t>( i );
        for ( uint32_t k = 0; k < n; ++k )
            take( _map->thing[_map->place[list[k]].thing] );
        bigFree( list );
    }
}
